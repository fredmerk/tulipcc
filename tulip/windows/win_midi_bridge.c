/* SPDX-License-Identifier: MIT */
#include "win_midi.h"
#include "win_noju.h"
#include "../shared/modula/midi_short.h"
#include "amy.h"
#include "amy_voice_control.h"
#include "amy_midi.h"
#include <string.h>
#include <windows.h>

extern void midi_clock_received(void);

static SRWLOCK amy_control = SRWLOCK_INIT;
enum { BUILTIN_INSTRUMENT_CHANNEL = 1 };
static HANDLE control_wake;
static volatile LONG requested_channel = -1;
static volatile LONG active_channel = MODULA_MIDI_DEFAULT_CHANNEL;
/* AMY addresses the built-in instrument on channel 1. Track the physical
 * sources separately so an Omni note-off cannot release another key. */
static uint16_t key_sources[128];
static uint16_t pedal_sources, bank_msb, bank_lsb;

void tulip_win_amy_control_lock(void) {
    AcquireSRWLockExclusive(&amy_control);
}

void tulip_win_amy_control_unlock(void) {
    ReleaseSRWLockExclusive(&amy_control);
}

void tulip_win_midi_output(uint8_t *bytes, uint16_t length) {
    win_midi_send(bytes, length);
}

static void release_keys(unsigned channel) {
    // AMY's velocity-only event returns every active voice to the render
    // path for release. A literal note zero only clears the allocator.
    amy_event event = amy_default_event();
    event.synth = channel;
    event.note_source_channel = channel;
    event.velocity = 0;
    amy_event_to_deltas_queue(&event, 0, 0, &amy_global.delta_queue);
}

static void release_channel(unsigned channel) {
    enum { PEDAL_UP = 0, PEDAL_INVERTED_UP = 127 };
    if (!instrument_number_exists(channel, NULL)) return;
    // Enqueue in live MIDI order, without AMY's optional command latency.
    amy_event event = amy_default_event();
    event.synth = channel;
    event.note_source_channel = channel;
    event.pedal = (instrument_get_flags(channel) & SYNTH_FLAGS_NEGATE_PEDAL) ? PEDAL_INVERTED_UP : PEDAL_UP;
    amy_event_to_deltas_queue(&event, 0, 0, &amy_global.delta_queue);
    release_keys(channel);
}

static void clear_sources(void) {
    memset(key_sources, 0, sizeof(key_sources));
    pedal_sources = bank_msb = bank_lsb = 0;
}

void tulip_win_midi_release_notes(void) {
    tulip_win_amy_control_lock();
    for (unsigned channel = 1; channel <= AMY_NUM_MIDI_CHANNELS; ++channel)
        release_channel(channel);
    clear_sources();
    tulip_win_amy_control_unlock();
}

void win_midi_bind_control(HANDLE control) {
    control_wake = control;
}

void win_midi_request_channel(unsigned channel) {
    if (channel > MODULA_MIDI_LAST_CHANNEL) return;
    InterlockedExchange(&requested_channel, channel);
    if (control_wake) SetEvent(control_wake); // The control owner's bounded wait is the fallback.
}

uint8_t win_midi_channel(void) {
    return (uint8_t)InterlockedCompareExchange(&active_channel, 0, 0);
}

void win_midi_request_panic(void) {
    win_midi_fence_notes(amy_voice_request_panic, amy_voice_panic_pending);
    if (control_wake) SetEvent(control_wake);
}

void win_midi_service_channel(void) {
    if (amy_voice_panic_pending()) {
        tulip_win_amy_control_lock();
        memset(key_sources, 0, sizeof(key_sources));
        pedal_sources = 0;
        bool complete = amy_voice_service_panic();
        tulip_win_amy_control_unlock();
        if (!complete) {
            // Control thread only. Yield to the renderer, then recheck stop first.
            Sleep(1);
            if (control_wake) SetEvent(control_wake);
            return;
        }
    }
    LONG channel = InterlockedExchange(&requested_channel, -1);
    if (channel < 0 || channel == win_midi_channel()) return;
    tulip_win_amy_control_lock();
    release_channel(BUILTIN_INSTRUMENT_CHANNEL);
    clear_sources();
    InterlockedExchange(&active_channel, channel);
    win_midi_ack_channel((uint8_t)channel);
    tulip_win_amy_control_unlock();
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

static void route_voice_message(uint8_t *bytes, uint8_t length) {
    uint8_t status = bytes[0] & 0xf0;
    unsigned origin = (bytes[0] & 0xf) + 1;
    uint8_t selected = win_midi_channel();
    if (selected != MODULA_MIDI_OMNI && selected != origin) return;
    uint16_t source = UINT16_C(1) << (origin - 1);
    if (status == 0xb0 && (bytes[1] == 0 || bytes[1] == 32)) {
        uint16_t *bank = bytes[1] ? &bank_lsb : &bank_msb;
        if (bytes[2]) *bank |= source;
        else *bank &= ~source;
        return;
    }
    if (status == 0xc0) {
        if (!((bank_msb | bank_lsb) & source)) win_noju_program(bytes[1]);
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

void tulip_win_midi_route(uint8_t *bytes, size_t length) {
    if (!modula_midi_short_valid(bytes, length)) return;
    tulip_win_amy_control_lock();
    if (bytes[0] < 0xf0) {
        route_voice_message(bytes, length);
    } else {
        if (bytes[0] == 0xf8) midi_clock_received();
        amy_event_midi_message_received(bytes, length, 0);
    }
    tulip_win_amy_control_unlock();
}
