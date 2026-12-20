"""Offline backup validation and bounded flash-plan preparation; no device I/O."""

import argparse
import binascii
import hashlib
import io
import json
from pathlib import Path
import struct
from esptool.bin_image import LoadFirmwareImage

PORT = Path(__file__).resolve().parents[1] / "tulip/esp32s3"
FLASH_SIZE = 0x2000000
SECTOR = 0x1000
OTA_SIZE = 0x390000
OTA_OFFSETS = (0x10000, 0x3A0000)
TABLE_OFFSET = 0x8000
OTA_DATA = 0xD000
VALID_STATES = (2, 0xFFFFFFFF)
TABLE_SHA = "796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b"
BOOT_HASHES = {
    "build": "15dd6a2e9cee192f3d62f18e6d51b03b57bcebe505918b9cee1f4f6076a2d05a",
    "build/native": "c468a0baeb0de6610e3f13b8e888d7e365434c5f4935af2312b12e4861cb730f",
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def full_image(path):
    data = path.read_bytes()
    require(len(data) == FLASH_SIZE, f"{path.name}: expected exactly 32 MiB")
    return data


def write_new(path, data):
    with path.open("xb") as stream:
        stream.write(data)


def selected_slot(backup):
    entries = []
    for offset in (OTA_DATA, OTA_DATA + SECTOR):
        record = backup[offset:offset + 32]
        if record == b"\xff" * 32:
            continue
        seq, _, state, crc = struct.unpack("<I20sII", record)
        require(state not in (0, 1), "OTA NEW/PENDING_VERIFY would change metadata on boot")
        require(0 < seq < 0xFFFFFFFF, "Malformed OTA sequence")
        require(crc == binascii.crc32(record[:4], 0xFFFFFFFF),
                "Malformed OTA CRC")
        require(state in (*VALID_STATES, 3, 4), "Unknown OTA state")
        if state in VALID_STATES:
            entries.append(seq)
    require(entries, "No stable valid OTA record; bootloader could write OTA metadata")
    return (max(entries) - 1) % len(OTA_OFFSETS)


def app_header(data, offset):
    require(len(data) >= 24 and data[0] == 0xE9, "Invalid ESP image magic")
    require(struct.unpack_from("<H", data, 12)[0] == 9, "Image is not ESP32-S3")
    try:
        image = LoadFirmwareImage("esp32s3", io.BytesIO(data))
    except Exception as error:
        raise ValueError(f"Invalid application image: {error}") from error
    require(image.checksum == image.calculate_checksum(), "Application checksum failed")
    require(image.append_digest and image.stored_digest == image.calc_digest,
            "Application validation hash failed")
    for segment in image.segments:
        if image.is_flash_addr(segment.addr):
            require((segment.addr - (offset + segment.file_offs + 8)) % 0x10000 == 0,
                    "Application mapped segment alignment incompatible with OTA slot")
    return data[2:4]


def prepare(folder, image, expected_hash):
    before = full_image(folder / "flash-before-a.bin")
    check = full_image(folder / "flash-before-b.bin")
    require(before == check, "Independent full-flash backups differ")
    table = (PORT / "build/native/partition_table/partition-table.bin").read_bytes()
    require(sha(table) == TABLE_SHA, "Local partition table identity differs from the reviewed layout")
    require(table == (PORT / "build/partition_table/partition-table.bin").read_bytes(),
            "Local product partition tables differ")
    require(before[TABLE_OFFSET:TABLE_OFFSET + len(table)] == table,
            "Device partition table differs from the verified R11 table")
    known_boot = []
    for version, expected in BOOT_HASHES.items():
        file = PORT / version / "bootloader/bootloader.bin"
        binary = file.read_bytes()
        if sha(binary) == expected and before[:len(binary)] == binary:
            known_boot.append(version)
    require(known_boot, "Device bootloader does not match either known product bootloader")

    slot = selected_slot(before)
    offset = OTA_OFFSETS[slot]
    original_slot = before[offset:offset + OTA_SIZE]
    test = image.read_bytes()
    require(sha(test).lower() == expected_hash.lower(), "Test image SHA-256 mismatch")
    reference = (PORT / "build/native/modula.bin").read_bytes()
    require(app_header(test, offset) == app_header(reference, OTA_OFFSETS[0]) ==
            app_header(original_slot, offset),
            "Test, product and selected slot flash headers differ")
    require(len(test) <= OTA_SIZE, "Test app does not fit selected OTA slot")
    count = (len(test) + SECTOR - 1) // SECTOR * SECTOR
    restore = original_slot[:count]
    # Sector-aligned write preserves the original tail bytes beyond the ELF image.
    payload = test + restore[len(test):]
    manifest = {
        "slot": f"ota_{slot}", "offset": offset, "offset_hex": hex(offset),
        "write_size": count, "write_size_hex": hex(count),
        "image_size": len(test),
        "bootloader_matches": known_boot, "backup_sha256": sha(before),
        "test_sha256": sha(test), "write_sha256": sha(payload),
        "restore_sha256": sha(restore), "ota_data_sha256": sha(before[OTA_DATA:OTA_DATA + 2 * SECTOR]),
    }
    outputs = (
        ("slot-before.bin", original_slot),
        ("restore.bin", restore),
        ("test-write.bin", payload),
        ("partition-before.bin", before[TABLE_OFFSET:TABLE_OFFSET + SECTOR]),
        ("otadata-before.bin", before[OTA_DATA:OTA_DATA + 2 * SECTOR]),
        ("plan.json", (json.dumps(manifest, indent=2) + "\n").encode()),
    )
    for name, _ in outputs:
        require(not (folder / name).exists(), f"Refusing to overwrite {name}")
    for name, data in outputs:
        write_new(folder / name, data)
    print(json.dumps(manifest, indent=2))


def verify(folder, snapshot, mode):
    plan = json.loads((folder / "plan.json").read_text())
    before = full_image(folder / "flash-before-a.bin")
    require(sha(before) == plan["backup_sha256"], "Original backup SHA-256 mismatch")
    offset, count = plan["offset"], plan["write_size"]
    require(offset in OTA_OFFSETS and 0 < count <= OTA_SIZE and count % SECTOR == 0,
            "Plan has an invalid application range")
    require(plan["offset_hex"] == hex(offset) and plan["write_size_hex"] == hex(count),
            "Hexadecimal plan range differs from the validated numeric range")
    require(offset == OTA_OFFSETS[selected_slot(before)], "Plan slot differs from backup")
    restore = (folder / "restore.bin").read_bytes()
    payload = (folder / "test-write.bin").read_bytes()
    require(len(restore) == len(payload) == count and
            restore == before[offset:offset + count] and
            sha(restore) == plan["restore_sha256"] and sha(payload) == plan["write_sha256"],
            "Plan payload or restore bytes differ from recorded manifest")
    size = plan["image_size"]
    require(0 < size <= count and sha(payload[:size]) == plan["test_sha256"] and
            payload[size:] == restore[size:],
            "Test payload does not contain the original app image and saved sector tail")
    actual = full_image(snapshot)
    if mode == "restored":
        require(actual == before, "Restoration differs from original full-flash backup")
    else:
        require(actual[:offset] == before[:offset] and
                actual[offset + count:] == before[offset + count:],
                "Flash changed outside planned app-sector range; stop for review")
        if mode == "written":
            require(actual[offset:offset + count] == payload,
                    "Test app sectors differ from planned write; stop and restore if safe")
    print(f"Offline {mode} verification passed: {snapshot.name}, SHA-256 {sha(actual)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    prep = commands.add_parser("prepare")
    prep.add_argument("folder", type=Path)
    prep.add_argument("image", type=Path)
    prep.add_argument("sha256")
    for mode in ("written", "outside", "restored"):
        cmd = commands.add_parser(mode)
        cmd.add_argument("folder", type=Path)
        cmd.add_argument("snapshot", type=Path)
    args = parser.parse_args()
    if args.command == "prepare":
        prepare(args.folder, args.image, args.sha256)
    else:
        verify(args.folder, args.snapshot, args.command)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(f"STOP: {error}")
