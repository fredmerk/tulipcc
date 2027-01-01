# SPDX-License-Identifier: MIT
[CmdletBinding()]
param(
    [ValidateNotNullOrEmpty()][string]$Reference = 'main',
    [switch]$DryRun,
    [string]$ImpactConcern,
    [switch]$FullApproved,
    [string]$FullReason,
    [ValidateSet('Quick', 'Integration', 'Full')][string]$Profile,
    [ValidateNotNullOrEmpty()][string]$SkipAudioReason
)

function Get-ModulaScope([string[]]$Paths, [string]$Concern) {
    # Exact module-owned files only. A shared directory or a name prefix
    # alone is insufficient. Add mappings only when ownership is reviewed.
    $noju = @(
        'tulip/shared/modula/noju_module.c', 'tulip/shared/modula/noju_parameters.h',
        'tulip/shared/modula/noju_presets.h', 'tulip/shared/modula_ui/noju_control.h',
        'tulip/shared/modula_ui/noju_owner.h', 'tulip/shared/modula_ui/noju_view.c',
        'tulip/shared/modula_ui/noju_view.h', 'tulip/windows/win_noju.c',
        'tulip/windows/win_noju.h', 'tulip/esp32s3/qualification_noju.h',
        'tools/test_noju_controls.c', 'tools/test_noju_controls.py',
        'tools/noju_gain_001/measure.c', 'tools/noju_gain_001/measure.py',
        'tools/noju_sound_001/gesture.h', 'tools/noju_sound_001/listen.c',
        'tools/noju_sound_001/probe.c', 'tools/noju_sound_001/render.py',
        'tools/noju_sound_001/report.py', 'tools/noju_sound_001/test_report.py'
    )
    $module = $false
    $unknown = $platform = $null
    foreach ($path in $Paths) {
        if ($path -cmatch '^(docs/.+|[^/]+|\.vscode/README-[^/]+|.+/README)\.md$' -or
            $path -cmatch '^docs/design/[^/]+\.(png|webp)$') { continue }
        if ($path -cin $noju) { $module = $true; continue }
        if ($path -cmatch '^(amy($|/)|tulip/|lv_binding_micropython_tulip/|tools/|\.vscode/|\.github/|assets/|LICENSES/|docs/audit/)' -or
            $path -cin @('VERSION', '.gitmodules', '.gitignore', '.python-version', 'requirements.txt',
                          'LICENSE', 'railway.json', 'tulipcc.code-workspace')) {
            if (!$platform) { $platform = $path }
        } elseif (!$unknown) { $unknown = $path }
    }
    if ($platform -and !$Concern) {
        $reason = "Outside module ownership: $platform"
        if ($unknown) { $reason += " (also unmapped: $unknown)" }
        return @{ scope = 'Platform'; reason = $reason }
    }
    if ($Concern -or $unknown) {
        $reason = if ($Concern) { $Concern } else { "Unmapped path: $unknown" }
        return @{ scope = 'Indeterminate'; reason = $reason }
    }
    if ($module) { return @{ scope = 'Instrument'; reason = 'Only NOJU owns the functional changes' } }
    if (!$Paths) { return @{ scope = 'Unchanged'; reason = 'No paths changed since the reference' } }
    return @{ scope = 'Documentation'; reason = 'Only documentation paths changed' }
}

