# NOJU sound trial (#35)

Listening reference A is Modula 0.0.0-dev at `d23b276c`, AMY `a3bd14b6`.

## Normal Windows and R11 builds

NOJU uses six voices, two tones and an auxiliary noise oscillator at offset 1.
Enabled tone filters use LPF24. Cutoff and Q settle over 20 ms rounded up to
four blocks. Other ramps retain their 100 ms setting. The shared AMY editor
owns the optional gain-only lane, validates the offset and retargets its gain
on held-note recall. NOJU supplies the musical range, envelope and LPF.

The Noise slider in the footer reads the confirmed level from 0 to 5 percent.
The NOJU control owner maps CC2 on the selected channel (including Omni)
to the nearest integer percent in that range. A busy control retains its
latest target until the next GUI or owner turn. Program changes discard
pending edits. A port or channel change cancels pending MIDI targets.
Save includes Noise in the named user preset. Reset reloads the selected
sound. The 16 factory sounds and existing v1 and v2 records start at zero.
Only explicit Save writes a v3 sound. The catalog is unchanged. Older
firmware cannot read new v3 records.

The following listening and timing procedures document lab builds. Normal
startup has no trigger note, automated gesture or profiling hooks.

## Listen

On Windows, build Release with `.vscode/Build-Desktop.ps1 -Configuration Release`
then run `python -B tools/noju_sound_001/render.py` from the repository root
with FFmpeg on PATH (tested with 8.1.1). Open
`tulip/windows/build-standard/native/noju-sound-001`. Each number has an A
and a B. Start with 09, then use 01 and 03 to distinguish the two changes.

| Pair | Source | B only | Listen for |
|---|---|---|---|
| 01 | Copper | AMY LPF24 on enabled filters | Harmonics at the bottom of the sweep |
| 02 | Copper | A-tone Q 1.00, 1.30, 1.60 vs 1.00, 1.10, 1.20 | Ringing as the filter closes |
| 03 | Copper | Cutoff and Q smoothing 4 blocks vs 18 | Reversal and release |
| 04 | Bass | AMY downward saw on tone A | Definition of low notes |
| 05 | Bass | A/B levels 23/28 vs 28/21 | Body from the lower sine |
| 06 | Pluck | AMY noise at 3% | Attack texture and gaps |
| 07 | Pad | Same noise overlay | Air under the held chord |
| 08 | Pad | AMY chorus level .14, delay 512 samples, .38 Hz, depth .32 | Stereo movement |
| 09 | Copper | LPF24 and 4-block filter smoothing | Low riff, six-note chord, opening and closing |

The offline driver reuses NOJU-GAIN-001 and the Windows MIDI route. Original
notes, velocities, timing and gesture positions are identical within each pair.
The six-note chord and the bass line use the same engine clock in all variants.
The saw is installed only on silent oscillators. The extended Q range is an
offline trial only. Chorus allocates AMY delay lines before playing. Its delay
tail needs separate PANIC qualification before considering a live version.
The noise overlay uses reserved offset 1 in each six-oscillator voice, AMY
wave 5, a 3.2 kHz LPF, Q .70 and its own 3/150/25%/200 ms ADSR. The compile
setting accepts 1–5 percent. Omitting it leaves the oscillator muted.

The `raw` directory holds the uncompensated stereo 44.1 kHz signed PCM16 WAVs,
with shared references reused. The gain observer checks the bus before AMY's
output curve and counts soft, hard and rail hits. No extra saturation stage
is used. For listening only, FFmpeg ebur128 measures integrated loudness.
Each file gets a single constant gain toward −20 LUFS, with a common target
reduced if either file would exceed 28000 PCM. No compressor or limiter.
`levels.csv` records raw and final peaks, loudness, gain and file digests.
The script checks final loudness difference, a silent last 100 ms, all 16
factory sounds at six voices with maximum velocity, levels and normal Q range,
cutoff extremes, sustain, live recall and PANIC across five builds.

