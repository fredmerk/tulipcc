/* SPDX-License-Identifier: MIT */
#include "module_v1.h"
#define MODULA_SERVICE_CLIENT
#include "services.h"
#include "modula/noju_module.c"

MODULA_EXPORT int32_t modula_instrument_v1(const modula_host_v1 *host, void *storage,
                                          uint32_t operation, uint32_t value, uint32_t arg)
{
    if (!host || host->abi != MODULA_ABI_V1 || host->bytes < sizeof(*host) ||
        !host->services || host->services->bytes < sizeof(*services) || !host->note)
        return -1;
    if (operation == MODULA_MODULE_PROBE) return 1;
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
        if (!noju_deactivate(active)) return -1;
        noju_deinit(active);
        modula_noju_storage(NULL);
        services = NULL;
        *active = 0;
        return 0;
    default: return -1;
    }
}
