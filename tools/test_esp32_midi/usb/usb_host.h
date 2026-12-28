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
       ESP_ERR_TIMEOUT, ESP_ERR_NOT_FINISHED, USB_HOST_LIB_EVENT_FLAGS_ALL_FREE,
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
#define usb_host_client_deregister(c) ESP_OK
#define usb_host_device_free_all() ESP_OK
#define usb_host_uninstall() ESP_OK
#define usb_host_lib_handle_events(t, p) ((void)(p), (int)ESP_ERR_TIMEOUT)
#define usb_host_client_handle_events(c, t) ESP_OK
#define xTaskCreatePinnedToCore(f, ...) ((void)(f), pdPASS)
#define vTaskDelete(t) ((void)0)
