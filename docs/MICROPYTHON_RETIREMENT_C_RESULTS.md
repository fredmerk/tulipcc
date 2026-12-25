# MicroPython retirement Stage C

Native TULIP4_R11 reads its two SDK defaults inputs from
[`native-sdkconfig`](../tulip/esp32s3/boards/TULIP4_R11/native-sdkconfig/).
Legacy R11 still reads the same files from the MicroPython checkout. The
board selection identifier stays `MICROPY_BOARD=TULIP4_R11` in both builds.

The defaults are applied in the same order for both profiles.

1. `sdkconfig.base`
2. `sdkconfig.240mhz`
3. `boards/sdkconfig.tulip`
4. `boards/N32R8/sdkconfig.board`
5. `boards/TULIP4_R11/sdkconfig.board`
6. `boards/TULIP4_R11/sdkconfig.native` for the native profile

## Provenance

Both files are byte-identical to the `ports/esp32/boards` Git blobs in the
pinned MicroPython commit `82e69df33e379bf491bea647e217d6d56c5b8090`.
Only their native input paths changed. The [MicroPython license and notices](../tulip/esp32s3/boards/TULIP4_R11/native-sdkconfig/LICENSE)
are the exact `LICENSE` blob `550ed9574d06a73d6a0e98d6f7dbf2acd4207f3d` from
that commit. The directory's Git attributes preserve LF checkout bytes.

| Input | Pinned Git blob |
| --- | --- |
| `sdkconfig.base` | `c7179b6125a1e87def2f2bdabc47d91373fd0387` |
| `sdkconfig.240mhz` | `c89a1ed2518991d33c081d555465d4839da44e6d` |

## Offline comparison

Both profiles use ESP-IDF 5.4.1 and Xtensa GCC 14.2.0. The comparison starts
from `0.0.0-dev` at `839725b29c8c484b9d59b518cf98b98daf6fc57d` with the
existing workstation and MicroPython edits. The after builds use the same
HEAD with uncommitted Stage C changes. Native builds use `BACKGROUND_ONLY`
scanout with audio, native validation and qualification disabled. The
documented commands run from the repository root.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
```

Before each build, the generated `sdkconfig` was saved under
`.idf/micropython-retirement-c` so ESP-IDF generated a new one from the defaults.
The comparison uses these regenerated configurations, generated headers,
dependency locks, flash artifacts and ELF files.

### Configuration reviewed

| Area | Effective native R11 configuration |
| --- | --- |
| Flash | OPI/DTR and 120 MHz selected in Kconfig. Generated flash arguments retain `dout`, `80m` and `32MB`. |
| Partitions | `boards/N32R8/tulip-partitions-32MB.csv`, partition table at `0x8000`, OTA app slots at `0x10000` and `0x3a0000`, each `0x390000` bytes. The `nvs`, `otadata`, `phy_init`, `system`, `vfs` and `drums` entries retain their offsets and sizes. |
| PSRAM | Octal, 120 MHz, capability allocator, instruction fetch and read-only data relocation enabled. |
| CPU and FreeRTOS | 240 MHz, dual core, 1 kHz tick. Native static-task cleanup callback disabled. The legacy profile keeps that callback enabled. |
| USB, audio and display | USB host control-transfer limit of 256 bytes, native audio off, I2S ISR IRAM-safe option disabled, `BACKGROUND_ONLY` scanout and LCD RGB restart in VSYNC enabled. |
| Security | Secure boot and flash encryption disabled. Bootloader application rollback enabled. |

### Before and after results

All four builds passed. A CMake check confirmed that only the two native
input paths changed, and the combined defaults matched the expected input
order in each profile. Both profiles regenerated exactly the same effective
`sdkconfig` before and after the switch. The combined defaults, application
and bootloader configuration headers, generated CMake and JSON configuration,
flash arguments, partition table, bootloader image and initial OTA data were
also byte-identical within each profile.

The shared `dependencies.lock` remained byte-identical throughout. It resolves
ESP-IDF 5.4.1, `esp_lcd_touch` 1.2.1, `esp_lcd_touch_ft5x06` 1.1.1 and `mdns`
1.1.0. Its SHA-256 is
`5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`.

The application images, complete ELFs and linker maps were byte-identical in
each before/after pair. Every allocated ELF section kept its address and
size. Initialized sections also kept their contents.

| Artifact or ELF section | Native before and after (bytes) | Legacy before and after (bytes) |
| --- | ---: | ---: |
| Firmware image | 1,199,024 | 3,171,040 |
| Application ELF | 11,127,620 | 29,958,488 |
| `.flash.text` | 463,780 | 1,636,248 |
| `.flash.rodata` | 653,640 | 1,412,360 |
| `.iram0.text` | 68,859 | 99,319 |
| `.dram0.data` | 11,324 | 21,424 |
| `.dram0.bss` | 12,688 | 40,720 |

| Firmware image | SHA-256 before and after |
| --- | --- |
| Native `modula.bin` | `2bae27827ca3c3670cb0130b40af36e18ff87f80c80c3f9b53d34e562ef2f74d` |
| Legacy `micropython.bin` | `2bbed4a0a347633e0d36ac620ef305c4df85c47ca7e1d956a1dd89e6cf843152` |

`git diff --check` passed. No hardware was accessed or flashed. The B3C, B4
and B5 qualification and activation gates remain in force. Stage D will
verify clean-clone build independence with MicroPython uninitialized.
