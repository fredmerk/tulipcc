/* SPDX-License-Identifier: MIT */
#include "module_v1.h"
#ifdef MX_PANEL_CLIENT
#include "modula_ui/noju_view.h"
#include "modula_ui/header.h"
#include <ctype.h>
#endif
#define MODULA_SERVICE_CLIENT
#include "services.h"
#include "modula/noju_module.c"

#ifdef MODULA_PRODUCT
#include "bank_ops.h"
#ifdef MX_PANEL_CLIENT
#include "panel_impl.h"
#endif
static int describe(modula_detail_v1 *out, unsigned id) {
    static const char *const labels[] = {
        "Pan A", "Pan B", "Level A", "Level B", "Cutoff A", "Cutoff B",
        "Resonance A", "Resonance B", "Detune A", "Detune B", "Width A", "Width B",
        "Pitch A", "Pitch B", "Wave A", "Wave B", "Attack A", "Attack B",
        "Decay A", "Decay B", "Sustain A", "Sustain B", "Release A", "Release B",
        "Noise", "Filter A", "Filter B"
    };
    if (!out || id > 27) return -1;
    out->identity = bank.identity;
    out->schema = bank.schema;
    out->count = 27;
    if (id) {
        const noju_range *r = modula_noju_range(id);
        out->low = r ? r->min : 0;
        out->high = r ? r->max : 1;
        out->initial = r ? modula_noju_initial(id) : 0;
        out->default_cc = id == NOJU_PARAM_NOISE ? 2 : 0;
        strcpy(out->label, labels[id - 1]);
    }
    return 0;
}
#endif

MODULA_EXPORT int32_t modula_instrument_v1(const modula_host_v1 *host, void *storage,
                                          uint32_t operation, uint32_t value, uint32_t arg)
{
    if (!host || host->abi != MODULA_ABI_V1 || host->bytes < sizeof(*host) ||
        !host->services || host->services->bytes < sizeof(*services) || !host->note)
        return -1;
    if (operation == MODULA_MODULE_PROBE) return 1;
#ifdef MODULA_PRODUCT
    /* Maintenance can borrow the bank without opening a voice or a panel. */
    if (operation == MODULA_MODULE_BANK && !storage && host->preset && !services) {
        services=host->services;
        bank.store=host->storage;
        *host->preset=&bank;
        return 0;
    }
#endif
    unsigned char *active = storage;
    if (!active) return -1;
    if (operation == MODULA_MODULE_START) {
        if (*active || services) return -1;
        services = host->services;
        modula_noju_storage(host->storage);
        if (!noju_init(active) || !noju_activate(active)) {
            modula_noju_storage(NULL);
            services = NULL;
            return -1;
        }
        *active = 1;
        return 0;
    }
    if (!*active || services != host->services) return -1;
#ifdef MODULA_PRODUCT
#ifdef MX_PANEL_CLIENT
    if (operation == MODULA_MODULE_DESCRIBE && host->panel) *host->panel=&surface_api;
#endif
    if (operation == MODULA_MODULE_DESCRIBE && host->preset) *host->preset = &bank;
    if (operation == MODULA_MODULE_DESCRIBE) return describe(host->detail, 0);
    if (operation == MODULA_MODULE_DETAIL) return describe(host->detail, value);
    if (operation >= MODULA_MODULE_FETCH) return bank_operation(host, operation, value);
    if (value == 26 || value == 27) {
        if (operation == MODULA_MODULE_READ) return (modula_noju_filters() >> (value - 26)) & 1;
        if (operation == MODULA_MODULE_PARAMETER)
            return arg <= 1 && modula_noju_filter(value - 26, arg) ? 0 : -1;
    }
#endif
    unsigned current;
    switch (operation) {
    case MODULA_MODULE_CAPTURE:
        if (!host->sound || bank.selected >= PRESET_COUNT) return -1;
        host->sound->identity = bank.identity;
        host->sound->schema = bank.schema;
        host->sound->size = bank.size;
        host->sound->program = bank.selected;
        encode(&sound, host->sound->bytes);
        return 0;
    case MODULA_MODULE_RESTORE:
        if (!host->sound || host->sound->identity != bank.identity ||
            host->sound->schema != bank.schema || host->sound->size != bank.size ||
            host->sound->program >= PRESET_COUNT || !valid_sound(host->sound->bytes) ||
            apply_sound(host->sound->bytes) != PRESET_OK) return -1;
        bank.selected = host->sound->program;
        return 0;
    case MODULA_MODULE_PARAMETER:
        return modula_noju_set_parameter(value, arg) == NOJU_PARAM_OK ? 0 : -1;
    case MODULA_MODULE_READ:
        return modula_noju_get_parameter(value, &current) ? (int32_t)current : -1;
    case MODULA_MODULE_PROGRAM:
        return modula_noju_program(value) == NOJU_RECALL_OK ? 0 : -1;
    case MODULA_MODULE_SAVE:
        return modula_noju_save(value) == PRESET_OK ? 0 : -1;
    case MODULA_MODULE_NOTE:
        if (value > 127 || arg > 127) return -1;
        return host->note(host->context, value, arg);
    case MODULA_MODULE_STOP:
        /* Detach the preset session before releasing the shared voice. The host
         * retains this module if either owner cannot confirm release. */
#ifdef MX_PANEL_CLIENT
        if (!modula_noju_session(NULL)) return -1;
#endif
        if (!noju_deactivate(active)) return -1;
        noju_deinit(active);
        modula_noju_storage(NULL);
        services = NULL;
        *active = 0;
        return 0;
    default: return -1;
    }
}
