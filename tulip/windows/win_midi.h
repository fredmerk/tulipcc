/* SPDX-License-Identifier: MIT */
#ifndef MODULA_WIN_MIDI_H
#define MODULA_WIN_MIDI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t timestamp_ms; /* Windows message-post time, modulo 2^32 */
    uint8_t bytes[3];
    uint8_t length;
} win_midi_message;

typedef struct {
    uint32_t input_dropped, output_dropped, output_sent, driver_errors;
} win_midi_stats;

/* One session. Start/stop from the owner thread. -1 disables a direction.
 * Receive from one consumer. Send copies a complete short message and may
 * be called by multiple producers. A full or contended queue drops newest.
 * Stop joins the driver thread and discards pending messages. */
void win_midi_list(void);
bool win_midi_start(int input, int output);
bool win_midi_send(const uint8_t *bytes, size_t length);
bool win_midi_receive(win_midi_message *message);
void win_midi_stop(void);
win_midi_stats win_midi_get_stats(void);

#endif
