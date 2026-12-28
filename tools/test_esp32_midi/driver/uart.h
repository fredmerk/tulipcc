/* SPDX-License-Identifier: MIT */
#pragma once
#include "esp_err.h"

enum { UART_NUM_1 = 1, UART_PIN_NO_CHANGE = -1, UART_DATA_8_BITS = 8,
       UART_PARITY_DISABLE, UART_STOP_BITS_1, UART_HW_FLOWCTRL_DISABLE, UART_SCLK_DEFAULT,
       UART_DATA, UART_FIFO_OVF, UART_BUFFER_FULL, UART_FRAME_ERR, UART_PARITY_ERR, UART_BREAK };
typedef struct { int baud_rate, data_bits, parity, stop_bits, flow_ctrl, source_clk; } uart_config_t;
typedef struct { int type; } uart_event_t;
typedef uart_event_t *QueueHandle_t;
static uart_event_t notices[16];
static uint8_t rx[256];
static unsigned rx_len, queued, deleted, polls;
static bool fail_install, fail_delete, fail_flush, fail_read;

// Run one iteration of the actual relay up to its next blocking call.
#include <setjmp.h>
static jmp_buf parked;
static void (*wake_task)(void *);
static void *owner_arg;
static bool waiting_ack, inject;
#undef xTaskCreatePinnedToCore
#undef vTaskDelete
#define xTaskCreatePinnedToCore(fn,name,size,arg,prio,out,core) \
    (assert(!wake_task && (prio) == 2), wake_task = (fn), owner_arg = (arg), *(out) = notices, pdPASS)
#define vTaskDelete(task) do { assert((task) == notices && wake_task); wake_task = NULL; } while (0)
#define xTaskNotifyGive(task) do { assert((task) == notices); waiting_ack = false; } while (0)
static int xQueuePeek(QueueHandle_t q, uart_event_t *event, TickType_t ticks) {
    assert(q == notices && ticks == portMAX_DELAY);
    if (!queued) longjmp(parked, 1);
    *event = q[0];
    return pdTRUE;
}
static void ulTaskNotifyTake(int clear, TickType_t ticks) {
    assert(clear && !waiting_ack);
    if (!ticks) return;
    assert(ticks == portMAX_DELAY);
    waiting_ack = true;
    longjmp(parked, 1);
}
static void schedule_relay(void) {
    if (!wake_task || waiting_ack) return;
    if (setjmp(parked) == 0) wake_task(owner_arg);
}

static esp_err_t uart_driver_install(int port, int size, int tx, int depth, QueueHandle_t *queue, int flags) {
    assert(port == 1 && size == sizeof(rx) && !tx && depth == 16 && !flags);
    if (fail_install) return ESP_FAIL;
    *queue = notices;
    return ESP_OK;
}
static esp_err_t uart_param_config(int port, const uart_config_t *c) {
    assert(port == 1 && c->baud_rate == 31250 && c->data_bits == 8 &&
           c->parity == UART_PARITY_DISABLE && c->stop_bits == UART_STOP_BITS_1 &&
           c->flow_ctrl == UART_HW_FLOWCTRL_DISABLE && c->source_clk == UART_SCLK_DEFAULT);
    return ESP_OK;
}
static esp_err_t uart_set_pin(int port, int tx, int pin, int rts, int cts) {
    assert(port == 1 && pin == 12 && tx == -1 && rts == -1 && cts == -1);
    return ESP_OK;
}
#define uart_set_rx_full_threshold(p,n) (assert((p) == 1 && (n) == 8), ESP_OK)
#define uart_set_rx_timeout(p,n) (assert((p) == 1 && (n) == 2), ESP_OK)
#define xQueueReset(q) (assert((q) == notices), queued = 0, pdPASS)
#define uxQueueMessagesWaiting(q) (assert((q) == notices), queued)
static int xQueueReceive(QueueHandle_t q, uart_event_t *out, unsigned wait) {
    assert(q == notices && !wait && queued);
    *out = q[0];
    memmove(q, q + 1, --queued * sizeof(*q));
    return pdTRUE;
}
static esp_err_t uart_flush_input(int port) {
    assert(port == 1 && !deleted);
    rx_len = 0;
    return fail_flush ? ESP_FAIL : ESP_OK;
}
static int uart_read_bytes(int port, void *data, unsigned cap, unsigned wait) {
    assert(port == 1 && !deleted && !wait && cap == 32);
    ++polls;
    if (fail_read) return -1;
    unsigned n = rx_len < cap ? rx_len : cap;
    memcpy(data, rx, n);
    memmove(rx, rx + n, rx_len -= n);
    if (inject) {
        inject = false;
        rx[rx_len++] = 0xf8;
        notices[queued++].type = UART_DATA;
        schedule_relay();
    }
    return (int)n;
}
static esp_err_t uart_driver_delete(int port) {
    assert(port == 1 && !fail_install && !deleted++);
    return fail_delete ? ESP_FAIL : ESP_OK;
}
