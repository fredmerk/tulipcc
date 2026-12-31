"""Run the existing NOJU offline AMY harness with the gain assessment cases."""

from array import array
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import runpy
import subprocess
import sys
import wave


SOURCE = Path(__file__).resolve().parent
ROOT = SOURCE.parents[1]
os.environ["MODULA_WINDOWS_TEST_OBJECTS"] = "release/tulip/obj"
HARNESS = runpy.run_path(str(ROOT / "tools/test_amy_core.py"))
GCC, WINDOWS, OUTPUT, OBJ, CORE = (HARNESS[key] for key in ("GCC", "WINDOWS", "OUTPUT", "OBJ", "CORE"))
BANK = OUTPUT / "noju-bank-001"
RUN_DIR = BANK / "stress"
ENV = dict(os.environ, PATH=os.pathsep.join((str(GCC.parent), str(OUTPUT), os.environ["PATH"])))
CONFIG = ("-DUNIX", "-DTULIP_DESKTOP", "-DTULIP_WINDOWS_PORT", "-DMODULA_NATIVE_LVGL",
          "-DAMY_NO_BUILTIN_PCM", "-D__USE_MINGW_ANSI_STDIO=1")
WRAPPED = ("malloc", "free", "__imp_InitializeCriticalSectionAndSpinCount",
           "__imp_DeleteCriticalSection", "amy_platform_init", "run_midi",
           "miniaudio_start", "transfer_init", "amy_event_to_deltas_queue")
PRESETS = []
VOICINGS = ("C4", "six-chord", "low-cluster", "mid-cluster", "high-cluster", "six-octaves", "harmonic-stack")
CLIP_START = 29491
EXE = RUN_DIR / "measure.exe"


def build():
    RUN_DIR.mkdir(parents=True, exist_ok=True)
    obj = RUN_DIR / "measure.o"
    subprocess.run([str(GCC), "-std=gnu99", "-O2", "-g", *CONFIG, "-I" + str(CORE), "-I../shared",
                    "-I.", "-c", str(SOURCE / "measure.c"), "-o", str(obj)],
                   cwd=WINDOWS, env=ENV, check=True)
    args = (OBJ / "link-args.txt").read_text()
    product_main = (OBJ.relative_to(WINDOWS) / "tulip/windows/main.o").as_posix()
    assert args.count(product_main) == args.count("-mwindows") == 1
    args = args.replace(product_main, f'"{obj.as_posix()}"').replace("-mwindows", "")
    args += " " + " ".join("-Wl,--wrap=" + symbol for symbol in WRAPPED)
    response = RUN_DIR / "measure-link.txt"
    response.write_text(args)
    subprocess.run([str(GCC), "-o", str(EXE), "@" + str(response)], cwd=WINDOWS, env=ENV, check=True)

    catalog = subprocess.check_output([EXE, "--catalog"], cwd=RUN_DIR, env=ENV, text=True)
    PRESETS.clear()
    for slot, line in enumerate(catalog.splitlines()):
        number, name = line.split(" ", 1)
        assert int(number) == slot and len(name) <= 12 and name.replace(" ", "").isalnum()
        PRESETS.append(name)


def dbfs(amp):
    return 20 * math.log10(amp / 32768) if amp else None


def case(preset, mode, voicing, velocity, cutoff=0, master=100, wav=False):
    name = f"{PRESETS[preset-1]}-{mode}-{VOICINGS[voicing]}-v{velocity}-f{cutoff}-m{master}"
    args = [str(EXE), str(preset), mode, *map(str, (voicing, velocity, cutoff, master))]
    raw_path = RUN_DIR / f"{name}.pcm"
    if wav:
        args.append(str(raw_path))
    run = subprocess.run(args, cwd=RUN_DIR, env=ENV, capture_output=True, text=True, timeout=20)
    if run.returncode:
        raise RuntimeError(f"{name} exited {run.returncode}\n{run.stdout}\n{run.stderr}")
    output = next(line.split()[1:] for line in run.stdout.splitlines() if line.startswith("gain "))
    rate, channels, held, early, frames, left, right, prepeak = map(int, output[:8])
    rms_l, rms_r, early_l, early_r, bus, oscillator, gain = map(float, output[8:15])
    soft, hard, rails, mismatches = map(int, output[15:])
    assert (rate, channels) == (44100, 2) and mismatches == 0, (name, mismatches)
    result = {
        "preset": PRESETS[preset-1], "mode": mode, "voicing": VOICINGS[voicing],
        "velocity": velocity, "cutoff_override_hz": cutoff, "master_percent": master,
        "peak_left_pcm": left, "peak_right_pcm": right, "peak_dbfs": dbfs(max(left, right)),
        "held_rms_dbfs": dbfs(math.hypot(rms_l, rms_r) / math.sqrt(2)),
        "held_rms_left_dbfs": dbfs(rms_l), "held_rms_right_dbfs": dbfs(rms_r),
        "early_rms_dbfs": dbfs(math.hypot(early_l, early_r) / math.sqrt(2)),
        "preclip_peak_pcm": prepeak, "linear_margin_db": 20 * math.log10(CLIP_START / prepeak) if prepeak else None,
        "bus_peak_internal": bus, "oscillator_peak_internal": oscillator, "fixed_point_master_gain": gain,
        "soft_samples": soft, "hard_samples": hard, "rail_samples": rails, "preclip_verification_mismatches": mismatches,
        "rate": rate, "channels": channels, "held_frames": held, "early_frames": early, "frames": frames,
        "wav": None, "wav_sha256": None,
    }
    if wav:
        raw = raw_path.read_bytes()
        samples = array("h", raw)
        assert len(samples) == channels * frames
        assert max(map(abs, samples[::2])) == left and max(map(abs, samples[1::2])) == right
        destination = RUN_DIR / f"{name}.wav"
        with wave.open(str(destination), "wb") as output:
            output.setparams((channels, 2, rate, frames, "NONE", "not compressed"))
            output.writeframes(raw)
        with wave.open(str(destination), "rb") as stored:
            assert stored.readframes(frames) == raw
        raw_path.unlink()
        result["wav"] = destination.name
        result["wav_sha256"] = hashlib.sha256(destination.read_bytes()).hexdigest()
    return result


