"""Rebuild the checked-in LVGL conversions offline. See docs/LICENSE_LVGL_001.md."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
DEST = HERE.parent.parent / "src/font"
INPUTS = {
    "unscii-8.ttf": "97a4eea8cfede2b57b3ce0f3fa111335edde58bc8b07b8670737351468a2c587",
    "mont.ttf": "33a453554324e9e5a8379283af655641f3e7f9eec5d2bf61954bb611a425cda7",
    "solid-900.ttf": "0ec51a8ea5dea019f06ec193771fcf5f0245d9ba3c6b64c838b4d5bb147cc4f7",
    "brands-400.ttf": "a3b93ee87b914e78f0c5b153a61367ff23e5d7ad78ef762ce11da6eb9dc9beb6",
}
SOLID = ("61441,61448,61451,61452,61453,61457,61459,61461,61465,61468,61473,61478,"
         "61479,61480,61502,61507,61512,61515,61516,61517,61521,61522,61523,61524,"
         "61543,61544,61550,61552,61553,61556,61559,61560,61561,61563,61587,61589,"
         "61636,61637,61639,61641,61664,61671,61674,61683,61724,61732,61787,61931,"
         "62016,62017,62018,62019,62020,62212,62189,62810,63426")


def generate(inputs, work):
    for name, digest in INPUTS.items():
        data = (inputs / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected SHA-256 for {name}")
        (work / name).write_bytes(data)
    converter = inputs / "node_modules/lv_font_conv"
    pkg = json.loads((converter / "package.json").read_bytes())
    if (pkg["name"], pkg["version"]) != ("lv_font_conv", "1.5.3"):
        raise ValueError("Use npm ci with the supplied lock")
    subprocess.run(["node", HERE / "return.cjs", converter], cwd=work, check=True)
    for size in (8, 16):
        name = f"lv_font_unscii_{size}.c"
        subprocess.run(["node", converter / "lv_font_conv.js", "--no-compress", "--no-prefilter",
                        "--bpp", "1", "--size", str(size), "--font", "unscii-8.ttf",
                        "-r", "0x20-0x7F", "--format", "lvgl", "-o", name,
                        "--force-fast-kern-format"], cwd=work, check=True)
        path = work / name
        text = path.read_text(encoding="utf8").replace('"lvgl/lvgl.h"', '"../../lvgl.h"')
        if text.count("/* U+") != 96:
            raise ValueError(f"Incomplete character set in {name}")
        path.write_bytes(("/* Public-domain Unscii-8 by Viznut, scaled by lv_font_conv. */\n"
                          + text.rstrip() + "\n").encode())

    for size, compressed in [(n, False) for n in range(8, 49, 2)] + [(28, True)]:
        name = f"lv_font_montserrat_{size}{'_compressed' if compressed else ''}.c"
        mode = ["--bpp", "4"] if compressed else ["--no-compress", "--no-prefilter", "--bpp", "1"]
        subprocess.run(["node", converter / "lv_font_conv.js", *mode, "--size", str(size),
                        "--font", "mont.ttf", "-r", "0x20-0x7F,0xB0,0x2022",
                        "--font", "solid-900.ttf", "-r", SOLID,
                        "--font", "brands-400.ttf", "-r", "62087,62099",
                        "--font", "return.otf", "-r", "63650",
                        "--format", "lvgl", "-o", name, "--force-fast-kern-format"],
                       cwd=work, check=True)
        path = work / name
        text = path.read_text(encoding="utf8")
        if text.count("/* U+") != 157 or "/* U+F8A2 " not in text:
            raise ValueError(f"Incomplete character set in {name}")
        if compressed:
            text = text.replace('"lvgl/lvgl.h"', '"../../lvgl.h"')
        notice = "/* Modified font data under OFL 1.1. See THIRD_PARTY_NOTICES.md and LICENSES/. */\n"
        path.write_bytes((notice + text.rstrip() + "\n").encode())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("inputs", type=Path, help="Private directory with TTFs and locked npm install")
    parser.add_argument("--write", action="store_true", help="Update tables instead of checking them")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        generate(args.inputs.resolve(), work)
        for path in sorted(work.glob("*.c")):
            target = DEST / path.name
            if args.write:
                shutil.copyfile(path, target)
            elif path.read_bytes() != target.read_text(encoding="utf8").encode():
                raise SystemExit(f"Table differs: {path.name}")
            print(hashlib.sha256(path.read_bytes()).hexdigest(), path.name)
