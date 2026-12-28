/* SPDX-License-Identifier: MIT */
#pragma once
/* One serialized input. The transport validates short messages first. */
#include "midi_inputs.h"
#include "amy.h"
#include "amy_midi.h"
#include <string.h>

enum { BUILTIN_INSTRUMENT_CHANNEL = 1 };
/* AMY addresses the built-in instrument on channel 1. Track the physical
 * sources separately so an Omni note-off cannot release another key. */
static uint16_t key_sources[128];
static uint16_t pedal_sources, bank_msb, bank_lsb;

static void release_keys(unsigned channel) {
    // AMY's velocity-only event returns every active voice to the render
    // path for release. A literal note zero only clears the allocator.
    amy_event event = amy_default_event();
    event.synth = channel;
    event.note_source_channel = channel;
    event.velocity = 0;
    amy_event_to_deltas_queue(&event, 0, 0, &amy_global.delta_queue);
}

static void clear_sources(void) {
    memset(key_sources, 0, sizeof(key_sources));
    pedal_sources = bank_msb = bank_lsb = 0;
}

static bool forward_note(uint8_t note, uint16_t source, bool on) {
    if (note == 0 || note >= sizeof(key_sources) / sizeof(key_sources[0])) return false;
    uint16_t prior = key_sources[note];
    if (on) {
        key_sources[note] |= source;
        return !prior || (prior & source);
    }
    key_sources[note] &= ~source;
    return (prior & source) && !key_sources[note];
}

static bool merge_pedal(uint8_t *value, uint16_t source) {
    bool inverted = !!(instrument_get_flags(BUILTIN_INSTRUMENT_CHANNEL) & SYNTH_FLAGS_NEGATE_PEDAL);
    bool down = (*value != 0) != inverted;
    bool prior = pedal_sources != 0;
    if (down) pedal_sources |= source;
    else pedal_sources &= ~source;
    down = pedal_sources != 0;
    *value = down != inverted ? 127 : 0;
    return down != prior;
}

static void route_voice_message(const uint8_t *bytes, uint8_t length, uint8_t selected,
                                void (*program)(unsigned)) {
    uint8_t status = bytes[0] & 0xf0;
    unsigned origin = (bytes[0] & 0xf) + 1;
    if (selected != MODULA_MIDI_OMNI && selected != origin) return;
    uint16_t source = UINT16_C(1) << (origin - 1);
    if (status == 0xb0 && (bytes[1] == 0 || bytes[1] == 32)) {
        uint16_t *bank = bytes[1] ? &bank_lsb : &bank_msb;
        if (bytes[2]) *bank |= source;
        else *bank &= ~source;
        return;
    }
    if (status == 0xc0) {
        if (!((bank_msb | bank_lsb) & source)) program(bytes[1]);
        return;
    }
    uint8_t routed[3] = {status | (BUILTIN_INSTRUMENT_CHANNEL - 1), bytes[1], length == 3 ? bytes[2] : 0};
    if (status == 0x90 || status == 0x80) {
        bool on = status == 0x90 && routed[2];
        if (!on && routed[1] == 0 && selected != MODULA_MIDI_OMNI) {
            // AMY has historically used this message as all-notes-off.
            memset(key_sources, 0, sizeof(key_sources));
            release_keys(BUILTIN_INSTRUMENT_CHANNEL);
            return;
        } else if (!forward_note(routed[1], source, on)) return;
    } else if (status == 0xb0 && routed[1] == 64 && selected == MODULA_MIDI_OMNI) {
        if (!merge_pedal(&routed[2], source)) return;
    } else if (status == 0xb0 && routed[1] == 123) {
        if (selected == MODULA_MIDI_OMNI) {
            for (unsigned note = 1; note < sizeof(key_sources) / sizeof(key_sources[0]); ++note) {
                if (!forward_note(note, source, false)) continue;
                uint8_t off[] = {0x80 | (BUILTIN_INSTRUMENT_CHANNEL - 1), note, 0};
                amy_event_midi_message_received(off, sizeof(off), 0);
            }
            return;
        }
        memset(key_sources, 0, sizeof(key_sources));
        release_keys(BUILTIN_INSTRUMENT_CHANNEL);
        return;
    }
    amy_event_midi_message_received(routed, length, 0);
}
