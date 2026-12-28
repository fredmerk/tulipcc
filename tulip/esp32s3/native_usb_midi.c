/* SPDX-License-Identifier: MIT */

#include <stdio.h>
#include "native_play.h"
#include "native_usb_packets.h"
#include "native_midi_ingress.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "usb/usb_host.h"
#include "esp_intr_alloc.h"

/* One task pumps both nonblocking event handlers. No synchronous control
 * transfers. The callback returns the sole IN buffer before any release. */
static usb_host_client_handle_t client;
static usb_device_handle_t device;
static usb_transfer_t *transfer;
static midi_endpoint ep;
static bool claimed, in_flight, flushing, closing, gone, failed;
static uint32_t submitted;
static uint8_t address;
static StaticSemaphore_t done_storage;
static SemaphoreHandle_t done;
static bool released;

static bool usb_ok(const char *step, esp_err_t result) {
    if (result == ESP_OK) return true;
    printf("Play USB failure step=%s result=%#x\n", step, (unsigned)result);
    return false;
}

static void event(const usb_host_client_event_msg_t *msg, void *arg) {
    (void)arg;
    if (msg->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        address = msg->new_dev.address;
    } else if (msg->event == USB_HOST_CLIENT_EVENT_DEV_GONE && msg->dev_gone.dev_hdl == device) {
        closing = gone = true;
        play_usb_present(false, false);
    }
}

static void receive(usb_transfer_t *t) {
    if (t != transfer || !in_flight) return;
    in_flight = false;
    play_command cmd = play_usb_command();
    if (flushing || closing || cmd.stop || cmd.hold || cmd.token != submitted) return;
    if (t->status != USB_TRANSFER_STATUS_COMPLETED) {
        closing = true;
        play_usb_present(false, false);
        return;
    }
    if (!submitted) return; // Drain unassigned input without admitting it.
    if (t->actual_num_bytes < 0 || t->actual_num_bytes > ep.size || t->actual_num_bytes % 4) {
        play_usb_loss(submitted, false);
        return;
    }
    bool accepted = false;
    for (int i = 0; i < t->actual_num_bytes; i += 4) {
        const uint8_t *packet = t->data_buffer + i;
        int n = midi_packet(packet);
        if (!n) continue;
        if (n < 0 || modula_midi_ingress_submit(MODULA_MIDI_USB, submitted, packet + 1, n)
                     != MODULA_MIDI_RX_ACCEPTED) {
            play_usb_loss(submitted, n > 0);
            return;
        }
        accepted = true;
    }
    if (accepted) play_usb_wake();
}

static bool open_input(void) {
    const usb_config_desc_t *config;
    usb_device_info_t info = {0};
    if (usb_host_device_open(client, address, &device) != ESP_OK ||
        usb_host_device_info(device, &info) != ESP_OK || info.parent.dev_hdl || info.speed != USB_SPEED_FULL ||
        usb_host_get_active_config_descriptor(device, &config) != ESP_OK ||
        config->wTotalLength > CONFIG_USB_HOST_CONTROL_TRANSFER_MAX_SIZE ||
        !midi_descriptor((const uint8_t *)config, config->wTotalLength, &ep) ||
        usb_host_interface_claim(client, device, ep.number, 0) != ESP_OK) return false;
    claimed = true;
    if (usb_host_transfer_alloc(ep.size, 0, &transfer) != ESP_OK) return false;
    transfer->device_handle = device;
    transfer->bEndpointAddress = ep.endpoint;
    transfer->num_bytes = ep.size;
    transfer->callback = receive;
    return true;
}

static bool retire(void) {
    if (transfer && !usb_ok("transfer_free", usb_host_transfer_free(transfer))) return false;
    transfer = NULL;
    if (claimed && !usb_ok("interface_release", usb_host_interface_release(client, device, ep.number))) return false;
    claimed = false;
    if (device && !usb_ok("device_close", usb_host_device_close(client, device))) return false;
    device = NULL;
    closing = gone = flushing = false;
    return true;
}

