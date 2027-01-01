# SPDX-License-Identifier: MIT
"""Host side of the opt-in MX26 development probe. No port or reset policy."""
from hashlib import sha256
import re
import time

from build_instrument import ROOT, validate_image


def approved(images):
    source = (ROOT / "tulip/esp32s3/native_module_probe.c").read_text()
    entries = re.findall(r'"([0-9a-f]{64})", (\d+), (\d+)\}', source)
    if len(entries) != 3 or len(images) != len(entries):
        raise ValueError("expected the complete probe catalog")
    for blob, (digest, size, offset) in zip(images, entries):
        if len(blob) != int(size) or sha256(blob).hexdigest() != digest:
            raise ValueError("image differs from development allowlist")
        validate_image(blob, int(offset))


def transfer(uart, images):
    """Use an already identified 115200 connection with a bounded read timeout."""
    approved(images)
    if uart.baudrate != 115200 or not uart.timeout or uart.timeout > 1:
        raise ValueError("expected bounded 115200 link")
    deadline = time.monotonic() + 45
    active = False
    offsets = [0] * 3
    last = -1
    while time.monotonic() < deadline:
        line = uart.readline(256).strip()
        if not line:
            continue
        if line == b"MX READY" and not active:
            active = True
            if uart.write(b"MX26GO") != 6:
                raise IOError("short request")
        elif active and line.startswith(b"MX GET "):
            match = re.fullmatch(rb"MX GET ([012]) (\d{1,6}) (\d{1,2})", line)
            if not match:
                raise ValueError("invalid transfer request")
            bank, offset, count = map(int, match.groups())
            if (bank < last or offset != offsets[bank] or count == 0 or
                    count != min(64, len(images[bank]) - offset)):
                raise ValueError("invalid transfer range")
            if uart.write(images[bank][offset:offset + count]) != count:
                raise IOError("short module write")
            offsets[bank] += count
            last = bank
        elif active and line == b"MX PASS":
            if any(n not in (0, len(blob)) for n, blob in zip(offsets, images)):
                raise IOError("incomplete transfer")
            return offsets
        elif active and line.startswith(b"MX "):
            if line.startswith((b"MX failed", b"MX READY")):
                raise IOError("probe failed or restarted")
            print(line.decode("ascii", "replace"))
    raise TimeoutError("no confirmed module probe")
