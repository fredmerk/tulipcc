/* SPDX-License-Identifier: MIT */
#include "native_midi_ingress.h"

#include <string.h>
#include "freertos/semphr.h"
#include "freertos/task.h"

typedef struct {
    uint8_t bytes[MODULA_MIDI_RX_CAPACITY];
    unsigned read;
    unsigned length;
    unsigned pending;
    uint32_t token;
    bool open;
} midi_rx_queue;

typedef struct {
    uint8_t message[3];
    unsigned used;
    unsigned expected;
    unsigned sysex_length;
    bool sysex;
} midi_parser;

static portMUX_TYPE ingress_lock = portMUX_INITIALIZER_UNLOCKED;
static StaticSemaphore_t wake_storage;
/* Once created, the doorbell outlives all producer calls and owner sessions. */
static SemaphoreHandle_t wake;
static TaskHandle_t owner;
static bool accepting;
static bool stop_requested;
static bool processing;
static midi_rx_queue queues[MODULA_MIDI_SOURCE_COUNT];
static midi_parser parsers[MODULA_MIDI_SOURCE_COUNT];
static modula_midi_source next_source;
static modula_midi_message deliver;
static modula_midi_notice report;
static void *callback_context;

bool modula_midi_ingress_start(modula_midi_message message, modula_midi_notice notice,
                              void *context) {
    if (!message || !notice) return false;

    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    portENTER_CRITICAL(&ingress_lock);
    bool available = owner == NULL;
    if (available) {
        owner = self;
        stop_requested = false;
    }
    portEXIT_CRITICAL(&ingress_lock);
    if (!available) return false;

    if (!wake) wake = xSemaphoreCreateBinaryStatic(&wake_storage);
    memset(parsers, 0, sizeof(parsers));
    next_source = MODULA_MIDI_UART;
    deliver = message;
    report = notice;
    callback_context = context;

    portENTER_CRITICAL(&ingress_lock);
    accepting = wake != NULL && !stop_requested;
    if (!wake) owner = NULL;
    portEXIT_CRITICAL(&ingress_lock);
    return wake != NULL;
}

uint32_t modula_midi_ingress_open(modula_midi_source source) {
    if ((unsigned)source >= MODULA_MIDI_SOURCE_COUNT) return 0;

    uint32_t token = 0;
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    portENTER_CRITICAL(&ingress_lock);
    midi_rx_queue *queue = &queues[source];
    if (accepting && owner == self && !queue->open && !queue->pending &&
        queue->token != UINT32_MAX) {
        queue->open = true;
        token = ++queue->token;
    }
    portEXIT_CRITICAL(&ingress_lock);
    return token;
}

/* Caller holds ingress_lock. Invalidation precedes any later accepted bytes. */
static void discard(midi_rx_queue *queue, unsigned flags) {
    queue->read = 0;
    queue->length = 0;
    queue->pending |= flags;
}

modula_midi_rx_result modula_midi_ingress_submit(modula_midi_source source, uint32_t token,
                                               const uint8_t *bytes, size_t length) {
    if ((unsigned)source >= MODULA_MIDI_SOURCE_COUNT || !token || !bytes ||
        !length || length > MODULA_MIDI_RX_FRAGMENT) return MODULA_MIDI_RX_INVALID;

    modula_midi_rx_result result = MODULA_MIDI_RX_CLOSED;
    portENTER_CRITICAL(&ingress_lock);
    midi_rx_queue *queue = &queues[source];
    if (accepting && queue->open && queue->token == token) {
        if (length > MODULA_MIDI_RX_CAPACITY - queue->length) {
            discard(queue, MODULA_MIDI_RX_LOST | MODULA_MIDI_RX_FULL);
            result = MODULA_MIDI_RX_OVERFLOW;
        } else {
            unsigned write = (queue->read + queue->length) % MODULA_MIDI_RX_CAPACITY;
            for (size_t i = 0; i < length; ++i) {
                queue->bytes[write] = bytes[i];
                write = (write + 1) % MODULA_MIDI_RX_CAPACITY;
            }
            queue->length += length;
            result = MODULA_MIDI_RX_ACCEPTED;
        }
    }
    portEXIT_CRITICAL(&ingress_lock);
    if (result != MODULA_MIDI_RX_CLOSED) xSemaphoreGive(wake);
    return result;
}

static bool invalidate(modula_midi_source source, uint32_t token, unsigned reason) {
    if ((unsigned)source >= MODULA_MIDI_SOURCE_COUNT || !token) return false;

    portENTER_CRITICAL(&ingress_lock);
    midi_rx_queue *queue = &queues[source];
    bool valid = accepting && queue->open && queue->token == token;
    if (valid) {
        discard(queue, reason);
        if (reason == MODULA_MIDI_DISCONNECTED) queue->open = false;
    }
    portEXIT_CRITICAL(&ingress_lock);
    if (valid) xSemaphoreGive(wake);
    return valid;
}

