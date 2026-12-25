/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NATIVE_MIDI_TX_H
#define MODULA_NATIVE_MIDI_TX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"

#define MODULA_MIDI_TX_CAPACITY 32
#define MODULA_MIDI_TX_BATCH 16

typedef enum {
    MODULA_MIDI_TX_UART,
    MODULA_MIDI_TX_USB,
    MODULA_MIDI_TX_DESTINATIONS
} modula_midi_tx_destination;

typedef enum {
    MODULA_MIDI_TX_QUEUED,
    MODULA_MIDI_TX_BUSY,
    MODULA_MIDI_TX_FULL,
    MODULA_MIDI_TX_CLOSED,
    MODULA_MIDI_TX_INVALID
} modula_midi_tx_result;

typedef enum {
    MODULA_MIDI_TX_SENT,
    MODULA_MIDI_TX_SUBMIT_FAILED,
    MODULA_MIDI_TX_PARTIAL,
    MODULA_MIDI_TX_TRANSFER_FAILED,
    MODULA_MIDI_TX_TIMED_OUT,
    MODULA_MIDI_TX_DISCONNECTED,
    MODULA_MIDI_TX_RELEASED,
    MODULA_MIDI_TX_RETAINED
} modula_midi_tx_event;

typedef enum {
    MODULA_MIDI_TX_IDLE,
    MODULA_MIDI_TX_MORE,
    MODULA_MIDI_TX_STOPPED,
    MODULA_MIDI_TX_STOP_RETAINED,
    MODULA_MIDI_TX_WRONG_OWNER
} modula_midi_tx_owner_result;

/* Hooks run on the existing owner outside the queue lock and must return
 * promptly. Submit false guarantees nothing was accepted and no buffer is
 * borrowed. Cancel true guarantees quiescence. Cancel false leaves the
 * buffer borrowed until a matching completion confirms quiescence. Cancel
 * must tolerate a completion that races the owner's cancellation decision. */
typedef struct {
    bool (*submit)(void *context, modula_midi_tx_destination destination, uint32_t ticket,
                   const uint8_t *bytes, size_t length);
    bool (*cancel)(void *context, modula_midi_tx_destination destination, uint32_t ticket);
    void (*report)(void *context, modula_midi_tx_destination destination, modula_midi_tx_event event);
} modula_midi_tx_hooks;

/* Start, open and process belong to one serialized task. Start returns the
 * service token for stop, or zero on failure. Open returns a destination token
 * for enqueue/disconnect, or zero if closed resources aren't yet reusable.
 * STOP_RETAINED keeps the owner and hooks alive. Keep servicing completions
 * until STOPPED before tearing down or restarting the owner. */
uint32_t modula_midi_tx_start(const modula_midi_tx_hooks *hooks, void *context, TickType_t timeout);
uint32_t modula_midi_tx_open(modula_midi_tx_destination destination);
/* Repeat after MORE or IDLE. An initially idle call may wait for an event
 * or the nearest active transfer deadline, limited by the supplied wait. */
modula_midi_tx_owner_result modula_midi_tx_process(TickType_t wait);

/* Task context. Enqueue copies one complete short MIDI message using a
 * try-lock. A full/busy result drops only this attempt. No transport calls. */
modula_midi_tx_result modula_midi_tx_enqueue(modula_midi_tx_destination destination, uint32_t token,
                                            const uint8_t *bytes, size_t length);
bool modula_midi_tx_disconnect(modula_midi_tx_destination destination, uint32_t token);
bool modula_midi_tx_request_stop(uint32_t session);

/* Driver task context. Publish only after the driver has finished borrowing
 * the buffer, even on error. Count logical MIDI bytes, not transport framing.
 * A completion can arrive during submit. Only the owner consumes it. */
bool modula_midi_tx_complete(modula_midi_tx_destination destination, uint32_t ticket,
                             bool success, size_t transferred);

#endif
