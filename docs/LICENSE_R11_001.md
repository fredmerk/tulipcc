# LICENSE-R11-001 | [#52](https://github.com/fredmerk/tulipcc/issues/52)

**Ready for Fred's R11 review. Distribution suspended.** The newlib seed object
is absent. No new binary permission for that implementation is claimed.
The private candidate predates this report. Review it at the exact application
commit below with the [#51 policy](audit/LICENSE_POLICY.md).

| TULIP4_R11 Writes, application only | Identity |
|---|---|
| Base / checker | 69d28b1d770ff159cc9674655d3545b95183f611 |
| Clean build, 0.0.0-dev | 7d826f2139ce6854f5ae24540abbcfa05a8dc335 |
| AMY | a3bd14b6c6594ac01ee075e30e07c511bb89c471 |
| R11.zip, 638,297 B | `b30e87e4644111933cd4bd0ced847e62f4fad90ed1c0a76d718ac6fe8ed229ac` |
| modula.bin, 831,568 B | `50071a7ea97d77b9bbc6f148d495bc92ac9653928faad267ed01072de0f09cc5` |
| ELF | `34aaa7674a0b2078e01fd6dcd7dc55e4a23100b4322ffa71ec051256f363b532` |
| Link map | `51f3708aa2074e79b4519143f921596975ea7b700fa6e16c4e6dceeab7ccd78b` |

## Why the local AMY seed is sufficient

[Espressif configuration](https://github.com/espressif/crosstool-NG/blob/esp-14.2.0_20241119/samples/xtensa-esp-elf/crosstool.config)
selects newlib 4.3.0 ref esp-4.3.0_20241119. Rechecked its commit
9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba. [srand48.c lines 1-12](https://github.com/espressif/newlib-esp32/blob/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba/newlib/libc/stdlib/srand48.c#L1-L12)
(SHA-256 `17f7ac99f358fe69d04656ff24d312f48f278d314a8e4b55cf1d7dcda85e6911`)
specifies redistribution of source with Martin Birgmeier's notice and conditions.
[Exact notice retained](../LICENSES/Newlib-linked.txt#L246).
[COPYING.NEWLIB](https://github.com/espressif/newlib-esp32/blob/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba/COPYING.NEWLIB)
defers to individual notices. Neither the [newlib overview](https://sourceware.org/newlib/info.html)
nor [ESP-IDF's license](https://github.com/espressif/esp-idf/blob/v5.4.1/LICENSE)
or its [newlib integration](https://github.com/espressif/esp-idf/blob/v5.4.1/components/newlib/CMakeLists.txt)
establishes an explicit binary grant for this file.

On the [#49](LICENSE_FINAL_REVIEW_001.md) Writes reference the application
SHA-256 was `d1abf6a35b02ec363ef366464b4a9d4258feccaa1b7df8c638a265ea47d4364e`.
The map attributes libc_nano.a(libc_a-srand48.o) to amy.c.obj.
Member SHA-256 `e046de4d94680b06d2449baa30eaedaed8ae39bdd253676308b914553997f47a`.
Xtensa objdump of amy_reset_oscs shows calls at 0x42023092 to srand48
and 0x420230de to my_srand48. The former brings in 16 bytes plus 100
for _srand48_r. No linked libc rand48 consumer was found.

[AMY reset](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/src/amy.c#L1366-L1376)
already seeds its [own generator](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/src/oscillators.c#L901-L948).
Only R11 preparation drops the unused libc seed and adjacent comment,
with exact single-match checks. No replacement libc state, no new algorithm,
no changes in the submodule or Windows staging. Reassess if a libc consumer
is introduced. The observable change is that reset no longer alters that
unused libc state.

New call at 0x420230d7 to my_srand48. No srand48, _srand48_r or other
libc rand48 symbol in nm and no corresponding member in the map.
The [reentrancy header](https://github.com/espressif/newlib-esp32/blob/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba/newlib/libc/include/sys/reent.h)
still declares rand48 support. The toolchain defines _REENT_SMALL, with an
optional state pointer. No rand48.h dependency in Ninja and no linked
implementation identified. Keep the historical credit and full terms.

## Measured comparison

| Bytes | Before | After | Delta |
|---|---:|---:|---:|
| App image | 831808 | 831568 | -240 |
| .flash.text | 551224 | 551080 | -144 |
| .flash.rodata | 197472 | 197384 | -88 |
| .iram0.text | 70147 | 70147 | 0 |
| .dram0.data / .dram0.bss | 11532 / 36976 | 11532 / 36976 | 0 |
| AMY rand_state (within BSS) | 8 | 8 | 0 |

Net image comparison includes alignment and build metadata. No runtime
heap or hardware measurement. Same sdkconfig. Build-Only via
`powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes`.
Existing XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND warnings remain.
Image headers, OTA slot bounds and overflow rejection passed offline.

`python -B tools/test_r11_noise_seed.py` reuses Windows Release objects
with R11-prepared reset and oscillator units and the existing offline harness.
Two perturbed states reset to the expected AMY state, with identical next
32 values and undisturbed host libc RNG. 16 NOJU sounds at each of 0/3/5%
matched the three [#45 PCM hashes](RELEASE_LICENSE_002.md). Host comparison
only. No hardware playback claim.

## Evidence for the five R11 topics

- **AMY, inputs and absence.** [34 original blobs, staged hashes and 21 linked objects](audit/LICENSE_R11_001_AMY.csv)
  from Ninja prerequisites and map. 32 inputs match [#50](LICENSE_WINDOWS_001.md).
  One changed reset, one R11 I2S implementation from the same MIT pin, no
  Windows audio wrapper or miniaudio. Retain MIT, Iowa and #50 component
  credits. All six packed Iowa parameter arrays and programs 256/257 occur
  once each. [#43](RELEASE_CONTENT_001.md) checks found no Juno/DX7 command,
  kit, Gamma sample or compiled map matches, or complete copies of the 19
  pending assets across all 20 files. Exact scans cannot identify every
  transformation. No permission inferred for unrelated data.
- **LVGL-fonts.** Unchanged [#47](LICENSE_LVGL_001.md) inputs, OFL and
  Font Awesome credits. Keep LVGL and binding licenses.
- **IDF-Xtensa-LittleFS and linked-content.** [#46](RELEASE_LICENSE_003.md)
  selection 598 to 597, nonzero contributions 508 to 507. Sole removal
  libc_a-srand48.o. Sorted selection SHA-256
  `fa25351c2104afc7ecae7006201bd1e89d05cadbfc14b0477ee748c6e478295d`.
  Of 106 remaining [#48 R11 rows](audit/LICENSE_RUNTIME_001.csv), 105
  match exact member hashes, including both candidates for duplicate names.
  Only esp_app_desc.c.obj changed (SHA-256
  `4278a2f9ee6b9b056b55ed537b090f70383fc345d574cf0475803471c4607c05`).
  Of 1,280 commands only the descriptor and UI revision defines changed.
  Retain [#48](LICENSE_RUNTIME_001.md) individual newlib, libm, ESP-IDF 5.4.1,
  FreeRTOS, Mbed TLS and LittleFS terms and [#45](RELEASE_LICENSE_002.md)
  HAL MIT evidence. HAL is distinct from GCC _sqrtf.o.
- **Rights inference.** Xtensa GCC 14.2.0 esp-14.2.0_20241119. No -flto
  or -fplugin in those commands. The same mapped _sqrtf.o and 16 libsupc++
  inputs carry [RLE 3.1](https://github.com/espressif/gcc/blob/673953b409379e2250f831307ba79579535b1b85/COPYING.RUNTIME).
  Staging emits C. Separate application modules use runtime interfaces.
  No incompatible intermediate processor identified. Recommend accepting
  eligible compilation and independence for this combination subject to
  Fred's review. [#49 limits](https://github.com/fredmerk/tulipcc/issues/49#issuecomment-8265343287)
  on corroborated supplier provenance and historical Iowa reconstruction
  still apply. No transfer of the Windows approval.
- **notices-source.** [Exact ZIP ledger](audit/LICENSE_R11_001_ZIP.csv).
  The #49 notice differs only by LF/CRLF. Package the clean checkout bytes.
  Every notices/ member matches #49 including the full newlib supplement.
  README clarifies the retained historical credit and carries the same MSFA,
  b64.c and Pure Data texts as #50. No bootloader or filesystem images.
  Private recipe and logs under .idf/artifacts/license-r11-001.

**Decision requested.** Does Fred accept the R11 inputs, grants, exclusions,
runtime reasoning, notices and remaining evidence limits for this exact ZIP?
21/21 checker tests passed. At the clean build revision,
`python -B tools/audit/check_licenses.py --scope R11 --artifacts .idf/artifacts/license-r11-001/lots`
passed composition and returned 1 solely for the missing human decision.
No approval record created.

**Shared release path.** Keep both private witnesses. After review and
separate resolution of the source blockers, freeze one approved version
and clean commit for Windows, R11 and both full Git exports. Build and
package once from that checkout using consistent notice bytes. Recheck
each new digest and the global gate, including global dependency status.
A single shared tag and simultaneous distribution require separate explicit
authorization. No tag or version change here.
