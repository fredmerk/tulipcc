"""Offline A/B, using the same Release objects and clipping observer as NOJU-GAIN-001."""
from array import array
import csv
import hashlib
import math
from pathlib import Path
import re
import subprocess
import sys
import wave

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "noju_gain_001"))
import measure as m

OUT = m.OUTPUT / "noju-sound-001"
RAW = OUT / "raw"
CASES = [("sweep", "lpf24"), ("sweep", "resonance"), ("sweep", "fast"),
         ("bass", "saw"), ("bass", "balance"), ("attack", "noise"),
         ("pad", "noise"), ("pad", "chorus"), ("final", "fast24")]
PROFILES = {"live": ["FAST", "24", "NOISE=0"], "A": [], "lpf24": ["24"], "fast": ["FAST"],
            "noise": ["NOISE=3"], "fast24": ["24", "FAST"]}


def build(profile):
    flags = ["-DNOJU_SOUND_" + flag for flag in PROFILES[profile]]
    if profile == "live":
        flags.append("-DMODULA_LIVE_TRIAL")
    else:
        flags.append("-DNOJU_SOUND_LEGACY")
    args = (m.OBJ / "link-args.txt").read_text().replace("-mwindows", "")
    sources = {"windows/main": HERE / "listen.c"}
    if flags:
        for name in ("shared/amy_voice_control", "shared/modula/noju_module"):
            sources[name] = m.ROOT / "tulip" / (name + ".c")
    for name, source in sources.items():
        driver = name == "windows/main"
        obj = OUT / ("listen.o" if driver and profile != "live" else profile + "-" + source.stem + ".o")
        if not driver or profile in ("A", "live"):
            subprocess.run([m.GCC, "-std=gnu99", "-O2", *m.CONFIG, *flags, "-I" + str(m.CORE),
                            "-I../shared", "-I.", "-c", source, "-o", obj],
                           cwd=m.WINDOWS, env=m.ENV, check=True)
        old = (m.OBJ.relative_to(m.WINDOWS) / "tulip" / (name + ".o")).as_posix()
        assert args.count(old) == 1
        args = args.replace(old, '"' + obj.as_posix() + '"')
    response = OUT / (profile + ".rsp")
    response.write_text(args + " " + " ".join("-Wl,--wrap=" + name for name in m.WRAPPED))
    exe = OUT / (profile + ".exe")
    subprocess.run([m.GCC, "-o", exe, "@" + str(response)], cwd=m.WINDOWS, env=m.ENV, check=True)
    return exe


def render(exe, scene, variant):
    pcm = RAW / f"{scene}-{variant}.pcm"
    run = subprocess.run([exe, scene, variant, pcm], env=m.ENV, cwd=OUT,
                         capture_output=True, text=True, timeout=30)
    if run.returncode:
        raise RuntimeError((scene, variant, run.stdout[-600:], run.stderr[-800:]))
    values = next(line.split()[1:] for line in run.stdout.splitlines() if line.startswith("audio "))
    rate, channels, block, pre, soft, hard, rails, errors = map(int, values)
    assert (rate, channels, block) == (44100, 2, 256) and not (hard or rails or errors)
    print(scene, variant, "pre", pre, "soft", soft, "hard", hard, "rails", rails, flush=True)
    if scene == "stress":
        return
    samples = array("h", pcm.read_bytes())
    assert max(map(abs, samples[-8820:])) <= 1
    path = pcm.with_suffix(".wav")
    write(path, samples)
    pcm.unlink()
    return samples, loudness(path), pre, soft


def write(path, samples):
    with wave.open(str(path), "wb") as wav:
        wav.setparams((2, 2, 44100, 0, "NONE", ""))
        wav.writeframes(samples.tobytes())


def loudness(path):
    log = subprocess.run(["ffmpeg", "-nostdin", "-hide_banner", "-i", path, "-af", "ebur128",
                          "-f", "null", "-"], capture_output=True, check=True).stderr
    return float(re.findall(rb"I:\s*(-?\d+\.\d+) LUFS", log)[-1])


def main():
    RAW.mkdir(parents=True, exist_ok=True)
    builds = {name: build(name) for name in PROFILES if name != "live"}
    for name, exe in builds.items():
        render(exe, "stress", name)
    references = {}
    with (OUT / "levels.csv").open("w", newline="") as file:
        rows = csv.writer(file)
        rows.writerow("file raw_lufs pre_peak soft hard rails raw_peak gain_db lufs peak sha256 raw_sha256".split())
        for i, (scene, variant) in enumerate(CASES, 1):
            if scene not in references:
                references[scene] = render(builds["A"], scene, "A")
            pair = [references[scene], render(builds.get(variant, builds["A"]), scene, variant)]
            assert pair[0][0] != pair[1][0] and len(pair[0][0]) == len(pair[1][0])
            target = min(-20, *(lu + 20 * math.log10(28000 / max(map(abs, s))) for s, lu, *_ in pair))
            levels = []
            for letter, (samples, lu, pre, soft) in zip("AB", pair):
                gain = target - lu
                scale = 10 ** (gain / 20)
                out = array("h", (round(x * scale) for x in samples))
                path = OUT / f"{i:02}-{letter}-{scene}-{'NOJU' if letter == 'A' else variant}.wav"
                write(path, out)
                levels.append(loudness(path))
                rows.writerow([path.name, lu, pre, soft, 0, 0, max(map(abs, samples)),
                               round(gain, 5), levels[-1], max(map(abs, out)),
                               hashlib.sha256(path.read_bytes()).hexdigest(),
                               hashlib.sha256((RAW / f"{scene}-{'A' if letter == 'A' else variant}.wav")
                                              .read_bytes()).hexdigest()])
            assert abs(levels[0] - levels[1]) <= 0.21, levels
    print("PASS", len(CASES), "pairs", OUT)


if __name__ == "__main__":
    main()
