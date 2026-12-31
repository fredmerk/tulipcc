# LICENSE-RUNTIME-001 | linked runtime evidence

[Issue #48](https://github.com/fredmerk/tulipcc/issues/48). Base
6e74451196483ee3fc66faebaa1a8a326cbfba66, clean branch license-runtime-001.
[Baseline #46](RELEASE_LICENSE_003.md) and [#47 binaries](LICENSE_LVGL_001.md)
at f98bee9e6cf09bee2f9f505be262f5e2502b5a39. Keep all distribution on hold.
This review concerns the two linked applications only. It does not license
a toolchain, a recursive checkout or a bootloader.

## Evidence model

**Measured.** Replayed the Windows Release link from tulip/windows with
the installed w64devkit GCC, the unchanged response file
@build-standard/native/release/tulip/obj/link-args.txt and -Wl,-Map.
Byte match with #47 EXE f85a192a3cea8acf687a9d740fccb3f05a7e824ccce85485fa474aa157b9a106.
Writes application SHA-256 1139d38965d47c11cb305e9ac6dfec8df94742ae3f127be901b3649228e8ec15.
Reapplied #46's sorted archive(member) and nonzero address checks on
win.map and play-writes/modula.map. Both selection hashes match.

| Target | Selected / nonzero | Selection SHA-256 |
|---|---:|---|
| Windows x86-64 | 318 / 316 | 998bb9fe5fb2693ef5cf0b10142e9899e0a2656cc110b43cab98041c6b22cb76 |
| ESP32-S3 Writes | 598 / 508 | 5eca5d68e378b35212d4ae13bad77c85ea4f40bfbc51a2a33c0e19d8d53f28fd |

All 754 [historical rows](audit/RELEASE_LICENSE_003_RUNTIME.csv) have
the same keys and map flags. Of 750 unique raw member digests, 749
match. The sole difference is esp_app_desc.c.obj (a69e9f91 to 823162db),
an Apache-2.0 application descriptor with build-dependent fields.
Four duplicate names never had unique hashes. The historical file remains
unchanged. Nonzero sections indicate contributions, not whole-object use.

The [198-row supplement](audit/LICENSE_RUNTIME_001.csv) records SHA-256
of raw object bytes (ar headers and alignment excluded) and source
bytes from pinned Git trees. It covers 88 Windows archive implementations,
three standalone startup objects, 96 Xtensa toolchain implementations
and eleven IDF records. Join on target, archive and member, retaining
multiple candidates. The three startup hashes cover complete .o files.
The 228 other Windows rows all contain .idata. They cover kernel32 (89),
msvcrt (86), SDL (28), winmm (16), user32 (5), cfgmgr32 (4). Retain
the MinGW terms for import glue and SDL's own notice for its DLL.
System DLLs are not distributed.

**Inferred.** A path match means the source path string occurs in the
object. All 98 GCC and newlib matches are paths. For MinGW, three
paths and 86 basenames match, with directory choice based on the
archive, x86-64 selection and [CRT build rules](https://github.com/mingw-w64/mingw-w64/blob/de62c283f3383bd825c98518cb0a42ba071d4ac2/mingw-w64-crt/Makefile.am).
No inference of identical upstream build inputs from a basename alone.
The CSV gives a candidate grant per implementation, including wrappers.
It does not attest every inline or transitive header or approve distribution.

### Primary pins

Official source bytes were checked against Git blob IDs from the
corresponding trees. No downloaded source was executed. Relative paths
in the inventory use these roots.

| Key | Release and primary tree |
|---|---|
| win | [GCC 15.2.0, 5115c7e447fc07457443df874bf57840e8316d5f](https://github.com/gcc-mirror/gcc/tree/5115c7e447fc07457443df874bf57840e8316d5f) |
| mw | [MinGW-w64 13.0.0, de62c283f3383bd825c98518cb0a42ba071d4ac2](https://github.com/mingw-w64/mingw-w64/tree/de62c283f3383bd825c98518cb0a42ba071d4ac2) |
| esp | [Espressif GCC esp-14.2.0_20241119, 673953b409379e2250f831307ba79579535b1b85](https://github.com/espressif/gcc/tree/673953b409379e2250f831307ba79579535b1b85) |
| nl | [Espressif newlib esp-4.3.0_20241119, 9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba](https://github.com/espressif/newlib-esp32/tree/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba) |
| idf | [ESP-IDF 5.4.1, 4c2820d377d1375e787bcef612f0c32c1427d183](https://github.com/espressif/esp-idf/tree/4c2820d377d1375e787bcef612f0c32c1427d183) |

The [local Windows toolchain record](../.vscode/README-esp-idf.md)
identifies w64devkit 2.4.0. Its previous archive validation is reused.
No independent rebuild or complete downstream patch history is claimed.
The [Xtensa configuration](https://github.com/espressif/crosstool-NG/blob/esp-14.2.0_20241119/samples/xtensa-esp-elf/crosstool.config)
(SHA-256 8236cb43736c1a4a1d89329d142c045dc761c2839e8969135a98de16307ceb61)
names the two Espressif refs and nano profile. The local toolchain ZIP
matches [IDF tools.json](https://github.com/espressif/esp-idf/blob/4c2820d377d1375e787bcef612f0c32c1427d183/tools/tools.json)
SHA-256 62ae704777d73c30689efff6e81178632a1ca44d1a2d60f4621eb997e040e028.
Compared the four installed esp32s3/no-rtti archives byte for byte to
that ZIP. This establishes package identity, not source reproducibility.

## Family decisions

### GCC on both targets

All 19 mapped implementation files expressly grant GPLv3-or-later with
[GCC Runtime Library Exception 3.1](https://github.com/espressif/gcc/blob/673953b409379e2250f831307ba79579535b1b85/COPYING.RUNTIME).
The two GCC trees and packaged text share SHA-256
9d6b43ce4d8de0c878bf16b54d8e7a10d9bd42b75178153e3af6a815bdc90f74.

| Family | Specific evidence |
|---|---|
| Windows libgcc | _chkstk_ms.o matches libgcc/config/i386/cygwin.S and emutls.o matches libgcc/emutls.c. _ctors.o has no nonzero contribution. |
| Xtensa libgcc | Only _sqrtf.o of 18 selected pairs maps. SHA-256 8f5506a284032a52be5afe4bc5e188925faff519baaefedfba716090d0c4581e. [ieee754-sf.S](https://github.com/espressif/gcc/blob/673953b409379e2250f831307ba79579535b1b85/libgcc/config/xtensa/ieee754-sf.S) names L_sqrtf and __ieee754_sqrtf, matches the object path and t-xtensa selection. Source SHA-256 ff110549e11ed491695e53aff7104434a798047a816ecaec25133c551accd3e7. The separate prebuilt HAL retains its [accepted MIT evidence](RELEASE_LICENSE_002.md#xtensa-hal). |
| Xtensa libstdc++ | 16 of 17 pairs map. Inspected all 16 [libsupc++ files](https://github.com/espressif/gcc/tree/673953b409379e2250f831307ba79579535b1b85/libstdc++-v3/libsupc++), including allocation, deletion, RTTI and exception handling. Each carries the explicit exception. |

**Conditional conclusion.** The exception covers conveyance of a target
code combination when every contributing target code compilation was
eligible and independent modules only use the runtime or its interfaces
without otherwise deriving from it. Preserve each module's own license.
GCC alone or with GPL-compatible tools, or compilation without GCC-derived
tools, can qualify. Noncompatible processing of GCC intermediate forms
would invalidate that rationale. No -flto or -fplugin observed in 1280
recorded IDF commands or the Windows response file. The ordinary native
build supports eligibility. It cannot certify every supplier pipeline.
Review these assumptions with Fred. Under those conditions the exception
itself imposes no application source offer or relink kit. It does not
clear standalone runtime redistribution, compiler intermediate files or
unrelated GPL components. Without coverage, hold for separate GPLv3
analysis, including Corresponding Source and any applicable Installation
Information. Keep GPLv3 and the exception in both lots.

### Windows

| Scope | Evidence and action |
|---|---|
| Startup | crt2.o identifies crtexe.c, crtbegin.o and crtend.o identify their MinGW namesakes, all explicitly public domain. The latter reside under the GCC directory. Do not infer GCC crtstuff.c from that location. |
| mingw32 19/20, mingwex 26/26, msvcrt 32 implementations | Separate the 32 from the other 86 msvcrt import members. [Project COPYING](https://github.com/mingw-w64/mingw-w64/blob/de62c283f3383bd825c98518cb0a42ba071d4ac2/COPYING) supplies ZPL 2.1 by default. Seven unmarked cases are cinitexe, mingw_matherr, mingw_usleep, invalid_parameter_handler, mingw_lock, strnlen and wcsnlen. strsafe.c instantiates the public-domain strsafe.h. |
| Math | powi plus cos, exp, log, pow, sin, sqrt and sqrtf and their selected definition headers carry ZPL 2.1. Preserve copyright, conditions and disclaimer in binary materials, no endorsement or trademark grant. Changed upstream files would need prominent dated notices. No Cephes implementation identified in reviewed sources. The composite FIXME remains in place. |
| Formatting | Retain Keith Marshall credit, including wide wrappers, and David M. Gay / Lucent permissions for dmisc, gmisc, gdtoa, misc, gdtoaimp.h and pformat including its wide wrapper. Preserve copyright in copies, permission and disclaimer in supporting documentation. No advertising use of Lucent's name without permission. |
| winpthreads 9/9 | clock and nanosleep are public domain. Seven implementations carry MIT terms including Intel 2015 on mutex and spinlock. Preserve those notices plus [project and Lockless conditions](https://github.com/mingw-w64/mingw-w64/blob/de62c283f3383bd825c98518cb0a42ba071d4ac2/mingw-w64-libraries/winpthreads/COPYING), including no endorsement. |

No source offer or relinking requirement identified for these permissive
grants. The project default and basename matches remain review inferences.

### ESP32-S3

| Scope | Specific evidence and action |
|---|---|
| newlib 4.3.0 | [COPYING.NEWLIB](https://github.com/espressif/newlib-esp32/blob/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba/COPYING.NEWLIB) exactly matches the installed file, SHA-256 422aa40293093fb54fc66e692a0d68fd0b24ed5602e5d1d33ad05ba3909057e9. Keep this composite plus file notices. The default applies subject to individual overrides. Fourteen files without a more specific grant are labelled default in the ledger. No Linux-only LGPL implementation identified in the 79 paths. |
| libc_nano 51/84 | Includes libm_a-s_nan.o. Preserve Red Hat, Berkeley (including the explicit documentation acknowledgement), Chris Torek, FreeBSD / Paul Borman, Arm, AT&T and David M. Gay / Lucent conditions. nano-svfprintf includes nano-vfprintf. Preserve permission and disclaimer in copies and supporting documentation and observe endorsement and publicity restrictions. |
| srand48 | [srand48.c](https://github.com/espressif/newlib-esp32/blob/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba/newlib/libc/stdlib/srand48.c) and rand48.h have Martin Birgmeier's 1993 terms. _srand48_r contributes in mapped .text (0x74 bytes for that member). The grant explicitly describes source redistribution with notice retention. Binary scope is not explicit. Keep the notice and obtain a defensible interpretation before shipping R11. No inferred source-offer requirement resolves this question. |
| libm_nano 28/28 | 26 SunPro grants, Arm BSD-3-Clause math_errf and default sf_nan. Preserve Sun's full notice and Arm conditions. Embedded paths disambiguate math from mathfp for sf_ceil, sf_cos, sf_fabs, sf_floor and sf_tan. IDF libnewlib.a is a separate wrapper archive. |
| ESP-IDF | Of 346 non-main nonzero pairs, 226 Apache-2.0, eight MIT and one BSD-3-Clause initial tags in #46. The 102 blanks comprise 96 toolchain pairs above, four prebuilt HAL pairs and two duplicate keys. The nine other cases are detailed below. Preserve Apache license, applicable NOTICE material, attribution and change notices on modified files. Retain [prior IDF component notices](RELEASE_LICENSE_003.md#runtime-evidence), including FreeRTOS, Mbed TLS Apache option, TLSF, ubsan, and Cadence terms. |

**Duplicate names.** Both implementations of esp_efuse_fields,
esp_efuse_utility, efuse_hal and touch_sensor_hal matched actual object
bytes in their respective archives. Used compile_commands.json plus the
tracked IDF sources. All eight files carry Apache-2.0. Candidate-1 means
nonzero at the shared key level (utility and efuse_hal), candidate-0
means no nonzero row. Do not count both implementations as shipped by
name alone. Their identical license classification resolves the terms
even where section ownership is ambiguous.

**Other nine.** debug_helpers_asm, nvs_item_hash_list, ledc_periph,
spi_flash_chip_boya and spi_flash_chip_issi carry Apache prose. The
ubsan.c two-clause notice and xtensa_intr.c MIT notice are already in
IDF.txt. For the two unmarked files, the [IDF copyright rule](https://github.com/espressif/esp-idf/blob/4c2820d377d1375e787bcef612f0c32c1427d183/docs/en/COPYRIGHT.rst)
assigns Apache-2.0 to original code subject to specific overrides.
Path histories for [panic_handler_asm.S](https://github.com/espressif/esp-idf/commit/420aef1ffe3939dd553bd3e10a9d75201d6f925f)
and [nvs_partition_lookup.cpp](https://github.com/espressif/esp-idf/commit/aca9ec28b3d091a73605ee89ab63f8f76a996491)
support an IDF origin. This is an inference, not a per-file grant.
The CI exclusion for the latter does not confer rights. Added credits
for the 18 Xtensa headers with a matching MIT permission body observed
in Ninja dependencies. Inclusion alone does not prove emitted code.

## Reproduction and archive checks

Keep the [#46 inventory](audit/RELEASE_LICENSE_003_RUNTIME.csv) immutable.
Hash the member payloads, excluding ar framing and pad. Match recorded
source paths against raw bytes at the listed commits. For duplicate IDF
objects compare both compiler outputs with the archive and hash sources
from Git to avoid host newline differences. The new inventory SHA-256
is 4c7077f2cc2f0a2d2a636463647928a44ec0f3754508ace4abc4b3469e7cd6d3.

The gate binds build_revision to HEAD and checks the revision embedded
in both applications. Reused #47 functionality, font validation and the
#45/#46 audio comparisons. Updated only the two package builds via
Build-Desktop.ps1 -Configuration Release and Build-Tulip.ps1 -Playable
Writes, offline. Incremental build drivers recompiled 287 Windows CC
lines and 302 IDF C object steps. No Debug, Full, hardware or new audio
campaign. Clean build c902f906133668a0592a13d4a0fef75868e58d5a,
0.0.0-dev, AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471.
The report and its links follow the measured snapshot.

The #48 relink again matches the EXE. Final payload SHA-256 values

~~~text
8a24abaeebda4027eb78e4f0b05716d434adff1af0092935a8650da0b9ffc8d7  tulip.exe
80af84b1e6666bdeb7e6c1813d4740f69665873c0a36fd25dfdd886c5fc04498  modula.bin
~~~

Selection hashes and 749 unique member hashes still match #47.
The esp_app_desc object now hashes to 9c485055 (prefix).
Relative to #47 only the embedded revision and PE checksum differ in
the 7878343-byte EXE. Only time, ELF digest, revision and integrity
trailer differ in the 831808-byte application. Image and bootloader
inspection, ELF binding, partition and both slot checks passed.
No new runtime code or behavior is inferred from this metadata refresh.

Use the [existing pack recipe](audit/RELEASE_LICENSE_002_PACK.md)
under .idf/artifacts/license-runtime-001 with the clean SHA above,
the cached TLSF input and the following addition before meta['files'].
Keep the original license bytes as prefixes. The unchanged checker
requires the existing member set. No extra runtime files are needed.

~~~python
supplements = ({"MinGW-w64": "MinGW-linked"} if win else
               {"newlib": "Newlib-linked", "IDF": "IDF-Xtensa-headers"})
for base, extra in supplements.items():
    files["notices/" + base + ".txt"] += b"\n\n" + read("LICENSES/" + extra + ".txt")
~~~

Checked manifests, CRCs, exact extracted file sets (19 and 20), SHA-256
and equality to prior composite bytes plus the respective [supplements](../LICENSES/README.md).
Both lots retain GPLv3 and the exception. Windows retains SDL2 and
miniaudio notices. No binary libraries, private files, source downloads,
linker maps or ZIPs published.

| Private lot | Bytes | SHA-256 |
|---|---:|---|
| source.zip | 41174569 | 0ce7957e1e982bc317a365e118795ce4b61c03e5585ca7e0e2466399a891497e |
| source.tar.gz | 40192182 | bb0f84cf4c5d5ea3b14409205846e5c3251e103596b743464b8481e86d397c0b |
| Windows.zip | 3802987 | df49ddf768dede86fc8f7ab875cc88fdfef7c10176a91b71837f3503cbb623bc |
| R11.zip | 632625 | 68a5f4119c2f1c012354407d3039894111d568acb7665b83baa46d7aa35a9ec1 |

### Decision for Fred

- Windows **HOLD**. Recommend accepting the implementation and notice
  mapping, subject to the stated MinGW build lineage and GCC eligibility
  assumptions. Do not apply a blanket exception to import archives.
- R11 **HOLD**. Review the GCC and IDF inferences separately. Resolve
  binary permission for srand48 before distribution. Retaining credits
  alone does not establish permission. No other affirmative source
  delivery or relink obligation identified for the specific permissive
  runtime grants reviewed here.
- Sources **HOLD**. Development inventory passed, 27 assets including
  19 pending, unchanged. All 11 checker tests passed. Actual
  python -B tools/audit/check_licenses.py --release --artifacts
  .idf/artifacts/license-runtime-001/lots returned 1 after composition
  passed. Source assets, unresolved AMY scope and missing exact artifact
  reviews remain. Native gate errors are AMY and exact reviews on each
  target. The runtime inferences above require human assessment outside
  that automated check. No policy or approval changes.
