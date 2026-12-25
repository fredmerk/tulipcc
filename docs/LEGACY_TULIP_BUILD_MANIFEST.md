# Historical Tulip source and build manifest

Stage A of [MicroPython retirement](../ROADMAP.md#micropython-dependency-retirement), reviewed from `17be57a001516938795172fe15cadc00e20db79a`. The references below preserve source and build inputs. Historical reports establish the scope of earlier validation. This stage checked local Git objects, records and a retained executable without repeating a build or qualifying a release.

## Source references

| Reference | Full repository commit | What it preserves |
| --- | --- | --- |
| Existing annotated `tulip-windows-baseline` tag | `c0bc3fae35b9d7f4035ec154219cd4acabd394bf` | Accepted M0 source anchor and parent of TinyCC retirement. Tag object `31ffa20a323d65f606b4b16ef653234596d8b260`. The tree includes the historical Windows VM build, legacy R11, and the optional macOS TinyCC path. |
| Source immediately before legacy Windows build removal (`8a8b32ea^`) | `fc0e9efb1d8b96b8887c86f84547861e97b6db79` | Last source anchor before removal of the Windows VM build path. Its Windows wrapper offers both the default VM build and `-NativeLvgl`. TinyCC had already been retired. |
| Legacy R11 source anchor at this review | `17be57a001516938795172fe15cadc00e20db79a` | Retains the ESP-IDF legacy build and its separate `-Native` profile. Use this full commit to preserve the currently retained legacy R11 source and lockfile before changing the dependency layout. |
| Last Modula revision before Stage E3 | `3ac01b7c8be70cb82bcf61eb79ba081c1899ec4f` | Retains the legacy R11, Linux, macOS, WASM, AMYboard and VCV Rack build entry points, and the inherited Linux CI workflow. Use the target-specific scripts from that revision in a separate checkout for historical work. |
| Last Modula revision before Stage E4 | `d1a91fed738931b6032c46287f8efdef2c9cbbbf` | Preserves the MicroPython gitlink, binding toolchain and every original per-file notice for the source retired in E4. The [retirement path index](audit/archive/E4_RETIRED_VM_PATHS.tsv) records the exact Git objects. |

Use the full commit appropriate to the target in a separate checkout. The M0 tag already exists. The remaining entries are documented source anchors. No new tag, distribution approval, or maintained legacy release branch is established here.

## Dependency revisions

| Dependency or tracked input | Exact identity |
| --- | --- |
| AMY | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` (`1.2.220`) at all listed refs. |
| MicroPython | `82e69df33e379bf491bea647e217d6d56c5b8090` at all listed refs. The pinned parent tree and each nested parent's gitlinks identify the complete recursive closure. |
| TinyCC | `97a6d8c75f40fd7eaf7646c131e65023fb3f01ec` at the M0 tag, for the optional historical macOS JIT. The Windows and R11 evidence below does not require TinyCC. |
| Vendored LVGL engine | LVGL `9.1.1`, Git tree `ba74472c36c860702da6ac57ddbd1ad4fbad5621` at all listed refs. The binding directory is tracked source. Its tree is `4c49a8f59ae23b074147e7532c4e391d11bcfc0c` at M0 and `a033ff164ba46d2abc8c4cf4cd7b786dead093cc` at the later refs. Use the selected ref's `lv_conf.h` with the engine. |
| ESP-IDF | v5.4.1 at `4c2820d377d1375e787bcef612f0c32c1427d183`. The SDK commit records its own nested dependency pins. |
| Standalone LittleFS in MicroPython | `lib/littlefs` tree `026f3b575e0ad9073791884eb4a238155ada8ee5` at the recorded MicroPython pin. Native R11 uses `lfs2.c`, `lfs2.h`, `lfs2_util.c` and `lfs2_util.h` from that tree. |

The shared legacy bootstrap selects these MicroPython children across its supported historical build paths. Individual targets use subsets of this list.

| Path under `micropython/` | Commit |
| --- | --- |
| `lib/axtls` | `531cab9c278c947d268bd4c94ecab9153a961b43` |
| `lib/berkeley-db-1.xx` | `85373b548f1fb0119a463582570b44189dfb09ae` |
| `lib/libffi` | `3d0ce1e6fcf19f853894862abcbac0ae78a7be60` |
| `lib/mbedtls` | `edb8fec9882084344a314368ac7fd957a187519c` |
| `lib/micropython-lib` | `50ed36fbeb919753bcc26ce13a8cffd7691d06ef` |
| `lib/tinyusb` | `5217cee5de4cd555018da90f9f1bcc87fb1c1d3a` |

This stage verified all **84** current recursive project gitlinks and their commit objects locally. Their paths and hashes match both `.idf/audit-baseline/submodules-before.txt` and `.idf/m0/accepted-pins.txt` once the retired TinyCC entry is accounted for. The TinyCC commit and its `COPYING` blob are still present in the local Git object store. The local ESP-IDF checkout matches the SDK pin, and all **25** recorded recursive SDK submodule commit objects were available. These checks establish local availability. Future fetchability from upstream is unverified.

## Toolchains and managed components

| Build profile | Recorded toolchain |
| --- | --- |
| Windows x86-64 VM desktop | w64devkit 2.4.0 with GCC 15.2.0, GNU ld 2.45 and Make 4.4.1. Git for Windows 2.54.0 with Git Bash 5.3.9, PowerShell 5.1.26100.9818, CPython 3.11.9, NumPy 2.4.6 for the AMY audio bank, and SDL2 MinGW x64 2.30.9. The historical `mpy-cross` reports MPY v6.3. Use the ref's `.vscode/Build-Desktop.ps1` with Debug or Release in a prepared Windows workspace. Select the default VM profile at `fc0e9efb`. [Desktop tool inputs](WINDOWS.md) |
| TULIP4_R11 legacy firmware | ESP-IDF v5.4.1 at the commit above, Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`), GNU ld 2.43.1, CMake 3.30.2, Ninja 1.12.1, CPython 3.11.9, esptool 4.14.0, `esp-idf-size` 1.8.0 and IDF Component Manager 2.5.2. Use the ref's `.vscode/Build-Tulip.ps1` default legacy profile with `TULIP4_R11` and the matching board and partition inputs. [IDF workspace setup](../.vscode/README-esp-idf.md) |

