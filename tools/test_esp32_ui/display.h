/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_DISPLAY_H
#define TEST_UI_DISPLAY_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "polyfills.h"
#define H_RES 1024
#define V_RES 600
typedef struct { int unused; } lv_display_t;
typedef struct { int unused; } lv_indev_t;
typedef struct { int unused; } lv_timer_t;
typedef struct {
    struct { int32_t x, y; } point;
    int state;
    bool continue_reading;
} lv_indev_data_t;
enum { LV_INDEV_TYPE_POINTER, LV_INDEV_STATE_RELEASED, LV_INDEV_STATE_PRESSED };
#define LV_NO_TIMER_READY UINT32_MAX
bool display_init(void);
void display_teardown(void);
#ifdef MODULA_DIRECT_PSRAM
int display_scanout_failed(void);
#endif
void run_esp32s3_display(void *startup_task);
void lv_init(void);
void lv_deinit(void);
void lv_tick_set_cb(uint32_t (*cb)(void));
lv_display_t *display_create_lvgl(void);
lv_indev_t *lv_indev_create(void);
void lv_indev_reset(lv_indev_t *input, void *obj);
void lv_indev_set_type(lv_indev_t *input, int type);
void lv_indev_set_display(lv_indev_t *input, lv_display_t *display);
void lv_indev_set_read_cb(lv_indev_t *input, void (*cb)(lv_indev_t *, lv_indev_data_t *));
lv_timer_t *lv_indev_get_read_timer(lv_indev_t *input);
void lv_timer_ready(lv_timer_t *timer);
uint32_t lv_timer_handler(void);
#endif
