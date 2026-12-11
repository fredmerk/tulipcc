# Native Windows Desktop

Current M0 setup, build configurations, identity and tests:
[docs/WINDOWS.md](../docs/WINDOWS.md). The older results below are historical.

Run **Tulip: simuler Windows** to build and launch, **Tulip: Build Desktop** to build only,
or **Tulip: Run Desktop** to launch the existing build. All tasks use the validated
`Simulate-Tulip.ps1` implementation. The ESP32 firmware remains the default build task.

See [README-esp-idf.md](README-esp-idf.md#simulateur-windows) for prerequisites,
output paths, runtime data, and validation results. Native compilation and a Windows
GUI launch were tested, including imports of Tulip, LVGL, AMY and ulab.numpy.

`Build-Desktop.ps1` retains `-Run`, `-ToolchainBin`, `-SdlRoot` and `-Python`,
with the corresponding `TULIP_DESKTOP_TOOLCHAIN`, `TULIP_DESKTOP_SDL` and
`TULIP_DESKTOP_PYTHON` environment overrides. SDL2 can be extracted under either
`windows/_sdl/` or `tulip/windows/_sdl/`. Keep its supplied license notices.

Build outputs, downloaded dependencies and workspace-local tools are ignored by Git.
