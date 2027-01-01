/* SPDX-License-Identifier: MIT */
#include "session.h"
#include "modula/record.h"
#include <stdio.h>
#include <string.h>

/* Reuse the platform MIDI codec with a bounded record sink. Single owner,
 * synchronous and non-reentrant, no file exposed until the final replace. */
enum { PREFIX = 14, MAP = 128, ROUTE = 12 + 2 * MIDI_ID_UNITS + MODULA_MIDI_NAME_BYTES,
       LIMIT = PREFIX + MAP + PRESET_MAX + ROUTE + 4 };
static uint8_t record[LIMIT + 1];
static size_t route_size;
static bool capture(const char *name, const uint8_t *data, size_t n) {
    if (strcmp(name, MIDI_SETTINGS_FILE) || n > ROUTE) return false;
    memcpy(record + PREFIX + MAP, data, n);
    route_size = n;
    return true;
}
static preset_result supply(const char *name, uint8_t *dst, size_t cap, size_t *n) {
    if (strcmp(name, MIDI_SETTINGS_FILE) || route_size > cap) return PRESET_CORRUPT;
    memcpy(dst, record + PREFIX + MAP, route_size);
    *n = route_size;
    return PRESET_OK;
}
static const preset_store codec = {supply, capture};

static void filename(char name[20], uint32_t id) {
    snprintf(name, 20, "ms-%08lx.bin", (unsigned long)id);
}

bool mx_save_session(const preset_store *store, const mx_mapping *map, const modula_sound_v1 *s) {
    if (!store || !store->replace || !map || !s || !s->identity || !s->schema ||
        !s->size || s->size > PRESET_MAX || s->program >= PRESET_COUNT ||
        map->controls[0] || map->controls[32] || !midi_settings_write(&codec, &map->route))
        return false;
    char name[20];
    filename(name, s->identity);
    memcpy(record, "MXS1", 4);
    record_put32(record + 4, s->identity);
    record[8] = s->schema;
    record[9] = s->schema >> 8;
    record[10] = s->size;
    record[11] = s->program;
    record[12] = route_size;
    record[13] = route_size >> 8;
    memcpy(record + PREFIX, map->controls, MAP);
    size_t n = PREFIX + MAP + route_size;
    memcpy(record + n, s->bytes, s->size);
    n += s->size;
    record_put32(record + n, record_checksum(record, n));
    return store->replace(name, record, n + 4);
}

bool mx_load_session(const preset_store *store, mx_mapping *map, modula_sound_v1 *s, uint32_t id) {
    if (!store || !store->read || !map || !s || !id) return false;
    char name[20];
    filename(name, id);
    uint8_t expected[8] = {'M','X','S','1'}, checksum[4];
    record_put32(expected + 4, id);
    size_t n = 0;
    if (store->read(name, record, sizeof(record), &n) != PRESET_OK ||
        n < PREFIX + MAP + 4 || n > LIMIT || memcmp(record, expected, 8)) return false;
    record_put32(checksum, record_checksum(record, n - 4));
    route_size = record[12] + 256u * record[13];
    unsigned size = record[10], schema = record[8] + 256u * record[9];
    if (!schema || !size || size > PRESET_MAX || record[11] >= PRESET_COUNT ||
        record[PREFIX] || record[PREFIX + 32] || route_size > ROUTE ||
        n != PREFIX + MAP + route_size + size + 4 || memcmp(checksum, record + n - 4, 4))
        return false;
    mx_mapping tmp;
    if (midi_settings_load(&codec, &tmp.route) != PRESET_OK) return false;
    memcpy(tmp.controls, record + PREFIX, MAP);
    *map = tmp;
    *s = (modula_sound_v1){.identity = id, .schema = schema, .size = size, .program = record[11]};
    memcpy(s->bytes, record + PREFIX + MAP + route_size, size);
    return true;
}
