# M1-012B3B1 — Targeted ESP-IDF I2S backports

**Status — implemented and compiled for human review.** The two corrections
are applied to a verified build-local I2S component at the existing ESP-IDF
pin. Host allocation and cleanup tests and both R11 firmware builds passed.
Actual ESP32-S3 fault injection remains a prerequisite for native audio
activation.

## Identity

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b3b1-esp-idf-i2s-backports` |
| Git SHA | `46e1566dd90d54bad0226f4b3b1b4d1def40e7ec` |
| Worktree | Dirty with this milestone and the pre-existing MicroPython and local VS Code changes |
| Firmware target | Native and legacy `TULIP4_R11` / `esp32s3` |
| ESP-IDF | v5.4.1, `4c2820d377d1375e787bcef612f0c32c1427d183` |
| AMY | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` |
| MicroPython / LittleFS | `82e69df33e379bf491bea647e217d6d56c5b8090` |
| Toolchains | Workspace Xtensa GCC 14.2.0 and w64devkit GCC 15.2.0 |

The [B3B review](M1_012B3B_RESULTS.md#pinned-sdk-failure-boundary)
identified two SDK allocation hazards that can prevent checked AMY startup.
This milestone applies only the corresponding I2S corrections.

## Upstream provenance and patch scope

The official GitHub commit objects and tagged source files were retrieved
and compared against the pinned SDK. The supplied
[PR 15607](https://github.com/espressif/esp-idf/pull/15607) returned HTTP
404 through the GitHub API. The two referenced commit objects were retrieved
successfully and establish the allocation guard independently.

| Correction | Verified provenance |
| --- | --- |
| DMA buffer-pointer allocation check | [v5.4 backport `21d470dd261ac1cb6072f5d80891b7a48ef3983d`](https://github.com/espressif/esp-idf/commit/21d470dd261ac1cb6072f5d80891b7a48ef3983d), [v5.5 correction `3cbd3914fcc91623ed7bab01315882c7dceea061`](https://github.com/espressif/esp-idf/commit/3cbd3914fcc91623ed7bab01315882c7dceea061) |
| Independently guarded DMA descriptor/buffer cleanup and size reset | [v5.4.2 `i2s_common.c`](https://github.com/espressif/esp-idf/blob/v5.4.2/components/esp_driver_i2s/i2s_common.c), blob `bcf15a342afa312967bde22ef27049381ed511fc`. The same cleanup is in [v5.5 `i2s_common.c`](https://github.com/espressif/esp-idf/blob/v5.5/components/esp_driver_i2s/i2s_common.c), blob `05637081d08e09cf0f0be306c4d4e8a61c6c5fb2`. |
| Standard-mode PM lock allocation cleanup | [v6.1 `i2s_std.c`](https://github.com/espressif/esp-idf/blob/v6.1/components/esp_driver_i2s/i2s_std.c), blob `a9826feaff55f806e5dc52d26b8c81020ccf0561` |

Both commit diffs add an allocation-result check before indexing the DMA
buffer pointer table. The v5.4 backport also contains unrelated IRAM-related
Kconfig and private-header changes. The selected allocation check is the
I2S common-source hunk. The tagged v5.4.2 cleanup independently checks each
array before visiting its elements, releases partially populated arrays and
resets the recorded DMA buffer size. Resetting the size permits a subsequent
slot configuration to allocate descriptors again correctly.

The pinned standard-mode function takes its channel mutex before creating
the PM lock. The v6.1 source routes PM lock creation failure through the
function's existing error label, which releases that mutex and returns the
failure status. This backport uses the corresponding existing v5.4.1
error label.

The [versioned patch](../tools/esp_idf_i2s_v5.4.1.patch) contains these
changes in two files only. Its canonical SHA-256 is
`7e6f8d0dcca615a082b1b28fb8f78bcd3dd86a8b99457aeb276c66f944b31aae`.
The source files retain Espressif copyright and Apache-2.0 SPDX notices
and include modification notices referencing their upstream release.
The installed SDK's Apache license and attribution are preserved. No
clock, DMA sizing, IRAM flags, Kconfig, PM or audio-task configuration
changes accompany the backports.

## Reproducible component override

[prepare_idf_i2s.py](../tools/prepare_idf_i2s.py) verifies the exact SDK HEAD
and the Git blob ID of every tracked file in its 55-file
`components/esp_driver_i2s` tree. In particular, pinned
`i2s_common.c` has blob `5d23e1ef12977366d15474b264f4447413773912`
and pinned `i2s_std.c` has blob
`d4965ede2cc662ca08662ca83670bf6b3a0fa39d`. Checkout CRLF bytes are
normalized only when required to match their canonical Git blob.
The script checks and applies the patch in a temporary build-local tree,
leaving all original SDK files intact.

[idf_i2s_backport.cmake](../tulip/esp32s3/idf_i2s_backport.cmake) selects
the prepared component with ESP-IDF's extra component directory mechanism.
It asserts the resolved component directory after the project is
configured. The native and legacy builds each use their own
`idf_backports/esp_driver_i2s` directory inside the existing build tree.
The pinned component's original CMake file, Kconfig and headers are
preserved in the override.

Only the two patched C files differ from the canonical source tree.
Two independent preparations produce identical source manifests, matching
the native, legacy and target-test component override trees. Compiler
command inspection verifies the selected `i2s_common.c` and
`i2s_std.c` paths within each build-local override.

## AMY retention policy

The B3B AMY backend retains an ambiguous standard-mode configuration OOM
and reports `AMY_ESP_ERR_DRIVER_STATE` during cleanup. While the two
identified driver defects are corrected in the selected component, the
policy remains in effect. Host mocks establish the corrected function
behavior and regression coverage of retention. Actual target allocation
failure, channel cleanup, mutex release and repeated acquisition must be
demonstrated before relaxing retention.

## Focused host tests

[test_idf_i2s_backport.py](../tools/test_idf_i2s_backport.py) prepares
the versioned component, extracts the complete patched
`i2s_free_dma_desc()`, `i2s_alloc_dma_desc()` and
`i2s_channel_init_std_mode()` function bodies, and compiles them with
[host allocation and mutex mocks](../tools/test_idf_i2s_backport.c).

| Case | Actual host result |
| --- | --- |
| Descriptor array, buffer-pointer array, each of six descriptor and six buffer allocations | All 14 injected failures returned OOM, released every tracked allocation, reset the size and permitted successful retry |
| Independent partial pointer tables | Both descriptor-only and buffer-only cleanup passed, including repeated cleanup |
| PM lock allocation | Returned OOM, released the mocked mutex, left the channel unready and permitted a subsequent successful initialization |
| Existing AMY ESP backend | All 13 acquisition/first-block failure cases and the cooperative stop, timeout, acknowledgement and retained-resource cases passed, including 254 consumer-quiescence checks and the isolated ambiguous SDK configuration OOM case |

The host tests exercise the actual backported function bodies and the
existing AMY lifecycle tests. Real ESP32 heap/driver allocation and
mutex/scheduler behavior require target execution.

## Prepared ESP32-S3 fault-injection tests

The [standalone target test](../tools/test_idf_i2s_target/main/test_i2s_faults.c)
uses the same component override and the actual ESP-IDF driver and allocator.
It is intentionally a separate test app with PM enabled, 44.1 kHz, six DMA
descriptors of 256 frames, 32-bit stereo Philips slots and the R11 TX pins.
Its linker wraps the allocator and PM lock creation functions. No channel
is enabled in the test.

- Inject failure at each pointer table inside the real private DMA allocator,
  assert OOM and cleared ownership/size, run cleanup again, then initialize
  and delete the channel successfully.
- Inject failure specifically in the standard-mode I2S PM lock creation,
  assert OOM and registered state, prove the mutex is available through
  a finite 100 ms take, delete the channel, then create, initialize and
  delete a fresh channel. The allocation wrappers are armed only for the
  calling test task.

The standalone ESP32-S3 test app compiled and linked successfully
(`i2s_backport_fault_test.bin`, 211,680 bytes).
Disassembly confirms that both DMA pointer-array allocation call sites
reach the allocator wrapper and the standard-mode PM lock allocation
reaches the PM wrapper. The test app is prepared for review and hardware
execution as a later, explicitly authorized step. It has its own test
configuration and partition image. Test wrappers are outside both product
firmware builds. The product's native B2 startup remains inactive for
audio and MIDI.

## Firmware build and linkage validation

| Build | Image bytes | Free bytes in 3,735,552-byte app partition | Headroom |
| --- | ---: | ---: | ---: |
| Native TULIP4_R11 | 1,199,760 | 2,535,792 | 67.88% |
| Legacy TULIP4_R11 | 3,171,136 | 564,416 | 15.11% |

Both production firmware builds used the documented workspace wrappers.
Their project version is `tulip-windows-baseline-49-g46e1566d-dirty`.
Both SDK configuration headers and the partition tables retain the B3B
SHA-256 identities. The component dependency lock retains
`5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`.
The partition table retains
`796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b`.
The compiler dependency, linker, archive, map and ELF inspection confirms
native MicroPython runtime isolation. All 19 hardware-profile AMY object
disassemblies match between native and legacy builds.

The original SDK checkout remained at the recorded commit with a clean Git
status. The original component blob verification and post-build manifests
passed. AMY and the MicroPython pin remain unchanged, and the recorded
pre-existing MicroPython modifications and VS Code settings were preserved.
`git diff --check` passed.

## Reproduction

Run from the repository root with the documented workspace toolchains.

```powershell
python tools/test_idf_i2s_backport.py
python tools/test_esp32_amy.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
```

To compile the standalone target test in a separate build directory:

```powershell
. .vscode/Enter-TulipIdf.ps1
& $tulipPython (Join-Path $env:IDF_PATH 'tools/idf.py') `
    -C ../../tools/test_idf_i2s_target -B "$PWD/build/m1-012b3b1/target-test" build
```

The evidence directory is `tulip/esp32s3/build/m1-012b3b1/`.
The final build logs, host tests, compiler-input checks and reproducibility
manifest are retained there.

## Remaining work

Hardware fault injection of both driver defects and independent audio
readiness and shutdown validation remain pending. B3C requires reviewed
target evidence. After Modula 1.0.0 stabilization, evaluate ESP-IDF 6.1
for compatibility, timing, resource consumption and patch retirement
before requesting an SDK upgrade. All changes remain local for review.
