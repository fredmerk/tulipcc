/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_GPIO_H
#define TEST_UI_GPIO_H
#include <stdint.h>
#include "esp_err.h"
typedef int gpio_num_t;
enum { GPIO_MODE_OUTPUT = 1, GPIO_PULLUP_DISABLE = 0 };
#define BIT64(n) (UINT64_C(1) << (n))
typedef struct {
    int mode;
    uint64_t pin_bit_mask;
} gpio_config_t;
esp_err_t gpio_config(const gpio_config_t *config);
esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level);
#endif
