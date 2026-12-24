"""Compile the checked ESP AMY backend against concurrent Windows mocks."""

import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "tulip/esp32s3/build/m1-012b3c1b/host"
MOCK = ROOT / "tools/test_esp32_amy"
CORE = OUT / "amy_core"
GCC = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN",
                          ROOT / ".idf/host/w64devkit/bin")) / "gcc.exe"


def run():
    OUT.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, str(ROOT / "tools/prepare_amy_core.py"), str(CORE)],
                   check=True)
    env = dict(os.environ, PATH=str(GCC.parent) + os.pathsep + os.environ["PATH"])
    legacy_dma_only = sys.argv[1:] == ["legacy-dma-config"]
    executable = OUT / ("test_backend_legacy_dma.exe" if legacy_dma_only else "test_backend.exe")
    profile_definitions = [] if legacy_dma_only else ["-DMODULA_NATIVE_I2S_AUTO_CLEAR"]
    main_includes = ["-I" + str(MOCK), "-I" + str(ROOT / "tools/test_esp32_ui"),
                     "-I" + str(ROOT / "tulip/esp32s3")]
    main_object = OUT / "native_main_audio.o"
    subprocess.run([
        str(GCC), "-std=gnu99", "-O0", "-g", "-Wall", "-Wextra", "-Werror",
        "-D", "MODULA_NATIVE_AUDIO", "-D", "ESP_PLATFORM", "-D", "TULIP",
        "-D", "TULIP4_R11", "-D", "MAKERFABS",
        "-D", "__USE_MINGW_ANSI_STDIO=1", *main_includes, "-I" + str(CORE),
        "-c", str(ROOT / "tulip/esp32s3/native_main.c"), "-o", str(main_object),
    ], env=env, check=True)
    subprocess.run([
        str(GCC), "-std=gnu99", "-O0", "-g", "-ffunction-sections", "-fdata-sections",
        *profile_definitions,
        "-D", "ESP_PLATFORM", "-D", "TULIP", "-D", "CONFIG_PM_ENABLE=1",
        "-D", "TULIP4_R11", "-D", "MAKERFABS",
        "-D", "__USE_MINGW_ANSI_STDIO=1", "-I" + str(MOCK),
        "-I" + str(ROOT / "tools/test_esp32_ui"), "-I" + str(CORE),
        "-I" + str(ROOT / "tulip/shared"), "-I" + str(ROOT / "tulip/esp32s3"),
        str(MOCK / "test_backend.c"), str(CORE / "api.c"), str(CORE / "i2s.c"),
        str(ROOT / "tulip/esp32s3/native_audio.c"),
        str(ROOT / "tulip/shared/modula/module.c"),
        str(main_object),
        "-Wl,--gc-sections", "-lm", "-o", str(executable),
    ], env=env, check=True)
    cases = ([case] for case in sys.argv[1:]) if len(sys.argv) > 1 else (
        [], ["pm-retain"], ["native-pm-retain"], ["main-runtime"],
        ["main-start-failure"], ["main-start-retained"], ["main-start-ambiguous"],
        ["main-runtime-retained"], ["main-restart-failure"])
    for args in cases:
        subprocess.run([str(executable), *args], env=env, check=True, timeout=90)


if __name__ == "__main__":
    run()
