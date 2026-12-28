/* SPDX-License-Identifier: MIT */
#include "native_play.h"
#include "native_midi_ingress.h"
#include "driver/uart.h"
#include "pins.h"

/* UART1 belongs exclusively to the main control task. Leave UART0 and TX
 * alone. No cable detection: an idle MIDI stream is normal. */
#define TRS_UART UART_NUM_1
enum { TRS_EVENTS = 16 };
static QueueHandle_t events;
static bool installed;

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
           uart_set_rx_timeout(TRS_UART, 2) == ESP_OK;
}

bool trs_midi_flush(void) {
    return xQueueReset(events) == pdPASS && uart_flush_input(TRS_UART) == ESP_OK;
}

bool trs_midi_stop(void) {
    if (installed && uart_driver_delete(TRS_UART) != ESP_OK) return false;
    installed = false;
    return true;
}

modula_midi_rx_result trs_midi_poll(uint32_t token) {
    uint8_t bytes[MODULA_MIDI_RX_FRAGMENT];
    int n = uart_read_bytes(TRS_UART, bytes, sizeof(bytes), 0);
    if (n < 0) return MODULA_MIDI_RX_INVALID;

    // Check faults before publishing the fragment. A saturated notification
    // queue may itself have dropped an error, even if bytes still fit.
    unsigned pending = uxQueueMessagesWaiting(events);
    if (pending >= TRS_EVENTS) return MODULA_MIDI_RX_OVERFLOW;
    for (unsigned i = 0; i < pending; ++i) {
        uart_event_t event;
        if (xQueueReceive(events, &event, 0) != pdTRUE) return MODULA_MIDI_RX_INVALID;
        if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL)
            return MODULA_MIDI_RX_OVERFLOW;
        if (event.type != UART_DATA) return MODULA_MIDI_RX_INVALID;
    }
    return n ? modula_midi_ingress_submit(MODULA_MIDI_UART, token, bytes, n) : MODULA_MIDI_RX_ACCEPTED;
}
