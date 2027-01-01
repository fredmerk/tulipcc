param(
    [switch]$PrepareOnly,
    [switch]$Flash,
    [switch]$ModuleProbe,
    [switch]$Modular,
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
$workload = $ValidationWorkload.ToUpperInvariant()
if ($SoundTrial) { $buildDir = 'build/noju-sound-001' }
$product = 'OFF'
if ($Modular) {
    if ($ModuleProbe -or $Playable -ne 'Writes') { throw 'Modular needs standalone Writes.' }
    $product = 'ON'
    $buildDir = 'build/modular-product'
}
$probe = 'OFF'
if ($ModuleProbe) {
    if ($Playable -ne 'Writes') { throw 'ModuleProbe requires -Playable Writes.' }
    $probe = 'ON'
    $buildDir = 'build/module-probe'
}
$scanout = $NativeScanout.ToUpperInvariant()
& $tulipPython (Join-Path $env:IDF_PATH 'tools\idf.py') `
    -B $buildDir -DMODULA_NATIVE=ON "-DMODULA_PLAYABLE=$mode" "-DMODULA_NATIVE_AUDIO=$audio" `
    "-DMODULA_NATIVE_VALIDATION=$validation" "-DMODULA_NATIVE_VALIDATION_WORKLOAD=$workload" `
    "-DMODULA_NATIVE_SCANOUT=$scanout" "-DMODULA_NATIVE_QUALIFICATION=$qualification" `
    "-DMODULA_PRODUCT=$product" "-DMODULA_MODULE_PROBE=$probe" "-DNOJU_SOUND_TRIAL=$SoundTrial" -DMICROPY_BOARD=TULIP4_R11 build
exit $LASTEXITCODE
