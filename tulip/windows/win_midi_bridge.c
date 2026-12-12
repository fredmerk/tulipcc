/* SPDX-License-Identifier: MIT */
#include "win_midi.h"
#include "amy.h"
#include "amy_midi.h"
#include <windows.h>

extern void midi_clock_received(void);

static SRWLOCK amy_control = SRWLOCK_INIT;

void tulip_win_amy_control_lock(void) {
    AcquireSRWLockExclusive(&amy_control);
}

void tulip_win_amy_control_unlock(void) {
    ReleaseSRWLockExclusive(&amy_control);
}

void tulip_win_midi_output(uint8_t *bytes, uint16_t length) {
    win_midi_send(bytes, length);
}

void tulip_win_midi_route(uint8_t *bytes, uint8_t length) {
    enum { MIDI_CLOCK = 0xf8 };
    tulip_win_amy_control_lock();
    if (bytes[0] == MIDI_CLOCK) midi_clock_received();
    amy_event_midi_message_received(bytes, length, 0);
    tulip_win_amy_control_unlock();
}

void tulip_win_midi_release_notes(void) {
    enum { ALL_NOTES = 0, PEDAL_UP = 0, PEDAL_INVERTED_UP = 127 };
    tulip_win_amy_control_lock();
    for (unsigned channel = 1; channel <= AMY_NUM_MIDI_CHANNELS; ++channel) {
        if (!instrument_number_exists(channel, NULL)) continue;
        // Enqueue in live MIDI order, without AMY's optional command latency.
        amy_event event = amy_default_event();
        event.synth = channel;
        event.note_source_channel = channel;
        event.pedal = (instrument_get_flags(channel) & SYNTH_FLAGS_NEGATE_PEDAL) ? PEDAL_INVERTED_UP : PEDAL_UP;
        amy_event_to_deltas_queue(&event, 0, 0, &amy_global.delta_queue);
        event = amy_default_event();
        event.synth = channel;
        event.note_source_channel = channel;
        event.midi_note = ALL_NOTES;
        event.velocity = 0;
        amy_event_to_deltas_queue(&event, 0, 0, &amy_global.delta_queue);
    }
    tulip_win_amy_control_unlock();
}

void tulip_win_midi_poll(void) {
    enum { INPUT_BATCH_SIZE = 64 };
    win_midi_message message;
    for (unsigned i = 0; i < INPUT_BATCH_SIZE; ++i) {
        win_midi_input input = win_midi_receive(&message);
        if (input == WIN_MIDI_EMPTY) return;
        if (input == WIN_MIDI_INPUT_LOST) {
            tulip_win_midi_release_notes();
        } else {
            tulip_win_midi_route(message.bytes, message.length);
        }
    }
}
