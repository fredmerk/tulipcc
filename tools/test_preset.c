/* SPDX-License-Identifier: MIT */
/* Standalone contract test. Only preset.c and the C runtime are linked. */
#include "modula/preset.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint8_t bytes[96]; size_t size; bool exists; } file;
static file disk[2][129];
static bool fail_read, refuse;
static unsigned writes, fail_at, applies;
static uint8_t playing[PRESET_MAX];

static file *lookup(const char *name) {
    unsigned id, key;
    assert(sscanf(name, "p%x-%u", &id, &key) == 2 && id >= 1 && id <= 2 && key <= 128);
    return &disk[id - 1][key];
}

static preset_result read_bytes(const char *name, uint8_t *data, size_t capacity, size_t *size) {
    if (fail_read) return PRESET_IO;
    file *f = lookup(name);
    if (!f->exists) return PRESET_EMPTY;
    *size = f->size < capacity ? f->size : capacity;
    memcpy(data, f->bytes, *size);
    return PRESET_OK;
}

static bool replace(const char *name, const uint8_t *data, size_t size) {
    file *f = lookup(name);
    assert(size <= PRESET_MAX + 16);
    if (++writes == fail_at) return false; // interrupted before atomic replacement
    memcpy(f->bytes, data, size);
    f->size = size;
    f->exists = true;
    return true;
}

static const preset_store storage = {read_bytes, replace};
static bool factory_a(unsigned slot, uint8_t *data) {
    data[0] = 7; data[1] = (uint8_t)slot;
    return slot == 0 || slot == 63;
}
static bool factory_b(unsigned slot, uint8_t *data) {
    memset(data, 42, PRESET_MAX);
    return slot == 0;
}
static bool valid_a(const uint8_t *data) { return data[0] <= 10; }
static bool reject_record(const uint8_t *data) { (void)data; return false; }
static bool valid_b(const uint8_t *data) { return data[PRESET_MAX - 1] == 42; }
static preset_result apply_a(const uint8_t *data) {
    ++applies;
    if (refuse) return PRESET_BUSY;
    memcpy(playing, data, 2);
    return PRESET_OK;
}
static preset_result apply_b(const uint8_t *data) {
    memcpy(playing, data, PRESET_MAX);
    return PRESET_OK;
}

