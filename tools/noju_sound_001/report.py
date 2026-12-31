"""Summarize three private Hold STOP logs. Never publish raw UART data."""
from pathlib import Path
import re
import sys


def fields(log, prefix):
    lines = [line for line in log.splitlines() if line.startswith(prefix + " ")]
    if len(lines) != 1:
        raise ValueError(f"Expected one {prefix} record")
    return {key: int(value) for key, value in re.findall(r"(\w+)=(-?\d+)", lines[0])}


def timing(log, prefix):
    t = fields(log, prefix)
    if (not {"n", "sum_us", "max_us", "late"} <= t.keys()
            or not 0 <= t["late"] <= t["n"]
            or not 0 < t["max_us"] <= t["sum_us"] <= t["max_us"] * t["n"]):
        raise ValueError(f"Invalid timing for {prefix}")
    return t


def trial(log, name):
    info = fields(log, "Sound " + name)
    if fields(log, "Sound gesture").get("steps") != 200:
        raise ValueError("Incomplete automated sweep")
    if info["notes"] != 6 or info["complete"] != 1 or not 9500000 <= info["window_us"] <= 10500000:
        raise ValueError("Expected a ten-second six-note hold on channel 1")
    if ("Play exit reason=hold-stop ui=0 panel=0 touch=0 audio=0 recovery=0 hold=1" not in log
            or "Play end audio=1 usb=1 first_fault=0 trs=1" not in log
            or "Play platform shutdown result=0" not in log):
        raise ValueError("Incomplete or faulted shutdown")
    midi = fields(log, "Play MIDI")
    if midi["messages"] < 2:
        raise ValueError("Expected USB trigger and release")
    block = timing(log, "Sound block")
    if block["n"] <= 0 or info["period_us"] != 5804:
        raise ValueError("Check block size and sample rate")
    for key in ("core0", "core1"):
        core = timing(log, "Sound " + key)
        if core["n"] != block["n"]:
            raise ValueError("Incomplete worker measurements")
        info[key] = f"{core['sum_us']/core['n']:.1f}/{core['max_us']}"
    return info, block, midi


def paired(log):
    common, rest = log.split("Sound LIVE ")
    sweeps = [line for line in common.splitlines() if line.startswith("Sound sweep ")]
    if sweeps:
        if len(sweeps) != 2:
            raise ValueError("Expected two sweep records")
        for i, line in enumerate(sweeps):
            sweep = fields(line, "Sound sweep")
            if sweep["pass"] != i or sweep["accepted"] != 200 or not 0 <= sweep["latest_ms"] < 50:
                raise ValueError("Missed sweep deadline")
    first, second = rest.split("Sound ZERO ")
    # Shutdown may follow the two windows.
    second, suffix = second.split("Sound check ", 1)
    check, end = suffix.split("\n", 1)
    for name, part in (("LIVE", first), ("ZERO", second + "Sound check " + check)):
        capture = common + "Sound " + name + " " + part + "\n" + end
        info, block, midi = trial(capture, name)
        stats = fields(capture, "Sound check")
        if stats["tail"] < 30 or stats["peak"] > 1:
            raise ValueError("Check release tail")
        if name == "LIVE" and not (stats["noise"] and stats["signal"]):
            raise ValueError("No filtered noise")
        if name == "ZERO" and (stats["noise"] or stats["signal"]):
            raise ValueError("Noise remains")
        yield name, info, block, midi, stats


def main(paths):
    if len(paths) == 1:
        for row in paired(Path(paths[0]).read_text(encoding="utf-8", errors="replace")):
            print(*row)
        return
    if len(paths) != 3:
        raise SystemExit("report.py A.log FAST24.log NOISE.log")
    print("Profile | Blocks | CPU0/1 % | Render0 µs avg/max | Render1 µs avg/max | "
          "Block µs avg/max | Worst margin µs | Late | Extra internal/PSRAM B | RX/drop/error/disconnect")
    print("---|" * 9 + "---")
    for name, path in zip(("A", "FAST24", "NOISE"), paths):
        info, block, midi = trial(Path(path).read_text(encoding="utf-8", errors="replace"), name)
        if name == "A":
            baseline = info
        cpu = "/".join(f"{100*info[k]/info['window_us']:.2f}" for k in ("cpu0", "cpu1"))
        extra = "/".join(str(baseline[k] - info[k]) for k in ("internal", "psram"))
        rx = "/".join(str(midi[k]) for k in ("messages", "overflows", "errors", "disconnects"))
        print(f"{name} | {block['n']} | {cpu} | {info['core0']} | {info['core1']} | "
              f"{block['sum_us']/block['n']:.1f}/{block['max_us']} | "
              f"{info['period_us']-block['max_us']} | {block['late']} | {extra} | {rx}")


if __name__ == "__main__":
    main(sys.argv[1:])
