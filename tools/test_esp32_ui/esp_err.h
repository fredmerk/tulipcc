/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_ESP_ERR_H
#define TEST_UI_ESP_ERR_H
#include <assert.h>
typedef int esp_err_t;
enum {
    ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_NO_MEM = 0x101,
    ESP_ERR_INVALID_STATE = 0x103, ESP_ERR_TIMEOUT = 0x107, ESP_ERR_NOT_FINISHED = 0x10c
};
#define ESP_ERROR_CHECK(expression) do { assert((expression) == ESP_OK); } while (0)
#endif
