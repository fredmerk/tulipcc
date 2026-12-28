# SPDX-License-Identifier: MIT
$ErrorActionPreference = 'Stop'
$entry = Join-Path $PSScriptRoot 'Invoke-ModulaValidation.ps1'
. $entry
$ps = Join-Path $PSHOME 'powershell.exe'
$dir = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$null = New-Item -ItemType Directory $dir
$run = @{ directory = $dir; steps = [Collections.Generic.List[object]]::new() }

function Assert-Equal($Actual, $Expected) {
    if ($Actual -cne $Expected) { throw "Expected [$Expected], received [$Actual]" }
}

function Invoke-Fixture($Name, $Code, $ExpectedStatus, $ExpectedExit, $SkipReason, [string[]]$Expected = @('^scenario done$')) {
    $encoded = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($Code))
    Invoke-ValidationStep $run $Name $ps @('-NoProfile', '-EncodedCommand', $encoded) $Expected -AllowedSkip $SkipReason
    $actual = $run.steps[$run.steps.Count - 1]
    Assert-Equal $actual.status $ExpectedStatus
    Assert-Equal $actual.exitCode $ExpectedExit
}

try {
    Invoke-Fixture 'valid' "Write-Output 'scenario done'" 'PASS' 0
    Assert-Equal (Get-ValidationOutcome $run) 'PASS'

    $skip = "Write-Output 'scenario done', 'test a ... skipped reason', 'test b ... skipped reason', 'OK (skipped=2)'"
    Invoke-Fixture 'allowed-skip' $skip 'SKIP' 0 'Explicit playback skip'
    Assert-Equal $run.steps[1].allowedSkip $true
    Assert-Equal (Get-ValidationOutcome $run) 'INCOMPLETE'

    Invoke-Fixture 'gain-zero' "Write-Output '2670 cases', 'Soft / hard / rails: 0 0 0'" 'PASS' 0 -Expected $modulaGainEvidence
    foreach ($counts in '1 0 0', '0 1 0', '0 0 1') {
        Invoke-Fixture "gain-nonzero-$($counts.Replace(' ', '-'))" "Write-Output '2670 cases', 'Soft / hard / rails: $counts'" 'FAIL' 0 -Expected $modulaGainEvidence
    }

    Invoke-Fixture 'unexpected-skip' $skip 'FAIL' 0
    Invoke-Fixture 'wrong-marker' "Write-Output 'different scenario done'" 'FAIL' 0
    Invoke-Fixture 'duplicate-marker' "Write-Output 'scenario done', 'scenario done'" 'FAIL' 0
    # Reuse a log name intentionally to verify empty child output cannot pass using the old marker.
    Invoke-Fixture 'valid' 'exit 0' 'FAIL' 0
    Invoke-Fixture 'child-failure' "Write-Output 'scenario done'; exit 77" 'FAIL' 77
    Invoke-Fixture 'later-pass' "Write-Output 'scenario done'" 'PASS' 0
    Invoke-ValidationStep $run 'blocked-child' $ps @() @() -Requires 'child-failure'
    Assert-Equal $run.steps[$run.steps.Count - 1].status 'SKIP'
    Assert-Equal $run.steps[$run.steps.Count - 1].allowedSkip $false
    Assert-Equal (Get-ValidationOutcome $run) 'FAIL'

    $ErrorActionPreference = 'Continue'
    & $ps -NoProfile -ExecutionPolicy Bypass -File $entry -Profile Typo *> (Join-Path $dir 'invalid.log')
    $invalidExit = $LASTEXITCODE
    & $ps -NoProfile -ExecutionPolicy Bypass -File $entry -Profile Quick -SkipAudioReason Test *> (Join-Path $dir 'incompatible.log')
    $incompatibleExit = $LASTEXITCODE
    $savedOptimize = $env:PYTHONOPTIMIZE
    try {
        $env:PYTHONOPTIMIZE = '1'
        & $ps -NoProfile -ExecutionPolicy Bypass -File $entry -Profile Quick *> (Join-Path $dir 'optimized.log')
        $optimizedExit = $LASTEXITCODE
        Assert-Equal $env:PYTHONOPTIMIZE '1'
    } finally {
        $env:PYTHONOPTIMIZE = $savedOptimize
    }
    $ErrorActionPreference = 'Stop'
    Assert-Equal ($invalidExit -ne 0) $true
    Assert-Equal ($incompatibleExit -ne 0) $true
    Assert-Equal ($optimizedExit -ne 0) $true
    Assert-Equal ([bool](Select-String -Quiet -LiteralPath (Join-Path $dir 'optimized.log') -Pattern 'requires Python assertions')) $true
    Write-Output 'Validation result contract passed.'
} finally {
    Get-ChildItem -LiteralPath $dir -File | Remove-Item
    Remove-Item -LiteralPath $dir
}
