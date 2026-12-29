/* SPDX-License-Identifier: MIT */
#pragma once
#include "esp_err.h"

typedef void *usb_host_client_handle_t, *usb_device_handle_t;
typedef struct { int speed; struct { void *dev_hdl; } parent; } usb_device_info_t;
typedef struct { uint8_t len, type; uint16_t wTotalLength; } usb_config_desc_t;
typedef struct {
    int event;
    struct { int address; } new_dev;
    struct { void *dev_hdl; } dev_gone;
} usb_host_client_event_msg_t;
typedef struct { int intr_flags; } usb_host_config_t;
typedef struct {
    int max_num_event_msg;
    struct { void (*client_event_callback)(const usb_host_client_event_msg_t *, void *); } async;
} usb_host_client_config_t;
typedef struct usb_transfer {
    void *device_handle;
    uint8_t bEndpointAddress;
    int num_bytes, actual_num_bytes, status;
    uint8_t data_buffer[64];
    void (*callback)(struct usb_transfer *);
} usb_transfer_t;

enum { USB_HOST_CLIENT_EVENT_NEW_DEV, USB_HOST_CLIENT_EVENT_DEV_GONE, USB_SPEED_FULL,
       ESP_ERR_TIMEOUT = 0x107, ESP_ERR_NOT_FINISHED = 0x10c,
       USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS = 1, USB_HOST_LIB_EVENT_FLAGS_ALL_FREE = 2,
       CONFIG_USB_HOST_CONTROL_TRANSFER_MAX_SIZE = 256, USB_TRANSFER_STATUS_COMPLETED = 0 };
static uint8_t descriptor[] = {9,2,25,0,1,1,0,128,50, 9,4,2,0,1,1,3,0,0, 7,5,129,2,64,0,0};
static usb_transfer_t buffer;
static bool fail_release;
static unsigned freed, flushed;
#define usb_host_install(h) ((void)(h), ESP_OK)
#define usb_host_client_register(c, p) ((void)(c), *(p) = &buffer, ESP_OK)
#define usb_host_device_open(c, a, p) (*(p) = &buffer, ESP_OK)
#define usb_host_device_info(d, i) ((i)->speed = USB_SPEED_FULL, ESP_OK)
#define usb_host_get_active_config_descriptor(d, p) (*(p) = (const void *)descriptor, ESP_OK)
#define usb_host_interface_claim(c, d, i, a) ESP_OK
#define usb_host_transfer_alloc(n, z, p) (*(p) = &buffer, ESP_OK)
#define usb_host_transfer_submit(t) ESP_OK
#define usb_host_endpoint_halt(d, e) ESP_OK
#define usb_host_endpoint_flush(d, e) (++flushed, ESP_OK)
#define usb_host_endpoint_clear(d, e) ESP_OK
#define usb_host_transfer_free(t) (++freed, ESP_OK)
#define usb_host_interface_release(c, d, i) (fail_release ? ESP_FAIL : ESP_OK)
#define usb_host_device_close(c, d) ESP_OK
/* IDF 5.4.1 keeps these flags pending until the library handler runs. */
static uint32_t lib_flags;
static unsigned deregistrations, uninstalls, pumps;
static esp_err_t free_result, uninstall_result;
static bool grouped, missing;
static esp_err_t usb_host_client_deregister(usb_host_client_handle_t c) {
    assert(c && ++deregistrations == 1);
    lib_flags |= USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS;
    return ESP_OK;
}
static esp_err_t usb_host_device_free_all(void) {
    if (grouped) lib_flags |= USB_HOST_LIB_EVENT_FLAGS_ALL_FREE;
    return free_result;
}
static esp_err_t usb_host_lib_handle_events(TickType_t ticks, uint32_t *flags) {
    if (deregistrations) {
        assert(ticks <= 500 && ++pumps <= 2);
        if (pumps == 2 && !missing && free_result == ESP_ERR_NOT_FINISHED)
            lib_flags |= USB_HOST_LIB_EVENT_FLAGS_ALL_FREE;
    }
    *flags = lib_flags;
    lib_flags = 0;
    return !ticks || *flags ? ESP_OK : ESP_ERR_TIMEOUT;
}
static esp_err_t usb_host_uninstall(void) {
    assert(++uninstalls == 1);
    if (lib_flags) uninstall_result = ESP_ERR_INVALID_STATE;
    return uninstall_result;
}
#define usb_host_client_handle_events(c, t) ESP_OK
#define xTaskCreatePinnedToCore(f, ...) ((void)(f), pdPASS)
#define vTaskDelete(t) ((void)0)
