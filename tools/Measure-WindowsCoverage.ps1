# SPDX-License-Identifier: MIT
param([string]$SkipAudioReason)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$buildRoot = 'build-coverage/native'
$output = Join-Path $root "tulip/windows/$buildRoot"
$objects = Join-Path $output 'coverage/tulip/obj'
$focused = Join-Path $output 'focused'
$report = Join-Path $output 'report'
$python = (Get-Command python.exe -ErrorAction Stop).Source
$venv = Join-Path $root '.idf/windows-coverage/venv'
$reportPython = Join-Path $venv 'Scripts/python.exe'
$lock = Join-Path $PSScriptRoot 'windows-coverage-requirements.txt'
$toolchain = if ($env:TULIP_DESKTOP_TOOLCHAIN) { $env:TULIP_DESKTOP_TOOLCHAIN } else { Join-Path $root '.idf/host/w64devkit/bin' }
$toolchain = (Resolve-Path $toolchain).Path
$gcc = Join-Path $toolchain 'gcc.exe'
$gcov = Join-Path $toolchain 'gcov.exe'
$title = 'Windows measured-scope coverage'
$timer = [Diagnostics.Stopwatch]::StartNew()

function Invoke-Checked($program, $arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$program failed with exit code $LASTEXITCODE." }
}

function Invoke-Test($label, $program, $arguments, [string[]]$expected) {
    $log = Join-Path $report "$label.log"
    Set-Content -LiteralPath $log -Value '' -Encoding UTF8
    $ErrorActionPreference = 'Continue'
    & $program @arguments 2>&1 | ForEach-Object { $_.ToString() } | Set-Content -LiteralPath $log -Encoding UTF8
    $status = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    $lines = @(Get-Content -LiteralPath $log)
    $lines | Out-Host
    Add-Content $statusFile "$label`: exit $status (see $label.log)"
    if ($status -ne 0) { $failures.Add($label) }
    else {
        foreach ($pattern in $expected) {
            if (@($lines -cmatch $pattern).Count -ne 1) {
                Add-Content $statusFile "Missing or ambiguous evidence for ${label}: $pattern"
                $failures.Add($label)
            }
        }
    }
}

