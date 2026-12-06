# Activate only the current terminal; never modify user or machine variables.
$tulipRoot = Split-Path $PSScriptRoot -Parent
$tulipLocal = Join-Path $tulipRoot '.idf'
# Keep build caches and temporary files inside this workspace as well.
$env:TEMP = Join-Path $tulipLocal 'tmp'
$env:TMP = $env:TEMP
$env:TMPDIR = $env:TEMP
$env:CCACHE_DIR = Join-Path $tulipLocal 'cache\ccache'
$env:XDG_CACHE_HOME = Join-Path $tulipLocal 'cache'
$env:IDF_COMPONENT_CACHE_PATH = Join-Path $tulipLocal 'cache\components'
$env:PIP_CACHE_DIR = Join-Path $tulipLocal 'cache\pip'
foreach ($tulipDirectory in @($env:TEMP, $env:CCACHE_DIR, $env:IDF_COMPONENT_CACHE_PATH, $env:PIP_CACHE_DIR)) {
    New-Item -ItemType Directory -Force -Path $tulipDirectory | Out-Null
}
$env:IDF_PATH = Join-Path $tulipRoot '.idf\esp-idf-v5.4.1'
$env:IDF_TOOLS_PATH = Join-Path $tulipRoot '.idf\tools'
$env:IDF_PYTHON_ENV_PATH = Join-Path $env:IDF_TOOLS_PATH 'python_env\idf5.4_py3.11_env'
$tulipPython = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts\python.exe'
if (-not (Test-Path -LiteralPath $tulipPython)) {
    throw 'Missing workspace ESP-IDF Python environment. See .vscode/README-esp-idf.md.'
}
# Bash build scripts call python3; provide the venv launcher under that name.
$tulipPython3 = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts\python3.exe'
if (-not (Test-Path -LiteralPath $tulipPython3)) {
    Copy-Item -LiteralPath $tulipPython -Destination $tulipPython3
}
$env:MICROPY_MPYCROSS = Join-Path $tulipLocal 'mpy-cross\mpy-cross.exe'
# Prefer Git Bash to the Windows/WSL bash launcher used by this project's CMake.
$env:Path = "$(Split-Path $tulipPython);C:\Program Files\Git\bin;C:\Program Files\Git\usr\bin;$env:Path"
$env:IDF_TARGET = 'esp32s3'
. (Join-Path $env:IDF_PATH 'export.ps1')
if ($LASTEXITCODE -ne 0) {
    throw 'ESP-IDF activation failed.'
}
$env:Path = "$env:Path;$(Join-Path $tulipLocal 'host\w64devkit\bin')"
Set-Location (Join-Path $tulipRoot 'tulip\esp32s3')
Write-Host 'Tulip CC / TULIP4_R11 - ESP-IDF 5.4.1 (workspace local)'
