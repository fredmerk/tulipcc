/* SPDX-License-Identifier: MIT */
#include "preset.h"
#include <stdio.h>
#include <string.h>

/* Two bitmaps and the last selected slot form the single commit point.
 * Keys 0..127 are two copies per user slot. Key 128 is the catalog. */
enum { COPY = 8, LAST = 16, CATALOG = 17, HEADER = 12, CHECK = 4, NAME = 16 };

static bool configured(const preset_bank *b) {
    return b && b->identity && b->schema && b->size && b->size <= PRESET_MAX &&
           (!b->legacy_size || (b->upgrade && b->legacy_schema && b->legacy_size < b->size)) &&
           b->factory && b->valid && b->apply &&
           (!b->store || (b->store->read && b->store->replace));
}

static void put32(uint8_t *p, uint32_t x) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(x >> (8 * i));
}

static uint32_t checksum(const uint8_t *p, size_t n) {
    uint32_t hash = 2166136261u;
    while (n--) hash = (hash ^ *p++) * 16777619u;
    return hash;
}

static void header(const preset_bank *b, unsigned key, uint8_t *p, char *name) {
    snprintf(name, NAME, "p%08lx-%03u", (unsigned long)b->identity, key);
    p[0] = 'M'; p[1] = 'P'; p[2] = 1; p[3] = (uint8_t)key;
    put32(p + 4, b->identity);
    p[8] = (uint8_t)b->schema;
    p[9] = (uint8_t)(b->schema >> 8);
    p[10] = (uint8_t)b->size;
    if (key == PRESET_COUNT && b->legacy_size) {
        p[8] = (uint8_t)b->legacy_schema;
        p[9] = (uint8_t)(b->legacy_schema >> 8);
        p[10] = b->legacy_size;
    }
    p[11] = key == PRESET_COUNT ? CATALOG : (uint8_t)b->size;
}

static preset_result read_file(const preset_bank *b, unsigned key, uint8_t *data) {
    char name[NAME];
    uint8_t expected[HEADER], bytes[HEADER + PRESET_MAX + CHECK + 1], check[CHECK];
    header(b, key, expected, name);
    size_t n = 0;
    preset_result r = b->store->read(name, bytes, sizeof(bytes), &n);
    if (r != PRESET_OK) return r;
    if (n < HEADER + CHECK || n > sizeof(bytes) - 1) return PRESET_CORRUPT;
    bool legacy = key != PRESET_COUNT && b->legacy_size && bytes[10] == b->legacy_size;
    if (legacy) {
        expected[8] = (uint8_t)b->legacy_schema;
        expected[9] = (uint8_t)(b->legacy_schema >> 8);
        expected[10] = expected[11] = b->legacy_size;
    }
    if (memcmp(expected, bytes, HEADER)) return PRESET_INCOMPATIBLE;
    if (n != (size_t)HEADER + expected[11] + CHECK) return PRESET_CORRUPT;
    put32(check, checksum(bytes, n - CHECK));
    if (memcmp(check, bytes + n - CHECK, CHECK)) return PRESET_CORRUPT;
    if (legacy) memset(data, 0, b->size);
    memcpy(data, bytes + HEADER, expected[11]);
    if (legacy && !b->upgrade(PRESET_USER + key / 2, data)) return PRESET_CORRUPT;
    return PRESET_OK;
}

static bool write_file(const preset_bank *b, unsigned key, const uint8_t *data) {
    char name[NAME];
    uint8_t bytes[HEADER + PRESET_MAX + CHECK];
    header(b, key, bytes, name);
    size_t length = bytes[11];
    memcpy(bytes + HEADER, data, length);
    put32(bytes + HEADER + length, checksum(bytes, HEADER + length));
    return b->store->replace(name, bytes, HEADER + length + CHECK);
}

static bool occupied(const uint8_t *catalog, unsigned slot) {
    return (catalog[(slot - PRESET_USER) / 8] & (1u << (slot % 8))) != 0;
}

static unsigned key_for(const uint8_t *catalog, unsigned slot) {
    unsigned user = slot - PRESET_USER;
    return 2 * user + ((catalog[COPY + user / 8] >> (user % 8)) & 1);
}

