# Native Windows Desktop

Windows x86-64 is a release target and rapid simulator. R11 sets the real-time design constraints. [Both require acceptance](../ROADMAP.md#release-contract-and-remaining-work). Find build configurations, identity and tests in
[docs/WINDOWS.md](../docs/WINDOWS.md).

Run **Tulip: simuler Windows** to build and launch, **Tulip: Build Desktop** to build only,
or **Tulip: Run Desktop** to launch the existing build. All tasks use the validated
`Simulate-Tulip.ps1` implementation. The default build task compiles native
TULIP4_R11 firmware.

The standalone C executable, SDL2.dll and build identity are in
`tulip/windows/build-standard/native/`. See [Windows setup](../docs/WINDOWS.md)
for the build prerequisites and validation commands.

`Build-Desktop.ps1` retains `-Run`, `-ToolchainBin`, `-SdlRoot` and `-Python`,
with the corresponding `TULIP_DESKTOP_TOOLCHAIN`, `TULIP_DESKTOP_SDL` and
`TULIP_DESKTOP_PYTHON` environment overrides. SDL2 can be extracted under either
`windows/_sdl/` or `tulip/windows/_sdl/`. Keep its supplied license notices.

Build outputs, downloaded dependencies and workspace-local tools are ignored by Git.
