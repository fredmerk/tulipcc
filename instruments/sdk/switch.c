/* SPDX-License-Identifier: MIT */
#include "switch.h"
#include <string.h>

bool mx_admit(const mx_switch *s, uint32_t epoch) {
    return s->mode == MX_PLAY && s->epoch == epoch;
}

static void cancel(mx_switch *s) {
    memset(s->pending, 0, sizeof(s->pending));
    s->confirming = false;
}

void mx_route(mx_switch *s, unsigned source, unsigned channel) {
    cancel(s);
    s->source = source;
    s->channel = channel;
    s->epoch++;
}

static bool enter(mx_switch *s) {
    if (s->mode != MX_PLAY || s->writing) return false;
    s->mode = MX_DRAIN;
    s->epoch++;
    cancel(s);
    if (!s->ops->quiesce(s->ctx) || !s->ops->release(s->ctx)) {
        s->mode = MX_RETAINED;
        return false;
    }
    s->mode = MX_MAINTENANCE;
    return true;
}

static bool resume(mx_switch *s, unsigned bank, unsigned program) {
    s->mode = MX_STARTING;
    mx_start result = s->ops->start(s->ctx, bank, program);
    bool requested = result == MX_STARTED;
    if (result == MX_REFUSED && bank != s->bank && s->ops->available(s->ctx, s->bank))
        result = s->ops->start(s->ctx, s->bank, MX_LOCAL);
    if (requested) s->bank = bank;
    s->epoch++;
    s->mode = result == MX_STARTED ? MX_PLAY :
              result == MX_REFUSED ? MX_MAINTENANCE : MX_RETAINED;
    return requested;
}

bool mx_select(mx_switch *s, unsigned bank, unsigned program) {
    if (s->mode != MX_PLAY || s->writing || program > MX_LOCAL) return false;
    cancel(s);
    if (!bank || bank > 32 || !s->ops->available(s->ctx, bank)) return false;
    if (bank == s->bank) return program == MX_LOCAL || s->ops->recall(s->ctx, program);
    return enter(s) && resume(s, bank, program);
}

bool mx_midi(mx_switch *s, uint32_t epoch, unsigned source, const uint8_t *b, unsigned n) {
    if (!mx_admit(s, epoch) || !source || s->source != source || !b || n < 2 || b[1] > 127)
        return false;
    unsigned ch = b[0] & 15, status = b[0] & 240;
    if (s->channel && ch + 1 != s->channel) return false;
    if (status == 0xb0 && n == 3 && b[2] <= 127) {
        if (b[1] == 0) {
            s->pending[ch] = 1;
            s->msb[ch] = b[2];
        } else if (b[1] == 32) {
            s->pending[ch] |= 2;
            s->lsb[ch] = b[2];
        } else return false;
        return true;
    }
    if (status != 0xc0 || n != 2) return false;
    unsigned bank = s->bank;
    if (s->pending[ch]) {
        bool valid = s->pending[ch] == 3 && !s->msb[ch] && s->lsb[ch] < 32;
        s->pending[ch] = 0;
        if (!valid) return false;
        bank = s->lsb[ch] + 1;
    }
    /* Live PC consumes this channel only. Other Omni latches survive. */
    if (bank == s->bank)
        return !s->writing && s->ops->recall(s->ctx, b[1]);
    return mx_select(s, bank, b[1]);
}

bool mx_gear_release(mx_switch *s, uint32_t held_ms, bool cancelled) {
    s->confirming = s->mode == MX_PLAY && !cancelled && held_ms >= 2000;
    return s->confirming;
}

bool mx_confirm(mx_switch *s, bool proceed) {
    bool armed = s->confirming;
    s->confirming = false;
    return armed && proceed && enter(s);
}

bool mx_exit(mx_switch *s) {
    if (s->mode != MX_MAINTENANCE || s->writing) return false;
    if (s->bank && s->ops->available(s->ctx, s->bank) && resume(s, s->bank, MX_LOCAL))
        return true;
    for (unsigned bank = 1; bank <= 32 && s->mode == MX_MAINTENANCE; bank++) {
        if (bank != s->bank && s->ops->available(s->ctx, bank) && resume(s, bank, MX_LOCAL))
            return true;
    }
    return false;
}
