# SPDX-License-Identifier: MIT
"""Run the offline loader probe against the existing Windows Release objects."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

from build_instrument import ROOT, GCC, SDK, build
from install_instrument import install


def compile_host(directory):
    windows = ROOT / "tulip/windows"
    obj = windows / "build-standard/native/release/tulip/obj"
    exe = directory / "sdk_test.exe"
    test = directory / "sdk_test.o"
    loader = directory / "sdk_loader.o"
    env = dict(os.environ, PATH=str(GCC.parent) + os.pathsep +
               str(windows / "build-standard/native") + os.pathsep + os.environ["PATH"])
    flags = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", SDK]
    subprocess.run([GCC, *flags, "-I", obj / "amy_core", "-I../shared",
                    "-DUNIX", "-DTULIP_DESKTOP", "-DTULIP_WINDOWS_PORT",
                    "-c", ROOT / "tools/test_instrument_sdk.c", "-o", test],
                   cwd=windows, env=env, check=True)
    subprocess.run([GCC, *flags, "-c", SDK / "windows_loader.c", "-o", loader],
                   cwd=windows, env=env, check=True)
    args = (obj / "link-args.txt").read_text()
    main = (obj.relative_to(windows) / "tulip/windows/main.o").as_posix()
    assert args.count(main) == 1 and args.count("-mwindows") == 1
    response = directory / "arguments.txt"
    response.write_text(args.replace(main, f'"{test.as_posix()}" "{loader.as_posix()}"')
                        .replace("-mwindows", "-municode"))
    subprocess.run([GCC, "-o", exe, "@" + str(response)], cwd=windows, env=env, check=True)
    return exe, env


def compile_r11_loader(directory):
    database = ROOT / "tulip/esp32s3/build/play-writes/compile_commands.json"
    rows = json.loads(database.read_text(encoding="utf8"))
    row = next(item for item in rows if Path(item["file"]).name == "native_main.c")
    # Use the accepted target's actual compiler options and SDK include paths.
    prefix, _ = row["command"].rsplit(" -o ", 1)
    output = directory / "r11-loader.o"
    source = SDK / "r11_loader.c"
    subprocess.run(prefix + f' -Wall -Wextra -Werror -o "{output}" -c "{source}"',
                   cwd=row["directory"], check=True)
    print("PASS: loader compiles with R11 Writes options", flush=True)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        exe, env = compile_host(directory)
        template = ROOT / "instruments/template/instrument.c"
        derived = directory / "derived.c"
        derived.write_text("#define TEMPLATE_TRANSPOSE\n" + template.read_text())
        catalog = directory / "installed"
        paths = []
        compile_r11_loader(directory)
        for bank, source, identifier, name in ((1, template, "template", "NO-TP"),
                                               (32, derived, "template-transpose", "NO-TX")):
            package = directory / identifier
            build(source, package, "windows-x86_64", identifier, name)
            paths.append(install(package, catalog, "windows-x86_64", bank) / "module.dll")
            r11_package = directory / (identifier + "-r11")
            build(source, r11_package, "tulip4-r11", identifier, name)
            r11_catalog = directory / "r11-installed"
            install(r11_package, r11_catalog, "tulip4-r11", bank)
            if bank == 1:
                try:
                    install(r11_package, catalog, "windows-x86_64", 3)
                except ValueError:
                    assert not (catalog / "03").exists()
                else:
                    raise AssertionError("wrong target installed")
                try:
                    install(package, catalog, "windows-x86_64", bank)
                except FileExistsError:
                    pass
                else:
                    raise AssertionError("published bank overwritten")
            payload = package / "module.dll"
            payload.write_bytes(payload.read_bytes() + b"\0")
            try:
                install(package, catalog, "windows-x86_64", 2)
            except ValueError:
                assert not (catalog / "02").exists()
            else:
                raise AssertionError("corrupt package installed")
        subprocess.run([exe, *paths], env=env, check=True)


if __name__ == "__main__":
    main()
