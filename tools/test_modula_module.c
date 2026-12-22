/* SPDX-License-Identifier: MIT */
#include "../tulip/shared/modula/module_registry.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { SMALL_SIZE = 3, LARGE_SIZE = MODULA_MODULE_STATE_CAPACITY };
static unsigned char *slot_address;
static bool fail_init;
static bool fail_activate;
static bool fail_deactivate;
static bool corrupt_on_activate;
static char calls[32];
static size_t call_count;

static void record_call(char call) {
    assert(call_count + 1 < sizeof(calls));
    calls[call_count++] = call;
}

static void init_state(unsigned char *state, size_t size, size_t alignment) {
    if (!slot_address) slot_address = state;
    assert(state == slot_address);
    assert((uintptr_t)state % alignment == 0);
    for (size_t i = 0; i < size; ++i) assert(state[i] == 0);
    memset(state, 1, size);
}

static bool init_small(unsigned char *state) {
    record_call('i');
    init_state(state, SMALL_SIZE, 1);
    return !fail_init;
}

static bool init_large(unsigned char *state) {
    record_call('I');
    init_state(state, LARGE_SIZE, MODULA_MODULE_STATE_ALIGNMENT);
    return true;
}

static bool activate(unsigned char *state) {
    assert(state[0] == 1);
    record_call('a');
    if (fail_activate) return false;
    state[0] = 2;
    if (corrupt_on_activate) state[SMALL_SIZE] ^= 1;
    return true;
}

static bool deactivate(unsigned char *state) {
    assert(state[0] == 2);
    if (fail_deactivate) {
        record_call('x');
        return false;
    }
    state[0] = 1;
    record_call('p');
    return true;
}

static void deinit(unsigned char *state) {
    assert(state[0] == 1);
    record_call('d');
}

static const modula_module_descriptor small = {
    .identifier = "test.small", .name = "Small", .version = "1",
    .state_size = SMALL_SIZE, .state_alignment = 1,
    .init = init_small, .deinit = deinit, .activate = activate, .deactivate = deactivate,
};

static const modula_module_descriptor large = {
    .identifier = "test.large", .name = "Large", .version = "2",
    .state_size = LARGE_SIZE, .state_alignment = MODULA_MODULE_STATE_ALIGNMENT,
    .init = init_large, .deinit = deinit, .activate = activate, .deactivate = deactivate,
};

static const modula_module_descriptor *const entries[] = { &small, &large };
const modula_module_registry modula_instruments = { entries, sizeof(entries) / sizeof(entries[0]) };

static void test_registry_and_descriptors(void) {
    assert(modula_module_count() == 2);
    assert(modula_module_at(0) == &small);
    assert(modula_module_at(1) == &large);
    assert(modula_module_at(2) == NULL);
    assert(modula_module_at(SIZE_MAX) == NULL);
    assert(modula_module_descriptor_valid(&small));
    assert(modula_module_descriptor_valid(&large));
    assert(!modula_module_descriptor_valid(NULL));

    modula_module_descriptor candidate = small;
    candidate.state_size = 1;
    assert(modula_module_descriptor_valid(&candidate));
    candidate.state_size = 0;
    assert(!modula_module_descriptor_valid(&candidate));
    candidate.state_size = MODULA_MODULE_STATE_CAPACITY + 1;
    assert(!modula_module_descriptor_valid(&candidate));
    candidate.state_size = SIZE_MAX;
    assert(!modula_module_descriptor_valid(&candidate));

    candidate = large;
    candidate.state_alignment = 0;
    assert(!modula_module_descriptor_valid(&candidate));
    candidate.state_alignment = 3;
    assert(!modula_module_descriptor_valid(&candidate));
    candidate.state_alignment = MODULA_MODULE_STATE_ALIGNMENT * 2;
    assert(!modula_module_descriptor_valid(&candidate));

    candidate = small;
    candidate.identifier = "";
    assert(!modula_module_descriptor_valid(&candidate));
    candidate = small;
    candidate.name = NULL;
    assert(!modula_module_descriptor_valid(&candidate));
    candidate = small;
    candidate.version = "";
    assert(!modula_module_descriptor_valid(&candidate));
    candidate = small;
    candidate.activate = NULL;
    assert(!modula_module_descriptor_valid(&candidate));
}

static void test_lifecycle(void) {
    assert(modula_module_load(2) == MODULA_MODULE_INVALID_DESCRIPTOR);
    assert(modula_module_activate() == MODULA_MODULE_BAD_STATE);
    assert(modula_module_unload() == MODULA_MODULE_BAD_STATE);

    fail_init = true;
    assert(modula_module_load(0) == MODULA_MODULE_INIT_FAILED);
    fail_init = false;
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_load(1) == MODULA_MODULE_BAD_STATE);
    assert(modula_module_deactivate() == MODULA_MODULE_BAD_STATE);
    fail_activate = true;
    assert(modula_module_activate() == MODULA_MODULE_ACTIVATE_FAILED);
    assert(modula_module_deactivate() == MODULA_MODULE_BAD_STATE);
    fail_activate = false;
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_BAD_STATE);
    assert(modula_module_unload() == MODULA_MODULE_BAD_STATE);
    // A failed deactivation keeps the module active and retryable.
    fail_deactivate = true;
    assert(modula_module_deactivate() == MODULA_MODULE_DEACTIVATE_FAILED);
    assert(modula_module_unload() == MODULA_MODULE_BAD_STATE);
    assert(modula_module_activate() == MODULA_MODULE_BAD_STATE);
    fail_deactivate = false;
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);

    assert(modula_module_load(1) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(strcmp(calls, "iiaaxpapdIapdid") == 0);
}

static void test_corruption(bool before_callback) {
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    if (before_callback) {
        // Deliberately corrupt the leading guard using the saved fixture pointer.
        slot_address[-1] ^= 1;
    } else {
        corrupt_on_activate = true;
    }
    assert(modula_module_activate() == MODULA_MODULE_CORRUPT);
    assert(modula_module_deactivate() == MODULA_MODULE_CORRUPT);
    assert(modula_module_unload() == MODULA_MODULE_CORRUPT);
    assert(modula_module_load(1) == MODULA_MODULE_CORRUPT);
    assert(strcmp(calls, before_callback ? "i" : "ia") == 0);
}

int main(int argc, char **argv) {
    if (argc == 1) {
        test_registry_and_descriptors();
        test_lifecycle();
        puts("Registry, descriptors and lifecycle passed");
    } else if (argc == 2 && strcmp(argv[1], "underflow") == 0) {
        test_corruption(true);
        puts("Leading canary detection passed");
    } else if (argc == 2 && strcmp(argv[1], "overflow") == 0) {
        test_corruption(false);
        puts("Trailing canary detection passed");
    } else {
        return 2;
    }
    return 0;
}