function Get-ModulaDecision($Root, $Reference, $Concern) {
    function Read-ChangeGit {
        $output = & git --no-optional-locks -C $Root -c core.quotePath=true @args
        if ($LASTEXITCODE) { throw "Git could not establish scope ($($args[0]))" }
        $output
    }
    $base = $null
    try {
        $base = Read-ChangeGit rev-parse --verify --quiet --end-of-options "$Reference^{commit}"
        $head = Read-ChangeGit rev-parse HEAD
        Read-ChangeGit merge-base --is-ancestor $base $head
        # Separate layers retain intermediate edits even when a later edit
        # cancels them. Split renames into deletion and addition on both sides.
        $flags = @('--name-only', '--no-renames', '--no-ext-diff', '--no-textconv', '--ignore-submodules=none')
        if (Read-ChangeGit ls-files --unmerged --) { throw 'Resolve unmerged entries before classification' }
        $paths = @(
            Read-ChangeGit log --format= --no-show-signature --full-history --diff-merges=first-parent @flags "$base..$head" --
            Read-ChangeGit diff @flags --cached $head --
            Read-ChangeGit diff @flags --
            Read-ChangeGit ls-files --others --exclude-standard --
        ) | Where-Object { $_ -ne '' } | Sort-Object -CaseSensitive -Unique
        $result = Get-ModulaScope -Paths $paths -Concern $Concern
        $result.compared = $true
    } catch {
        $result = @{ scope = 'Indeterminate'; reason = $_.Exception.Message }
    }
    $result.reference = "$Reference $base".Trim()
    $result
}

function Invoke-ValidationStep {
    param($Run, [string]$Name, [string]$Program, [string[]]$Arguments,
          [string[]]$Expected, [string[]]$Requires, [string]$AllowedSkip,
          [string]$IdentityPath, [string]$Configuration)

    $timer = [Diagnostics.Stopwatch]::StartNew()
    $log = Join-Path $Run.Directory "$Name.log"
    $result = [ordered]@{ name = $Name; status = 'FAIL'; exitCode = $null
        reason = ''; allowedSkip = $false; seconds = 0; log = $log }
    $blocked = @($Run.Steps | Where-Object { $_.name -in $Requires -and $_.status -ne 'PASS' })
    if ($blocked.Count) {
        $result.status = 'SKIP'
        $result.reason = 'Failed prerequisite: ' + ($blocked.name -join ', ')
        Set-Content -LiteralPath $log -Value $result.reason
    } else {
        Set-Content -LiteralPath $log -Value '' -Encoding UTF8
        try {
            if (!(Test-Path -LiteralPath $Program -PathType Leaf)) {
                throw "Child executable unavailable: $Program"
            }
            $ErrorActionPreference = 'Continue'
            & $Program @Arguments 2>&1 | ForEach-Object { $_.ToString() } |
                Add-Content -LiteralPath $log -Encoding UTF8 -ErrorAction Stop
            $result.exitCode = $LASTEXITCODE
            $ErrorActionPreference = 'Stop'
            $lines = @(Get-Content -LiteralPath $log)
            if ($null -eq $result.exitCode -or $result.exitCode -ne 0) {
                $result.reason = 'Child process failed'
            } else {
                foreach ($pattern in $Expected) {
                    if (@($lines -cmatch $pattern).Count -ne 1) {
                        $result.reason = "Expected exactly one match for $pattern"
                        break
                    }
                }
                if (!$result.reason -and $IdentityPath) {
                    $identity = Get-Content -Raw -LiteralPath $IdentityPath | ConvertFrom-Json
                    if ($identity.revision -ne $Run.revision -or $identity.dirty -ne $Run.dirty -or
                        $identity.version -ne $Run.version -or $identity.target -ne 'windows-x86_64' -or
                        $identity.configuration -ne $Configuration) {
                        throw "Build identity does not match $Configuration for this run"
                    }
                    $result.identity = $identity
                }
                $skipLines = @($lines -cmatch "^OK \(skipped=|\.\.\. skipped |^setUpClass .*skipped")
                if (!$result.reason) {
                    if ($AllowedSkip -and $skipLines.Count -eq 3) {
                        $result.status = 'SKIP'
                        $result.allowedSkip = $true
                        $result.reason = $AllowedSkip
                    } elseif ($skipLines.Count -or $AllowedSkip) {
                        $result.reason = 'Unexpected or missing skip evidence'
                    } else {
                        $result.status = 'PASS'
                    }
                }
            }
        } catch {
            $result.reason = $_.Exception.Message
        }
    }
    $result.seconds = [Math]::Round($timer.Elapsed.TotalSeconds, 3)
    $Run.Steps.Add([pscustomobject]$result)
    Write-Host ('{0,-4} {1,-22} {2,7:F2} s  exit={3}  {4}  {5}' -f
        $result.status, $Name, $result.seconds, $result.exitCode, $result.reason, $log)
}

