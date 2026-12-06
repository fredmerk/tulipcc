# SPDX-License-Identifier: MIT
param([switch]$Run, [string]$ToolchainBin = $env:TULIP_DESKTOP_TOOLCHAIN,
      [string]$SdlRoot = $env:TULIP_DESKTOP_SDL, [string]$Python = $env:TULIP_DESKTOP_PYTHON)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$desktop = Join-Path $root 'tulip\windows'
$exe = Join-Path $desktop 'build-standard\tulip\obj\tulip.exe'
if ($Run) {
    if (!(Test-Path $exe) -or !(Test-Path (Join-Path (Split-Path $exe) 'SDL2.dll'))) {
        throw 'Build Desktop first.'
    }
    Push-Location $desktop
    try { & $exe --console } finally { Pop-Location }
    exit
}
if ($root -match '\s') { throw 'Use a checkout path without spaces (upstream Makefile limitation).' }
if (!$ToolchainBin) { $ToolchainBin = Join-Path $root '.idf\host\w64devkit\bin' }
if (!(Test-Path (Join-Path $ToolchainBin 'gcc.exe'))) {
    throw 'Set TULIP_DESKTOP_TOOLCHAIN to a native x64 MinGW-w64 bin directory with GCC and Make.'
}
if (!$SdlRoot) { $SdlRoot = Join-Path $desktop '_sdl\SDL2-2.30.9\x86_64-w64-mingw32' }
$SdlRoot = [IO.Path]::GetFullPath($SdlRoot)
if ($SdlRoot -match '\s') { throw 'SDL2 path must not contain spaces.' }
foreach ($f in @('include\SDL2\SDL.h','lib\libSDL2.dll.a','lib\libSDL2main.a','bin\SDL2.dll')) {
    if (!(Test-Path (Join-Path $SdlRoot $f))) { throw "Missing SDL2 file $f. See README-desktop.md." }
}
$git = (Get-Command git.exe -ErrorAction Stop).Source
$gitRoot = Split-Path (Split-Path $git)
$bash = Join-Path $gitRoot 'bin\bash.exe'
if (!(Test-Path $bash)) { throw 'Git for Windows Bash not found. Put Git cmd directory on PATH.' }
if (!$Python) {
    $local = Join-Path $root '.idf\tools\python_env\idf5.4_py3.11_env\Scripts\python.exe'
    if (Test-Path $local) { $Python = $local } else { $Python = (Get-Command python.exe -ErrorAction Stop).Source }
}
if ($Python -match '\s') { throw 'Set TULIP_DESKTOP_PYTHON to a Python executable without spaces.' }
$env:Path = "$ToolchainBin;$(Split-Path $Python);$gitRoot\usr\bin;$env:Path"
$gcc = Join-Path $ToolchainBin 'gcc.exe'
$make = Join-Path $ToolchainBin 'make.exe'
if (!(Test-Path $make)) { throw 'GNU Make is missing from the toolchain.' }
$target = & $gcc -dumpmachine
if ($LASTEXITCODE -ne 0 -or $target -notmatch 'x86_64.*mingw') { throw "Expected x64 MinGW-w64, got $target" }
$pthread = & $gcc -print-file-name=libwinpthread.a
if ($LASTEXITCODE -ne 0 -or !(Test-Path $pthread)) { throw 'Toolchain lacks static winpthread; select a compatible MinGW-w64 toolchain.' }
$env:CC = 'gcc'
$env:CXX = 'g++'
$env:CROSS_COMPILE = ''
$env:SDL_INC = "-I$($SdlRoot.Replace('\','/'))/include/SDL2 -I$($SdlRoot.Replace('\','/'))/include"
$env:SDL_LIB = "-L$($SdlRoot.Replace('\','/'))/lib -lmingw32 -lSDL2main -lSDL2"
$py = $Python.Replace('\','/')
Push-Location (Join-Path $root 'tulip\shared')
try {
    & $bash ./grab_submodules.sh
    if ($LASTEXITCODE -ne 0) { throw 'Submodule bootstrap failed.' }
} finally { Pop-Location }
$mpy = Join-Path $root 'micropython\mpy-cross\build-desktop'
& $make -C (Join-Path $root 'micropython\mpy-cross') BUILD=build-desktop "CC=gcc" "PYTHON=$py" -j4
if ($LASTEXITCODE -ne 0) { throw 'Desktop mpy-cross build failed.' }
$mpyExe = Join-Path $mpy 'mpy-cross.exe'
if (!(Test-Path $mpyExe)) { throw 'Desktop mpy-cross executable missing.' }
Push-Location $desktop
try {
    & $make -f Makefile "SHELL=$($bash.Replace('\','/'))" "CROSS_COMPILE=" "CC=gcc" "PYTHON=$py" "MICROPY_MPYCROSS=$($mpyExe.Replace('\','/'))" "MICROPY_MPYCROSS_DEPENDENCY=$($mpyExe.Replace('\','/'))" DEBUG=1
    if ($LASTEXITCODE -ne 0 -or !(Test-Path $exe)) { throw 'Desktop build failed.' }
    Copy-Item (Join-Path $SdlRoot 'bin\SDL2.dll') (Split-Path $exe) -Force
    Write-Host "Desktop build output: $exe"
} finally { Pop-Location }
