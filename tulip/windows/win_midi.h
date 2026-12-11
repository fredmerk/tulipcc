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

enum { WIN_MIDI_DEVICE_NAME_BYTES = 128 };
unsigned win_midi_device_count(bool input);
bool win_midi_device_name(bool input, unsigned index, char name[WIN_MIDI_DEVICE_NAME_BYTES]);

/* One session. Start and stop are serialized control-thread operations and
 * can wait for the driver. -1 disables a direction. Quiesce application
 * producers before switching devices if their traffic belongs to the old port.
 * Receive from one consumer. Send copies a complete short message and may
 * be called by multiple producers. A full queue drops the new message.
 * Send also drops on contention and success means queued. Stop joins the
 * worker, closes the ports and discards pending messages. */
void win_midi_list(void);
bool win_midi_start(int input, int output);
bool win_midi_send(const uint8_t *bytes, size_t length);
bool win_midi_receive(win_midi_message *message);
void win_midi_stop(void);
win_midi_stats win_midi_get_stats(void);

#endif
