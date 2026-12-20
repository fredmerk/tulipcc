/* SPDX-License-Identifier: MIT */
/* Standalone target-only fault test. Compile without flashing.
 * Uses the actual override component and never enables the I2S channel. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_pm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "i2s_private.h"

#if !CONFIG_PM_ENABLE
#error "The PM fault test requires CONFIG_PM_ENABLE"
#endif
#ifdef NDEBUG
#error "The fault test requires enabled assertions"
#endif

static unsigned fail_table;
static unsigned matched_tables;
static bool fail_pm;
static bool pm_injected;
static TaskHandle_t injection_owner;

static bool is_injection_owner(void) {
    TaskHandle_t owner = __atomic_load_n(&injection_owner, __ATOMIC_ACQUIRE);
    return owner && xTaskGetCurrentTaskHandle() == owner;
}

void *__real_heap_caps_calloc(size_t n, size_t size, uint32_t caps);
void *__wrap_heap_caps_calloc(size_t n, size_t size, uint32_t caps) {
    // The two pointer arrays in the private allocator have identical
    // arguments on ESP32-S3. Only arm while calling that allocator directly.
    if (is_injection_owner() && fail_table &&
        n == 6 && size == sizeof(void *) &&
        caps == I2S_MEM_ALLOC_CAPS && ++matched_tables == fail_table) {
        fail_table = 0;
        return NULL;
    }
    return __real_heap_caps_calloc(n, size, caps);
}

esp_err_t __real_esp_pm_lock_create(esp_pm_lock_type_t type, int arg,
                                   const char *name, esp_pm_lock_handle_t *out);
esp_err_t __wrap_esp_pm_lock_create(esp_pm_lock_type_t type, int arg,
                                   const char *name, esp_pm_lock_handle_t *out) {
    if (is_injection_owner() && fail_pm &&
        name && !strcmp(name, "i2s_driver")) {
        fail_pm = false;
        pm_injected = true;
        return ESP_ERR_NO_MEM;
    }
    return __real_esp_pm_lock_create(type, arg, name, out);
}

static i2s_chan_handle_t new_tx(void) {
    i2s_chan_config_t config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    config.dma_desc_num = 6;
    config.dma_frame_num = 256;
    i2s_chan_handle_t tx = NULL;
    ESP_ERROR_CHECK(i2s_new_channel(&config, &tx, NULL));
    assert(tx);
    return tx;
}

static i2s_std_config_t r11_config(void) {
    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = 8,
            .ws = 2,
            .dout = 5,
            .din = I2S_GPIO_UNUSED,
        },
    };
    return config;
}

void app_main(void) {
    __atomic_store_n(&injection_owner, xTaskGetCurrentTaskHandle(), __ATOMIC_RELEASE);
    i2s_std_config_t config = r11_config();
    for (unsigned point = 1; point <= 2; ++point) {
        i2s_chan_handle_t tx = new_tx();
        matched_tables = 0;
        fail_table = point;
        assert(i2s_alloc_dma_desc(tx, 6, 2048) == ESP_ERR_NO_MEM);
        assert(!fail_table && matched_tables == point);
        assert(!tx->dma.desc && !tx->dma.bufs && !tx->dma.buf_size);
        ESP_ERROR_CHECK(i2s_free_dma_desc(tx));
        // Successful initialization after cleanup exercises the reset size.
        ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &config));
        ESP_ERROR_CHECK(i2s_del_channel(tx));
    }
    puts("Target DMA descriptor and buffer array fault cases passed");

    i2s_chan_handle_t tx = new_tx();
    fail_pm = true;
    assert(i2s_channel_init_std_mode(tx, &config) == ESP_ERR_NO_MEM);
    assert(pm_injected && !fail_pm && !tx->pm_lock);
    assert(tx->state == I2S_CHAN_STATE_REGISTER);
    // A bounded mutex take detects a retained lock without hanging the test.
    assert(xSemaphoreTake(tx->mutex, pdMS_TO_TICKS(100)) == pdTRUE);
    assert(xSemaphoreGive(tx->mutex) == pdTRUE);
    ESP_ERROR_CHECK(i2s_del_channel(tx));
    tx = new_tx();
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &config));
    ESP_ERROR_CHECK(i2s_del_channel(tx));
    puts("Target PM lock fault, mutex release and new-channel retry passed");
}
