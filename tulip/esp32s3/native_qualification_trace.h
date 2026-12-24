/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NATIVE_QUALIFICATION_TRACE_H
#define MODULA_NATIVE_QUALIFICATION_TRACE_H

#include <stdint.h>
#include "esp_cpu.h"

typedef struct {
    unsigned count;
    unsigned peak;
} qualification_timing;

extern const void *volatile qualification_cache_lock[2];
extern uint32_t qualification_mask_start[2];
extern qualification_timing qualification_mask[2];
extern qualification_timing qualification_i2s_clear;
extern qualification_timing qualification_i2s_irq_gap;
extern uint32_t qualification_i2s_last_irq;

static inline __attribute__((always_inline)) void qualification_record(qualification_timing *stats,
                                                                       uint32_t elapsed) {
    if (elapsed > __atomic_load_n(&stats->peak, __ATOMIC_RELAXED)) {
        __atomic_store_n(&stats->peak, elapsed, __ATOMIC_RELAXED);
    }
    unsigned count = __atomic_load_n(&stats->count, __ATOMIC_RELAXED);
    __atomic_store_n(&stats->count, count + 1, __ATOMIC_RELAXED);
}

#endif
