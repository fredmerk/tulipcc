# Target dependency usage audit — 2026-12-06

Scope: TULIP4_R11 ESP32-S3 and native Windows Desktop. Static build configuration review, not binary verification. All 85 checkout entries are inventoried in DEPENDENCY_INVENTORY.csv.

## Evidence

- tulip/shared/grab_submodules.sh initializes AMY, MicroPython and six direct MicroPython children (axtls, libffi, mbedtls, berkeley-db-1.xx, micropython-lib, tinyusb), without recursive initialization. Pico SDK is already omitted. The marker .submodules_ok is not proof of a complete target-specific checkout.
- tulip/windows/Makefile and mpconfigport.mk disable SSL (both backends), FFI, btree, socket and VFS FAT/LFS. Nevertheless the Makefile adds Berkeley DB to GIT_SUBMODULES and an mbedtls include directory. These references are not proof of linked code.
- tulip/windows/variants/manifest.py requires bundle-networking; micropython-lib is a build-time source of frozen Python modules.
- tulip/esp32s3/esp32_common.cmake enables btree and explicitly links micropy_extmod_btree. Pinned MicroPython extmod/extmod.cmake builds Berkeley DB sources for this feature.
- TULIP4_R11/mpconfigboard.cmake sets MICROPY_PY_TINYUSB ON; esp32_common.cmake lists TinyUSB sources and includes them in the IDF component. The port header disables MicroPython USBDEV and CDC; this does not establish that all TinyUSB code is removed by the linker. USB host is separate and must be preserved.
- ESP32 common CMake lists ESP-IDF lwip and mbedtls components. Distinguish those from the MicroPython gitlinks of the same names. The port header enables SSL/Mbed TLS and disables Bluetooth/NimBLE.
- ESP32 manifest: # Just not _boot, we have our own; freeze("$(PORT_DIR)/modules", "apa106.py"); freeze("$(PORT_DIR)/modules", "inisetup.py"); freeze("$(PORT_DIR)/modules", "espnow.py"); freeze("$(PORT_DIR)/modules", "flashbdev.py"); require("bundle-networking"); ; include("$(MPY_DIR)/extmod/asyncio"); ; # Useful networking-related packages.; #require("mip"); require("ntptime"); #require("webrepl"); ; # Require some micropython-lib modules.; # require("aioespnow"); require("dht"); require("ds18x20"); require("onewire"); require("umqtt.robust"); require("umqtt.simple"); ; freeze("$(PORT_DIR)/../shared/py"); # AMYboard's python module, so Tulip can run AMYboard World sketches; # (world.amyboard.download). CV helpers no-op on Tulip; I2C accessories work.; freeze("$(PORT_DIR)/../shared/amyboard-py", "amyboard.py"); package("amy", base_path="$(MPY_DIR)/../amy"); ; #freeze("$(MPY_DIR)/lib/micropython-lib/micropython/utarfile", "utarfile.py")

## Target matrix

| Component | ESP32 | Windows |
|---|---|---|
| AMY, MicroPython | explicit source inputs | explicit source inputs |
| micropython-lib | manifest dependency to verify transitively | manifest require bundle-networking |
| Berkeley DB | explicit compile/link configuration | btree disabled; checkout declaration remains |
| TinyUSB 0.17 | explicit compile configuration; retained symbols unknown | no direct requirement found |
| MicroPython mbedtls | IDF mbedtls explicitly required; separate gitlink use unverified | SSL disabled; include path remains |
| axtls | no selected TLS backend | disabled |
| libffi | no direct requirement found | disabled |
| MicroPython lwIP | IDF lwip explicitly required; separate gitlink use unverified | no direct requirement found |
| TinyCC | no direct link declaration found | no direct link declaration found |
| Pico SDK and descendants | no direct requirement found | no direct requirement found |
| Other MCU SDKs | no direct requirement found | no direct requirement found |
| LVGL, ulab (vendored) | explicit source inputs | explicit source inputs |
| SDL2, miniaudio, winpthread | not Windows runtime | explicit link/source inputs |

