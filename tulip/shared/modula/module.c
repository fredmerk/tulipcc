/* SPDX-License-Identifier: MIT */
#include "module_registry.h"
#include <string.h>

enum slot_phase { SLOT_EMPTY, SLOT_INACTIVE, SLOT_ACTIVE, SLOT_CORRUPT };
enum { GUARD_SIZE = MODULA_MODULE_STATE_ALIGNMENT, GUARD_BEFORE = 0xa5, GUARD_AFTER = 0x5a };

static _Alignas(MODULA_MODULE_STATE_ALIGNMENT) unsigned char storage[
    GUARD_SIZE + MODULA_MODULE_STATE_CAPACITY + GUARD_SIZE];
static unsigned char *const state_bytes = storage + GUARD_SIZE;
static const modula_module_descriptor *loaded_module;
static enum slot_phase phase;

size_t modula_module_count(void) {
    return modula_instruments.count;
}

const modula_module_descriptor *modula_module_at(size_t index) {
    if (index >= modula_instruments.count) return NULL;
    return modula_instruments.entries[index];
}

bool modula_module_descriptor_valid(const modula_module_descriptor *module) {
    if (!module || !module->identifier || !module->identifier[0]
        || !module->name || !module->name[0] || !module->version || !module->version[0]
        || !module->init || !module->deinit || !module->activate || !module->deactivate) {
        return false;
    }
    size_t alignment = module->state_alignment;
    return module->state_size > 0 && module->state_size <= MODULA_MODULE_STATE_CAPACITY
        && alignment > 0 && alignment <= MODULA_MODULE_STATE_ALIGNMENT
        && (alignment & (alignment - 1)) == 0;
}

static modula_module_result check_guards(void) {
    if (phase == SLOT_CORRUPT) return MODULA_MODULE_CORRUPT;
    if (loaded_module) {
        const unsigned char *after = state_bytes + loaded_module->state_size;
        for (size_t i = 0; i < GUARD_SIZE; ++i) {
            if (storage[i] != GUARD_BEFORE || after[i] != GUARD_AFTER) {
                phase = SLOT_CORRUPT;
                return MODULA_MODULE_CORRUPT;
            }
        }
    }
    return MODULA_MODULE_OK;
}

static modula_module_result require_phase(enum slot_phase expected) {
    modula_module_result result = check_guards();
    if (result != MODULA_MODULE_OK) return result;
    return phase == expected ? MODULA_MODULE_OK : MODULA_MODULE_BAD_STATE;
}

static void clear_slot(void) {
    memset(storage, 0, sizeof(storage));
    loaded_module = NULL;
    phase = SLOT_EMPTY;
}

modula_module_result modula_module_load(size_t index) {
    modula_module_result result = require_phase(SLOT_EMPTY);
    if (result != MODULA_MODULE_OK) return result;

    const modula_module_descriptor *module = modula_module_at(index);
    if (!modula_module_descriptor_valid(module)) return MODULA_MODULE_INVALID_DESCRIPTOR;
    loaded_module = module;
    memset(storage, GUARD_BEFORE, GUARD_SIZE);
    memset(state_bytes + module->state_size, GUARD_AFTER, GUARD_SIZE);
    bool initialized = module->init(state_bytes);

    result = check_guards();
    if (result != MODULA_MODULE_OK) return result;
    if (!initialized) {
        clear_slot();
        return MODULA_MODULE_INIT_FAILED;
    }
    phase = SLOT_INACTIVE;
    return MODULA_MODULE_OK;
}

modula_module_result modula_module_activate(void) {
    modula_module_result result = require_phase(SLOT_INACTIVE);
    if (result != MODULA_MODULE_OK) return result;
    bool activated = loaded_module->activate(state_bytes);
    result = check_guards();
    if (result != MODULA_MODULE_OK) return result;
    if (!activated) return MODULA_MODULE_ACTIVATE_FAILED;
    phase = SLOT_ACTIVE;
    return MODULA_MODULE_OK;
}

modula_module_result modula_module_deactivate(void) {
    modula_module_result result = require_phase(SLOT_ACTIVE);
    if (result != MODULA_MODULE_OK) return result;
    bool deactivated = loaded_module->deactivate(state_bytes);
    result = check_guards();
    if (result != MODULA_MODULE_OK) return result;
    if (!deactivated) return MODULA_MODULE_DEACTIVATE_FAILED;
    phase = SLOT_INACTIVE;
    return MODULA_MODULE_OK;
}

modula_module_result modula_module_unload(void) {
    modula_module_result result = require_phase(SLOT_INACTIVE);
    if (result != MODULA_MODULE_OK) return result;
    loaded_module->deinit(state_bytes);
    result = check_guards();
    if (result == MODULA_MODULE_OK) clear_slot();
    return result;
}
