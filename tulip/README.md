# Tulip folder structure

Modula builds from `windows` and the native profile in `esp32s3` for
TULIP4_R11. The folders described below also include legacy Tulip targets.
Use the [historical build manifest](../docs/LEGACY_TULIP_BUILD_MANIFEST.md)
to find the build entry points at their recorded revisions.

```
amyboard - headless Tulip for the AMYboard
amyboardweb - web version of amyboard
amyrepl - micropython build for AMY-included python with no display or tulip stuff
esp32s3 - native TULIP4_R11 firmware and retained historical board sources
fs/tulip - the filesystem that gets flashed as /sys on first run -- examples, images, etc
fs/amyboard - same but for AMYboard
linux - all Tulip Desktop for Linux specific files - note, NOT supported by us
macos - all Tulip Desktop for macOS specific files
server - code that handles server proxies for Tulip World
shared - code shared between all AMYboard/Tulip ports (hardware & Desktop & web)
shared/py - Python modules that get loaded into Tulip/AMYboard
shared/desktop - code shared between Tulip Desktop ports (macOS, iOS, Linux, Web)
web - all Tulip Web specific files
```


