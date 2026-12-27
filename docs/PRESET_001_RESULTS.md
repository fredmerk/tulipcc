# PRESET-001 | Instrument banks and NOJU user sounds

[Issue #10 and supplemental criteria](https://github.com/fredmerk/tulipcc/issues/10) · 2026-12-27 · accepted by the owner at 675b73a2 with documentation completion. See the [review](https://github.com/fredmerk/tulipcc/issues/10#issuecomment-8125928639) and [instrument guide](INSTRUMENTS.md).

Modula 0.0.0-dev, Windows x86-64 and TULIP4_R11 offline, ESP-IDF 5.4.1. Base `d359c67c8ba2ed696d5f57578b0665907b5cdc7a`, dirty with task changes during testing. [Accepted comparison](NOJU_ARCH_001_RESULTS.md). No AMY pin, original sound, attribution, dependency, hardware activation or qualification changes.

## Contract and use

Each instrument has its own 128 slots. NOJU factory IDs 1–4 remain Init, Bass, Pluck and Pad and map to indices 0–3. Factory slots 4–63 are empty and all 64 are read-only. User IDs equal indices 64–127. AMY scratch patch numbers never identify sounds. No Program Change handling.

The Windows header displays the acknowledged sound. Use its dropdown for factory sounds. Choose a user slot in the footer and press **Load** or **Save**. Save explicitly overwrites that target with the last accepted values, even during a ramp. **Reset** reloads the selected sound. Idle restrictions still apply to all recalls and resets. First boot loads Init without writing. Restart restores the last committed selection and its saved contents. Edits alone never write. The master and MIDI preferences are outside the sound.

### Adding a bank

1. Declare a [preset_bank](../tulip/shared/modula/preset.h) with a unique nonzero 32-bit identity, positive 16-bit schema version, fixed encoded size of 1–64 bytes and initial selection PRESET_NONE. Supply immutable factory lookup, validation and application callbacks. The two-schema [standalone test](../tools/test_preset.c) is the smallest example.
2. Bind the platform store before activation. Use one serialized owner per storage directory. A null store supports factory-only offline tests. Call `preset_restore` at activation. Use `preset_get` to copy checked bytes without applying, `preset_save` for explicit user writes, `preset_recall` to validate and apply and `preset_reset` to reload the acknowledged selection. The library has no engine, MIDI, GUI or platform dependency. All scratch arrays have fixed bounds.
3. Publish selected and edited state from the owner. Empty, incompatible, corrupt, invalid, read-only, busy and I/O results are distinct. An apply rejection leaves selection unchanged. A destructive engine loss clears it and retains lifecycle cleanup responsibility. Successful apply followed by catalog write failure returns PRESET_NOT_REMEMBERED. The UI acknowledges the actual sound and warns that restart may use the previous one. Inaccessible or invalid startup data falls back to Init without rewriting the bank. Engine startup failure retains the existing failure path.

### NOJU and AMY

Before this task NOJU indexed the original bank for tuning and defaults. Factory-only formatting used a shared envelope and could not represent 100% sustain. [NOJU schema v1](../tulip/shared/modula/noju_module.c) uses identity `0x4e4f4a55` and 52 bytes. Two little-endian 16-bit base frequencies in Hz (20–20,000) precede 24 little-endian 16-bit targets in [stable ID order](../tulip/shared/modula/noju_parameters.h). This includes independent A/B ADSR, waveform, pitch, detune, pulse width, pan, gain, cutoff (zero bypass) and Q. Other synthesis constants are fixed by schema v1. Accepted edits are compared with the last saved or recalled values. No pointers, allocator state, oscillator IDs or wire commands are stored.

The [four engine operations](../tulip/shared/amy_voice_control.h) and one-layout, six-voice, 36-oscillator, two-editable-slot limits remain. Open and recall now take a trusted scratch patch with two cents offsets. NOJU constructs the wire from validated numbers. AMY adds relative tuning to the parsed base coefficient under the existing render lock before publication. This avoids a second lookup-table rounding through decimal Hz. No extra edit sequence, render callback, thread or queue. UI and MIDI still use the same serialized control owner. No storage, parsing or new allocation in rendering. Synchronous storage can delay subsequent owner work, and physical flash operations may interfere with audio. R11 has the owner/storage path when native audio is enabled. Its existing validation UI does not gain a Windows-style editor.

## Durability and limits

[Shared format](../tulip/shared/modula/preset.c) uses file names `pIIIIIIII-KKK` (hex identity, decimal key). The 12-byte header is MP, format byte 1, key byte, LE32 identity, LE16 schema, record-size byte and payload-length byte. A trailing LE32 FNV-1a over header and payload detects accidental damage. It provides no authentication. A read probes beyond the maximum record and rejects unexpected lengths.

Key 128 is a 17-byte catalog payload with two 64-bit bitmaps (occupied and active copy, least significant bit first) and one remembered slot byte. Keys 0–127 hold two alternate copies per user slot. Save replaces the inactive record, then atomically replaces the catalog to publish both copy choice and selection. Failed staging or publication leaves the prior committed generation reachable under the tested replace contract. Orphans are ignored and reused. Recall only updates the catalog after acceptance and skips unchanged references. Corruption is reported. No implicit switch to an older generation.

[Windows](../tulip/windows/native_storage.c) uses the executable's data directory, FlushFileBuffers and same-directory MoveFileExW replacement. [R11](../tulip/esp32s3/native_storage.c) uses the mounted user volume, LittleFS sync, close and rename. Both use one reusable temporary name. No format or migration. Assumes one writer and reliable filesystem replacement. No cross-process coordination, forced repair or physical power-loss claim.

Maximum per-bank logical file contents including a temporary record are 8,805 B for NOJU and 10,353 B for 64-byte schemas. Filesystem metadata, allocation rounding, free space for replacement and flash wear are additional. Generic scratch uses a 17-byte catalog, at most 64 bytes of copied sound and up to 113 bytes of local name/header/data/check arrays inside a read. NOJU keeps two 52-byte sounds and builds a 292-byte patch on the owner stack. These bounds exclude call frames and platform libraries. No resident 128-record bank or library heap.

## Evidence

| Linked bytes | File | Text | Read-only | Data | BSS |
|---|---:|---:|---:|---:|---:|
| Windows Release | 11,831,886 → 11,879,385 | 716,112 → 726,304 | 4,421,984 → 4,423,392 | 51,664 → 52,496 | 3,072 → 3,072 |
| R11 default | 1,168,128 → 1,169,296 | 466,572 → 467,696 | 619,944 → 619,960 | 11,324 → 11,356 | 12,888 → 12,944 |
| R11 Direct PSRAM LOCAL | 1,176,688 → 1,179,232 | 472,192 → 474,644 | 622,104 → 622,152 | 11,400 → 11,432 | 17,256 → 17,312 |

Same profiles as #9. Windows PE virtual sections and R11 app BIN with ELF flash text/rodata and DRAM data/BSS. IRAM text unchanged at 68,859 / 69,571 B. Both R11 profiles add 88 writable bytes. The qualification ELF links the storage adapters and restore path. Unused save and recall entry points are garbage collected on R11, so these sizes exclude a future on-device user editor. The Windows directory buffer accounts for 520 bytes. Bank descriptor size is 56 B on Windows and 32 B on R11. Release object imports show only snprintf and memcmp for the generic unit, and only the four approved engine operations for NOJU's AMY access.

| Host workload | Accepted | PRESET-001 |
|---|---:|---:|
| Optimized combined block µs | 29.42 / 228.4 | 30.78 / 316.5 |
| Optimized ten-control submission µs | 9.83 / 152.7 | 10.34 / 30.2 |
| Coverage build, 100 factory recalls mean / max µs | 152.0 / 246.0 | 224.4 / 493.6 |
| Release 64 batches to UI readback mean / max ms | 34.70 / 50.91 | 35.71 / 52.80 |
| Release combined MIDI render mean / max µs | 45.1 / 461.1 | 44.4 / 265.7 |
| AMY tracked core / steady heap B | 90,284 / 117,876 | 90,284 / 117,876 |
| MIDI / mixed peak deltas of 2,048 | 108 / 120 | 108 / 120 |

First two rows give median of run means / worst maximum across ten alternating Release pairs, using the retained #9 executable and the same isolated C4 test with current linked objects (192 blocks, batch every four blocks). Factory recall now includes conversion and validation. No new active-edit allocations, no storage calls during the saved-sound signature and zero combined MIDI render overruns at 256 frames / 44.1 kHz. Separate temporary Windows probe, 100 operations per type on a 52-byte test schema with trivial apply, mean / max in ms per operation. Save 8.25 / **139.00**, read 0.13 / 0.32, alternating factory/user selection with remembered reference 3.79 / 5.07. Control-owner latency remains unqualified under slow I/O. All timings are scheduler- and filesystem-dependent.

- QA-001B2 Full **FAIL** in 369.15 s, 21 passed, zero skipped, one failure. Windows Debug/Release, MIDI, audio, controls, shutdown, coverage, host mocks, gain replay and both R11 builds passed. Existing IDF warnings for XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND remain. The sole failure was the known [license inventory discrepancy](QA_001B2_RESULTS.md) for `docs/design/noju-ui-v2.png`. Quick **PASS** in 17.68 s, all six steps. The same standalone test is also wired into Integration, which was not separately repeated.
- Standalone GCC C11 test links only the C runtime, test and shared library. Two identities, 2- and 64-byte records, all user slots, factory/invalid boundaries, schema and length failures, missing/truncated/damaged data, rejected callbacks, overwrite, restart, unsaved edits and failures at both publication steps passed. The separate vendored LittleFS mock retained the prior replacement across a failed write and remount. The isolated Xtensa storage compile and dependency check passed. The separate R11 audio fault-test project also built and linked offline in its own directory.
- Windows Debug and Release linked tests exercised LVGL selection, save, reset, empty slots, acknowledged values and actual temporary Windows files. Initial test development exposed an idle-sensitive edit after the MIDI workload and a stale factory dropdown index on return from a user slot. The test starts idle and the header restores its acknowledged index. The [offline core test](../tools/test_amy_core.c) verifies Pad's 439/442 Hz bases, all 24 targets including 100% sustain, identical edited-sound PCM signatures on recall and restart, failed save, held-note rejection, corruption fallback and cleanup. Six voices / 36 oscillators preserved.
- A temporary tap on the same offline Debug fill calls reproduced the #9 trace byte for byte (8,936,448 bytes, SHA-256 `b267c9dcb2cfef8a3d2fc3298e95f85e58629656c3631a0d683c44daab1a1dec`). Gain playback reproduced the [accepted 556-row CSV](validation/noju-gain-001/metrics.csv) byte for byte including 15 WAV hashes, zero soft/hard/rail counters. Campaign lines 2,162/3,261 → 2,343/3,503, including 177/180 NOJU and 97/107 generic lines. The separate standalone run is outside this denominator.

No flash, runtime activation change, physical power interruption, MIDI equipment or listening qualification. R11 deadlines under combined load, heap/PSRAM, stack and storage endurance remain open. Live transitions, MIDI preferences, controller mapping and interchange remain separate.
