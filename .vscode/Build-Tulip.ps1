param(
    [switch]$PrepareOnly,
    [switch]$Flash,
    [switch]$Maintenance,
    [switch]$Native = $true,
    [ValidateSet('Volatile','Writes')]
    [string]$Playable,
    [ValidateSet('A','FAST24','NOISE','LIVE')]
    [string]$SoundTrial,
    [switch]$NativeAudio,
    [switch]$NativeValidation,
    [switch]$NativeQualification,
    [ValidateSet('BACKGROUND_ONLY','DIRECT_PSRAM','COMPOSITOR')]
    [string]$NativeScanout = 'BACKGROUND_ONLY',
    [ValidateSet('REFERENCE','LOCAL','QUANTIZED')]
    [string]$ValidationWorkload = 'REFERENCE'
)
$ErrorActionPreference = 'Stop'
if (-not $Native) { throw 'Legacy Tulip builds are retired. See docs/LEGACY_TULIP_BUILD_MANIFEST.md.' }
if ($Flash) { throw 'Native flashing is not enabled in this wrapper.' }
if ($NativeValidation -and -not $NativeAudio) {
    throw 'NativeValidation requires -NativeAudio.'
}
if (-not $NativeValidation -and $PSBoundParameters.ContainsKey('ValidationWorkload')) {
    throw 'ValidationWorkload requires -NativeValidation.'
}
if ($NativeQualification -and (-not $NativeValidation -or $NativeScanout -ne 'DIRECT_PSRAM' -or $ValidationWorkload -ne 'LOCAL')) {
    throw 'NativeQualification requires -NativeValidation -NativeScanout DIRECT_PSRAM -ValidationWorkload LOCAL.'
}
. (Join-Path $PSScriptRoot 'Enter-TulipIdf.ps1')

if ($PrepareOnly) { exit 0 }
if ($SoundTrial -and $Playable -ne 'Volatile') { throw 'Sound trials require -Playable Volatile.' }
if ($Maintenance -and $Playable -ne 'Writes') { throw 'Maintenance requires -Playable Writes.' }
if ($Playable) {
    if ($NativeValidation -or $NativeQualification) { throw 'Playable is separate from QA.' }
    $NativeAudio = $true
    $NativeScanout = 'DIRECT_PSRAM'
}
$mode = if ($Playable) { $Playable.ToUpperInvariant() } else { 'OFF' }
$audio = if ($NativeAudio) { 'ON' } else { 'OFF' }
$validation = if ($NativeValidation) { 'ON' } else { 'OFF' }
$qualification = if ($NativeQualification) { 'ON' } else { 'OFF' }
$buildDir = if ($Playable) { "build/play-$($mode.ToLowerInvariant())" } elseif ($NativeValidation) { 'build/native-validation' } else { 'build/native' }
$wifi = if ($Maintenance) { 'ON' } else { 'OFF' }
if ($Maintenance) { $buildDir = 'build/wifi-writes' }
$workload = $ValidationWorkload.ToUpperInvariant()
if ($SoundTrial) { $buildDir = 'build/noju-sound-001' }
$scanout = $NativeScanout.ToUpperInvariant()
& $tulipPython (Join-Path $env:IDF_PATH 'tools\idf.py') `
    -B $buildDir -DMODULA_NATIVE=ON "-DMODULA_MAINTENANCE=$wifi" "-DMODULA_PLAYABLE=$mode" "-DMODULA_NATIVE_AUDIO=$audio" `
    "-DMODULA_NATIVE_VALIDATION=$validation" "-DMODULA_NATIVE_VALIDATION_WORKLOAD=$workload" `
    "-DMODULA_NATIVE_SCANOUT=$scanout" "-DMODULA_NATIVE_QUALIFICATION=$qualification" `
    "-DNOJU_SOUND_TRIAL=$SoundTrial" -DMICROPY_BOARD=TULIP4_R11 build
exit $LASTEXITCODE
