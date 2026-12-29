/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_LCD_PANEL_IO_H
#define TEST_UI_LCD_PANEL_IO_H
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
typedef struct mock_io *esp_lcd_panel_io_handle_t;
typedef void *esp_lcd_i2c_bus_handle_t;
typedef struct {
    uint32_t dev_addr, control_phase_bytes, dc_bit_offset, lcd_cmd_bits;
    struct { unsigned disable_control_phase : 1; } flags;
} esp_lcd_panel_io_i2c_config_t;
esp_err_t esp_lcd_new_panel_io_i2c(esp_lcd_i2c_bus_handle_t bus,
                                  const esp_lcd_panel_io_i2c_config_t *config,
                                  esp_lcd_panel_io_handle_t *io);
esp_err_t esp_lcd_panel_io_rx_param(esp_lcd_panel_io_handle_t io, int cmd, void *data, size_t size);
esp_err_t esp_lcd_panel_io_del(esp_lcd_panel_io_handle_t io);
#endif
