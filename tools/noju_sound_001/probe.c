/* SPDX-License-Identifier: MIT */
// Volatile lab builds only. Read counters after joining both AMY tasks.
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "amy.h"
#include <stdio.h>

typedef struct {
    unsigned n, longest, late;
    uint64_t sum;
} timing;
static timing whole, render[2];
static unsigned gate, start, cpu[2], window, internal, external, notes;
static bool recording, complete;

static void add(timing *t, unsigned us) {
    ++t->n;
    t->sum += us;
    if (us > t->longest) t->longest = us;
    t->late += us > AMY_BLOCK_US;
}

// Control owner only. Snapshot scheduled task time outside the render path.
static unsigned runtime(const char *name) {
    TaskHandle_t handle = xTaskGetHandle(name);
    configASSERT(handle);
    TaskStatus_t info;
    vTaskGetInfo(handle, &info, pdFALSE, eInvalid);
    return info.ulRunTimeCounter;
}

void sound_probe_midi(const uint8_t *msg) {
    if (complete) return;
    if (msg[0] == 0x90 && msg[2]) {
        if (++notes != 6) return;
        internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        external = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        cpu[0] = runtime(AMY_RENDER_TASK_NAME);
        cpu[1] = runtime(AMY_FILL_BUFFER_TASK_NAME);
        window = esp_timer_get_time();
        __atomic_store_n(&gate, 1, __ATOMIC_RELEASE);
    } else if (notes >= 6 && (msg[0] == 0x80 || msg[0] == 0x90)) {
        __atomic_store_n(&gate, 0, __ATOMIC_RELEASE);
        window = (unsigned)esp_timer_get_time() - window;
        cpu[0] = runtime(AMY_RENDER_TASK_NAME) - cpu[0];
        cpu[1] = runtime(AMY_FILL_BUFFER_TASK_NAME) - cpu[1];
        complete = true;
    }
}

void __real_amy_execute_deltas(void);
void __wrap_amy_execute_deltas(void) {
    recording = __atomic_load_n(&gate, __ATOMIC_ACQUIRE);
    if (recording) start = esp_timer_get_time();
    __real_amy_execute_deltas();
}

void __real_amy_render(uint16_t a, uint16_t b, uint8_t core);
void __wrap_amy_render(uint16_t a, uint16_t b, uint8_t core) {
    unsigned before = esp_timer_get_time();
    __real_amy_render(a, b, core);
    // The fill task signals this block and waits for both halves before mixing.
    if (recording) add(&render[xPortGetCoreID()], (unsigned)esp_timer_get_time() - before);
}

int16_t *__real_amy_fill_buffer(void);
int16_t *__wrap_amy_fill_buffer(void) {
    int16_t *out = __real_amy_fill_buffer();
    if (recording) add(&whole, (unsigned)esp_timer_get_time() - start);
    return out;
}

static void report(const char *name, timing t) {
    // R11 newlib-nano does not support %llu. Reject an out-of-range capture.
    if (t.sum > UINT32_MAX) {
        printf("Sound %s invalid sum\n", name);
        return;
    }
    printf("Sound %s n=%u sum_us=%u max_us=%u late=%u\n", name, t.n,
           (unsigned)t.sum, t.longest, t.late);
}

void sound_probe_report(void) {
    printf("Sound %s complete=%d notes=%u window_us=%u cpu0=%u cpu1=%u internal=%u psram=%u period_us=%u\n",
           NOJU_SOUND_TRIAL, complete, notes, window, cpu[0], cpu[1], internal, external, (unsigned)AMY_BLOCK_US);
    report("block", whole);
    report("core0", render[0]);
    report("core1", render[1]);
}
