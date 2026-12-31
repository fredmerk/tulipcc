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
typedef struct {
    timing whole, render[2];
    unsigned cpu[2], window, internal, external, notes;
    bool complete;
#ifdef MODULA_LIVE_TRIAL
    unsigned noise[2], filters[2], work[2], signal[2], tail, peak;
#endif
} capture;
static capture runs[3];
static unsigned gate, start, current;
static capture *recording;
#ifdef MODULA_LIVE_TRIAL
void sound_probe_next(void) { ++current; }
void sound_probe_tail(bool enable) {
    __atomic_store_n(&gate, enable ? 4 + current : 0, __ATOMIC_RELEASE);
}
SAMPLE __real_render_noise(SAMPLE *, uint16_t);
SAMPLE __wrap_render_noise(SAMPLE *buf, uint16_t osc) {
    if (recording) ++recording->noise[xPortGetCoreID()];
    return __real_render_noise(buf, osc);
}
SAMPLE __real_filter_process(SAMPLE *, uint16_t, SAMPLE);
SAMPLE __wrap_filter_process(SAMPLE *buf, uint16_t osc, SAMPLE max) {
    // Mirror AMY a3bd14b6's zero-input/empty-delay early return.
    bool active = max != 0;
    if (recording && synth[osc]->wave == NOISE && !active) {
        for (unsigned i = 0; i < 2 * FILT_NUM_DELAYS; ++i)
            active |= synth[osc]->filter_delay[i] != 0;
    }
    SAMPLE result = __real_filter_process(buf, osc, max);
    if (recording && synth[osc]->wave == NOISE) {
        unsigned core = xPortGetCoreID();
        ++recording->filters[core];
        recording->work[core] += active;
        if (result != 0) ++recording->signal[core];
    }
    return result;
}
static capture *tail;
#endif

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
    capture *c = &runs[current];
    if (c->complete) return;
    if (msg[0] == 0x90 && msg[2]) {
        if (++c->notes != 6) return;
        c->internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        c->external = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        c->cpu[0] = runtime(AMY_RENDER_TASK_NAME);
        c->cpu[1] = runtime(AMY_FILL_BUFFER_TASK_NAME);
        c->window = esp_timer_get_time();
        __atomic_store_n(&gate, current + 1, __ATOMIC_RELEASE);
    } else if (c->notes >= 6 && (msg[0] == 0x80 || msg[0] == 0x90)) {
        __atomic_store_n(&gate, 0, __ATOMIC_RELEASE);
        c->window = (unsigned)esp_timer_get_time() - c->window;
        c->cpu[0] = runtime(AMY_RENDER_TASK_NAME) - c->cpu[0];
        c->cpu[1] = runtime(AMY_FILL_BUFFER_TASK_NAME) - c->cpu[1];
        c->complete = true;
    }
}

void __real_amy_execute_deltas(void);
void __wrap_amy_execute_deltas(void) {
    unsigned phase = __atomic_load_n(&gate, __ATOMIC_ACQUIRE);
    recording = phase && phase <= 3 ? &runs[phase - 1] : NULL;
#ifdef MODULA_LIVE_TRIAL
    tail = phase >= 4 ? &runs[phase - 4] : NULL;
#endif
    if (recording) start = esp_timer_get_time();
    __real_amy_execute_deltas();
}

void __real_amy_render(uint16_t a, uint16_t b, uint8_t core);
void __wrap_amy_render(uint16_t a, uint16_t b, uint8_t core) {
    unsigned before = esp_timer_get_time();
    __real_amy_render(a, b, core);
    // The fill task signals this block and waits for both halves before mixing.
    if (recording) add(&recording->render[xPortGetCoreID()], (unsigned)esp_timer_get_time() - before);
}

int16_t *__real_amy_fill_buffer(void);
int16_t *__wrap_amy_fill_buffer(void) {
    int16_t *out = __real_amy_fill_buffer();
    if (recording) add(&recording->whole, (unsigned)esp_timer_get_time() - start);
#ifdef MODULA_LIVE_TRIAL
    if (tail && out) {
        ++tail->tail;
        for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i) {
            unsigned v = out[i] < 0 ? -out[i] : out[i];
            if (v > tail->peak) tail->peak = v;
        }
    }
#endif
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

static void summary(const char *name, capture *c) {
    printf("Sound %s complete=%d notes=%u window_us=%u cpu0=%u cpu1=%u internal=%u psram=%u period_us=%u\n",
           name, c->complete, c->notes, c->window, c->cpu[0], c->cpu[1], c->internal, c->external, (unsigned)AMY_BLOCK_US);
    report("block", c->whole);
    report("core0", c->render[0]);
    report("core1", c->render[1]);
}

void sound_probe_report(void) {
#ifdef MODULA_LIVE_TRIAL
    printf("Sound diagnostic complete=%u window_us=%u blocks=%u late=%u tail=%u peak=%u\n",
           runs[0].complete, runs[0].window, runs[0].whole.n, runs[0].whole.late,
           runs[0].tail, runs[0].peak);
    for (unsigned i = 0; i < 2; ++i) {
        capture *c = &runs[i + 1];
        summary(i ? "ZERO" : "LIVE", c);
        printf("Sound check noise=%u filter=%u work=%u signal=%u tail=%u peak=%u\n",
               c->noise[0]+c->noise[1], c->filters[0]+c->filters[1],
               c->work[0]+c->work[1], c->signal[0]+c->signal[1], c->tail, c->peak);
    }
#else
    summary(NOJU_SOUND_TRIAL, runs);
#endif
}
