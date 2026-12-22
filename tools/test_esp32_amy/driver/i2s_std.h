/* SPDX-License-Identifier: MIT */
#ifndef TEST_AMY_I2S_STD_H
#define TEST_AMY_I2S_STD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
typedef struct mock_channel *i2s_chan_handle_t;
enum {
    I2S_NUM_AUTO = -1, I2S_ROLE_MASTER = 1, I2S_DATA_BIT_WIDTH_32BIT = 32,
    I2S_SLOT_MODE_STEREO = 2, I2S_GPIO_UNUSED = -1
};
typedef struct {
    int id, role;
    unsigned dma_desc_num, dma_frame_num;
    bool auto_clear_after_cb, auto_clear_before_cb;
} i2s_chan_config_t;
typedef struct {
    struct { unsigned sample_rate_hz; } clk_cfg;
    struct { unsigned data_bit_width, slot_mode; bool philips; } slot_cfg;
    struct {
        int mclk, bclk, ws, dout, din;
        struct { bool mclk_inv, bclk_inv, ws_inv; } invert_flags;
    } gpio_cfg;
} i2s_std_config_t;
#define I2S_CHANNEL_DEFAULT_CONFIG(id_, role_) { .id = (id_), .role = (role_) }
#define I2S_STD_CLK_DEFAULT_CONFIG(rate_) { .sample_rate_hz = (rate_) }
#define I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(width_, mode_) \
    { .data_bit_width = (width_), .slot_mode = (mode_), .philips = true }
esp_err_t i2s_new_channel(const i2s_chan_config_t *config, i2s_chan_handle_t *tx,
                         i2s_chan_handle_t *rx);
esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t channel, const i2s_std_config_t *config);
esp_err_t i2s_channel_enable(i2s_chan_handle_t channel);
esp_err_t i2s_channel_disable(i2s_chan_handle_t channel);
esp_err_t i2s_del_channel(i2s_chan_handle_t channel);
esp_err_t i2s_channel_write(i2s_chan_handle_t channel, const void *buffer,
                            size_t size, size_t *written, uint32_t timeout_ms);
esp_err_t i2s_channel_read(i2s_chan_handle_t channel, void *buffer,
                           size_t size, size_t *read, uint32_t timeout_ms);
#endif
