/* SPDX-License-Identifier: MIT */
#include "native_midi_tx.h"

#include <string.h>
#include "freertos/semphr.h"
#include "freertos/task.h"

typedef struct {
    uint8_t bytes[3];
    uint8_t length;
} tx_message;

typedef struct {
    tx_message ring[MODULA_MIDI_TX_CAPACITY];
    tx_message active;
    uint32_t token;
    uint32_t ticket;
    TickType_t started;
    size_t transferred;
    unsigned read;
    unsigned count;
    bool open;
    bool disconnected;
    bool busy;
    bool retained;
    bool completed;
    bool success;
} tx_destination;

static portMUX_TYPE tx_lock = portMUX_INITIALIZER_UNLOCKED;
static StaticSemaphore_t wake_storage;
/* Firmware lifetime also covers a delayed give from an old producer. */
static SemaphoreHandle_t wake;
static TaskHandle_t owner;
static uint32_t session;
static bool running;
static bool stopping;
static bool processing;
static TickType_t transfer_timeout;
static tx_destination destinations[MODULA_MIDI_TX_DESTINATIONS];
static unsigned next_destination;
static modula_midi_tx_hooks transport;
static void *transport_context;

static void close_destination(tx_destination *dest) {
    dest->open = false;
    dest->read = 0;
    dest->count = 0;
}

static void release_transfer(tx_destination *dest) {
    dest->busy = false;
    dest->retained = false;
    dest->completed = false;
}

uint32_t modula_midi_tx_start(const modula_midi_tx_hooks *hooks, void *context, TickType_t timeout) {
    if (!hooks || !hooks->submit || !hooks->cancel || !hooks->report ||
        !timeout || timeout > portMAX_DELAY / 2) return 0;

    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    portENTER_CRITICAL(&tx_lock);
    bool available = !owner && session != UINT32_MAX;
    if (available) owner = self;
    portEXIT_CRITICAL(&tx_lock);
    if (!available) return 0;

    if (!wake) wake = xSemaphoreCreateBinaryStatic(&wake_storage);
    transport = *hooks;
    transport_context = context;
    transfer_timeout = timeout;
    next_destination = 0;

    portENTER_CRITICAL(&tx_lock);
    uint32_t token = 0;
    if (wake) {
        token = ++session;
        stopping = false;
        running = true;
    } else {
        owner = NULL;
    }
    portEXIT_CRITICAL(&tx_lock);
    return token;
}

uint32_t modula_midi_tx_open(modula_midi_tx_destination destination) {
    if ((unsigned)destination >= MODULA_MIDI_TX_DESTINATIONS) return 0;

    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    uint32_t token = 0;
    portENTER_CRITICAL(&tx_lock);
    tx_destination *dest = &destinations[destination];
    if (running && !stopping && owner == self && !dest->open && !dest->busy &&
        !dest->disconnected && dest->token != UINT32_MAX && dest->ticket != UINT32_MAX) {
        dest->open = true;
        token = ++dest->token;
    }
    portEXIT_CRITICAL(&tx_lock);
    return token;
}

static bool valid_message(const uint8_t *bytes, size_t length) {
    if (!bytes || !length || length > 3) return false;
    uint8_t status = bytes[0];
    size_t expected;
    if (status < 0x80) return false;
    if (status < 0xf0) {
        expected = status >= 0xc0 && status <= 0xdf ? 2 : 3;
    } else if (status == 0xf1 || status == 0xf3) {
        expected = 2;
    } else if (status == 0xf2) {
        expected = 3;
    } else if (status == 0xf6 || (status >= 0xf8 && status != 0xf9 && status != 0xfd)) {
        expected = 1;
    } else {
        return false;
    }
    if (length != expected) return false;
    for (size_t i = 1; i < length; ++i) {
        if (bytes[i] >= 0x80) return false;
    }
    return true;
}

