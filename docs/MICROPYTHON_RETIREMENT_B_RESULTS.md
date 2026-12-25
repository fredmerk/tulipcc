# MicroPython retirement Stage B

Native TULIP4_R11 compiles LittleFS from `tulip/esp32s3/third_party/littlefs`.
Legacy R11 still compiles its original sources from the MicroPython checkout.
The native `LFS2_MULTIVERSION`, `LFS2_NO_MALLOC` and `LFS2_NO_DEBUG` definitions,
storage code and filesystem configuration are unchanged. Native R11 still
reads MicroPython's `sdkconfig.base` and `sdkconfig.240mhz` defaults. Their
extraction belongs to Stage C. All B3C, B4 and B5 qualification and activation
gates still apply.

## Source identity and license

Each file was copied directly from the `lib/littlefs` tree
`026f3b575e0ad9073791884eb4a238155ada8ee5` in the pinned MicroPython commit
`82e69df33e379bf491bea647e217d6d56c5b8090` and verified with
`git hash-object --no-filters`. MicroPython imported LittleFS 2.8.1 in
`7ad84e0422a521fe97ce5d742df280c6b8a3ff87`.

| File | Git blob |
| --- | --- |
| `lfs2.c` | `d89c42fd59a21c119d89b90ab2130d4ba635c30b` |
| `lfs2.h` | `4c426fc4c7096d3ebd01efbff58b683acacdd980` |
| `lfs2_util.c` | `c9850e78869c380a1c89dda81ec7a407ed17f0ee` |
| `lfs2_util.h` | `dd2cbcc106d840fe8dc704b88743be3e6f98da00` |