## Local evidence required before changing bootstrap

Collect ESP32 compile_commands.json and micropython.map (actual names discover under build), Windows verbose make/link command or link map, frozen manifest dependencies, and PE DLL imports. Distinguish compiled objects, retained linker sections, headers, frozen modules and runtime DLLs. A missing direct reference is not proof of absence. Do not publish local absolute paths or secrets. Test a fresh isolated checkout with the existing selective bootstrap before proposing a smaller per-target list; retain other upstream targets. No source, dependency or build changes in this audit.

## Local ESP32 build evidence (2026-12-06)
User-provided compile_commands.json grouping: Berkeley DB 14 entries, TinyUSB 6, littlefs 4, oofatfs 2, mbedtls_errors 1. No other micropython/lib source groups reported. Headers and frozen modules are not excluded by this evidence. Map pattern counts: liblwip 3175, libmbedcrypto 5122, libmbedtls 775; counts are not sizes. User-provided idf.py size-components report (total bytes, mixed memory categories): libmain.a 2010951, libesp_app_format.a 403441, liblwip.a 87609, libmbedcrypto.a 77866, libmbedtls.a 25816, libmbedx509.a 9019, libusb.a 34950, libfreertos.a 19202. These archives contribute retained sections. Berkeley DB and TinyUSB retention requires per-object report; absence of separate archive rows is not evidence of absence. Investigate large esp_app_format contribution (403145 bytes in a data category; header missing in pasted report, exact category unverified). Candidate minimal checkout: AMY, MicroPython, micropython-lib, Berkeley DB and TinyUSB; fresh isolated build required before any bootstrap changes. Windows binary evidence remains pending. No code changes.

## ESP32 per-object retained sections (2026-12-06)
User-provided idf.py size-files output: 1080 object rows. Twelve bt_ objects total 19459 bytes plus mpool.c.obj 1982 bytes (Berkeley DB 21441 bytes); modbtree.c.obj 1561 bytes separately. LittleFS lfs1/lfs2 and utilities total 26878 bytes; ff.c.obj 12791 bytes. TinyUSB compiled but retained object attribution remains unverified (USB host objects alone do not prove TinyUSB origin). Manifest generation explicitly uses micropython-lib. frozen_content.c.obj 317741 bytes. esp_app_desc.c.obj contains 402889 bytes .rodata and 256 bytes .appdesc; investigate symbols before proposing changes. amy.c.obj flash code/data 407876 bytes; lv_mpy.c.obj 180449 bytes. Montserrat, Unscii and other font data retained: verify licenses. DM9051, KSZ8851SNL and W5500 Ethernet objects retained: investigate target requirements before pruning. App binary 0x3316c0 = 3348160 bytes, partition 0x390000, free 0x5e940 = 387392 bytes; same size as baseline, hash not checked. size-files invoked incremental ninja build; no flash reported. Windows evidence and fresh minimal checkout validation remain pending. No source changes.

## Windows executable evidence (2026-12-06)
User-provided w64devkit objdump -p output for tulip.exe: direct DLL imports bcrypt.dll, KERNEL32.dll, msvcrt.dll, WINHTTP.dll, SDL2.dll. SDL2 is the only non-system direct import; transitive DLL dependencies and runtime dynamic loading remain unverified. nm --defined-only prefix counts: mp_ 4769, lv_ 2641, ma_ 1248, amy_ 133, pthread_ 113. No matches reported for mbedtls_, ffi_, tusb_, tcc_, __bt_. Counts are not code sizes and missing prefixes do not establish absence. Results corroborate source configuration and static integration of MicroPython, LVGL, miniaudio, AMY and pthread implementation. Candidate Windows checkout: AMY, MicroPython, micropython-lib; fresh isolated build and header/frozen-module dependency verification required. Preserve upstream targets. No source or build changes. License verification for exact miniaudio, winpthread, runtime/toolchain and frozen modules remains pending.
