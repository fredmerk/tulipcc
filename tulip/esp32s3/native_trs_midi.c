/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include "native_play.h"
#include "native_midi_ingress.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "pins.h"

/* UART1 belongs exclusively to the main control task. Leave UART0 and TX
 * alone. No cable detection: an idle MIDI stream is normal. */
#define TRS_UART UART_NUM_1
enum { TRS_EVENTS = 16 };
static QueueHandle_t events;
static bool installed;
static TaskHandle_t relay;
static struct {
    uint32_t wakes, fifo, ring, queue, frame, parity, breaks, read, flush, other;
} rx_stats;

// IDF 5.4.1 does not call the select hook on BREAK or BUFFER_FULL.
// Peek only: the owner consumes events and bytes together. Waiting for
// acknowledgement prevents a nonempty queue from spinning at priority 2.
static void uart_wake(void *arg) {
    TaskHandle_t owner = arg;
    uart_event_t event;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, 0); // Discard any earlier idle flush acknowledgement.
        if (xQueuePeek(events, &event, portMAX_DELAY) == pdTRUE) {
            __atomic_add_fetch(&rx_stats.wakes, 1, __ATOMIC_RELAXED);
            xTaskNotify(owner, 0, eNoAction);
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        }
    }
}

void trs_midi_report(void) {
    printf("Play TRS wakes=%u fifo=%u ring=%u queue=%u frame=%u parity=%u break=%u "
           "read=%u flush=%u other=%u\n",
           (unsigned)__atomic_load_n(&rx_stats.wakes, __ATOMIC_RELAXED), (unsigned)rx_stats.fifo, (unsigned)rx_stats.ring,
           (unsigned)rx_stats.queue, (unsigned)rx_stats.frame, (unsigned)rx_stats.parity,
           (unsigned)rx_stats.breaks, (unsigned)rx_stats.read, (unsigned)rx_stats.flush,
           (unsigned)rx_stats.other);
}

bool trs_midi_start(void) {
    const uart_config_t config = {
        .baud_rate = 31250, .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_driver_install(TRS_UART, 256, 0, TRS_EVENTS, &events, 0) != ESP_OK) return false;
    installed = true;
    return uart_param_config(TRS_UART, &config) == ESP_OK &&
           uart_set_pin(TRS_UART, UART_PIN_NO_CHANGE, MIDI_IN_PIN,
                        UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) == ESP_OK &&
           uart_set_rx_full_threshold(TRS_UART, 8) == ESP_OK &&
           uart_set_rx_timeout(TRS_UART, 2) == ESP_OK &&
           xTaskCreatePinnedToCore(uart_wake, "trs-wake", 2048, xTaskGetCurrentTaskHandle(),
                                   2, &relay, xPortGetCoreID()) == pdPASS;
}

bool trs_midi_flush(void) {
    bool ok = xQueueReset(events) == pdPASS && uart_flush_input(TRS_UART) == ESP_OK;
    if (!ok) ++rx_stats.flush;
    xTaskNotifyGive(relay);
    return ok;
}

bool trs_midi_stop(void) {
    // Pinned to the main core and higher priority than main. The relay
    // can only be blocked here and owns neither bytes nor a driver lock.
    if (relay) {
        vTaskDelete(relay);
        relay = NULL;
    }
    if (installed && uart_driver_delete(TRS_UART) != ESP_OK) return false;
    installed = false;
    return true;
}

modula_midi_rx_result trs_midi_read(uint32_t token, bool *more) {
    uint8_t bytes[MODULA_MIDI_RX_FRAGMENT];
    unsigned before = uxQueueMessagesWaiting(events);
    int n = uart_read_bytes(TRS_UART, bytes, sizeof(bytes), 0);
    if (n < 0) {
        ++rx_stats.read;
        return MODULA_MIDI_RX_INVALID;
    }
    // A full queue could have lost a fault. On failure the next fence
    // flushes the queue and acknowledges the relay after silence.
    unsigned pending = uxQueueMessagesWaiting(events);
    if (pending >= TRS_EVENTS) {
        ++rx_stats.queue;
        return MODULA_MIDI_RX_OVERFLOW;
    }
    for (unsigned i = 0; i < pending; ++i) {
        uart_event_t event;
        if (xQueueReceive(events, &event, 0) != pdTRUE) {
            ++rx_stats.other;
            return MODULA_MIDI_RX_INVALID;
        }
        switch (event.type) {
        case UART_DATA: continue;
        case UART_FIFO_OVF: ++rx_stats.fifo; return MODULA_MIDI_RX_OVERFLOW;
        case UART_BUFFER_FULL: ++rx_stats.ring; return MODULA_MIDI_RX_OVERFLOW;
        case UART_FRAME_ERR: ++rx_stats.frame; break;
        case UART_PARITY_ERR: ++rx_stats.parity; break;
        case UART_BREAK: ++rx_stats.breaks; break;
        default: ++rx_stats.other; break;
        }
        return MODULA_MIDI_RX_INVALID;
    }
    if (pending) xTaskNotifyGive(relay);
    // Revisit a full fragment or an event arriving during the read, even
    // when all notifications coalesced. Main checks faults between passes.
    *more = n == sizeof(bytes) || pending > before;
    return n ? modula_midi_ingress_submit(MODULA_MIDI_UART, token, bytes, n) : MODULA_MIDI_RX_ACCEPTED;
}
