# SPDX-License-Identifier: MIT
"""Compare legacy text scanlines locally. Run from root with an output PNG path."""
import re
import subprocess
import sys
from pathlib import Path
from PIL import Image

BASE = "967f03f66eda66daf7f103cb4fe01ca95ee38beb"


def tables(old):
    for file in ["bigfont", "smallfont"]:
        path = "tulip/shared/" + file + ".c"
        data = (subprocess.check_output(["git", "show", BASE + ":" + path])
                if old else Path(path).read_bytes())
        for body in re.findall(rb"=\s*\{(.*?)\};", data, re.S):
            yield [int(x, 16) for x in re.findall(rb"0x([0-9a-fA-F]+)", body)]


def compare(path):
    sample = b"NOJU #09 B  Noise 0-5%  0123456789  MIDI  Il1 O0  @&?"
    canvas = Image.new("1", (len(sample) * 12, 96))
    y0 = 0
    for (w, h, first), before, after in zip(
            [(12, 16, 0), (6, 8, 32), (8, 12, 0)], tables(True), tables(False), strict=True):
        shift = 16 if w == 12 else 8
        assert len(before) == len(after) == (256 - first) * h
        for start in range(0, len(after), h):
            assert any(before[start:start+h]) == any(after[start:start+h]), (w, start // h + first)
        assert all(0 <= x < (1 << shift) and x % (1 << (shift-w)) == 0 for x in after)
        assert len({tuple(after[(i-first)*h:(i-first+1)*h]) for i in range(32, 127)}) == 95
        if w == 6:
            assert after[95*8:96*8] != after[96*8:97*8]
            assert all(after[i:i+8] == after[96*8:97*8] for i in range(96*8, 128*8, 8))
        print(w, h, len(after), "rows, same nonempty slots")
        for table in [before, after]:
            for i, code in enumerate(sample):
                for y in range(h):
                    row = table[(code-first)*h+y]
                    for x in range(w):
                        canvas.putpixel((i*w+x, y0+y), (row >> (shift-1-x)) & 1)
            y0 += h + 4
    canvas.resize((canvas.width*2, canvas.height*2), Image.Resampling.NEAREST).save(path)


if __name__ == "__main__":
    compare(sys.argv[1])