def audition():
    rows = []
    for slot, name in enumerate(PRESETS):
        path = BANK / f"{slot:03d} {name}.wav"
        pcm = path.with_suffix(".pcm")
        output = subprocess.check_output([EXE, str(slot+1), "listen", "0", "100", "0", "100", pcm],
                                         cwd=RUN_DIR, env=ENV, text=True, timeout=30)
        rate, channels, left, right = map(int, output.split("audition ")[1].split())
        raw = pcm.read_bytes()
        samples = array("h", raw)
        assert (rate, channels, len(samples)) == (44100, 2, 2600 * 256 * 2)
        assert not any(samples[-rate:]) and min(left, right) > 0
        assert [max(map(abs, samples[i::2])) for i in (0, 1)] == [left, right]
        rms = math.sqrt(sum(s*s for s in samples) / len(samples))
        dc = [sum(samples[i::2]) / (len(samples) // 2) for i in (0, 1)]
        with wave.open(str(path), "wb") as dest:
            dest.setparams((2, 2, rate, 0, "NONE", "not compressed"))
            dest.writeframes(raw)
        with wave.open(str(path), "rb") as src:
            assert src.readframes(src.getnframes()) == raw
        pcm.unlink()
        rows.append(dict(slot=slot, name=name, peak_dbfs=dbfs(max(left, right)), rms_dbfs=dbfs(rms),
                         dc_left_pcm=dc[0], dc_right_pcm=dc[1], last_500ms_peak=0, clips=0,
                         sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
        print(f"{slot:03d} {name:12} {dbfs(max(left,right)):6.2f} {dbfs(rms):6.2f} {dc[0]:7.3f} {dc[1]:7.3f}")
    assert len({row["sha256"] for row in rows}) == len(PRESETS)
    with (BANK / "audition.csv").open("w", newline="") as report:
        writer = csv.DictWriter(report, fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)


def assess(ids):
    results = []
    for preset in ids:
        for voicing in (0, 1):
            for velocity in (100, 127):
                results.append(case(preset, "factory", voicing, velocity, wav=velocity == 127))
            for mode in ("levels", "maxq"):
                results.append(case(preset, mode, voicing, 127, wav=mode == "maxq" and voicing == 1))
        for voicing in (1, 2, 3, 4, 5, 6):
            for cutoff in ((100, 262, 1047, 8000) if preset != 1 else (0,)):
                results.append(case(preset, "maxq", voicing, 127, cutoff))
            cutoffs = (100, 131, 185, 220, 262, 311, 440, 523, 740, 1047, 2093, 8000)
            for mode in ("sine", "pulse"):
                for cutoff in (cutoffs if preset != 1 else (0,)):
                    results.append(case(preset, mode, voicing, 127, cutoff))
    selected = max(results, key=lambda row: row["preclip_peak_pcm"])
    args = (PRESETS.index(selected["preset"]) + 1, selected["mode"], VOICINGS.index(selected["voicing"]),
            selected["velocity"], selected["cutoff_override_hz"])
    replay = case(*args, wav=True)
    assert replay["preclip_peak_pcm"] == selected["preclip_peak_pcm"]
    assert replay["held_rms_dbfs"] == selected["held_rms_dbfs"]
    selected.update(replay)
    for master in (50, 0):
        results.append(case(*args, master=master, wav=True))
    return results


def main():
    build()
    assert len(PRESETS) == 16
    if sys.argv[1:] == ["--listen"]:
        audition()
        return
    # Keep the original worst-case replay and master sweep independently reproducible.
    results = assess(range(1, 5)) + assess(range(5, len(PRESETS) + 1))
    selected = max(results, key=lambda row: row["preclip_peak_pcm"])
    (RUN_DIR / "metrics.json").write_text(json.dumps(results, indent=2) + "\n")
    with (RUN_DIR / "metrics.csv").open("w", newline="") as report:
        writer = csv.DictWriter(report, fieldnames=results[0])
        writer.writeheader()
        writer.writerows(results)
    print(len(results), "cases")
    print("Strongest at 100%:", json.dumps(selected, indent=2))
    print("Soft / hard / rails:", *(sum(row[field] for row in results)
                                     for field in ("soft_samples", "hard_samples", "rail_samples")))
    assert all(row["preclip_peak_pcm"] < CLIP_START for row in results)


if __name__ == "__main__":
    main()
