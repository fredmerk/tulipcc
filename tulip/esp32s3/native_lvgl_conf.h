/* SPDX-License-Identifier: MIT */
#ifndef MODULA_ESP32_NATIVE_LVGL_CONF_H
#define MODULA_ESP32_NATIVE_LVGL_CONF_H

#if !defined(ESP_PLATFORM) || !defined(MODULA_NATIVE_LVGL)
#error "Select the ESP32 native LVGL profile explicitly"
#endif

// Reuse Windows' native global state and the existing Tulip LVGL settings.
#include "../../lv_binding_micropython_tulip/lv_conf.h"

// R11 enables PSRAM capability allocations, but not PSRAM for plain malloc.
// Select the native PSRAM allocator without changing either legacy profile.
#undef LV_USE_STDLIB_MALLOC
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CUSTOM

// The pinned engine has allocation paths that cannot safely unwind partial
// construction. Keep its assertions enabled and enter the SDK panic path
// instead of spinning indefinitely on the display core.
#undef LV_ASSERT_HANDLER_INCLUDE
#define LV_ASSERT_HANDLER_INCLUDE <stdlib.h>
#undef LV_ASSERT_HANDLER
#define LV_ASSERT_HANDLER abort();

#if LV_ENABLE_GLOBAL_CUSTOM || defined(LV_GC_INIT)
#error "The native LVGL profile must not use the MicroPython global state"
#endif
#if LV_COLOR_DEPTH != 8 || LV_DRAW_BUF_STRIDE_ALIGN != 1 || LV_DRAW_BUF_ALIGN != 4
#error "Preserve the existing Tulip display color and draw-buffer configuration"
#endif
#if LV_USE_OS != LV_OS_NONE || LV_DRAW_SW_DRAW_UNIT_CNT != 1 || LV_DEF_REFR_PERIOD != 33
#error "Preserve the existing LVGL execution and refresh configuration"
#endif

#endif