The files retain the original BSD-3-Clause SPDX and copyright notices for
The littlefs authors and Arm Limited. The [bundled license](../tulip/esp32s3/third_party/littlefs/LICENSE)
is the [LittleFS 2.8.1 BSD-3-Clause text](https://raw.githubusercontent.com/littlefs-project/littlefs/v2.8.1/LICENSE.md)
with Markdown-only trailing spaces removed. Local Git attributes preserve LF
checkout bytes. Two lines with trailing whitespace (`lfs2.c:1082` and
`lfs2.h:270`) and the final blank line in `lfs2.c` were carried over verbatim.

## Offline validation

- The existing host storage test passed with and without the AMY file hooks,
  using GCC 15.2.0 and mock partitions. Failed mounts of blank, corrupt,
  missing and wrong-geometry media, and mounts with injected read failures,
  performed zero writes and erases.
- System disk format 2.0 and VFS formats 2.0 and 2.1 passed file I/O, handle
  cleanup and remount checks. Each test wrote files through the native API,
  verified them with the legacy default LittleFS configuration and checked
  that the disk-format version stayed unchanged.
- AMY hook checks covered path and mode rejection, short reads, EOF, seek,
  close, shared handle limits, task ownership and injected I/O failures.
- The target compiler probes passed with and without `--amy-hooks` using native
  R11 build metadata. They checked header prerequisites, rejected MicroPython
  symbol dependencies, and verified that native storage does not call format.
  The AMY probe uses the pinned headers and takes SDK include paths from the
  build-local AMY compile entry.

Run the checks from the repository root after the native build, with the
workspace MinGW GCC on `PATH`.

```powershell
python -B tools/test_esp32_storage/compile_esp32.py
python -B tools/test_esp32_storage/compile_esp32.py --amy-hooks

$lfs = 'tulip/esp32s3/third_party/littlefs'
$out = '.idf/micropython-retirement-b'
New-Item -ItemType Directory -Force $out | Out-Null
$common = @('-std=c11', '-O0', '-g', '-Wall', '-Wextra', '-Werror',
    '-DLFS2_MULTIVERSION', '-DLFS2_NO_MALLOC', '-DLFS2_NO_DEBUG',
    '-Itulip/esp32s3', '-Itools/test_esp32_storage', "-I$lfs",
    'tools/test_esp32_storage/test_storage.c', 'tulip/esp32s3/native_storage.c',
    "$lfs/lfs2.c", "$lfs/lfs2_util.c")
gcc @common -o "$out/test_storage.exe"
& "$out/test_storage.exe"
gcc @common -DMODULA_TEST_AMY_STORAGE -Iamy/src `
    tulip/esp32s3/native_amy_storage.c -o "$out/test_storage_amy.exe"
& "$out/test_storage_amy.exe"
```

## R11 build and artifact comparison

Both R11 profiles built successfully before and after the extraction with
ESP-IDF 5.4.1 and Xtensa GCC 14.2.0. The baseline was `0.0.0-dev` at
`bdcf5fffb8abfb67274b6e7ba4fe4fec016a112b` with pre-existing local changes.
The second build used the same HEAD plus the uncommitted Stage B changes.
The native default profile used `BACKGROUND_ONLY` scanout with audio and
qualification disabled. Both builds used the documented PowerShell entry
point from the repository root.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
```

| Artifact or allocated ELF section | Native before (bytes) | Native after (bytes) | Legacy before and after (bytes) |
| --- | ---: | ---: | ---: |
| Application `.bin` | 1,199,040 | 1,199,024 | 3,171,040 |
| Application `.elf` on disk | 11,127,564 | 11,127,620 | 29,958,488 |
| `.flash.text` | 463,780 | 463,780 | 1,636,248 |
| `.flash.rodata` | 653,656 | 653,640 | 1,412,360 |
| `.iram0.text` | 68,859 | 68,859 | 99,319 |
| `.dram0.data` | 11,324 | 11,324 | 21,424 |
| `.dram0.bss` | 12,688 | 12,688 | 40,720 |

The native compile database points to the vendored files with the same three
LittleFS definitions. The legacy database still points into MicroPython.
Both profiles retained byte-identical SDK configurations, bootloader images
and partition tables across the comparison. The legacy application ELF and
image were also byte-identical.

### Final ELF review

The native ELF files and linker maps account for the 16-byte reduction. The
LittleFS `__FILE__` string at `0x3c081ae8` changes from
`C:/WORSPACE/tulipcc/micropython/lib/littlefs/lfs2.c` to
`./third_party/littlefs/lfs2.c`. The string shrinks from 52 to 30 bytes
including the terminator. Two bytes of string padding leave a 20-byte
reduction. Farther into `.flash.rodata`, the linker adds four bytes of padding
to align `_xt_coproc_sa_offset` to 16 bytes. This accounts for the net 16 bytes.

After accounting for those changes, every remaining difference in
`.flash.rodata` was a relocated address or a reference to an identical
linker-merged `c` string. All 3,040 sized functions in `.flash.text` and
`.iram0.text` retained their addresses, sizes and bytes. The changed words in
those sections were literal-pool data. The changed words in `.dram0.data`
were relocated read-only addresses. The thread-local `render_lock_depth`
offset moved by the same 16 bytes as the FreeRTOS thread-local template, so
the runtime address calculation still refers to the same four-byte slot.
The visible behavior change is the filename printed in LittleFS diagnostics.
The review found no unexplained functional differences.

ELF debug information also records the relocated sources. The earlier
offline `esptool image_info` checks verified both native image checksums and
validation hashes. The final review used existing artifacts and did not
repeat the builds or storage tests. Build logs and comparison artifacts
remain local under `.idf/micropython-retirement-b`.

| Application image | SHA-256 |
| --- | --- |
| Native before | `aeeca295ec6062c4fb5757e611c9e71b4b55d0cb11b977649f2379e7d2c46649` |
| Native after | `41a28e607e200d1f2fc67c5db5bda09abcf3ed5def8e39de7a69ff3c79823a8d` |
| Legacy before and after | `cd7aacf9413e76a497a1027241a13f1e0f298aaff3ebad8fd7ebee0bb91ee692` |

The whitespace check found only those three inherited lines in the vendored
files. All four source blobs were verified byte for byte against the pinned
originals. Storage compatibility was exercised on mock partitions. No
hardware or physical storage was accessed.
