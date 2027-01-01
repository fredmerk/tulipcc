/* SPDX-License-Identifier: MIT */
#include "native_storage.h"
#include "native_audio.h"
#include "esp_heap_caps.h"
#include "esp_rom_uart.h"
#include "esp_timer.h"
#include "mbedtls/sha256.h"
#include "services.h"
#include "r11_loader.h"
#include "image.h"
#include "lfs2.h"
#include "probe_voice.h"

/* Test allowlist. A serial peer cannot authorize a new executable. */
static const struct {
    const char *name, *file, *sha;
    unsigned bytes, entry;
} catalog[] = {
    {"NO-TP", "mx26-tp.bin", "d6f0b1b59f01a443871fad64a35dddd4a141bac2a4c20b203c38f594aff1ab36", 792, 20},
    {"NO-TX", "mx26-tx.bin", "454ad343b518fa0510d4e31190988399e1a6d8e65e38b13eac7511e326c7fb48", 832, 20},
    {"NOJU", "mx26-ju.bin", "6fefbc681da5baf571ea36b18011d7a252ac0808b83e86f904f4e7abf77bc8e2", 6676, 60}
};

static bool receive(uint8_t *dst, unsigned n) {
    int64_t end = esp_timer_get_time() + 1500000;
    while (n && esp_timer_get_time() < end) {
        if (esp_rom_output_rx_one_char(dst)) vTaskDelay(1);
        else { ++dst; --n; }
    }
    return n == 0;
}

static bool verified(unsigned i, const uint8_t *buf) {
    unsigned char digest[32];
    mx_header header;
    if (!mx_validate(&header, buf, catalog[i].bytes, catalog[i].entry) ||
        mbedtls_sha256(buf, catalog[i].bytes, digest, 0)) return false;
    char hex[65];
    for (unsigned j = 0; j < sizeof(digest); j++)
        snprintf(hex + 2*j, 3, "%02x", digest[j]);
    return !strcmp(hex, catalog[i].sha);
}

static int read_image(unsigned i, uint8_t *buf) {
    int fd = modula_storage_open(MODULA_STORAGE_USER, catalog[i].file, MODULA_STORAGE_READ);
    if (fd < 0) return fd;
    int n = modula_storage_read(fd, buf, catalog[i].bytes + 1);
    if (modula_storage_close(fd) || n != (int)catalog[i].bytes || !verified(i, buf)) return -1;
    return 0;
}

static bool install(unsigned i, uint8_t *buf) {
    int prior = read_image(i, buf);
    if (!prior) return true;
    if (prior != LFS2_ERR_NOENT) return false;
    unsigned n = catalog[i].bytes;
    for (unsigned off = 0; off < n; off += 64) {
        unsigned count = n - off < 64 ? n - off : 64;
        printf("MX GET %u %u %u\n", i, off, count);
        fflush(stdout);
        if (!receive(buf + off, count)) return false;
    }
    if (!verified(i, buf)) return false;
    int fd = modula_storage_open(MODULA_STORAGE_USER, catalog[i].file, MODULA_STORAGE_WRITE);
    if (fd < 0) return false;
    bool ok = modula_storage_write(fd, buf, n) == (int)n && !modula_storage_sync(fd);
    if (modula_storage_close(fd) || !ok) return false;
    return read_image(i, buf) == 0;
}

static void margins(const char *phase) {
    unsigned exec = MALLOC_CAP_EXEC | MALLOC_CAP_INTERNAL | MALLOC_CAP_32BIT;
    printf("MX %s internal=%u exec=%u largest=%u psram=%u stack=%u\n", phase,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
           (unsigned)heap_caps_get_free_size(exec), (unsigned)heap_caps_get_largest_free_block(exec),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
           (unsigned)uxTaskGetStackHighWaterMark(NULL));
}

static bool exercise(unsigned i, uint8_t *buf) {
    static modula_r11_image image;
    static _Alignas(16) unsigned char state[MODULA_STATE_MAX];
    static const modula_host_v1 host = {MODULA_ABI_V1, sizeof(host), NULL, open_voice,
                                        set_level, note, close_voice, &modula_services, NULL, NULL};
    if (read_image(i, buf)) return false;
    unsigned n = catalog[i].bytes, entry = catalog[i].entry;
    if (modula_r11_open(&image, buf, n - 1, entry) ||
        !modula_r11_open(&image, buf, n, entry)) return false;
    margins(catalog[i].name);
    modula_host_v1 bad = host;
    bad.abi++;
    if (image.entry(&bad, NULL, MODULA_MODULE_PROBE, 0, 0) >= 0) return false;
    int32_t size = image.entry(&host, NULL, MODULA_MODULE_PROBE, 0, 0);
    if (size <= 0 || size > MODULA_STATE_MAX) return false;
    memset(state, 0, sizeof(state));
    if (image.entry(&host, state, MODULA_MODULE_START, 0, 0)) return false;
    if (i == 2) {
        if (image.entry(&host, state, MODULA_MODULE_PARAMETER, 3, 19) ||
            image.entry(&host, state, MODULA_MODULE_READ, 3, 0) != 19) return false;
    } else if (image.entry(&host, state, MODULA_MODULE_LEVEL, 250, 0) || level != 250 ||
               (i == 1 && image.entry(&host, state, MODULA_MODULE_PARAMETER, 7, 0))) return false;
    key = 0;
    if (image.entry(&host, state, MODULA_MODULE_NOTE, 60, 100) || key != (i == 1 ? 67 : 60))
        return false;
    bool audible = false;
    for (unsigned block = 0; block < 8; block++) {
        const int16_t *pcm = amy_simple_fill_buffer();
        if (!pcm) return false;
        for (unsigned j = 0; j < AMY_BLOCK_SIZE * AMY_NCHANS; j++) audible |= pcm[j] != 0;
    }
    if (!audible || image.entry(&host, state, MODULA_MODULE_NOTE, 60, 0) ||
        image.entry(&host, state, MODULA_MODULE_STOP, 0, 0) || !modula_r11_close(&image))
        return false;
    margins("unloaded");
    return true;
}

bool native_module_probe(void) {
    puts("MX READY");
    fflush(stdout);
    uint8_t request[6];
    if (!receive(request, sizeof(request)) || memcmp(request, "MX26GO", 6)) return true;
    margins("before");
    size_t capacity = 0;
    for (unsigned i = 0; i < 3; i++)
        if (catalog[i].bytes > capacity) capacity = catalog[i].bytes;
    uint8_t *buf = heap_caps_malloc(capacity + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) return false;
    for (unsigned i = 0; i < 3; i++) if (!install(i, buf)) return false;
    for (unsigned pass = 0; pass < 2; pass++) {
        for (unsigned i = 0; i < 3; i++) {
            amy_config_t config = amy_default_config();
            config.audio = AMY_AUDIO_IS_NONE;
            config.midi = AMY_MIDI_IS_NONE;
            config.platform.multicore = config.platform.multithread = 0;
            config.features.default_synths = config.features.startup_bleep = 0;
            if (amy_core_init(config) != AMY_OK || !exercise(i, buf) || amy_core_deinit() != AMY_OK)
                return false;
            vTaskDelay(1);
            margins("released");
        }
    }
    heap_caps_free(buf);
    margins("after");
    puts("MX PASS");
    return true;
}
