# Native Windows Desktop (experimental)

Open tulipcc.code-workspace and run **Tulip: Build Desktop**, then **Tulip: Run Desktop** from Tasks: Run Task (Sources folder). ESP-IDF is not required for these tasks. The ESP32 build remains the default build task.

Prerequisites (install locally, no administrator or global changes required):
- Git for Windows (Git cmd directory on PATH), Python 3, x64 MinGW-w64 GCC and GNU Make with static winpthread. The script first tries the existing .idf/host/w64devkit/bin; if incompatible, set TULIP_DESKTOP_TOOLCHAIN to a compatible bin directory.
- SDL2 2.30.9 MinGW development archive from the upstream [SDL release](https://github.com/libsdl-org/SDL/releases/tag/release-2.30.9). Verify provenance and archive integrity before extracting; retain all supplied license notices. Extract to tulip/windows/_sdl or set TULIP_DESKTOP_SDL to the extracted x86_64-w64-mingw32 directory.
- Optional TULIP_DESKTOP_PYTHON: full path to Python executable. The existing project Python is preferred when present.
- Checkout and SDL/Python paths without spaces for now.

From repository root: powershell -NoProfile -File .vscode/Build-Desktop.ps1 (add -Run to launch an existing build). Environment overrides can be set in the calling PowerShell session. The script does not download tools, install packages, change global settings, flash hardware, or publish binaries.

The upstream Makefile and source files remain unchanged. Desktop mpy-cross uses a separate build directory. The upstream submodule bootstrap may make its documented local MicroPython patches. If AMY generated sources need regeneration, follow upstream AMY dependency instructions rather than bypassing generation. Do not commit generated executables or DLLs. SDL2 uses the zlib license; review the supplied notices and all toolchain/runtime and existing Tulip dependencies before distributing binaries. This is not a completed license audit.

Status: source-reviewed integration only; native build and runtime have not been tested. Upstream CI uses Linux-hosted MinGW; Windows command length, shell behavior, Python dependencies and compiler compatibility may need further work. Record exact versions and build errors before changing shared code.
