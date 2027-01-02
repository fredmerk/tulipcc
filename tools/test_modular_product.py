# SPDX-License-Identifier: MIT
import subprocess
import sys
import tempfile
from pathlib import Path
import struct
from module_transfer import exchange, validate
from test_instrument_sdk import compile_host
from build_instrument import ROOT, build

with tempfile.TemporaryDirectory() as tmp:
    directory = Path(tmp)
    exe, env = compile_host(directory, True)
    if len(sys.argv) == 4 and sys.argv[1] in ("--menus", "--noyu", "--noyu-fonts"):
        packages = [Path(arg).resolve() for arg in sys.argv[2:]]
        for package in packages:
            if validate(package.read_bytes(), b"MXW1") != "mxp":
                raise ValueError("expected Windows product package")
        mode = [] if sys.argv[1] == "--menus" else [sys.argv[1]]
        subprocess.run([exe, *packages, *mode], env=env, cwd=directory, check=True)
        raise SystemExit(0)
    if len(sys.argv) != 1:
        raise SystemExit("use --menus NOJU.mxp NO-TP.mxp or --noyu / --noyu-fonts NOJU.mxp NO-YU.mxp")
    paths = []
    for src, identity, name in (("noju", "noju", "NOJU"), ("template", "template", "NO-TP"),
                                ("transpose", "template-transpose", "NO-TX")):
        source = ROOT / "instruments" / src / "instrument.c"
        build(source, directory / src, "windows-x86_64", identity, name, True)
        paths.append(directory / src / "instrument.mxp")
        build(source, directory / (src + "-r11"), "tulip4-r11", identity, name, True)
    # A new stable ID, absent from the host and the original probe.
    build(ROOT / "instruments/template/instrument.c", directory / "custom",
          "windows-x86_64", "sdk-test-only", "TEST", True, version=4)
    custom = directory / "custom/instrument.mxp"
    foreign = directory / "noju-r11" / "instrument.mxp"
    damaged = directory / "damaged.mxp"
    data = paths[0].read_bytes()
    damaged.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
    subprocess.run([exe, *paths, foreign, damaged, custom], env=env, cwd=directory, check=True)

    class SerialReplay:
        def __init__(self, lines):
            self.lines = iter(lines)
            self.sent = bytearray()

        def readline(self, maximum):
            return next(self.lines)

        def write(self, chunk):
            self.sent += chunk
            return len(chunk)

    blob = foreign.read_bytes()
    assert validate(blob, b"MXR1") == "mxp"
    uart = SerialReplay([b"MX SIZE"] + [
        f"MX GET 0 {i} {min(len(blob)-i, 64)}".encode() for i in range(0, len(blob), 64)])
    exchange(uart, blob)
    assert uart.sent == struct.pack("<I", len(blob)) + blob
    bank = (directory / "outgoing.mxb").read_bytes()
    uart = SerialReplay([f"MX BANK {len(bank)}".encode()] + [
        b"MX DATA " + bank[i:i+32].hex().encode() for i in range(0, len(bank), 32)] + [b"MX END"])
    assert exchange(uart, None) == bank
    print("PASS package upload and bank download on replayed UART")
