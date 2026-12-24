param(
    [switch]$PrepareOnly,
    [switch]$Flash,
    [string]$Port = $env:TULIP_FLASH_PORT,
    [switch]$Native,
    [switch]$NativeAudio,
    [switch]$NativeValidation,
    [switch]$NativeQualification,
    [ValidateSet('BACKGROUND_ONLY','DIRECT_PSRAM','COMPOSITOR')]
    [string]$NativeScanout = 'BACKGROUND_ONLY',
    [ValidateSet('REFERENCE','LOCAL','QUANTIZED')]
    [string]$ValidationWorkload = 'REFERENCE'
)
$ErrorActionPreference = 'Stop'
if ($NativeAudio -and -not $Native) { throw 'NativeAudio requires -Native.' }
if ($NativeValidation -and (-not $Native -or -not $NativeAudio)) {
    throw 'NativeValidation requires -Native and -NativeAudio.'
}
if (-not $Native -and $PSBoundParameters.ContainsKey('NativeScanout')) {
    throw 'NativeScanout requires -Native.'
}
if (-not $NativeValidation -and $PSBoundParameters.ContainsKey('ValidationWorkload')) {
    throw 'ValidationWorkload requires -NativeValidation.'
}
if ($NativeQualification -and (-not $NativeValidation -or $NativeScanout -ne 'DIRECT_PSRAM' -or $ValidationWorkload -ne 'LOCAL')) {
    throw 'NativeQualification requires -NativeValidation -NativeScanout DIRECT_PSRAM -ValidationWorkload LOCAL.'
}
if ($Port -and $Port -notmatch '^COM[1-9][0-9]*$') {
    throw 'Port invalide : utiliser COM3, COM4, etc., ou laisser vide pour la detection automatique.'
}
. (Join-Path $PSScriptRoot 'Enter-TulipIdf.ps1')

if ($Native) {
    if ($Flash) { throw 'Native flashing is not enabled in this wrapper.' }
    if ($PrepareOnly) { exit 0 }
    $audio = if ($NativeAudio) { 'ON' } else { 'OFF' }
    $validation = if ($NativeValidation) { 'ON' } else { 'OFF' }
    $qualification = if ($NativeQualification) { 'ON' } else { 'OFF' }
    $buildDir = if ($NativeValidation) { 'build/native-validation' } else { 'build/native' }
    $workload = $ValidationWorkload.ToUpperInvariant()
    $scanout = $NativeScanout.ToUpperInvariant()
    & $tulipPython (Join-Path $env:IDF_PATH 'tools\idf.py') `
        -B $buildDir -DMODULA_NATIVE=ON "-DMODULA_NATIVE_AUDIO=$audio" `
        "-DMODULA_NATIVE_VALIDATION=$validation" "-DMODULA_NATIVE_VALIDATION_WORKLOAD=$workload" `
        "-DMODULA_NATIVE_SCANOUT=$scanout" "-DMODULA_NATIVE_QUALIFICATION=$qualification" `
        -DMICROPY_BOARD=TULIP4_R11 build
    exit $LASTEXITCODE
}

# The bootstrap skips submodule setup when the marker exists and still patches mpy-cross.
Push-Location (Join-Path $tulipRoot 'tulip\shared')
try {
    & 'C:\Program Files\Git\bin\bash.exe' ./grab_submodules.sh
    if ($LASTEXITCODE -ne 0) { throw 'Tulip submodule setup failed.' }
} finally { Pop-Location }

$tulipMake = Join-Path $tulipLocal 'host\w64devkit\bin\make.exe'
if (-not (Test-Path -LiteralPath $tulipMake)) {
    throw 'Missing workspace host toolchain (.idf/host/w64devkit). See README-esp-idf.md.'
}
& $tulipMake -C (Join-Path $tulipRoot 'micropython\mpy-cross') `
    "BUILD=$($tulipRoot.Replace('\', '/'))/.idf/mpy-cross" `
    "CC=$($tulipLocal.Replace('\', '/'))/host/w64devkit/bin/gcc.exe" `
    "PYTHON=$($tulipPython.Replace('\', '/'))" -j4
if ($LASTEXITCODE -ne 0) { throw 'mpy-cross build failed.' }
if (-not (Test-Path -LiteralPath $env:MICROPY_MPYCROSS)) {
    throw 'mpy-cross executable was not generated.'
}
if ($PrepareOnly) {
    Write-Host 'Tulip CC is ready. Press Ctrl+Shift+B to build.'
    exit 0
}
$tulipIdfArgs = @('-DMODULA_NATIVE=OFF', '-DMICROPY_BOARD=TULIP4_R11')
if ($Port) { $tulipIdfArgs += @('-p', $Port) }
$tulipIdfArgs += 'build'
if ($Flash) { $tulipIdfArgs += 'flash' }
& $tulipPython (Join-Path $env:IDF_PATH 'tools\idf.py') @tulipIdfArgs
exit $LASTEXITCODE
