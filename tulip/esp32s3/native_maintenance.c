/* SPDX-License-Identifier: MIT */
#include "native_maintenance.h"
#include "maintenance_image.h"
#include "native_ui.h"
#include "bootloader_random.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/semphr.h"
#include "mbedtls/sha256.h"
#include <stdio.h>

#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE || CONFIG_ESP_PHY_CALIBRATION_AND_DATA_STORAGE || CONFIG_ESP_WIFI_NVS_ENABLED
#error "Maintenance needs rollback and volatile RF/Wi-Fi state"
#endif

const char modula_maintenance_marker[] __attribute__((section(".rodata_custom_desc"))) =
    R11_MAINTENANCE_ID;

#define AP_NAME "MODULA-MAINT"
static char message[240];
static SemaphoreHandle_t received;
static uint8_t *image;
static size_t image_size;

const char *maintenance_message(void) {
    return message[0] ? message : NULL;
}

/* Only the HTTP task receives. No flash access until the server has stopped.
 * A single POST consumes the session, even on rejection. */
static esp_err_t upload(httpd_req_t *req) {
    static bool attempted;
    if (attempted) return ESP_FAIL;
    attempted = true;
    const size_t size = req->content_len;
    char type[32];
    uint8_t digest[32];
    if (!maintenance_size(size) ||
        httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        strcmp(type, "application/octet-stream") ||
        httpd_req_get_hdr_value_len(req, "Transfer-Encoding")) goto reject;

    image = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!image) goto reject;
    for (size_t offset = 0; offset < size;) {
        size_t left = size - offset;
        int n = httpd_req_recv(req, (char *)image + offset, left < 4096 ? left : 4096);
        if (n <= 0 || (size_t)n > left) goto reject;
        offset += n;
    }
    if (!maintenance_image(image, size) ||
        mbedtls_sha256(image, size - 32, digest, 0) ||
        memcmp(digest, image + size - 32, 32)) goto reject;

    httpd_resp_set_status(req, "202 Accepted");
    httpd_resp_set_hdr(req, "Connection", "close");
    if (httpd_resp_sendstr(req, "Received. Keep power connected until NOJU restarts.\n") == ESP_OK)
        image_size = size;
    xSemaphoreGive(received);
    return ESP_OK;
reject:
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Upload rejected");
    xSemaphoreGive(received);
    return ESP_FAIL;
}

static bool start_ap(void) {
    wifi_config_t config = { .ap = {
        .ssid = AP_NAME, .channel = 1, .max_connection = 1, .authmode = WIFI_AUTH_WPA2_PSK
    }};
    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    bootloader_random_enable();
    esp_fill_random(config.ap.password, 16);
    bootloader_random_disable();
    for (unsigned i = 0; i < 16; ++i)
        config.ap.password[i] = alphabet[config.ap.password[i] & 31];

    if (esp_netif_init() != ESP_OK) return false;
    esp_netif_t *ap = esp_netif_create_default_wifi_ap();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    esp_netif_ip_info_t ip;
    if (!ap || esp_wifi_init(&init) != ESP_OK ||
        esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
        esp_wifi_set_mode(WIFI_MODE_AP) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_AP, &config) != ESP_OK ||
        esp_wifi_start() != ESP_OK || esp_netif_get_ip_info(ap, &ip) != ESP_OK) return false;

    snprintf(message, sizeof(message),
             "MODULA   /   R11 MAINTENANCE\n\nWi-Fi    " AP_NAME "\nPassword    %s\n"
             "POST    http://" IPSTR "/update\n\n3 minutes   /   Keep power connected until restart",
             (char *)config.ap.password, IP2STR(&ip.ip));
    return true;
}

static bool install(const esp_partition_t *slot) {
    esp_ota_handle_t handle;
    if (esp_ota_begin(slot, image_size, &handle) != ESP_OK) return false;
    /* Flash operations may disable external RAM access. */
    uint8_t chunk[4096];
    for (size_t offset = 0; offset < image_size;) {
        size_t n = image_size - offset;
        if (n > sizeof(chunk)) n = sizeof(chunk);
        memcpy(chunk, image + offset, n);
        if (esp_ota_write(handle, chunk, n) != ESP_OK) {
            esp_ota_abort(handle);
            return false;
        }
        offset += n;
    }
    uint8_t digest[32];
    return esp_ota_end(handle) == ESP_OK &&
           esp_partition_get_sha256(slot, digest) == ESP_OK &&
           !memcmp(digest, image + image_size - 32, 32) &&
           esp_ota_set_boot_partition(slot) == ESP_OK;
}

static bool maintenance(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running || running != esp_ota_get_boot_partition()) return false;
    const esp_partition_t *slot = esp_ota_get_next_update_partition(running);
    if (!slot || slot->size != R11_SLOT_BYTES || running->size != R11_SLOT_BYTES ||
        !((running->address == 0x10000 && slot->address == 0x3a0000) ||
          (running->address == 0x3a0000 && slot->address == 0x10000))) return false;

    received = xSemaphoreCreateBinary();
    bool quiesced;
    if (!received || !start_ap() || native_ui_startup(&quiesced) != ESP_OK) return false;
    httpd_handle_t server;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.max_open_sockets = 2;
    cfg.lru_purge_enable = true;
    const httpd_uri_t route = {.uri = "/update", .method = HTTP_POST, .handler = upload};
    if (httpd_start(&server, &cfg) != ESP_OK ||
        httpd_register_uri_handler(server, &route) != ESP_OK ||
        xSemaphoreTake(received, pdMS_TO_TICKS(180000)) != pdTRUE) return false;
    if (httpd_stop(server) != ESP_OK) return false;
    // Give the final TCP response a chance to leave the AP.
    vTaskDelay(pdMS_TO_TICKS(200));
    if (esp_wifi_stop() != ESP_OK || !image_size || native_ui_fault() != ESP_OK ||
        !native_ui_shutdown()) return false;
    return install(slot);
}

static bool requested(void) {
    /* BOOT must be pressed after the ROM has sampled the strap. Do not
     * intercept software resets, watchdog recovery or an unconfirmed trial. */
    if (esp_reset_reason() != ESP_RST_POWERON) return false;
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (!running || esp_ota_get_state_partition(running, &state) != ESP_OK ||
        state != ESP_OTA_IMG_VALID || gpio_input_enable(GPIO_NUM_0) != ESP_OK) return false;
    vTaskDelay(pdMS_TO_TICKS(650));
    for (int i = 0; i < 5; ++i) {
        if (gpio_get_level(GPIO_NUM_0)) return false;
        vTaskDelay(pdMS_TO_TICKS(40));
    }
    return true;
}

void maintenance_at_boot(void) {
    if (!requested()) return;
    bool ok = maintenance();
    printf("R11 maintenance: %s\n", ok ? "trial selected" : "no update");
    esp_restart();
}
