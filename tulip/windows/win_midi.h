/* SPDX-License-Identifier: MIT */
#ifndef MODULA_WIN_MIDI_H
#define MODULA_WIN_MIDI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <windows.h>

typedef struct {
    uint32_t timestamp_ms; /* Windows message-post time, modulo 2^32 */
    uint8_t bytes[3];
    uint8_t length;
#ifdef WIN_MIDI_BASELINE
    int64_t enqueue_ticks;
#endif
} win_midi_message;

typedef struct {
    uint32_t input_dropped, output_dropped, output_sent, driver_errors;
} win_midi_stats;

typedef enum {
    WIN_MIDI_EMPTY, WIN_MIDI_MESSAGE, WIN_MIDI_INPUT_LOST
} win_midi_input;

enum { WIN_MIDI_DEVICE_NAME_BYTES = 128 };
unsigned win_midi_device_count(bool input);
bool win_midi_device_name(bool input, unsigned index, char name[WIN_MIDI_DEVICE_NAME_BYTES]);

/* One session. Start and stop are serialized control-thread operations and
 * can wait for the driver. -1 disables a direction. Quiesce application
 * producers before switching devices if their traffic belongs to the old port.
 * Receive from one consumer. Send copies a complete short message and may
 * be called by multiple producers. A full queue drops the new message.
 * Send uses try-lock acquisition, drops on contention and signals pending TX
 * work on an empty transition. Success means queued. The worker may wait
 * for the short TX queue lock. Join the control consumer before stop, which
 * joins the worker, closes the ports and work events, and discards pending
 * messages. */
void win_midi_list(void);
bool win_midi_start(int input, int output);
bool win_midi_send(const uint8_t *bytes, size_t length);
/* Single audio-control consumer only. May wait for the short RX queue lock.
 * Loss discards the backlog under the lock. The consumer must release held
 * notes before accepting further input from this session. */
win_midi_input win_midi_receive(win_midi_message *message);
/* One control consumer, after start and before stop. Shutdown has priority.
 * WAIT_OBJECT_0 + 1 means RX work, WAIT_TIMEOUT is a failure-check wake. */
DWORD win_midi_wait_rx(HANDLE shutdown, volatile LONG *shutdown_requested);
void win_midi_stop(void);
win_midi_stats win_midi_get_stats(void);

/* Called by the native audio control thread, never the WASAPI render callback. */
void tulip_win_midi_drain(void);
void tulip_win_midi_route(uint8_t *bytes, uint8_t length);
void tulip_win_midi_release_notes(void);

/* Serialize AMY's mutable instrument and MIDI-mapping control state across
 * native input and the VM bindings. The audio render callback never takes it. */
void tulip_win_amy_control_lock(void);
void tulip_win_amy_control_unlock(void);

#endif
