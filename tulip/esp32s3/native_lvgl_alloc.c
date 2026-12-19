/* SPDX-License-Identifier: MIT */
#include "stdlib/lv_mem.h"
#include "esp_heap_caps.h"

#if LV_USE_STDLIB_MALLOC != LV_STDLIB_CUSTOM || LV_ENABLE_GLOBAL_CUSTOM
#error "Build the ESP32 LVGL allocator with native_lvgl_conf.h"
#endif

// The existing capability heap owns allocation lifetime and synchronization.
// LVGL allocations use byte-addressable PSRAM, with no internal-RAM fallback.
#define LVGL_HEAP_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

void lv_mem_init(void) {
}

void lv_mem_deinit(void) {
}

void *lv_malloc_core(size_t size) {
    return heap_caps_malloc(size, LVGL_HEAP_CAPS);
}

void *lv_realloc_core(void *ptr, size_t new_size) {
    return heap_caps_realloc(ptr, new_size, LVGL_HEAP_CAPS);
}

void lv_free_core(void *ptr) {
    heap_caps_free(ptr);
}

// Like the existing C library backend, no separate LVGL pools or allocator
// monitoring are provided. lv_mem_monitor() initializes the result to zero.
lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes) {
    (void)mem;
    (void)bytes;
    return NULL;
}

void lv_mem_remove_pool(lv_mem_pool_t pool) {
    (void)pool;
}

void lv_mem_monitor_core(lv_mem_monitor_t *mon) {
    (void)mon;
}

lv_result_t lv_mem_test_core(void) {
    return LV_RESULT_OK;
}