static preset_result catalog_read(const preset_bank *b, uint8_t *catalog) {
    preset_result r = b->store ? read_file(b, PRESET_COUNT, catalog) : PRESET_EMPTY;
    if (r == PRESET_EMPTY) {
        memset(catalog, 0, CATALOG);
        catalog[LAST] = PRESET_NONE;
        return PRESET_OK;
    }
    if (r != PRESET_OK) return r;
    unsigned last = catalog[LAST];
    if (last >= PRESET_COUNT || (last >= PRESET_USER && !occupied(catalog, last)))
        return PRESET_CORRUPT;
    return PRESET_OK;
}

static preset_result load(const preset_bank *b, unsigned slot, const uint8_t *catalog, uint8_t *data) {
    if (slot < PRESET_USER) {
        if (!b->factory(slot, data)) return PRESET_EMPTY;
    } else {
        if (!occupied(catalog, slot)) return PRESET_EMPTY;
        preset_result r = read_file(b, key_for(catalog, slot), data);
        if (r != PRESET_OK) return r == PRESET_EMPTY ? PRESET_CORRUPT : r;
    }
    return PRESET_OK;
}

preset_result preset_get(const preset_bank *b, unsigned slot, void *data, size_t size) {
    if (!configured(b) || !data || size != b->size || slot >= PRESET_COUNT) return PRESET_INVALID;
    uint8_t catalog[CATALOG] = {0}, record[PRESET_MAX];
    if (slot >= PRESET_USER) {
        preset_result r = catalog_read(b, catalog);
        if (r != PRESET_OK) return r;
    }
    preset_result r = load(b, slot, catalog, record);
    if (r != PRESET_OK) return r;
    if (!b->valid(record)) return PRESET_CORRUPT;
    memcpy(data, record, size);
    return PRESET_OK;
}

preset_result preset_save(preset_bank *b, unsigned slot, const void *data, size_t size) {
    if (!configured(b) || !data || size != b->size || slot >= PRESET_COUNT) return PRESET_INVALID;
    if (slot < PRESET_USER) return PRESET_READ_ONLY;
    if (!b->valid(data)) return PRESET_INVALID;
    if (!b->store) return PRESET_IO;
    uint8_t catalog[CATALOG];
    preset_result r = catalog_read(b, catalog);
    if (r != PRESET_OK) return r;
    unsigned byte = (slot - PRESET_USER) / 8, bit = 1u << (slot % 8);
    catalog[byte] |= bit;
    catalog[COPY + byte] ^= bit;
    catalog[LAST] = (uint8_t)slot;
    if (!write_file(b, key_for(catalog, slot), data) ||
        !write_file(b, PRESET_COUNT, catalog)) return PRESET_IO;
    b->selected = slot;
    return PRESET_OK;
}

static preset_result select_sound(preset_bank *b, unsigned slot, bool startup,
                                  bool (*recover)(uint8_t *)) {
    if (!configured(b) || slot >= PRESET_COUNT) return PRESET_INVALID;
    uint8_t catalog[CATALOG], record[PRESET_MAX];
    preset_result metadata = catalog_read(b, catalog);
    if (metadata != PRESET_OK && (startup || slot >= PRESET_USER)) return metadata;
    if (startup && catalog[LAST] != PRESET_NONE) slot = catalog[LAST];
    preset_result r = load(b, slot, catalog, record);
    if (r != PRESET_OK) return r;
    bool repaired = !b->valid(record);
    if (repaired && (!startup || slot < PRESET_USER || b->selected != PRESET_NONE ||
                     !recover || !recover(record) || !b->valid(record))) return PRESET_CORRUPT;
    r = b->apply(record);
    if (r == PRESET_LOST) b->selected = PRESET_NONE;
    if (r != PRESET_OK) return r;
    b->selected = slot;
    if (repaired) return PRESET_RECOVERED;
    if (startup || !b->store) return PRESET_OK;
    if (metadata != PRESET_OK) return PRESET_NOT_REMEMBERED;
    if (catalog[LAST] == slot) return PRESET_OK;
    catalog[LAST] = (uint8_t)slot;
    return write_file(b, PRESET_COUNT, catalog) ? PRESET_OK : PRESET_NOT_REMEMBERED;
}

preset_result preset_recall(preset_bank *b, unsigned slot) {
    return select_sound(b, slot, false, NULL);
}

preset_result preset_reset(preset_bank *b) {
    return b ? preset_recall(b, b->selected) : PRESET_INVALID;
}

preset_result preset_restore(preset_bank *b, unsigned first_boot, bool (*recover)(uint8_t *)) {
    return select_sound(b, first_boot, true, recover);
}