static bool service(play_command cmd) {
    if (cmd.hold) return true; // Wait for silence before retirement.
    if (cmd.stop) closing = true;
    if (in_flight) {
        if (!gone && !flushing && (closing || submitted != cmd.token)) {
            flushing = true;
            if (!usb_ok("endpoint_halt", usb_host_endpoint_halt(device, ep.endpoint)) ||
                !usb_ok("endpoint_flush", usb_host_endpoint_flush(device, ep.endpoint))) return false;
        }
        return true;
    }
    if (closing) return retire();
    if (flushing && !usb_ok("endpoint_clear", usb_host_endpoint_clear(device, ep.endpoint))) return false;
    flushing = false;
    bool fresh = false;
    if (address && !device) {
        fresh = open_input();
        address = 0;
        if (!fresh) return retire();
    }
    if (!transfer) return true;
    submitted = cmd.token;
    if (usb_host_transfer_submit(transfer) != ESP_OK) {
        closing = true;
        play_usb_present(false, false);
        return true;
    }
    in_flight = true;
    if (fresh) play_usb_present(true, false);
    if (submitted) play_usb_armed(submitted);
    return true;
}

static bool pump(void) {
    uint32_t flags = 0;
    esp_err_t r = usb_host_lib_handle_events(0, &flags);
    if (r != ESP_ERR_TIMEOUT && !usb_ok("lib_events", r)) return false;
    r = usb_host_client_handle_events(client, 1);
    return r == ESP_ERR_TIMEOUT || usb_ok("client_events", r);
}

static bool shutdown_host(void) {
    // The last client posts NO_CLIENTS even when there are no devices.
    uint32_t pending = 0;
    if (client) {
        if (!usb_ok("deregister", usb_host_client_deregister(client))) return false;
        client = NULL;
        pending = USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS;
    }
    esp_err_t r = usb_host_device_free_all();
    if (r == ESP_ERR_NOT_FINISHED) pending |= USB_HOST_LIB_EVENT_FLAGS_ALL_FREE;
    else if (!usb_ok("free_all", r)) return false;

    TickType_t start = xTaskGetTickCount();
    while (pending) {
        TickType_t elapsed = xTaskGetTickCount() - start;
        if (elapsed >= pdMS_TO_TICKS(500)) return usb_ok("drain_events", ESP_ERR_TIMEOUT);
        uint32_t flags = 0;
        r = usb_host_lib_handle_events(pdMS_TO_TICKS(500) - elapsed, &flags);
        if (!usb_ok("drain_events", r)) return false;
        pending &= ~flags;
    }
    return usb_ok("uninstall", usb_host_uninstall());
}

static void run(void *arg) {
    (void)arg;
    for (;;) {
        if (!pump()) break;
        play_command cmd = play_usb_command();
        if (!service(cmd)) break;
        if (cmd.stop && !cmd.hold && !device && !in_flight) {
            released = shutdown_host();
            break;
        }
    }
    if (!released) play_usb_present(false, true);
    xSemaphoreGive(done);
    vTaskDelete(NULL);
}

bool usb_midi_start(void) {
    usb_host_config_t host = {.intr_flags = ESP_INTR_FLAG_LEVEL1};
    usb_host_client_config_t config = {.max_num_event_msg = 5, .async.client_event_callback = event};
    if (usb_host_install(&host) != ESP_OK) return false;
    done = xSemaphoreCreateBinaryStatic(&done_storage);
    if (usb_host_client_register(&config, &client) == ESP_OK &&
        xTaskCreatePinnedToCore(run, "usb-midi", 4608, NULL, 3, NULL, 0) == pdPASS) return true;
    failed = !shutdown_host();
    done = NULL;
    return false;
}

bool play_usb_stop(void) {
    if (!done) return !failed;
    if (!xSemaphoreTake(done, pdMS_TO_TICKS(1500))) return usb_ok("task_wait", ESP_ERR_TIMEOUT);
    return released;
}
