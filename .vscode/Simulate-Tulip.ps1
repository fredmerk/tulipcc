param(
    [switch]$BuildOnly, [switch]$SkipBuild, [switch]$NativeLvgl,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Debug',
    [string]$ToolchainBin = $env:TULIP_DESKTOP_TOOLCHAIN,
    [string]$SdlRoot = $env:TULIP_DESKTOP_SDL,
    [string]$Python = $env:TULIP_DESKTOP_PYTHON
)
$ErrorActionPreference = 'Stop'
$tulipRoot = Split-Path $PSScriptRoot -Parent
$tulipWindows = Join-Path $tulipRoot 'tulip/windows'
if (-not $ToolchainBin) { $ToolchainBin = Join-Path $tulipRoot '.idf/host/w64devkit/bin' }
$tulipTools = [IO.Path]::GetFullPath($ToolchainBin)
if (-not $Python) { $Python = (Get-Command python.exe -ErrorAction Stop).Source }
$tulipPython = $Python.Replace('\', '/')
$tulipSdl = $SdlRoot
if (-not $tulipSdl) {
    $tulipSdl = Join-Path $tulipRoot 'windows/_sdl/SDL2-2.30.9/x86_64-w64-mingw32'
}
if (-not $SdlRoot -and -not (Test-Path $tulipSdl)) {
    $tulipSdl = Join-Path $tulipWindows '_sdl/SDL2-2.30.9/x86_64-w64-mingw32'
}
$tulipSdl = [IO.Path]::GetFullPath($tulipSdl)
$tulipBuildRoot = if ($NativeLvgl) { 'build-standard/native' } else { 'build-standard' }
$tulipOutput = Join-Path $tulipWindows $tulipBuildRoot
$tulipExe = Join-Path $tulipOutput 'tulip.exe'
$tulipSavedEnvironment = @{}
foreach ($tulipEnvName in @('Path', 'MICROPY_MPYCROSS', 'MICROPY_MPYCROSS_DEPENDENCY')) {
    $tulipSavedEnvironment[$tulipEnvName] = [Environment]::GetEnvironmentVariable($tulipEnvName, 'Process')
}
try {
$env:Path = "C:\Program Files\Git\usr\bin;$tulipTools;$env:Path"
if (-not $SkipBuild) {
    foreach ($tulipRequired in @("$tulipTools/make.exe", "$tulipSdl/bin/SDL2.dll", 'C:/Program Files/Git/bin/bash.exe')) {
        if (-not (Test-Path -LiteralPath $tulipRequired)) { throw "Prerequis manquant : $tulipRequired" }
    }
    # Building must not fetch, change pins, or patch submodule worktrees.
    $tulipSubmodules = if ($NativeLvgl) {
        & git -C $tulipRoot submodule status --recursive -- amy
    } else {
        & git -C $tulipRoot submodule status --recursive
    }
    if ($LASTEXITCODE -ne 0 -or ($tulipSubmodules | Where-Object { $_ -match '^[-+U]' })) {
        throw 'Submodules must be initialized at recorded pins. See docs/WINDOWS.md.'
    }
    if (-not $NativeLvgl) {
        $ErrorActionPreference = 'Continue' # PS 5 treats native stderr warnings as errors when redirected.
        & "$tulipTools/make.exe" -C "$tulipRoot/micropython/mpy-cross" `
            "BUILD=$($tulipRoot.Replace('\', '/'))/.idf/mpy-cross" "PYTHON=$tulipPython" `
            'CFLAGS_EXTRA=-Wno-error=unterminated-string-initialization' -j4
        $ErrorActionPreference = 'Stop'
        if ($LASTEXITCODE -ne 0) { throw 'Compilation de mpy-cross impossible.' }
        $env:MICROPY_MPYCROSS = (Join-Path $tulipRoot '.idf/mpy-cross/mpy-cross.exe').Replace('\', '/')
        $env:MICROPY_MPYCROSS_DEPENDENCY = $env:MICROPY_MPYCROSS
    }
    if (-not (Test-Path "$tulipRoot/amy/build/drums_bin.c")) {
        # Preserve the committed header; the generator changes its path comments.
        $tulipHeader = Join-Path $tulipRoot 'amy/src/pcm_samples_gamma808.h'
        $tulipHeaderBytes = [IO.File]::ReadAllBytes($tulipHeader)
        Push-Location (Join-Path $tulipRoot 'amy')
        try {
            & $tulipPython -m amy.headers gamma9001
            if ($LASTEXITCODE -ne 0) { throw 'Generation des banques de sons impossible (numpy requis).' }
        } finally {
            [IO.File]::WriteAllBytes($tulipHeader, $tulipHeaderBytes)
            Pop-Location
        }
    }
    $tulipSdlMake = $tulipSdl.Replace('\', '/')
    $tulipDebug = if ($Configuration -eq 'Debug') { '1' } else { '0' }
    $tulipBuild = "$tulipBuildRoot/$($Configuration.ToLower())/tulip/obj"
    Push-Location $tulipWindows
    try {
        $ErrorActionPreference = 'Continue'
        & "$tulipTools/make.exe" -f native.mk -j8 'SHELL=C:/PROGRA~1/Git/bin/sh.exe' `
            "BUILD=$tulipBuild" "DEBUG=$tulipDebug" "MODULA_NATIVE_LVGL=$([int]$NativeLvgl.IsPresent)" `
            "PYTHON=$tulipPython" `
            "SDL_INC=-I$tulipSdlMake/include/SDL2 -I$tulipSdlMake/include" `
            "SDL_LIB=-L$tulipSdlMake/lib -lmingw32 -lSDL2main -lSDL2"
        $ErrorActionPreference = 'Stop'
        if ($LASTEXITCODE -ne 0) { throw 'Compilation du simulateur impossible.' }
        Copy-Item "$tulipBuild/tulip.exe" $tulipExe -Force
        Copy-Item "$tulipBuild/genhdr/build_identity.json" "$tulipOutput/build_identity.json" -Force
        Copy-Item "$tulipSdl/bin/SDL2.dll" $tulipOutput -Force
    } finally { Pop-Location }
}
if (-not (Test-Path $tulipExe)) { throw "Executable manquant : $tulipExe" }
Write-Host "Simulateur : $tulipExe"
if (-not $BuildOnly) {
    $tulipStart = New-Object System.Diagnostics.ProcessStartInfo
    $tulipStart.FileName = $tulipExe
    $tulipStart.WorkingDirectory = $tulipOutput
    $tulipStart.UseShellExecute = $false
    if (-not $NativeLvgl) {
        # Tulip uses HOME/Documents on Windows; scope HOME to the child process.
        $tulipRuntimeHome = (Join-Path $tulipOutput 'data').Replace('\', '/')
        $tulipData = Join-Path $tulipRuntimeHome 'Documents/tulipcc'
        New-Item -ItemType Directory -Force "$tulipData/sys", "$tulipData/user" | Out-Null
        Copy-Item "$tulipRoot/tulip/fs/tulip/*" "$tulipData/sys" -Recurse -Force
        $tulipStart.EnvironmentVariables['HOME'] = $tulipRuntimeHome
    }
    [System.Diagnostics.Process]::Start($tulipStart) | Out-Null
}
} finally {
    foreach ($tulipEnvName in $tulipSavedEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($tulipEnvName, $tulipSavedEnvironment[$tulipEnvName], 'Process')
    }
}