bool modula_midi_ingress_lost(modula_midi_source source, uint32_t token) {
    return invalidate(source, token, MODULA_MIDI_RX_LOST);
}

bool modula_midi_ingress_disconnect(modula_midi_source source, uint32_t token) {
    return invalidate(source, token, MODULA_MIDI_DISCONNECTED);
}

void modula_midi_ingress_request_stop(void) {
    portENTER_CRITICAL(&ingress_lock);
    bool notify = accepting;
    if (owner) stop_requested = true;
    accepting = false;
    portEXIT_CRITICAL(&ingress_lock);
    if (notify) xSemaphoreGive(wake);
}

static void parse_byte(modula_midi_source source, uint8_t byte) {
    midi_parser *parser = &parsers[source];
    if (byte >= 0xf8) {
        if (byte != 0xf9 && byte != 0xfd) deliver(callback_context, source, &byte, 1);
        return;
    }

    if (parser->sysex) {
        if (byte < 0x80) {
            if (parser->sysex_length <= MODULA_MIDI_SYSEX_LIMIT &&
                ++parser->sysex_length > MODULA_MIDI_SYSEX_LIMIT)
                report(callback_context, source, MODULA_MIDI_SYSEX_OVERFLOW);
            return;
        }
        parser->sysex = false;
        if (byte == 0xf7) {
            if (parser->sysex_length <= MODULA_MIDI_SYSEX_LIMIT)
                report(callback_context, source, MODULA_MIDI_SYSEX_BLOCKED);
            return;
        }
        report(callback_context, source, MODULA_MIDI_SYSEX_CANCELLED);
    }

    if (byte >= 0x80) {
        parser->used = 0;
        parser->expected = 0;
        if (byte == 0xf0) {
            parser->sysex = true;
            parser->sysex_length = 0;
            return;
        }
        if (byte == 0xf6) {
            deliver(callback_context, source, &byte, 1);
            return;
        }
        if (byte < 0xf0 || (byte >= 0xf1 && byte <= 0xf3)) {
            unsigned kind = byte >> 4;
            parser->message[0] = byte;
            parser->expected = (kind == 0xc || kind == 0xd || byte == 0xf1 || byte == 0xf3) ? 2 : 3;
            parser->used = 1;
        }
        return;
    }

    if (!parser->expected) return;
    parser->message[parser->used++] = byte;
    if (parser->used == parser->expected) {
        deliver(callback_context, source, parser->message, parser->expected);
        parser->used = 1;
        if (parser->message[0] >= 0xf0) parser->expected = 0;
    }
}

modula_midi_owner_result modula_midi_ingress_process(TickType_t wait) {
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    portENTER_CRITICAL(&ingress_lock);
    bool allowed = owner == self && !processing;
    if (allowed) processing = true;
    portEXIT_CRITICAL(&ingress_lock);
    if (!allowed) return MODULA_MIDI_WRONG_OWNER;

    modula_midi_owner_result result = MODULA_MIDI_MORE;
    for (unsigned budget = 0; budget < 64; ++budget) {
        unsigned flags = 0;
        uint8_t byte = 0;
        modula_midi_source source = MODULA_MIDI_SOURCE_COUNT;

        portENTER_CRITICAL(&ingress_lock);
        if (!accepting) {
            for (unsigned i = 0; i < MODULA_MIDI_SOURCE_COUNT; ++i) {
                queues[i].open = false;
                queues[i].pending = 0;
                discard(&queues[i], 0);
            }
            processing = false;
            owner = NULL;
            portEXIT_CRITICAL(&ingress_lock);
            return MODULA_MIDI_STOPPED;
        }
        for (unsigned i = 0; i < MODULA_MIDI_SOURCE_COUNT; ++i) {
            modula_midi_source candidate = (next_source + i) % MODULA_MIDI_SOURCE_COUNT;
            midi_rx_queue *queue = &queues[candidate];
            if (!queue->pending && !queue->length) continue;

            source = candidate;
            next_source = (source + 1) % MODULA_MIDI_SOURCE_COUNT;
            flags = queue->pending;
            if (flags) {
                queue->pending = 0;
            } else {
                byte = queue->bytes[queue->read];
                queue->read = (queue->read + 1) % MODULA_MIDI_RX_CAPACITY;
                --queue->length;
            }
            break;
        }
        portEXIT_CRITICAL(&ingress_lock);

        if (source == MODULA_MIDI_SOURCE_COUNT) {
            if (budget == 0 && wait && xSemaphoreTake(wake, wait) == pdTRUE) continue;
            result = MODULA_MIDI_IDLE;
            break;
        }
        if (flags) {
            if (parsers[source].sysex) flags |= MODULA_MIDI_SYSEX_CANCELLED;
            parsers[source] = (midi_parser){0};
            report(callback_context, source, flags);
        } else {
            parse_byte(source, byte);
        }
    }

    portENTER_CRITICAL(&ingress_lock);
    processing = false;
    portEXIT_CRITICAL(&ingress_lock);
    return result;
}
