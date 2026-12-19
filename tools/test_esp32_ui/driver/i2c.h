/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_I2C_H
#define TEST_UI_I2C_H
#include <stddef.h>
#include "driver/gpio.h"
enum { I2C_NUM_0 = 0, I2C_MODE_MASTER = 1 };
typedef struct {
    int mode, sda_io_num, scl_io_num, sda_pullup_en, scl_pullup_en;
    struct { uint32_t clk_speed; } master;
} i2c_config_t;
esp_err_t i2c_param_config(int port, const i2c_config_t *config);
esp_err_t i2c_driver_install(int port, int mode, size_t rx, size_t tx, int flags);
esp_err_t i2c_driver_delete(int port);
#endif
