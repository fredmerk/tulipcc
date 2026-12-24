/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NATIVE_DISPLAY_REFILL_H
#define MODULA_NATIVE_DISPLAY_REFILL_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t count;
    uint32_t total_us;
    uint32_t max_us;
    uint32_t invalid;
} native_refill_stats;

void native_display_refill(void *buffer, int pos_px, int len_bytes, void *user_ctx);
bool native_display_refill_snapshot(native_refill_stats *stats);

#endif
