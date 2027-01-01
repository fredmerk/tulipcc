/* SPDX-License-Identifier: MIT */
#include "win_midi.h"
#include "win_noju.h"
#ifdef MODULA_PRODUCT
#include "product.h"
#endif
#include "../shared/modula/midi_short.h"
#include "amy.h"
#include "amy_voice_control.h"
#include "amy_midi.h"
#include <string.h>
#include <windows.h>
#include "modula_ui/midi_route.h"

extern void midi_clock_received(void);

static SRWLOCK amy_control = SRWLOCK_INIT;
static HANDLE control_wake;
static volatile LONG requested_channel = -1;
static volatile LONG active_channel = MODULA_MIDI_DEFAULT_CHANNEL;
void tulip_win_amy_control_lock(void) {
    AcquireSRWLockExclusive(&amy_control);
}

void tulip_win_amy_control_unlock(void) {
    ReleaseSRWLockExclusive(&amy_control);
}

void tulip_win_midi_output(uint8_t *bytes, uint16_t length) {
    win_midi_send(bytes, length);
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

void tulip_win_midi_release_notes(void) {
    tulip_win_amy_control_lock();
    for (unsigned channel = 1; channel <= AMY_NUM_MIDI_CHANNELS; ++channel)
        release_channel(channel);
#ifdef MODULA_PRODUCT
    mx_clear_input();
#else
    win_noju_cancel_noise();
#endif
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
#ifdef MODULA_PRODUCT
        mx_clear_input();
#else
        win_noju_cancel_noise();
#endif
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
#ifdef MODULA_PRODUCT
    mx_clear_input();
#else
    win_noju_cancel_noise();
#endif
    clear_sources();
    InterlockedExchange(&active_channel, channel);
    win_midi_ack_channel((uint8_t)channel);
    tulip_win_amy_control_unlock();
}

void tulip_win_midi_route(uint8_t *bytes, size_t length) {
    if (!modula_midi_short_valid(bytes, length)) return;
    tulip_win_amy_control_lock();
    if (bytes[0] < 0xf0) {
        uint8_t selected = win_midi_channel();
#ifdef MODULA_PRODUCT
        if (!mx_input(bytes,length,selected))
            route_voice_message(bytes,length,selected,NULL);
#else
        if ((bytes[0] & 0xf0) == 0xb0 && bytes[1] == 2) {
            if (selected == MODULA_MIDI_OMNI || selected == (bytes[0] & 15) + 1)
                win_noju_noise_cc(bytes[2]);
        } else route_voice_message(bytes, length, selected, win_noju_program);
#endif
    } else {
        if (bytes[0] == 0xf8) midi_clock_received();
        amy_event_midi_message_received(bytes, length, 0);
    }
    tulip_win_amy_control_unlock();
}
