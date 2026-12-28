/* SPDX-License-Identifier: MIT */
#ifndef MODULA_RECORD_H
#define MODULA_RECORD_H
#include <stdint.h>
#include <stddef.h>

static inline void record_put32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(x >> (8 * i));
}

static inline uint32_t record_checksum(const uint8_t *p, size_t n) {
    uint32_t hash = 2166136261u;
    while (n--) hash = (hash ^ *p++) * 16777619u;
    return hash;
}

#endif