function Get-ValidationOutcome($Run) {
    if (!$Run.Steps.Count -or @($Run.Steps | Where-Object {
        $_.status -eq 'FAIL' -or ($_.status -eq 'SKIP' -and !$_.allowedSkip)
    }).Count) { return 'FAIL' }
    if (@($Run.Steps | Where-Object status -eq 'SKIP').Count) { return 'INCOMPLETE' }
    return 'PASS'
}

function Invoke-WindowsChecks {
    $python = (Get-Command python.exe -CommandType Application | Select-Object -First 1).Source
    & $python -c 'import sys; sys.exit(sys.flags.optimize)'
    if ($LASTEXITCODE -ne 0) { throw 'The selected Python must run with assertions enabled.' }

    foreach ($name in 'PSModulePath', 'MODULA_WINDOWS_TEST_OUTPUT', 'MODULA_WINDOWS_TEST_OBJECTS',
                      'MODULA_WINDOWS_AUDIO_SKIP', 'M0_PLAYBACK_DEVICE', 'M0_CAPTURE_DEVICE', 'Path') {
        $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
    }
    # Child Windows PowerShell can discover its built-in modules even under a different parent shell.
    $env:PSModulePath = Join-Path $PSHOME 'Modules'
    $env:MODULA_WINDOWS_TEST_OUTPUT = $null
    $env:MODULA_WINDOWS_TEST_OBJECTS = $null
    $env:MODULA_WINDOWS_AUDIO_SKIP = $null
    # Exercise the same audio defaults as the desktop launcher.
    $env:M0_PLAYBACK_DEVICE = $null
    $env:M0_CAPTURE_DEVICE = $null
    $toolchain = if ($env:TULIP_DESKTOP_TOOLCHAIN) { $env:TULIP_DESKTOP_TOOLCHAIN } else {
        Join-Path $root '.idf/host/w64devkit/bin'
    }
    $env:Path = "$toolchain;$env:Path"
    $ps = Join-Path $PSHOME 'powershell.exe'
    $psFlags = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File')
    function Invoke-NojuControls($config) {
        Invoke-ValidationStep $run "noju-$config" $python @('tools/test_noju_controls.py', $config) @(
            '^PASS: NO-JU and NO-55 RGB332, PANIC touch, MIDI pulses, losses and review$',
            '^PASS: MIDI settings coalesce across stalled storage, Save, Program Change, Revert and PANIC$',
            '^PASS: blocked MIDI write coalesced to device B channel 2 after disconnect$',
            '^PASS: PANIC during blocked Save$', '^PASS: WinMM scenario --panic-fence$',
            '^PASS: circular 128 slots, numeric and duplicate name lookup$',
            '^PASS: Save completion survives MIDI before LVGL read$',
            '^PASS: asynchronous Save, edited reference, MIDI switch, retained stop and restart$',
            '^PASS: live pitch, waveform dependencies and ADSR on sustained voices$', '^PASS: unified selector, named Save and MIDI programs$', '^PASS: 25 widgets,', '^PASS: WinMM scenario --input-change-audio$',
            '^PASS: WinMM scenario --combined-midi-load$', '^PASS: WinMM scenario --loss-release-during-failed-cleanup$'
        ) -Requires "windows-$config"
    }
    if (!$instrument) {
        $presetExe = Join-Path $run.directory 'preset.exe'
        Invoke-ValidationStep $run 'preset-build' (Join-Path $toolchain 'gcc.exe') @(
            '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Itulip/shared',
            'tools/test_preset.c', 'tulip/shared/modula/preset.c', '-o', $presetExe)
        Invoke-ValidationStep $run 'preset' $presetExe @() @(
            '^PASS: independent preset banks, boundaries, recovery and faults$') -Requires 'preset-build'
    }
    $debugBuild = 'windows-debug'
    $standardIdentity = 'tulip/windows/build-standard/native/build_identity.json'
    Invoke-ValidationStep $run $debugBuild $ps ($psFlags + '.vscode/Build-Desktop.ps1' + @('-Configuration', 'Debug')) @('^Simulateur : ') -IdentityPath $standardIdentity -Configuration Debug
    if (!$instrument) {
        Invoke-ValidationStep $run 'miniaudio-glue' $python @('tools/test_windows_miniaudio_lifecycle.py') @('^Windows Miniaudio startup, partial failure, shutdown and restart passed$') -Requires $debugBuild
    }
    $cli = @('tools/test_win_midi_cli.py', 'LauncherEvidenceTests',
        'WinMmCliTests.test_rejects_invalid_invocations', 'WinMmCliTests.test_standalone_opt_in')
    if ($Profile -eq 'Quick') {
        if ($instrument) {
            Invoke-NojuControls 'debug'
        } else {
            Invoke-ValidationStep $run 'midi-cli' $python ($cli + 'WinMmCliTests.test_default') @('^Ran 6 tests in ', '^OK$')
        }
        Invoke-ValidationStep $run 'amy-core' $python @('tools/test_amy_core.py') @('^PASS: overload cold recovery ', '^NOJU combined: AMY heap ', '^PASS: NOJU complete saved sound, PCM, rejection, reset and restart$', '^PASS: ROBUSTNESS-001 boundaries and recovery$', '^PASS: NOJU live edits on both tones, held and sustained$', '^PASS: PANIC PCM, contention, saturation, tails and fresh notes$', '^PASS: 256 live factory pairs, pedal, tails and rapid recall$') -Requires $debugBuild
    } else {
        Invoke-ValidationStep $run 'result-contract' $ps ($psFlags + 'tools/Test-ModulaValidation.ps1') @(
            '^Validation result contract passed\.$')
        $releaseBuild = 'windows-release'
        Invoke-ValidationStep $run $releaseBuild $ps ($psFlags + '.vscode/Build-Desktop.ps1' + @('-Configuration', 'Release')) @('^Simulateur : ') -IdentityPath $standardIdentity -Configuration Release
        if ($Profile -eq 'Full') {
            Invoke-ValidationStep $run 'midi-cli-and-burst' $python ($cli + 'WinMmCliTests.test_synthetic_baseline') @('^Ran 6 tests in ', '^OK$', '^burst seconds=')
        } else {
            Invoke-ValidationStep $run 'midi-cli' $python $cli @('^Ran 5 tests in ', '^OK$')
        }
        foreach ($config in 'debug', 'release') {
            Invoke-NojuControls $config
        }
        Invoke-ValidationStep $run 'windows-shutdown' $python @('tools/test_windows_display_shutdown.py') @(
            '^preset-stall: exit 1 .*teardown verified$', '^settings-stall: exit 1 .*teardown verified$', '^normal: exit 0 ', '^midi-retention-wait-failure: exit 77 .*retention backoff verified$'
        ) -Requires @($debugBuild, $releaseBuild)
        $coverageArgs = $psFlags + 'tools/Measure-WindowsCoverage.ps1'
        $smoke = '^OK$'
        if ($SkipAudioReason) {
            $coverageArgs += @('-SkipAudioReason', $SkipAudioReason)
            $smoke = '^OK \(skipped=2\)$'
        }
        Invoke-ValidationStep $run 'windows-coverage' $ps $coverageArgs @(
            '^Ran 7 tests in ', $smoke, '^PASS: WinMM scenario default$', '^Report: '
        ) -Requires $releaseBuild -AllowedSkip $SkipAudioReason -IdentityPath 'tulip/windows/build-coverage/native/build_identity.json' -Configuration Coverage
        Invoke-ValidationStep $run 'esp-host-audio' $python @('tools/test_esp32_amy.py') @(
            '^PASS: 57 UI and audio-off owner cases$', '^Owner overload via fill task: two restarts and terminal stop passed$',
            '^Owner terminal UI: cooperative stop, retention=0 passed$', '^Owner terminal UI: cooperative stop, retention=1 passed$',
            '^Owner UI stall retained until explicit release passed$', '^Owner shutdown during recovery suppressed restart$',
            '^Overload then short write before confirmation: RAM retry passed$',
            '^Late UI after terminal audio retained=0 passed$', '^Late UI after terminal audio retained=1 passed$',
            '^Main failed restart retried within the restart budget$')
        Invoke-ValidationStep $run 'esp-host-i2s' $python @('tools/test_idf_i2s_backport.py') @(
            '^14 DMA allocation failures, independent NULL cleanup, retry and teardown passed$',
            '^PM allocation failure returns OOM ')
        $gcc = Join-Path $toolchain 'gcc.exe'
        $storage = Join-Path $run.directory 'play-storage.exe'
        $lfs = 'tulip/esp32s3/third_party/littlefs'
        Invoke-ValidationStep $run 'play-storage-build' $gcc @(
            '-std=c11', '-O0', '-Wall', '-Wextra', '-Werror', '-DLFS2_MULTIVERSION', '-DLFS2_NO_MALLOC',
            '-DLFS2_NO_DEBUG', '-DMODULA_PLAY_WRITES', '-Itulip/esp32s3', '-Itools/test_esp32_storage',
            "-I$lfs", 'tools/test_esp32_storage/test_storage.c', 'tulip/esp32s3/native_storage.c',
            'tulip/shared/modula/midi_settings.c', "$lfs/lfs2.c", "$lfs/lfs2_util.c", '-o', $storage)
        Invoke-ValidationStep $run 'play-storage' $storage @() @(
            '^PASS: playable foreign file, temp and preference protection$', '^Native storage tests passed$'
        ) -Requires 'play-storage-build'
        foreach ($mode in 'ingress', 'tx') {
            $exe = Join-Path $run.directory "esp-midi-$mode.exe"
            $compile = "esp-midi-$mode-build"
            Invoke-ValidationStep $run $compile $gcc @('-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                '-Itools/test_esp32_midi', '-Itulip/esp32s3', "tools/test_esp32_midi/test_$mode.c",
                "tulip/esp32s3/native_midi_$mode.c", '-o', $exe)
            $marker = if ($mode -eq 'ingress') { '^M2-001F ingress: 12 scenarios passed,' } else {
                '^M2-001G TX: 11 scenarios passed$'
            }
            Invoke-ValidationStep $run "esp-midi-$mode" $exe @() @($marker) -Requires $compile
        }
        Invoke-ValidationStep $run 'license-inventory' $python @('tools/audit/check_licenses.py') @(
            '^Inventory consistency OK; not legal clearance$')
        if ($Profile -eq 'Full') {
            Invoke-ValidationStep $run 'esp-host-legacy-dma' $python @('tools/test_esp32_amy.py', 'legacy-dma-config') @(
                '^Legacy channel setup preserves both SDK DMA auto-clear defaults$')
            Invoke-ValidationStep $run 'noju-gain' $python @('tools/noju_gain_001/measure.py') $modulaGainEvidence -Requires $releaseBuild
            Invoke-ValidationStep $run 'r11-default' $ps ($psFlags + '.vscode/Build-Tulip.ps1' + '-Native') @(
                '^Project build complete\.')
            Invoke-ValidationStep $run 'r11-direct-qualification' $ps (
                $psFlags + '.vscode/Build-Tulip.ps1' + @('-Native', '-NativeAudio', '-NativeValidation',
                    '-NativeQualification', '-NativeScanout', 'DIRECT_PSRAM', '-ValidationWorkload', 'LOCAL')
            ) @('^Project build complete\.')
        }
    }
}