int main(void) {
    preset_bank a = {1, 1, 2, factory_a, valid_a, apply_a, &storage, PRESET_NONE, 0, 0, NULL, 0, 0};
    preset_bank b = {2, 7, PRESET_MAX, factory_b, valid_b, apply_b, &storage, PRESET_NONE, 0, 0, NULL, 0, 0};
    uint8_t data[PRESET_MAX], value[] = {8, 99};
    assert(preset_reset(&a) == PRESET_INVALID);
    assert(preset_restore(&a, 0, NULL) == PRESET_OK && playing[0] == 7 && !writes);
    assert(preset_restore(&b, 0, NULL) == PRESET_OK && playing[0] == 42);
    assert(preset_get(&a, 63, data, 2) == PRESET_OK && data[1] == 63);
    assert(preset_get(&a, 1, data, 2) == PRESET_EMPTY);
    assert(preset_save(&a, 0, value, 2) == PRESET_READ_ONLY);
    assert(preset_save(&a, 63, value, 2) == PRESET_READ_ONLY && !writes);
    assert(preset_save(&a, 128, value, 2) == PRESET_INVALID);
    assert(preset_get(&a, -1, data, 2) == PRESET_INVALID);
    assert(preset_get(&a, 64, NULL, 2) == PRESET_INVALID);
    assert(preset_get(&a, 64, data, 1) == PRESET_INVALID);
    assert(preset_save(&a, UINT_MAX, value, 2) == PRESET_INVALID);
    assert(preset_save(&a, 64, NULL, 2) == PRESET_INVALID);
    assert(preset_save(&a, 64, value, SIZE_MAX) == PRESET_INVALID);
    assert(preset_get(&a, 64, value, SIZE_MAX) == PRESET_INVALID);
    assert(preset_save(&a, 64, value, 3) == PRESET_INVALID);
    preset_bank bad = b;
    bad.size++;
    assert(preset_get(&bad, 0, data, bad.size) == PRESET_INVALID);
    bad.size = 0;
    assert(preset_get(&bad, 0, data, 0) == PRESET_INVALID);
    bad = b; bad.identity = 0;
    assert(preset_recall(&bad, 0) == PRESET_INVALID);
    bad = b; bad.schema = 0;
    assert(preset_recall(&bad, 0) == PRESET_INVALID);
    for (unsigned i = 64; i < 128; ++i)
        assert(preset_get(&a, i, data, 2) == PRESET_EMPTY);
    assert(preset_save(&a, 64, value, 2) == PRESET_OK && a.selected == 64);
    assert(preset_recall(&b, 64) == PRESET_EMPTY && b.selected == 0);
    memset(data, 42, sizeof(data)); data[0] = 77;
    assert(preset_save(&b, 64, data, sizeof(data)) == PRESET_OK);
    assert(preset_reset(&b) == PRESET_OK && playing[0] == 77 && playing[63] == 42);
    assert(preset_get(&a, 64, data, 2) == PRESET_OK && !memcmp(data, value, 2));
    assert(preset_recall(&a, 0) == PRESET_OK);
    refuse = true;
    assert(preset_recall(&a, 64) == PRESET_BUSY && a.selected == 0 && playing[0] == 7);
    refuse = false;
    a.selected = PRESET_NONE;
    assert(preset_restore(&a, 63, NULL) == PRESET_OK && a.selected == 0);
    value[0] = 11;
    assert(preset_save(&a, 64, value, 2) == PRESET_INVALID);
    value[0] = 9;
    for (unsigned step = 1; step <= 2; ++step) {
        fail_at = writes + step;
        assert(preset_save(&a, 64, value, 2) == PRESET_IO && a.selected == 0);
        a.selected = PRESET_NONE;
        assert(preset_restore(&a, 63, NULL) == PRESET_OK && a.selected == 0);
        assert(preset_get(&a, 64, data, 2) == PRESET_OK && data[0] == 8);
    }
    assert(preset_save(&a, 64, value, 2) == PRESET_OK);
    playing[0] = 1;
    assert(preset_reset(&a) == PRESET_OK && playing[0] == 9);
    value[0] = 3;
    assert(preset_save(&a, 127, value, 2) == PRESET_OK);
    playing[0] = 2;
    a.selected = PRESET_NONE;
    assert(preset_restore(&a, 0, NULL) == PRESET_OK && playing[0] == 3 && a.selected == 127);
    fail_read = true;
    assert(preset_recall(&a, 64) == PRESET_IO && a.selected == 127);
    assert(preset_save(&a, 64, value, 2) == PRESET_IO);
    fail_read = false;
    fail_at = writes + 1;
    assert(preset_recall(&a, 63) == PRESET_NOT_REMEMBERED && a.selected == 63 && playing[0] == 7);
    assert(preset_restore(&a, 0, NULL) == PRESET_OK && a.selected == 127);
    unsigned before = applies;
    file original = disk[0][0]; // second generation of slot 64
    for (size_t n = 0; n < original.size; ++n) {
        disk[0][0].size = n;
        assert(preset_recall(&a, 64) == PRESET_CORRUPT);
    }
    disk[0][0].size = sizeof(original.bytes);
    assert(preset_recall(&a, 64) == PRESET_CORRUPT);
    for (unsigned i = 0; i < original.size; ++i) {
        disk[0][0] = original;
        disk[0][0].bytes[i] ^= 1;
        assert(preset_recall(&a, 64) == (i < 12 ? PRESET_INCOMPATIBLE : PRESET_CORRUPT));
    }
    disk[0][0] = original;
    // A well-framed record still has to pass the instrument's validator.
    bad = a;
    bad.valid = reject_record;
    assert(preset_recall(&bad, 64) == PRESET_CORRUPT);
    disk[0][0].exists = false;
    assert(preset_recall(&a, 64) == PRESET_CORRUPT);
    disk[0][0] = original;
    bad = a; bad.schema++;
    assert(preset_save(&bad, 64, value, 2) == PRESET_INCOMPATIBLE);
    disk[0][128].bytes[13] ^= 1;
    assert(preset_recall(&a, 64) == PRESET_CORRUPT);
    assert(preset_save(&a, 64, value, 2) == PRESET_CORRUPT);
    disk[0][128] = disk[1][128];
    assert(preset_recall(&a, 64) == PRESET_INCOMPATIBLE);
    disk[0][128].bytes[0] ^= 1;
    data[0] = 111;
    assert(preset_get(&a, 64, data, 2) == PRESET_INCOMPATIBLE && data[0] == 111);
    assert(applies == before && a.selected == 127 && playing[0] == 3);
    assert(preset_get(&a, 0, data, 2) == PRESET_OK && data[0] == 7);
    for (unsigned i = 64; i < 128; ++i) {
        memset(data, 42, sizeof(data)); data[0] = (uint8_t)i;
        assert(preset_save(&b, i, data, sizeof(data)) == PRESET_OK);
    }
    for (unsigned i = 64; i < 128; ++i)
        assert(preset_recall(&b, i) == PRESET_OK && playing[0] == i);
    preset_session session, other;
    preset_session_open(&session, &b);
    preset_session_open(&other, &a);
    preset_job job;
    unsigned saved_writes = writes;
    assert(preset_cached_get(&session, PRESET_COUNT, data, sizeof(data)) == PRESET_INVALID);
    assert(preset_cached_get(&session, 64, NULL, sizeof(data)) == PRESET_INVALID);
    assert(preset_cached_get(&session, 64, data, sizeof(data) - 1) == PRESET_INVALID);
    assert(preset_cached_get(&session, 0, data, sizeof(data)) == PRESET_OK);
    assert(preset_submit(&session, 63, data, sizeof(data), true) == PRESET_READ_ONLY);
    assert(preset_submit(&session, 64, NULL, sizeof(data), true) == PRESET_INVALID);
    assert(preset_submit(&session, 64, data, sizeof(data) - 1, true) == PRESET_INVALID);
    assert(preset_submit(&session, PRESET_COUNT, data, sizeof(data), true) == PRESET_INVALID);
    data[PRESET_MAX - 1] = 0;
    assert(preset_submit(&session, 64, data, sizeof(data), true) == PRESET_INVALID);
    session.stopping = true;
    assert(preset_submit(&session, 64, data, sizeof(data), true) == PRESET_BUSY);
    session.stopping = false;
    assert(!preset_dispatch(&session, &job) && !preset_complete(&session, NULL));
    assert(writes == saved_writes && b.selected == 127);
    for (unsigned step = 1; step <= 2; ++step) {
        memset(data, 42, sizeof(data));
        data[0] = 25;
        fail_at = writes + step;
        assert(preset_submit(&session, 64, data, sizeof(data), true) == PRESET_OK);
        assert(preset_submit(&session, 65, data, sizeof(data), true) == PRESET_BUSY);
        assert(preset_cached_recall(&session, 64) == PRESET_BUSY);
        assert(preset_dispatch(&session, &job));
        assert(!preset_dispatch(&session, &job));
        assert(preset_cached_get(&session, 64, data, sizeof(data)) == PRESET_OK && data[0] == 64);
        preset_execute(&job);
        assert(job.result == PRESET_IO && !preset_complete(&session, &job));
        assert(preset_get(&b, 64, data, sizeof(data)) == PRESET_OK && data[0] == 64);
        assert(b.selected == 127);
    }
    fail_at = 0;
    data[0] = 25;
    assert(preset_submit(&session, 64, data, sizeof(data), false) == PRESET_IO);
    assert(preset_submit(&session, 64, data, sizeof(data), true) == PRESET_OK);
    assert(preset_dispatch(&session, &job));
    // A stale completion must leave the real in-flight job and cache intact.
    preset_job stale = job;
    assert(!preset_complete(&session, &stale) && session.active == &job);
    assert(!preset_dispatch(&session, NULL));
    assert(preset_cached_recall(&session, 65) == PRESET_OK);
    assert(preset_cached_recall(&session, 127) == PRESET_OK);
    preset_execute(&job);
    assert(job.result == PRESET_OK && !preset_complete(&other, &job));
    assert(!preset_complete(&session, &job) && b.selected == 127);
    assert(preset_cached_get(&session, 64, data, sizeof(data)) == PRESET_OK && data[0] == 25);
    assert(preset_dispatch(&session, &job) && !job.save && job.slot == 127);
    preset_execute(&job);
    assert(job.result == PRESET_OK && !preset_complete(&session, &job));
    assert(!preset_dispatch(&session, &job));
    b.selected = PRESET_NONE;
    assert(preset_restore(&b, 0, NULL) == PRESET_OK && b.selected == 127);
    puts("PASS: independent preset banks, boundaries, recovery and faults");
    return 0;
}
