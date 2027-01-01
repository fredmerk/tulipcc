/* SPDX-License-Identifier: MIT */
#ifndef MODULA_IMAGE_H
#define MODULA_IMAGE_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum { MX_RAM = 0x100000, MX_LIMIT = 192 * 1024 };
typedef struct {
    unsigned char magic[4];
    uint32_t code, init, zero, entry, count;
} mx_header;
_Static_assert(sizeof(mx_header) == 24, "MX01 little-endian layout");

static inline uint32_t mx_get(const unsigned char *src) {
    uint32_t value;
    memcpy(&value, src, 4);
    return value;
}

/* Input is immutable until copying finishes. No allocation on invalid layout. */
static inline bool mx_validate(mx_header *h, const unsigned char *src, size_t n, size_t entry) {
    if (!src || n < sizeof(*h) || n > MX_LIMIT) return false;
    memcpy(h, src, sizeof(*h));
    if (memcmp(h->magic, "MX01", 4) || h->code < 4 || h->code > 65536 ||
        h->init > 65536 || h->zero > 65536 - h->init ||
        (h->code | h->init | h->zero | h->entry) % 4 ||
        h->entry != entry || entry >= h->code) return false;
    uint32_t length = h->code + h->init;
    if (h->count > length / 4 || n != sizeof(*h) + length + 4 * h->count) return false;
    src += sizeof(*h);
    uint32_t next = 0;
    for (uint32_t i = 0; i < h->count; i++) {
        uint32_t site = mx_get(src + length + 4 * i);
        if (site < next || site >= length || site % 4) return false;
        next = site + 4;
        uint32_t target = mx_get(src + site);
        if (target >= h->code && (target < MX_RAM || target - MX_RAM >= h->init + h->zero))
            return false;
    }
    return true;
}

/* Executable RAM is word-access only. Never read it with byte operations. */
static inline void mx_copy(const mx_header *h, const unsigned char *src,
                           volatile uint32_t *code, uint32_t *data,
                           uint32_t code_base, uint32_t data_base) {
    src += sizeof(*h);
    uint32_t length = h->code + h->init;
    const unsigned char *fix = src + length;
    uint32_t ix = 0;
    for (uint32_t off = 0; off < length; off += 4) {
        uint32_t word = mx_get(src + off);
        if (ix < h->count && mx_get(fix + ix * 4) == off) {
            word = word < MX_RAM ? code_base + word : data_base + (word - MX_RAM);
            ix++;
        }
        if (off < h->code) code[off / 4] = word;
        else data[(off - h->code) / 4] = word;
    }
    if (h->zero) memset(data + h->init / 4, 0, h->zero);
}
#endif