$saved = @{}
foreach ($name in 'PATH', 'MODULA_WINDOWS_TEST_OUTPUT', 'MODULA_WINDOWS_TEST_OBJECTS', 'MODULA_WINDOWS_AUDIO_SKIP', 'TULIP_DESKTOP_TOOLCHAIN') {
    $saved[$name] = [Environment]::GetEnvironmentVariable($name)
}
Push-Location $root
try {
    $env:PATH = "$toolchain;$env:PATH"
    $env:TULIP_DESKTOP_TOOLCHAIN = $toolchain
    $env:MODULA_WINDOWS_TEST_OUTPUT = $output
    $env:MODULA_WINDOWS_TEST_OBJECTS = 'coverage/tulip/obj'
    $env:MODULA_WINDOWS_AUDIO_SKIP = $SkipAudioReason
    if ((& $gcc -dumpfullversion) -ne ((& $gcov --version | Select-Object -First 1) -replace '^.*\s', '')) {
        throw 'Use GCC and gcov from the same version of the workspace toolchain.'
    }
    if (!(Test-Path -LiteralPath $reportPython)) { Invoke-Checked $python @('-m', 'venv', $venv) }
    $stamp = Join-Path $venv 'requirements.sha256'
    $hash = (Get-FileHash -LiteralPath $lock).Hash
    if (!(Test-Path -LiteralPath $stamp) -or (Get-Content -LiteralPath $stamp) -ne $hash) {
        Invoke-Checked $reportPython @('-m', 'pip', '--isolated', '--disable-pip-version-check', '--no-cache-dir', 'install', '--only-binary=:all:', '--require-hashes', '--index-url', 'https://pypi.org/simple', '-r', $lock)
        Invoke-Checked $reportPython @('-m', 'pip', 'check')
        Set-Content -LiteralPath $stamp -Value $hash -Encoding ASCII
    }

    & (Join-Path $root '.vscode/Simulate-Tulip.ps1') -BuildOnly -Configuration Coverage -ToolchainBin $toolchain -Python $python
    New-Item -ItemType Directory -Force $focused, $report | Out-Null
    Get-ChildItem -LiteralPath $objects, $focused -Recurse -File -Filter '*.gcda' |
        ForEach-Object { Remove-Item -LiteralPath $_.FullName }
    $statusFile = Join-Path $report 'test-status.txt'
    Set-Content -LiteralPath $statusFile $title
    $failures = [Collections.Generic.List[string]]::new()

    $midi = Join-Path $focused 'win-midi.exe'
    $module = Join-Path $focused 'module.exe'
    $preset = Join-Path $focused 'preset.exe'
    $flags = @('-O0', '-g', '--coverage', '-fprofile-update=atomic', '-Wall', '-Wextra', '-Werror')
    Invoke-Checked $gcc ($flags + @('-std=c11', 'tools/test_win_midi.c', 'tulip/shared/modula/midi_settings.c', '-o', $midi, '-lwinmm', '-luser32'))
    Invoke-Checked $gcc ($flags + @('-std=c11', 'tools/test_modula_module.c', 'tulip/shared/modula/module.c', '-o', $module))
    Invoke-Checked $gcc ($flags + @('-std=c11', '-Itulip/shared', 'tools/test_preset.c', 'tulip/shared/modula/preset.c', '-o', $preset))
    $smokeResult = if ($SkipAudioReason) { '^OK \(skipped=2\)$' } else { '^OK$' }
    Invoke-Test 'windows-smoke' $python @('tools/test_windows.py') @('^Ran 7 tests in ', $smokeResult)
    $skips = @(Select-String -Path (Join-Path $report 'windows-smoke.log') -Pattern "\.\.\. skipped|^setUpClass.*skipped")
    if ($skips.Count) { $skips.Line | Add-Content $statusFile }
    else { Add-Content $statusFile 'No unittest skips reported.' }
    Invoke-Test 'windows-midi' $midi @() @('^PASS: WinMM scenario ', '^PASS: WinMM scenario default$', '^PASS: MIDI messages, RX/TX notification/reset, backlog, contention, fairness, recovery, shutdown, failures and restart$')
    Invoke-Test 'module' $module @() @('^Registry, descriptors and lifecycle passed$')
    Invoke-Test 'module-underflow' $module @('underflow') @('^Leading canary detection passed$')
    Invoke-Test 'module-overflow' $module @('overflow') @('^Trailing canary detection passed$')
    Invoke-Test 'amy-core' $python @('tools/test_amy_core.py') @('^PASS: overload cold recovery ', '^NOJU combined: AMY heap ', '^PASS: NOJU complete saved sound, PCM, rejection, reset and restart$', '^PASS: ROBUSTNESS-001 boundaries and recovery$', '^PASS: NOJU live edits on both tones, held and sustained$', '^PASS: PANIC PCM, contention, saturation, tails and fresh notes$', '^PASS: 256 live factory pairs, pedal, tails and rapid recall$')

    Invoke-Test 'preset' $preset @() @('^PASS: independent preset banks, boundaries, recovery and faults$')
    Invoke-Test 'noju-controls' $python @('tools/test_noju_controls.py') @(
        '^PASS: RGB332 bounds, transparency and keyboard navigation$',
        '^PASS: PANIC during blocked Save$',
        '^PASS: 24 widgets, preset readback/recall, six held voices, rejected edits and final convergence$')

    # Use current link inputs to keep old objects and notes out of the report after renames.
    $objectPrefix = "$buildRoot/$env:MODULA_WINDOWS_TEST_OBJECTS/"
    $nativeUnits = (Get-Content -Raw -LiteralPath (Join-Path $objects 'link-args.txt')) -split '\s+' |
        Where-Object { $_.StartsWith("${objectPrefix}tulip/") -and $_.EndsWith('.o') } |
        ForEach-Object { $_.Substring($objectPrefix.Length) -replace '\.o$', '.c' } |
        Where-Object { $_ -notmatch '/(smallfont|bigfont|u8fontdata|u8g2_fonts)\.c$' }
    $nativeCounters = @($nativeUnits | ForEach-Object {
        $data = Join-Path $objects ($_ -replace '\.c$', '.gcda')
        $notes = [IO.Path]::ChangeExtension($data, 'gcno')
        if (Test-Path -LiteralPath $data -PathType Leaf) { $data }
        elseif (Test-Path -LiteralPath $notes -PathType Leaf) { $notes }
    })
    if (!$nativeCounters.Count) { throw 'No coverage data or notes found for linked Windows objects.' }

    $summaryPath = Join-Path $report 'summary.json'
    Invoke-Checked $reportPython (@('-m', 'gcovr', '--root', $root, '--gcov-executable', 'gcov',
        '--gcov-object-directory', $report,
        '--filter', '^tulip/(windows|shared)/', '--exclude', '/build-[^/]+/',
        '--exclude', '/(smallfont|bigfont|u8fontdata|u8g2_fonts)\.c$',
        '--html-title', $title, '--html-details', (Join-Path $report 'index.html'),
        '--json-summary', $summaryPath, '--print-summary', $focused) + $nativeCounters)
    $summary = Get-Content -Raw $summaryPath | ConvertFrom-Json
    $measured = @($summary.files | ForEach-Object { $_.filename.Replace('\', '/') })
    $espSources = Get-ChildItem 'tulip/esp32s3/*' -File -Include 'native_*.c', 'esp32s3_display.c', 'gt911_touchscreen.c' |
        ForEach-Object { "tulip/esp32s3/$($_.Name)" }
    $unmeasured = @($nativeUnits + $espSources | Sort-Object -Unique | Where-Object { $_ -notin $measured })
    Set-Content -LiteralPath (Join-Path $report 'unmeasured-sources.txt') -Value @(
        "$title. Sources below are outside the reported denominator.",
        'Lists missing Windows build units and native R11 counterparts.',
        $unmeasured
    )
    if (!$summary.line_total) { throw 'No measured first-party lines were found.' }
    $timer.Stop()
    Add-Content $statusFile ('Elapsed: {0:F1} seconds' -f $timer.Elapsed.TotalSeconds)
    Write-Host "Report: $(Join-Path $report 'index.html')"
    Write-Host "Test status and unmeasured source list: $report"
    if ($failures.Count) { throw ('Coverage produced with test failures: ' + ($failures -join ', ')) }
} finally {
    Pop-Location
    foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name, $saved[$name]) }
}