The [tracked R11 component lock](../tulip/esp32s3/dependencies.lock) at `fc0e9efb` and `17be57a0` is Git blob `64d84eb3b15d2b9bf4731219d876b6e73efce25f`, SHA-256 `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`. The locally installed component manifests report the versions below. The M0 tag lacks a tracked lockfile, so its build record supplies the observed versions. The table identifies hashes from the later tracked lock.

| Component | Version | Component hash |
| --- | --- | --- |
| `espressif/esp_lcd_touch` | `1.2.1` | `3f85a7d95af876f1a6ecca8eb90a81614890d0f03a038390804e5a77e2caf862` |
| `espressif/esp_lcd_touch_ft5x06` | `1.1.1` | `d49f3dec3ae89617c31d96ac6f31bbc3212a0f049354eabd55c9457e454c56ae` |
| `espressif/mdns` | `1.1.0` | `46ee81d32fbf850462d8af1e83303389602f6a6a9eddd2a55104cb4c063858ed` |

## Bootstrap and generated inputs

- Use the selected ref's `.gitmodules` and `tulip/shared/grab_submodules.sh`. The historical bootstrap adds guarded warning overrides to the pinned `mpy-cross/Makefile`. The legacy R11 CMake copies the ref's `mpconfigport.h` into the MicroPython checkout. The [audit baseline](audit/BUILD_BASELINE.md) records the local diffs and origin of those files. `Makefile.bak` is an intermediate backup. Reproduce bootstrap changes in an isolated checkout.
- Build `mpy-cross` with the recorded host compiler and ref-specific flags. M0 documents `CFLAGS_EXTRA=-Wno-error=unterminated-string-initialization` for pristine GCC 15 builds. Retain the frozen manifest and Python sources, generated frozen C, QSTR headers and prerequisites, and the version/identity inputs. The later `tulip/esp32s3/windows_micropython.cmake` generates build-local rules and response files. Older refs use the rules in their own trees.
- Generate `lvgl.pp.c`, `lv_mpy.c` and `lv_mpy.json` using the same preprocessor, `lv_conf.h`, vendored `gen_mpy.py` and `pycparser` from the chosen ref. Preserve the AMY Gamma9001 manifest and samples, generator and NumPy version used for `amy/build/drums_bin.c`. Capture the generated audio bank and its hash with any future reproduction record.
- Preserve the R11 board selection, ordered SDK defaults, generated `sdkconfig`, partition table, build and link inputs, maps and artifact hashes. The current R11 anchor includes the [build-local I2S backport](../tulip/esp32s3/idf_i2s_backport.cmake). Follow the chosen ref's patch set. The optional M0 macOS compiler path builds `libtcc.a` and stages `libtcc1.a` and TinyCC headers. Its build and distribution obligations are separate from the Windows and R11 records here.

