/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct { uint8_t number, endpoint, size; } midi_endpoint;

/* Full speed, alternate zero, one MIDIStreaming 1.0 bulk input. */
static bool midi_descriptor(const uint8_t *p, size_t length, midi_endpoint *out) {
    if (!p || length < 9 || p[0] != 9 || p[1] != 2 ||
        length != (size_t)p[2] + 256u * p[3]) return false;
    bool stream = false, found = false;
    unsigned remaining = 0;
    for (size_t i = 9; i < length; i += p[i]) {
        const uint8_t *d = p + i;
        if (length - i < 2 || d[0] < 2 || d[0] > length - i) return false;
        if (d[1] == 4) {
            if (d[0] < 9 || remaining) return false;
            stream = d[3] == 0 && d[5] == 1 && d[6] == 3 && !d[7];
            if (stream) {
                if (found || !d[4]) return false;
                remaining = d[4];
                out->number = d[2];
            }
        } else if (stream && d[1] == 5) {
            if (!remaining || d[0] < 7 || !(d[2] & 15) || (d[2] & 0x70)) return false;
            --remaining;
            if (!(d[2] & 0x80)) continue;
            if (found || d[3] != 2 || d[5] ||
                (d[4] != 8 && d[4] != 16 && d[4] != 32 && d[4] != 64)) return false;
            out->endpoint = d[2];
            out->size = d[4];
            found = true;
        } else if (stream && d[1] == 0x24 && d[0] >= 3 && d[2] == 1) {
            if (d[0] < 7 || d[3] || d[4] != 1) return false;
        }
    }
    return found && !remaining;
}

/* Zero skips unrelated traffic, including clocks, SysEx and other cables.
 * A damaged voice packet may have lost a release and requires a fence. */
static int midi_packet(const uint8_t *p) {
    if (p[0] & 0xf0) return 0;
    unsigned cin = p[0];
    if (cin < 8 || cin == 15) return 0;
    if (cin != p[1] >> 4 || p[2] >= 128 || p[3] >= 128) return -1;
    if (cin == 12) return p[3] ? -1 : 2;
    if (cin == 8 || cin == 9) return 3;
    if (cin == 11 && (p[2] == 0 || p[2] == 32 || p[2] == 64 || p[2] == 123)) return 3;
    return 0;
}