$modulaGainEvidence = @('^2670 cases$', '^Soft / hard / rails: 0 0 0$')

# The contract test dot-sources this file without executing a profile.
if ($MyInvocation.InvocationName -eq '.') { return }

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$decision = Get-ModulaDecision $root $Reference $ImpactConcern
$instrument = $decision.scope -eq 'Instrument'
$advice = switch ($decision.scope) {
    Documentation { 'None - Git diff and references only' }
    Unchanged { 'None - reuse applicable evidence or select an earlier baseline' }
    Instrument { 'Quick (NOJU) or Integration (R11) for missing evidence; short release play if needed' }
    Platform { 'Target affected components (Quick or Integration only if the bundle fits); propose Full with justification and await Fred' }
    Indeterminate { 'Resolve scope; propose Full with justification and await Fred' }
}
Write-Host "Reference: $($decision.reference)"
Write-Host "Scope: $($decision.scope)"
Write-Host "Reason: $($decision.reason)"
Write-Host "Recommended: $advice"
if ($DryRun -or !$PSBoundParameters.ContainsKey('Profile')) { return }
if ($decision.scope -in 'Documentation', 'Unchanged') { return }
if ($decision.scope -eq 'Indeterminate' -and (!$decision.compared -or $Profile -ne 'Full')) {
    throw 'Check the baseline and scope. Uncertain impact requires review.'
}
if ($Profile -eq 'Full' -and ($instrument -or !$FullApproved -or [string]::IsNullOrWhiteSpace($FullReason))) {
    throw 'Full requires platform or uncertain impact, a justification and explicit approval from Fred.'
}
if ($PSVersionTable.PSEdition -ne 'Desktop') { throw 'Run this entry point with Windows PowerShell (powershell.exe).' }
if ($PSBoundParameters.ContainsKey('SkipAudioReason') -and
    ($instrument -or $Profile -eq 'Quick' -or [string]::IsNullOrWhiteSpace($SkipAudioReason) -or $SkipAudioReason -match '[\r\n]')) {
    throw 'Use a single-line playback skip reason with platform Integration or Full.'
}
if ($env:PYTHONOPTIMIZE -and $env:PYTHONOPTIMIZE -ne '0') {
    throw 'Validation requires Python assertions. Clear PYTHONOPTIMIZE.'
}

