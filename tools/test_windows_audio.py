# SPDX-License-Identifier: MIT
"""Measure AMY render clock progress during sustained Windows playback."""
import argparse
import json
from pathlib import Path
import subprocess
import time

from test_windows import ENV, EXE, MIDI_ARGS, OUTPUT, WindowsSmoke


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=int, default=180)
    parser.add_argument("--playback", type=int, default=0)
    parser.add_argument("--capture", type=int, default=0)
    parser.add_argument("--exe", type=Path, default=EXE)
    args = parser.parse_args()
    if args.seconds < 10:
        parser.error("at least 10 seconds required")
    WindowsSmoke.setUpClass()
    executable = args.exe.resolve()
    identity = json.loads(subprocess.check_output([executable, "--build-info"], timeout=10))
    code = f"""
import amy, time
for osc in range(8):
    amy.send(osc=osc, wave=0, freq=110 * (osc + 1), amp=0.009, vel=1)
start = time.ticks_ms()
render_start = amy.ticks_ms()
while time.ticks_diff(time.ticks_ms(), start) < {args.seconds * 1000}:
    time.sleep_ms(250)
    print('SAMPLE', time.ticks_diff(time.ticks_ms(), start), amy.ticks_ms() - render_start)
for osc in range(8):
    amy.send(osc=osc, vel=0)
time.sleep_ms(200)
"""
    start = time.monotonic()
    result = subprocess.run([executable, "-d", str(args.playback), "-C", str(args.capture),
                             *MIDI_ARGS, "-c", code], env=ENV, cwd=OUTPUT,
                            capture_output=True, text=True, timeout=args.seconds + 30)
    log = OUTPUT / "m0-audio-samples.log"
    log.write_text(result.stdout + result.stderr, encoding="utf-8")
    result.check_returncode()
    samples = [line.split()[1:] for line in result.stdout.splitlines() if line.startswith("SAMPLE ")]
    if len(samples) < 2:
        raise RuntimeError(f"Missing render samples. See {log}")
    wall, render = ([int(row[i]) for row in samples] for i in (0, 1))
    intervals = list(zip(wall, wall[1:], render, render[1:]))
    print(json.dumps({
        "build": identity,
        "playback": args.playback,
        "capture": args.capture,
        "midi_args": MIDI_ARGS,
        "wall_seconds": round(time.monotonic() - start, 3),
        "samples": len(samples),
        "vm_elapsed_ms": wall[-1],
        "amy_clock_elapsed_ms": render[-1],
        "max_sample_gap_ms": max(b - a for a, b, _, _ in intervals),
        "no_progress_intervals": sum(c >= d for _, _, c, d in intervals),
        "raw_log": str(log),
    }, indent=2))


if __name__ == "__main__":
    main()
