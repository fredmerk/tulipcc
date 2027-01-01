# SPDX-License-Identifier: MIT
"""Offline R11 maintenance checks. Real upload/install code, RAM transport and slot."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "tulip/esp32s3"
TLS = ROOT / ".idf/esp-idf-v5.4.1/components/mbedtls/mbedtls"

FIXTURE = r"""
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "maintenance_image.h"
#include "mbedtls/sha256.h"

typedef int esp_err_t, esp_partition_t, esp_ota_handle_t;
typedef struct { size_t content_len; } httpd_req_t;
enum { ESP_OK, ESP_FAIL };
static const char *scenario;
static size_t available, cursor, written, image_size;
static uint8_t input[R11_SLOT_BYTES], *image;
static int selected, aborted, notified;
#define CASE(name) (!strcmp(scenario, name))
#define heap_caps_malloc(n, caps) (CASE("oom") ? NULL : malloc(n))
#define httpd_req_get_hdr_value_str(r,h,t,n) (strcpy(t, CASE("type") ? "text/plain" : "application/octet-stream"), 0)
#define httpd_req_get_hdr_value_len(r,h) CASE("chunked")
#define httpd_resp_set_hdr(r,k,v) ((void)0)
#define httpd_resp_set_status(r,s) ((void)0)
#define httpd_resp_send_err(r,c,m) ((void)0)
#define httpd_resp_sendstr(r,s) (CASE("reply") ? ESP_FAIL : ESP_OK)
#define xSemaphoreGive(s) (++notified)

/* Run the boot gate with the real decision logic, without a network stack. */
enum { ESP_RST_POWERON = 1, ESP_OTA_IMG_VALID = 2 };
typedef int esp_ota_img_states_t;
static int reset_reason, pressed, valid;
#define esp_reset_reason() reset_reason
#define esp_ota_get_running_partition() (&valid)
#define esp_ota_get_state_partition(p,s) (*(s) = valid, ESP_OK)
#define gpio_input_enable(p) ESP_OK
#define gpio_get_level(p) (pressed-- <= 0)
#define vTaskDelay(t) ((void)0)

static int httpd_req_recv(httpd_req_t *r, char *out, size_t n) {
    if (n > 713) n = 713;
    if (n > available - cursor) n = available - cursor;
    memcpy(out, input + cursor, n);
    cursor += n;
    return (int)n;
}
static int esp_ota_begin(const int *p, size_t n, int *h) {
    assert(*p == 1 && n == available);
    *h = 7;
    return CASE("begin");
}
static int esp_ota_write(int h, const void *data, size_t n) {
    assert(h == 7 && n <= 4096 && n <= available - written);
    assert(!memcmp(input + written, data, n));
    written += n;
    return CASE("write") && written > 4096;
}
static void esp_ota_abort(int h) { assert(h == 7); aborted++; }
static int esp_ota_end(int h) { assert(h == 7 && written == available); return CASE("end"); }
static int esp_partition_get_sha256(const int *p, uint8_t *hash) {
    memcpy(hash, input + available - 32, 32);
    if (CASE("readback")) hash[0] ^= 1;
    return 0;
}
static int esp_ota_set_boot_partition(const int *p) {
    assert(*p == 1 && written == available);
    selected++;
    return 0;
}
"""

MAIN = r"""
int main(int argc, char **argv) {
    assert(argc == 4);
    reset_reason = ESP_RST_POWERON;
    valid = ESP_OTA_IMG_VALID;
    assert(!requested()); /* no BOOT */
    pressed = 3;
    assert(!requested()); /* short pulse */
    pressed = 5;
    valid = 1;
    assert(!requested()); /* pending verification */
    valid = ESP_OTA_IMG_VALID;
    reset_reason = 0;
    assert(!requested()); /* software restart */
    reset_reason = ESP_RST_POWERON;
    assert(requested());
    scenario = argv[1];
    FILE *f = fopen(argv[2], "rb");
    assert(f);
    available = fread(input, 1, sizeof(input), f);
    assert(!ferror(f) && feof(f));
    fclose(f);
    httpd_req_t request = { available };
    if (CASE("empty")) request.content_len = 0;
    if (CASE("oversize")) request.content_len = R11_SLOT_BYTES + 16;
    if (CASE("partial")) available--;
    if (CASE("corrupt")) input[available / 2] ^= 1;
    upload(&request);
    assert(notified == 1 && upload(&request) == ESP_FAIL && notified == 1);
    assert((image_size != 0) == (atoi(argv[3]) != 0));
    int inactive = 1;
    if (image_size) assert(install(&inactive) == CASE("ok"));
    assert(selected == CASE("ok") && aborted == CASE("write"));
    free(image);
}
"""


def main():
    gcc = ROOT / ".idf/host/w64devkit/bin/gcc.exe"
    env = dict(os.environ, PATH=str(gcc.parent) + os.pathsep + os.environ["PATH"])
    source = (PORT / "native_maintenance.c").read_text()
    upload = source[source.index("static esp_err_t upload("):source.index("static bool start_ap(")]
    install = source[source.index("static bool install("):source.index("static bool maintenance(")]
    gate = source[source.index("static bool requested("):source.index("void maintenance_at_boot(")]
    data = (PORT / "build/wifi-writes/modula.bin").read_bytes()
    assert hashlib.sha256(data[:-32]).digest() == data[-32:]
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "receiver.c"
        src.write_text(FIXTURE + gate + upload + install + MAIN, encoding="utf8")
        exe = src.with_suffix(".exe")
        subprocess.run([gcc, "-std=c11", "-Wall", "-Werror", "-I", PORT, "-I", TLS / "include",
                        src, TLS / "library/sha256.c", TLS / "library/platform_util.c",
                        "-o", exe], env=env, check=True)
        path = src.with_suffix(".bin")
        path.write_bytes(data)
        for case in ("ok", "begin", "write", "end", "readback"):
            subprocess.run([exe, case, path, "1"], check=True)
        for case in ("empty", "oversize", "partial", "corrupt", "type", "chunked", "oom", "reply"):
            subprocess.run([exe, case, path, "0"], check=True)
        for offset in (0, 12, 28, 288):
            bad = bytearray(data[:-32])
            bad[offset] ^= 1
            path.write_bytes(bad + hashlib.sha256(bad).digest())
            subprocess.run([exe, "incompatible", path, "0"], check=True)
    print("PASS: 5 boot decisions and 17 offline cases, only the complete matching image selected")


if __name__ == "__main__":
    main()