modula_midi_tx_result modula_midi_tx_enqueue(modula_midi_tx_destination destination, uint32_t token,
                                            const uint8_t *bytes, size_t length) {
    if ((unsigned)destination >= MODULA_MIDI_TX_DESTINATIONS || !token ||
        !valid_message(bytes, length)) return MODULA_MIDI_TX_INVALID;
    if (!portTRY_ENTER_CRITICAL(&tx_lock, 0)) return MODULA_MIDI_TX_BUSY;

    tx_destination *dest = &destinations[destination];
    modula_midi_tx_result result = MODULA_MIDI_TX_CLOSED;
    bool notify = false;
    if (dest->open && dest->token == token) {
        if (dest->count == MODULA_MIDI_TX_CAPACITY) {
            result = MODULA_MIDI_TX_FULL;
        } else {
            unsigned write = (dest->read + dest->count) % MODULA_MIDI_TX_CAPACITY;
            memcpy(dest->ring[write].bytes, bytes, length);
            dest->ring[write].length = length;
            notify = dest->count++ == 0;
            result = MODULA_MIDI_TX_QUEUED;
        }
    }
    portEXIT_CRITICAL(&tx_lock);
    if (notify) xSemaphoreGive(wake);
    return result;
}

bool modula_midi_tx_disconnect(modula_midi_tx_destination destination, uint32_t token) {
    if ((unsigned)destination >= MODULA_MIDI_TX_DESTINATIONS || !token) return false;

    portENTER_CRITICAL(&tx_lock);
    tx_destination *dest = &destinations[destination];
    bool valid = dest->open && dest->token == token;
    if (valid) {
        close_destination(dest);
        dest->disconnected = true;
    }
    portEXIT_CRITICAL(&tx_lock);
    if (valid) xSemaphoreGive(wake);
    return valid;
}

bool modula_midi_tx_request_stop(uint32_t token) {
    portENTER_CRITICAL(&tx_lock);
    bool valid = running && !stopping && session == token;
    if (valid) {
        stopping = true;
        for (unsigned i = 0; i < MODULA_MIDI_TX_DESTINATIONS; ++i)
            close_destination(&destinations[i]);
    }
    portEXIT_CRITICAL(&tx_lock);
    if (valid) xSemaphoreGive(wake);
    return valid;
}

bool modula_midi_tx_complete(modula_midi_tx_destination destination, uint32_t ticket,
                             bool success, size_t transferred) {
    if ((unsigned)destination >= MODULA_MIDI_TX_DESTINATIONS || !ticket) return false;

    portENTER_CRITICAL(&tx_lock);
    tx_destination *dest = &destinations[destination];
    bool valid = dest->busy && dest->ticket == ticket && !dest->completed;
    if (valid) {
        dest->completed = true;
        dest->success = success;
        dest->transferred = transferred;
    }
    portEXIT_CRITICAL(&tx_lock);
    if (valid) xSemaphoreGive(wake);
    return valid;
}

typedef enum { TX_NONE, TX_REPORT, TX_SUBMIT, TX_CANCEL, TX_CANCEL_TIMEOUT } tx_action;

/* Called under tx_lock. Completion wins over an expiry observed in this pass. */
static tx_action select_action(tx_destination *dest, TickType_t now, TickType_t *wait,
                               modula_midi_tx_event *event) {
    if (dest->disconnected) {
        dest->disconnected = false;
        *event = MODULA_MIDI_TX_DISCONNECTED;
        return TX_REPORT;
    }
    if (dest->completed) {
        if (dest->retained) {
            *event = MODULA_MIDI_TX_RELEASED;
        } else if (dest->success && dest->transferred == dest->active.length) {
            *event = MODULA_MIDI_TX_SENT;
        } else {
            *event = dest->transferred && dest->transferred < dest->active.length ?
                     MODULA_MIDI_TX_PARTIAL : MODULA_MIDI_TX_TRANSFER_FAILED;
            close_destination(dest);
        }
        release_transfer(dest);
        return TX_REPORT;
    }
    if (dest->busy) {
        if (dest->retained) return TX_NONE;
        if (!dest->open) return TX_CANCEL;
        TickType_t elapsed = now - dest->started;
        if (elapsed >= transfer_timeout) {
            close_destination(dest);
            return TX_CANCEL_TIMEOUT;
        }
        TickType_t remaining = transfer_timeout - elapsed;
        if (*wait > remaining) *wait = remaining;
        return TX_NONE;
    }
    if (!dest->count) return TX_NONE;
    if (dest->ticket == UINT32_MAX) {
        close_destination(dest);
        *event = MODULA_MIDI_TX_SUBMIT_FAILED;
        return TX_REPORT;
    }

    dest->active = dest->ring[dest->read];
    dest->read = (dest->read + 1) % MODULA_MIDI_TX_CAPACITY;
    --dest->count;
    dest->started = now;
    ++dest->ticket;
    dest->busy = true;
    return TX_SUBMIT;
}

