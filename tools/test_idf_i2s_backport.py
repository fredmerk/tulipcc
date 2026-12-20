"""Extract the three backported functions and run focused host fault tests."""

import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "tulip/esp32s3/build/m1-012b3b1/host"
SDK = ROOT / ".idf/esp-idf-v5.4.1"
GCC = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN",
                          ROOT / ".idf/host/w64devkit/bin")) / "gcc.exe"


def function(source, name):
    start = source.index(f"esp_err_t {name}(")
    end = source.index("\n}\n", start) + 3
    return source[start:end]


def run():
    component = OUT / "esp_driver_i2s"
    subprocess.run([sys.executable, str(ROOT / "tools/prepare_idf_i2s.py"),
                    str(SDK), str(component)], check=True)
    common = (component / "i2s_common.c").read_text(encoding="utf-8")
    std = (component / "i2s_std.c").read_text(encoding="utf-8")
    (OUT / "i2s_functions.inc").write_text("\n".join([
        function(common, "i2s_free_dma_desc"),
        function(common, "i2s_alloc_dma_desc"),
        function(std, "i2s_channel_init_std_mode"),
    ]), encoding="utf-8")
    env = dict(os.environ, PATH=str(GCC.parent) + os.pathsep + os.environ["PATH"])
    exe = OUT / "test_idf_i2s_backport.exe"
    subprocess.run([str(GCC), "-std=gnu99", "-O0", "-g", "-I" + str(OUT),
                    str(ROOT / "tools/test_idf_i2s_backport.c"), "-o", str(exe)],
                   env=env, check=True)
    subprocess.run([str(exe)], env=env, check=True, timeout=10)


if __name__ == "__main__":
    run()