## R11 measurement protocol

Use `.vscode/Build-Tulip.ps1 -Playable Volatile -SoundTrial A`, then
`FAST24` or `NOISE` in place of `A`. Keep each BIN/ELF and hash before
reusing the isolated `tulip/esp32s3/build/noju-sound-001` folder. Never use
a lab image for qualification or distribution. Hardware writing and activation
require separate approval.

1. Use the same board, USB MIDI input, channel 1, low monitoring level and
   active UI. Check the menu before playing. Tap one key once, then leave
   the controls alone. The first USB note triggers the owner to load Copper,
   set Q A to 1.05 and cutoff A to 350 Hz, then settle for 500 ms. The owner
   routes MIDI 38/45/53/60/64/69 at velocity 97, performs two triangular sweeps
   from 180 to 5100 Hz (200 targets, 50 ms apart) and releases all six notes
   after ten seconds. Check silence, then use Hold STOP. The lab route consumes
   the physical USB stream separately. Only the trigger and other real input
   count toward USB RX. The twelve generated messages do not test transport.
2. Capture one private UART log per trial. Run
   `python -B tools/noju_sound_001/report.py A.log FAST24.log NOISE.log`.
   Check at least the USB trigger and release and all 200 targets. Discard any
   run with unintended gestures, other notes, resets or transport faults.
3. The window runs from dispatch of note six to the first release. FreeRTOS
   runtime counter deltas (ESP timer, µs) estimate scheduled CPU per pinned
   task divided by elapsed window time. Core 0 runs the render helper and core
   1 runs the fill task including its render half, mix and driver work. These
   counters have context-switch granularity and can include interrupt time.
   They do not isolate DSP instructions or total system CPU.
4. As in native validation, wrap AMY calls with the ESP timer. Report elapsed
   render time on each physical core separately. Whole block time spans
   delta execution through mix, including synchronization and preemption,
   excluding I2S output waits and initial render lock acquisition. Do not add
   overlapping core times. Compare against 256/44100 s (5804.99 µs).
   Late blocks are observable deadline misses, not a DMA underrun count.
   Heap deltas compare free internal and external 8-bit memory at the trigger.
   They exclude static storage and later peaks. Compare linker sizes separately.
   MIDI drop/error counters cover the session. Print only after audio shutdown.

## Paired LIVE trial

Use the same Volatile command with -SoundTrial LIVE. The physical results
in #35 used 240c6a06 before persistence was added. Run the in-memory
Windows check from tools/noju_sound_001
with the existing Release objects:

```powershell
python -B -c "import render as r; r.subprocess.run([r.build('live'),'final','live','unused'],env=r.m.ENV,cwd=r.OUT,check=True)"
```

Tap and release one USB key. Listen for Copper C4 at 0, 3 and 0 percent
(1.2 s each). A diagnostic chord at 3 percent uses the old five-tick retry. Both measured
windows follow automatically at 3 then 0 percent.
Wait at least 45 seconds from trigger before Hold STOP. After the trial only,
USB channel 1 CC2 maps 0-127 to 0-5 percent for live playing. Keep it untouched
for the timed session. Run report.py with the single UART log. Each check
counts generator calls, filter entries, calls past the AMY silence guard,
nonzero filtered blocks and the final PCM peak over 250 ms starting 1.2 s
after release. Extra instrumentation is included in elapsed timings.
The owner normally wakes every 5 ms. Retry a refused cutoff after one tick
to avoid repeatedly meeting the render lock. Require 200 accepted targets
per measured window and a maximum dispatch lag below the 50 ms target interval.
The cadence and sweep records separate render-lock BUSY results from other
failures. Retried counts distinct targets with refusals, longest counts
consecutive refusals. Lag uses the owner tick at the successful attempt,
relative to the target deadline. It excludes smoothing and output latency.