## Evidence and reproducibility limits

| Evidence | What was verified locally | Limit |
| --- | --- | --- |
| [Early Windows and R11 audit baseline](audit/BUILD_BASELINE.md) | The audit source object `63ccafa932c96d4302cb8535454c8a83ea17ac3f`, tool inventory, firmware build log, and historical pin list are present. The report records artifact hashes. | These were workspace builds with local MicroPython bootstrap edits and existing caches. |
| [Accepted M0 playback and firmware evidence](M0_RESULTS.md) | Local accepted Windows identity JSON records `dec6f55960fd87b63c550803d834de3d09d11aae` and `dirty=true`. The retained `.idf/m0/accept-listening/tulip.exe` matches the documented Release SHA-256 `c9929d824dc347c28b5cab554b882eda06fee7577dd3a057c7a90f8147f81eee`. Its SDL2 DLL matches `b67bca20a0a35c0e0689495f9f3095526aa6575543c2678646c1593107410800`. The legacy R11 log and documented firmware checksum are also present. | The playback artifact identifies an earlier source revision than the M0 tag. Its matching hash verifies the retained copy. The current ignored `build/micropython.bin` has a different hash from the recorded M0 and M1-012A binaries. |
| [Independent native Windows build](M1_010B_RESULTS.md) | The report and its source object `fe4beb45f1fb480ae35db83bc16a2d060e870858` are present. The earlier validation built fresh Debug and Release binaries with MicroPython uninitialized and covered device-independent smoke tests. | Its scope was native Windows. Playback-dependent cases could not open an endpoint in the isolated checkout. |
| [Native and legacy R11 build evidence](M1_012A_RESULTS.md) | Build and link inspection logs are present under `tulip/esp32s3/build/m1-012a/`. The report records base `29ab3e5d50582bb159302d993d1409dcc0b45fec`, a dirty worktree with milestone changes, and hashes for the two images, SDK configs and partition tables. | This is earlier build evidence with the MicroPython input files available. R11 clean-clone independence remains open. |

The older Windows and R11 results contain local changes, generated inputs, tool caches and build identity metadata. Source refs and pinned dependencies alone do not promise bit-identical binaries. There is no independent historical binary rebuild result from this stage, and the macOS, Linux and web build environments were not reproduced. Ignored workspace logs and artifacts are local evidence. Preserve them separately if required for a later reproduction or audit. The historical release and deployment workflows remain disabled.

## Licenses and attribution

Preserve the [root license](../LICENSE), [credits](../CREDITS.md), [third-party notices](../THIRD_PARTY_NOTICES.md) and applicable per-file notices. AMY and MicroPython use MIT with component-specific exceptions. Preserve the LVGL engine and binding MIT texts, pycparser and PLY notices, and the separate font and asset provenance. The pinned LittleFS source carries BSD-3-Clause terms and copyright notices. Preserve SDL2's Zlib terms, ESP-IDF's Apache-2.0 and component-specific terms, and the supplied toolchain notices. Retain the original TinyCC LGPL and xcc700 notices for historical code. Assess source and relinking obligations for any historical artifact that actually links TinyCC before distribution. The manifest does not clear any source or binary for redistribution. Follow the [license release policy](audit/LICENSE_POLICY.md).
