/* SPDX-License-Identifier: MIT */
#include "module_v1.h"

typedef struct {
    uint32_t active;
    uint32_t level;
#ifdef TEMPLATE_TRANSPOSE
    uint32_t transpose;
#endif
} template_state;

MODULA_EXPORT int32_t modula_instrument_v1(const modula_host_v1 *host, void *storage,
                                          uint32_t operation, uint32_t value, uint32_t velocity)
{
    if (!host || host->abi != MODULA_ABI_V1 || host->bytes < sizeof(*host) ||
        !host->open_voice || !host->set_level || !host->note || !host->close)
        return -1;
    if (operation == MODULA_MODULE_PROBE) return sizeof(template_state);
    if (!storage) return -1;
    template_state *state = storage;
    if (operation == MODULA_MODULE_START) {
        if (state->active || host->open_voice(host->context, MODULA_WAVE_SINE, 500) != 0) return -1;
        state->active = 1;
        state->level = 500;
        return 0;
    }
    if (!state->active) return -1;
    if (operation == MODULA_MODULE_LEVEL) {
        if (value > 1000 || host->set_level(host->context, value) != 0) return -1;
        state->level = value;
        return 0;
    }
#ifdef TEMPLATE_TRANSPOSE
    if (operation == MODULA_MODULE_PARAMETER) {
        if (value > 12) return -1;
        state->transpose = value;
        return 0;
    }
#endif
    if (operation == MODULA_MODULE_NOTE) {
#ifdef TEMPLATE_TRANSPOSE
        if (value > 127 - state->transpose) return -1;
        value += state->transpose;
#endif
        if (value > 127 || velocity > 127) return -1;
        return host->note(host->context, value, velocity);
    }
    if (operation == MODULA_MODULE_STOP) {
        if (host->close(host->context) != 0) return -1;
        state->active = 0;
        return 0;
    }
    return -1;
}
