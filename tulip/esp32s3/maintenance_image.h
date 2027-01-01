/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Pinned ESP-IDF 5.4.1, S3 image header + segment header + app descriptor.
 * The custom descriptor identifies the board, layout and startup contract.
 * It is a compatibility check, not a signature. */
#define R11_MAINTENANCE_ID "Modula:TULIP4_R11:WRITES:OTA-10000-3a0000:v1"
enum { R11_SLOT_BYTES = 0x390000, R11_MARKER_OFFSET = 32 + 256 };

static inline bool maintenance_size(size_t length) {
    return length >= R11_MARKER_OFFSET + sizeof(R11_MAINTENANCE_ID) + 32 &&
           length <= R11_SLOT_BYTES && length % 16 == 0;
}

static inline uint32_t image_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline bool maintenance_image(const uint8_t *data, size_t length) {
    if (!maintenance_size(length) || data[0] != 0xe9 || !data[1] || data[1] > 16 ||
        data[2] != 3 || data[3] != 0x5f || data[12] != 9 || data[13] != 0 || data[23] != 1 ||
        image_u32(data + 28) < 256 + sizeof(R11_MAINTENANCE_ID) ||
        image_u32(data + 32) != 0xabcd5432 ||
        memcmp(data + R11_MARKER_OFFSET, R11_MAINTENANCE_ID, sizeof(R11_MAINTENANCE_ID))) {
        return false;
    }
    /* Require exactly the declared segments, padded checksum and appended SHA-256. */
    size_t offset = 24;
    for (unsigned i = 0; i < data[1]; ++i) {
        if (length - offset < 8) return false;
        uint32_t bytes = image_u32(data + offset + 4);
        offset += 8;
        if (bytes > length - offset || bytes % 4) return false;
        offset += bytes;
    }
    return (offset / 16 + 1) * 16 + 32 == length;
}
