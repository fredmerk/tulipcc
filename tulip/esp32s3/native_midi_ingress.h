/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NATIVE_MIDI_INGRESS_H
#define MODULA_NATIVE_MIDI_INGRESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"

#define MODULA_MIDI_RX_CAPACITY 128
#define MODULA_MIDI_RX_FRAGMENT 32
#define MODULA_MIDI_SYSEX_LIMIT 256 /* Payload bytes; no payload is stored. */

typedef enum {
    MODULA_MIDI_UART,
    MODULA_MIDI_USB,
    MODULA_MIDI_LOCAL,
    MODULA_MIDI_SOURCE_COUNT
} modula_midi_source;

enum {
    MODULA_MIDI_RX_LOST = 1u << 0,
    MODULA_MIDI_RX_FULL = 1u << 1,
    MODULA_MIDI_DISCONNECTED = 1u << 2,
    MODULA_MIDI_SYSEX_BLOCKED = 1u << 3,
    MODULA_MIDI_SYSEX_CANCELLED = 1u << 4,
    MODULA_MIDI_SYSEX_OVERFLOW = 1u << 5
};

typedef enum {
    MODULA_MIDI_RX_ACCEPTED,
    MODULA_MIDI_RX_OVERFLOW,
    MODULA_MIDI_RX_CLOSED,
    MODULA_MIDI_RX_INVALID
} modula_midi_rx_result;

typedef enum {
    MODULA_MIDI_IDLE,
    MODULA_MIDI_MORE,
    MODULA_MIDI_STOPPED,
    MODULA_MIDI_WRONG_OWNER
} modula_midi_owner_result;

/* Invoked synchronously on the owner, outside the ingress lock. Copy a
 * message during the call if it must outlive the call. SysEx never goes here. */
typedef void (*modula_midi_message)(void *context, modula_midi_source source,
                                    const uint8_t *bytes, size_t length);
typedef void (*modula_midi_notice)(void *context, modula_midi_source source,
                                   unsigned flags);

/* Only the serialized control task starts, opens sources, and processes.
 * The task stays alive through STOPPED, which acknowledges no more callbacks
 * for this session. A previous producer token is never valid on reopen. */
bool modula_midi_ingress_start(modula_midi_message message, modula_midi_notice notice,
                              void *context);
uint32_t modula_midi_ingress_open(modula_midi_source source);
/* Repeat after IDLE (no work observed) and MORE (budget exhausted). The
 * timeout applies only when initially idle. An in-flight callback can finish
 * after a producer's loss/disconnect or a stop request is published. */
modula_midi_owner_result modula_midi_ingress_process(TickType_t wait);

/* Task-context APIs. Each producer serializes its data and loss/disconnect
 * reports for its stream. Submit ordered MIDI bytes in 1..FRAGMENT chunks,
 * after transport framing (USB CIN/cable handling belongs to the adapter). */
modula_midi_rx_result modula_midi_ingress_submit(modula_midi_source source, uint32_t token,
                                               const uint8_t *bytes, size_t length);
bool modula_midi_ingress_lost(modula_midi_source source, uint32_t token);
bool modula_midi_ingress_disconnect(modula_midi_source source, uint32_t token);
void modula_midi_ingress_request_stop(void);

#endif
