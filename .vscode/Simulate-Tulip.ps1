param(
    [switch]$BuildOnly, [switch]$SkipBuild,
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
$tulipOutput = Join-Path $tulipWindows 'build-standard'
$tulipExe = Join-Path $tulipOutput 'tulip.exe'
$env:Path = "C:\Program Files\Git\usr\bin;$tulipTools;$env:Path"
if (-not $SkipBuild) {
    foreach ($tulipRequired in @("$tulipTools/make.exe", "$tulipSdl/bin/SDL2.dll", 'C:/Program Files/Git/bin/bash.exe')) {
        if (-not (Test-Path -LiteralPath $tulipRequired)) { throw "Prerequis manquant : $tulipRequired" }
    }
    Push-Location (Join-Path $tulipRoot 'tulip/shared')
    try {
        & 'C:/Program Files/Git/bin/bash.exe' ./grab_submodules.sh
        if ($LASTEXITCODE -ne 0) { throw 'Initialisation des sous-modules impossible.' }
    } finally { Pop-Location }
    & "$tulipTools/make.exe" -C "$tulipRoot/micropython/mpy-cross" `
        "BUILD=$($tulipRoot.Replace('\', '/'))/.idf/mpy-cross" "PYTHON=$tulipPython" -j4
    if ($LASTEXITCODE -ne 0) { throw 'Compilation de mpy-cross impossible.' }
    $env:MICROPY_MPYCROSS = (Join-Path $tulipRoot '.idf/mpy-cross/mpy-cross.exe').Replace('\', '/')
    $env:MICROPY_MPYCROSS_DEPENDENCY = $env:MICROPY_MPYCROSS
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
    Push-Location $tulipWindows
    try {
        & "$tulipTools/make.exe" -f native.mk -j8 'SHELL=C:/PROGRA~1/Git/bin/sh.exe' `
            "PYTHON=$tulipPython" `
            "SDL_INC=-I$tulipSdlMake/include/SDL2 -I$tulipSdlMake/include" `
            "SDL_LIB=-L$tulipSdlMake/lib -lmingw32 -lSDL2main -lSDL2"
        if ($LASTEXITCODE -ne 0) { throw 'Compilation du simulateur impossible.' }
        Copy-Item 'build-standard/tulip/obj/tulip.exe' $tulipExe -Force
        Copy-Item "$tulipSdl/bin/SDL2.dll" $tulipOutput -Force
    } finally { Pop-Location }
}
if (-not (Test-Path $tulipExe)) { throw "Executable manquant : $tulipExe" }
Write-Host "Simulateur : $tulipExe"
if (-not $BuildOnly) {
    # Tulip uses HOME/Documents on Windows; scope HOME to the child process.
    $env:HOME = (Join-Path $tulipOutput 'data').Replace('\', '/')
    $tulipData = Join-Path $env:HOME 'Documents/tulipcc'
    New-Item -ItemType Directory -Force "$tulipData/sys", "$tulipData/user" | Out-Null
    Copy-Item "$tulipRoot/tulip/fs/*" "$tulipData/sys" -Recurse -Force
    Start-Process -FilePath $tulipExe -WorkingDirectory $tulipOutput
}