/* Only the owner updates the active record and consumes completion. Drivers
 * publish callbacks under tx_lock and cannot start another transfer. */
static void perform_action(unsigned index, tx_action action, modula_midi_tx_event event) {
    tx_destination *dest = &destinations[index];
    if (action == TX_SUBMIT) {
        if (transport.submit(transport_context, index, dest->ticket,
                             dest->active.bytes, dest->active.length)) return;
        portENTER_CRITICAL(&tx_lock);
        close_destination(dest);
        release_transfer(dest);
        portEXIT_CRITICAL(&tx_lock);
        event = MODULA_MIDI_TX_SUBMIT_FAILED;
    } else if (action == TX_CANCEL || action == TX_CANCEL_TIMEOUT) {
        if (action == TX_CANCEL_TIMEOUT) transport.report(transport_context, index, MODULA_MIDI_TX_TIMED_OUT);
        bool released = transport.cancel(transport_context, index, dest->ticket);
        portENTER_CRITICAL(&tx_lock);
        if (released) release_transfer(dest);
        else dest->retained = true;
        portEXIT_CRITICAL(&tx_lock);
        event = released ? MODULA_MIDI_TX_RELEASED : MODULA_MIDI_TX_RETAINED;
    }
    transport.report(transport_context, index, event);
}

modula_midi_tx_owner_result modula_midi_tx_process(TickType_t wait) {
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    portENTER_CRITICAL(&tx_lock);
    bool allowed = running && owner == self && !processing;
    if (allowed) processing = true;
    portEXIT_CRITICAL(&tx_lock);
    if (!allowed) return MODULA_MIDI_TX_WRONG_OWNER;

    modula_midi_tx_owner_result result = MODULA_MIDI_TX_MORE;
    for (unsigned budget = 0; budget < MODULA_MIDI_TX_BATCH; ++budget) {
        TickType_t now = xTaskGetTickCount();
        TickType_t sleep = wait;
        unsigned index = 0;
        tx_action action = TX_NONE;
        modula_midi_tx_event event = MODULA_MIDI_TX_SENT;

        portENTER_CRITICAL(&tx_lock);
        for (unsigned i = 0; i < MODULA_MIDI_TX_DESTINATIONS; ++i) {
            index = (next_destination + i) % MODULA_MIDI_TX_DESTINATIONS;
            action = select_action(&destinations[index], now, &sleep, &event);
            if (action != TX_NONE) {
                next_destination = (index + 1) % MODULA_MIDI_TX_DESTINATIONS;
                break;
            }
        }
        if (action == TX_NONE && stopping &&
            !destinations[MODULA_MIDI_TX_UART].busy && !destinations[MODULA_MIDI_TX_USB].busy) {
            processing = false;
            running = false;
            owner = NULL;
            portEXIT_CRITICAL(&tx_lock);
            return MODULA_MIDI_TX_STOPPED;
        }
        bool stop_pending = stopping;
        portEXIT_CRITICAL(&tx_lock);

        if (action != TX_NONE) {
            perform_action(index, action, event);
        } else if (budget == 0 && sleep) {
            /* Recheck after a give or after an actual transfer deadline. */
            xSemaphoreTake(wake, sleep);
        } else {
            result = stop_pending ? MODULA_MIDI_TX_STOP_RETAINED : MODULA_MIDI_TX_IDLE;
            break;
        }
    }

    portENTER_CRITICAL(&tx_lock);
    processing = false;
    portEXIT_CRITICAL(&tx_lock);
    return result;
}
