param(
    [switch]$BuildOnly, [switch]$SkipBuild,
    [ValidateSet('Debug', 'Release', 'Coverage')][string]$Configuration = 'Debug',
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
$tulipBuildRoot = if ($Configuration -eq 'Coverage') { 'build-coverage/native' } else { 'build-standard/native' }
$tulipOutput = Join-Path $tulipWindows $tulipBuildRoot
$tulipExe = Join-Path $tulipOutput 'tulip.exe'
$tulipSavedPath = $env:Path
try {
$env:Path = "C:\Program Files\Git\usr\bin;$tulipTools;$env:Path"
if (-not $SkipBuild) {
    foreach ($tulipRequired in @("$tulipTools/make.exe", "$tulipSdl/bin/SDL2.dll", 'C:/Program Files/Git/bin/bash.exe')) {
        if (-not (Test-Path -LiteralPath $tulipRequired)) { throw "Prerequis manquant : $tulipRequired" }
    }
    # Building must not fetch, change pins, or patch submodule worktrees.
    $tulipSubmodules = & git -C $tulipRoot submodule status --recursive -- amy
    if ($LASTEXITCODE -ne 0 -or ($tulipSubmodules | Where-Object { $_ -match '^[-+U]' })) {
        throw 'Submodules must be initialized at recorded pins. See docs/WINDOWS.md.'
    }
    if (-not (Test-Path "$tulipRoot/amy/build/drums_bin.c")) {
        if ($Configuration -eq 'Coverage') { throw 'Prepare the Windows audio bank with the standard build first.' }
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
    $tulipDebug = if ($Configuration -eq 'Release') { '0' } else { '1' }
    $tulipCoverage = if ($Configuration -eq 'Coverage') { '1' } else { '0' }
    $tulipBuild = "$tulipBuildRoot/$($Configuration.ToLower())/tulip/obj"
    Push-Location $tulipWindows
    try {
        $ErrorActionPreference = 'Continue'
        & "$tulipTools/make.exe" -j8 'SHELL=C:/PROGRA~1/Git/bin/sh.exe' `
            "BUILD=$tulipBuild" "DEBUG=$tulipDebug" "COVERAGE=$tulipCoverage" `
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
    [System.Diagnostics.Process]::Start($tulipStart) | Out-Null
}
} finally {
    $env:Path = $tulipSavedPath
}
