/* SPDX-License-Identifier: MIT */
#include "module_v1.h"
#define MODULA_SERVICE_CLIENT
#include "services.h"

typedef struct {
    uint32_t active;
    uint32_t level;
    uint32_t transpose;
} template_state;

/* Borrowed activation state. The host supplies and retains it until STOP. */
static template_state *current;
static const modula_host_v1 *owner;

/* The bank and parameter descriptions are enough for the host to supply the
 * default controls and numbered presets. This voice needs no panel. */
static bool factory(unsigned slot, uint8_t *bytes) {
    if (slot) return false;
    bytes[0] = 500 & 255;
    bytes[1] = 500 >> 8;
    bytes[2] = 0;
    return true;
}

static bool valid(const uint8_t *bytes) {
    if (bytes[0] + 256 * bytes[1] > 1000) return false;
#ifdef TEMPLATE_TRANSPOSE
    return bytes[2] <= 12;
#else
    return !bytes[2];
#endif
}

static preset_result apply(const uint8_t *bytes) {
    unsigned level = bytes[0] + 256 * bytes[1];
    if (!current || !valid(bytes) || owner->set_level(owner->context, level)) return PRESET_FAILED;
    current->level = level;
    current->transpose = bytes[2];
    return PRESET_OK;
}

static preset_bank bank = {
#ifdef MODULA_BANK_ID
    .identity = MODULA_BANK_ID,
#elif defined(TEMPLATE_TRANSPOSE)
    .identity = 0x4e4f5458,
#else
    .identity = 0x4e4f5450,
#endif
    .schema = 1, .size = 3, .factory = factory, .valid = valid, .apply = apply,
    .selected = PRESET_NONE
};

#ifdef MODULA_PRODUCT
#include "bank_ops.h"
#endif
MODULA_EXPORT int32_t modula_instrument_v1(const modula_host_v1 *host, void *storage,
                                          uint32_t operation, uint32_t value, uint32_t velocity)
{
    if (!host || host->abi != MODULA_ABI_V1 || host->bytes < sizeof(*host) ||
        !host->services || host->services->bytes < sizeof(*services) ||
        !host->open_voice || !host->set_level || !host->note || !host->close)
        return -1;
    if (operation == MODULA_MODULE_PROBE) return sizeof(template_state);
#ifdef MODULA_PRODUCT
    if (operation == MODULA_MODULE_BANK && !storage && host->preset && !services) {
        services=host->services;
        bank.store=host->storage;
        *host->preset=&bank;
        return 0;
    }
#endif
    if (!storage) return -1;
    template_state *state = storage;
    if (operation == MODULA_MODULE_START) {
        if (current || state->active || host->open_voice(host->context, MODULA_WAVE_SINE, 500) != 0) return -1;
        current = state;
        services = host->services;
        owner = host;
        bank.store = host->storage;
        bank.selected = 0;
        state->transpose = 0;
        state->active = 1;
        state->level = 500;
        return 0;
    }
    if (current != state || !state->active || host != owner) return -1;
#ifdef MODULA_PRODUCT
    if (operation == MODULA_MODULE_DESCRIBE && host->preset) *host->preset = &bank;
    if (operation == MODULA_MODULE_DESCRIBE || operation == MODULA_MODULE_DETAIL) {
        modula_detail_v1 *d = host->detail;
        if (!d) return -1;
        d->identity = bank.identity;
        d->schema = bank.schema;
        d->count = 1;
#ifdef TEMPLATE_TRANSPOSE
        d->count++;
#endif
        if (operation == MODULA_MODULE_DETAIL) {
            if (!value || value > d->count) return -1;
            d->low = 0;
            d->high = value == 1 ? 1000 : 12;
            d->initial = value == 1 ? 500 : 0;
            strcpy(d->label, value == 1 ? "Level" : "Transpose");
        }
        return 0;
    }
    if (operation >= MODULA_MODULE_FETCH) return bank_operation(host, operation, value);
    if (operation == MODULA_MODULE_READ) {
        if (value == 1) return state->level;
#ifdef TEMPLATE_TRANSPOSE
        if (value == 2) return state->transpose;
#endif
        return -1;
    }
    if (operation == MODULA_MODULE_PARAMETER) {
        if (value == 1) operation = MODULA_MODULE_LEVEL;
        else if (value != 2) return -1;
        value = velocity;
    }
#endif
    if (operation == MODULA_MODULE_CAPTURE) {
        /* Copy the musical state into host scratch. Storage is a separate
         * preset-service operation, outside the voice renderer. */
        if (!host->sound) return -1;
        host->sound->identity = bank.identity;
        host->sound->schema = bank.schema;
        host->sound->size = bank.size;
        host->sound->program = bank.selected;
        host->sound->bytes[0] = state->level & 255;
        host->sound->bytes[1] = state->level >> 8;
        host->sound->bytes[2] = state->transpose;
        return 0;
    }
    if (operation == MODULA_MODULE_RESTORE) {
        if (!host->sound || host->sound->identity != bank.identity ||
            host->sound->schema != bank.schema || host->sound->size != bank.size ||
            host->sound->program >= PRESET_COUNT || apply(host->sound->bytes) != PRESET_OK)
            return -1;
        bank.selected = host->sound->program;
        return 0;
    }
    if (operation == MODULA_MODULE_PROGRAM)
        return preset_recall(&bank, value) == PRESET_OK ? 0 : -1;
    if (operation == MODULA_MODULE_SAVE) {
        uint8_t bytes[] = {state->level & 255, state->level >> 8, state->transpose};
        return preset_save(&bank, value, bytes, sizeof(bytes)) == PRESET_OK ? 0 : -1;
    }
    if (operation == MODULA_MODULE_READ && value == 0) return state->level;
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
        current = NULL;
        owner = NULL;
        services = NULL;
        bank.store = NULL;
        bank.selected = PRESET_NONE;
        state->active = 0;
        return 0;
    }
    return -1;
}
