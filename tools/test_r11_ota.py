# SPDX-License-Identifier: MIT
"""Run pinned IDF selection and rollback code against RAM. No device APIs."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

import modula_install as kit

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / ".idf/esp-idf-v5.4.1"
REV = "4c2820d377d1375e787bcef612f0c32c1427d183"


def function(source, name):
    # Extract unchanged function definitions into a disposable translation unit.
    return re.search(r"^[\w *]+ " + name + r"\([^\n]*\)\n\{.*?^\}", source, re.M | re.S)[0]


SHIMS = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#define CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE 1
#define ESP_LOGD(...)
#define ESP_LOGE(...)
#define ESP_LOGI(...)
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_NOT_FOUND 1
#define ESP_ERR_INVALID_ARG 2
#define ESP_ERR_OTA_ROLLBACK_FAILED 3
#define INVALID_INDEX -2
#define FACTORY_INDEX -1
#define FLASH_SECTOR_SIZE 4096
#define MAX(a,b) ((a)>(b)?(a):(b))
#define MIN(a,b) ((a)<(b)?(a):(b))
typedef int esp_err_t, esp_partition_subtype_t;
typedef struct { unsigned erase_size; } esp_partition_t;
typedef struct { unsigned offset; } pos_t;
typedef struct { pos_t ota_info, factory; unsigned app_count; } bootloader_state_t;
static bool ota_has_initial_contents;
static esp_ota_select_entry_t entries[2];
static esp_partition_t partition = {4096};
static int writes;
static const esp_partition_t *read_otadata(esp_ota_select_entry_t *out) {
    memcpy(out, entries, sizeof entries);
    return &partition;
}
static int bootloader_common_read_otadata(const pos_t *p, esp_ota_select_entry_t *out) {
    assert(p->offset == 0xd000);
    read_otadata(out);
    return ESP_OK;
}
static int esp_partition_erase_range(const esp_partition_t *p, unsigned off, unsigned n) {
    assert(p == &partition && off == 4096 && n == 4096);
    memset(entries+1, 255, sizeof entries[1]);
    return ESP_OK;
}
static int esp_partition_write(const esp_partition_t *p, unsigned off, const void *data, unsigned n) {
    assert(p == &partition && off == 4096 && n == 32);
    memcpy(entries+1, data, n);
    writes++;
    return ESP_OK;
}
static void write_otadata(const esp_ota_select_entry_t *data, unsigned addr, bool encrypted) {
    assert(!encrypted && addr == 0xe000);
    esp_partition_write(&partition, 4096, data, 32);
}
static bool esp_flash_encryption_enabled(void) { return false; }
static int esp_ota_get_app_partition_count(void) { return 2; }
static bool esp_ota_check_rollback_is_possible(void) { abort(); }
static void esp_restart(void) { abort(); }
static uint32_t esp_rom_crc32_le(uint32_t init, const uint8_t *data, unsigned n) {
    uint32_t crc = ~init;
    while (n--) {
        crc ^= *data++;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}
"""

CASES = r"""
int main(void) {
    const bootloader_state_t bs = {{0xd000}, {0}, 2};
    memset(entries, 255, sizeof entries);
    memcpy(entries, original, sizeof original);
    assert(bootloader_utility_get_selected_boot_partition(&bs) == 0 && !writes);
    assert(esp_rewrite_ota_data(0x11) == ESP_OK && writes == 1);
    assert(!memcmp(entries+1, trial, sizeof trial));
    assert(bootloader_utility_get_selected_boot_partition(&bs) == 1 && writes == 2);
    assert(entries[1].ota_state == ESP_OTA_IMG_PENDING_VERIFY);
    // No acceptance before the next boot.
    assert(bootloader_utility_get_selected_boot_partition(&bs) == 0 && writes == 3);
    assert(entries[1].ota_state == ESP_OTA_IMG_ABORTED);
    memcpy(entries+1, trial, sizeof trial);
    assert(bootloader_utility_get_selected_boot_partition(&bs) == 1 && writes == 4);
    assert(esp_ota_mark_app_valid_cancel_rollback() == ESP_OK && writes == 5);
    assert(bootloader_utility_get_selected_boot_partition(&bs) == 1 && writes == 5);
    assert(entries[1].ota_state == ESP_OTA_IMG_VALID);
    assert(!memcmp(entries, original, sizeof original));
    entries[1].crc ^= 1;
    assert(bootloader_utility_get_selected_boot_partition(&bs) == 0);
    puts("PASS IDF first selection, unconfirmed rollback, confirmation, persistence and bad CRC");
}
"""


def main():
    def git(*args):
        return subprocess.check_output(["git", "-C", SDK, *args], text=True).strip()

    if git("rev-parse", "HEAD") != REV:
        raise ValueError("wrong SDK")

    def source(path):
        return git("show", REV + ":components/" + path)

    header = source("bootloader_support/include/esp_flash_partitions.h")
    common = source("bootloader_support/src/bootloader_common_loader.c")
    loader = source("bootloader_support/src/bootloader_utility.c")
    ota = source("app_update/esp_ota_ops.c")
    parts = ["#include <stdint.h>\n#include <stdlib.h>",
             header[header.index("typedef enum {", header.index("OTA_DATA states")):
                    header.index("} esp_ota_select_entry_t;") + len("} esp_ota_select_entry_t;")],
             re.search("^#define SUB_TYPE_ID.*", ota, re.M)[0], SHIMS]
    for name, data in (("original", kit.active_record()), ("trial", kit.TRIAL[:32])):
        parts.append("static const unsigned char " + name + "[] = {" + ",".join(map(str, data)) + "};")
    for suffix in ("ota_select_crc", "ota_select_invalid", "ota_select_valid",
                   "select_otadata", "get_active_otadata"):
        parts.append(function(common, "bootloader_common_" + suffix))
    for name in ("set_new_state_otadata", "rewrite_ota_seq", "esp_rewrite_ota_data",
                 "esp_ota_current_ota_is_workable", "esp_ota_mark_app_valid_cancel_rollback"):
        parts.append(function(ota, name))
    parts.extend([function(loader, "bootloader_utility_get_selected_boot_partition"), CASES])
    gcc = ROOT / ".idf/host/w64devkit/bin/gcc.exe"
    env = dict(os.environ, PATH=str(gcc.parent) + os.pathsep + os.environ["PATH"])
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "ota.c"
        src.write_text("\n".join(parts), encoding="utf8")
        exe = src.with_suffix(".exe")
        subprocess.run([gcc, "-std=c11", "-Wall", "-Werror", src, "-o", exe], env=env, check=True)
        subprocess.run([exe], check=True)


if __name__ == "__main__":
    main()