$archive = Join-Path $root '.idf/validation'
$null = New-Item -ItemType Directory -Path $archive -Force
# The lock file remains in place. Its open handle excludes another profile in this checkout.
$lock = [IO.File]::Open((Join-Path $archive 'run.lock'), 'OpenOrCreate', 'Write', 'None')
$timer = [Diagnostics.Stopwatch]::StartNew()
$run = [ordered]@{
    profile = $Profile
    decision = $decision
    fullReason = $FullReason
    directory = Join-Path $archive ([guid]::NewGuid().ToString())
    steps = [Collections.Generic.List[object]]::new()
}
$saved = @{}
Push-Location $root
try {
    $null = New-Item -ItemType Directory -Path $run.directory
    $run.revision = & git rev-parse HEAD
    if ($LASTEXITCODE) { throw 'Could not read Git revision.' }
    $changes = & git status --porcelain --untracked-files=normal --ignore-submodules=none
    if ($LASTEXITCODE) { throw 'Could not read Git status.' }
    $run.dirty = [bool]$changes
    $run.version = (Get-Content VERSION -Raw).Trim()
    $r11Module = $instrument -and $Profile -eq 'Integration'
    $run.targets = if ($r11Module) { @('TULIP4_R11 Writes offline build') }
                   elseif ($Profile -eq 'Full') { @('windows-x86_64', 'TULIP4_R11 offline build') } else { @('windows-x86_64') }

    if ($r11Module) {
        $ps = Join-Path $PSHOME 'powershell.exe'
        Invoke-ValidationStep $run 'noju-r11-writes' $ps @(
            '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', '.vscode/Build-Tulip.ps1',
            '-Playable', 'Writes') @('^Project build complete\.')
        Write-Host 'Offline build only. Review module behavior and resource margins separately.'
    } else {
        Invoke-WindowsChecks
    }
} catch {
    $run.error = $_.Exception.Message
    Write-Warning $run.error
} finally {
    foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process') }
    Pop-Location
    $lock.Dispose()
}
$run.seconds = [Math]::Round($timer.Elapsed.TotalSeconds, 3)
$run.outcome = if ($run.error) { 'FAIL' } else { Get-ValidationOutcome $run }
$summary = Join-Path $run.directory 'summary.json'
$run | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $summary -Encoding UTF8
Write-Host ('{0} {1} in {2:F2} s  {3}' -f $run.outcome, $Profile, $run.seconds, $summary)
if ($run.outcome -eq 'FAIL') { exit 1 }
exit 0
