/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MIDI_SHORT_H
#define MODULA_MIDI_SHORT_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* Complete short frames only. Stream running status belongs to the parser. */
static inline unsigned modula_midi_short_length(uint8_t status) {
    if (status < 0x80) return 0;
    if (status < 0xc0) return 3;
    if (status < 0xe0) return 2;
    if (status < 0xf0) return 3;
    switch (status) {
        case 0xf1: case 0xf3: return 2;
        case 0xf2: return 3;
        case 0xf6: case 0xf8: case 0xfa: case 0xfb:
        case 0xfc: case 0xfe: case 0xff: return 1;
        default: return 0;
    }
}

static inline bool modula_midi_short_valid(const uint8_t *bytes, size_t length) {
    if (!bytes || length == 0 || length != modula_midi_short_length(bytes[0])) return false;
    for (size_t i = 1; i < length; ++i) {
        if (bytes[i] >= 0x80) return false;
    }
    return true;
}

#endif
