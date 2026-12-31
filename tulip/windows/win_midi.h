/* SPDX-License-Identifier: MIT */
#ifndef MODULA_WIN_MIDI_H
#define MODULA_WIN_MIDI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <windows.h>
#include "../shared/modula_ui/midi_inputs.h"
#include "../shared/modula/midi_settings.h"

// Load once before control admission. Stage and finish on the serialized
// control owner, execute only on the shared storage worker.
uint8_t win_midi_load_settings(const preset_store *store, HANDLE wake);
void win_midi_ack_channel(uint8_t channel);
bool win_midi_settings_enabled(void);
bool win_midi_stage_settings(void);
void win_midi_write_settings(void);
void win_midi_finish_settings(void);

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
    uint32_t received, rx_errors, tx_errors, disconnects;
} win_midi_stats;

typedef enum {
    WIN_MIDI_EMPTY, WIN_MIDI_MESSAGE, WIN_MIDI_INPUT_LOST, WIN_MIDI_INPUT_CHANGING
} win_midi_input;

enum { WIN_MIDI_DEVICE_NAME_BYTES = MODULA_MIDI_NAME_BYTES };
unsigned win_midi_device_count(bool input);
bool win_midi_device_name(bool input, unsigned index, char name[WIN_MIDI_DEVICE_NAME_BYTES]);

/* Main owns lifecycle calls for one session. -1 disables a direction.
 * Begin returns borrowed readiness and worker handles, both NULL with no
 * ports or discovery. Discovery uses the same worker even with no open ports.
 * Check readiness after its event fires. Quiesce closes traffic before
 * audio teardown. Request stop after the RX consumer exits. Finish releases
 * handles only after the worker confirms port release and exits. Call finish
 * even if begin failed, to release handles allocated before the failure.
 * Send copies a complete short message and may
 * be called by multiple producers. A full queue drops the new message.
 * Send uses try-lock acquisition, drops on contention and signals pending TX
 * work on an empty transition. Success means queued. The worker may wait
 * for the short TX queue lock. Finish discards pending messages. */
void win_midi_list(void);
bool win_midi_begin(int input, int output, bool discover, HANDLE *readiness, HANDLE *owner);
bool win_midi_is_ready(void);
/* SDL owner only. These never query a driver or wait for the worker. */
bool win_midi_refresh_inputs(void);
/* One in-flight request. A port is scoped to a completed catalog revision.
 * -1 unassigns the input and needs no catalog. Read status for completion. */
bool win_midi_request_input(uint32_t revision, int port);
/* When supplied, inputs receives a changed catalog from the same snapshot. */
bool win_midi_read_input_change(modula_midi_change_status *status, modula_midi_inputs *inputs);
/* Main can check this after begin, before starting the control owner. */
bool win_midi_has_rx_wake(void);
void win_midi_quiesce(void);
void win_midi_request_stop(void);
bool win_midi_finish_stop(void);
bool win_midi_send(const uint8_t *bytes, size_t length);
/* Single audio-control consumer only. May wait for the short RX queue lock.
 * Loss discards the backlog under the lock. The consumer must release held
 * notes before accepting further input from this session. */
win_midi_input win_midi_receive(win_midi_message *message);
/* One control consumer, after start and before stop. Shutdown has priority.
 * WAIT_OBJECT_0 + 1 means RX work, WAIT_TIMEOUT is a failure-check wake. */
DWORD win_midi_wait_rx(HANDLE shutdown, volatile LONG *shutdown_requested);
/* As above, with WAIT_OBJECT_0 + 2 for a wake from the instrument controls. */
DWORD win_midi_wait_control(HANDLE shutdown, volatile LONG *shutdown_requested, HANDLE control, bool retry);
DWORD win_midi_wait_rx_or_control(HANDLE shutdown, volatile LONG *shutdown_requested, HANDLE control);
win_midi_stats win_midi_get_stats(void);

/* Called by the native audio control thread, never the WASAPI render callback. */
void tulip_win_midi_drain(void);
void tulip_win_midi_route(uint8_t *bytes, size_t length);
void tulip_win_midi_release_notes(void);

/* Modula routing. Main binds the existing audio-control wake for the
 * lifetime of the UI and control owner. UI submits; audio control applies. */
void win_midi_bind_control(HANDLE control);
void win_midi_request_panic(void);
void win_midi_fence_notes(void (*request)(void), bool (*pending)(void));
void win_midi_request_channel(unsigned channel);
uint8_t win_midi_channel(void);
void win_midi_service_channel(void);

/* Serialize AMY's mutable instrument and MIDI-mapping control state across
 * native input and the VM bindings. The audio render callback never takes it. */
void tulip_win_amy_control_lock(void);
void tulip_win_amy_control_unlock(void);

#endif
