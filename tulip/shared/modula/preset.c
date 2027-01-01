/* SPDX-License-Identifier: MIT */
#include "preset.h"
#include "record.h"
#include <stdio.h>
#include <string.h>

/* Two bitmaps and the last selected slot form the single commit point.
 * Keys 0..127 are two copies per user slot. Key 128 is the catalog. */
enum { COPY = 8, LAST = 16, CATALOG = 17, HEADER = 12, CHECK = 4, NAME = 16 };

static bool configured(const preset_bank *b) {
    return b && b->identity && b->schema && b->size && b->size <= PRESET_MAX &&
           (!b->legacy_size || (b->upgrade && b->legacy_schema && b->legacy_size < b->size)) &&
           (!b->prefix_size || (b->prefix_schema && b->prefix_size < b->size && b->prefix_size != b->legacy_size)) &&
           b->factory && b->valid && b->apply &&
           (!b->store || (b->store->read && b->store->replace));
}

static void header(const preset_bank *b, unsigned key, uint8_t *p, char *name) {
    snprintf(name, NAME, "p%08lx-%03u", (unsigned long)b->identity, key);
    p[0] = 'M'; p[1] = 'P'; p[2] = 1; p[3] = (uint8_t)key;
    record_put32(p + 4, b->identity);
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
    bool prefix = key != PRESET_COUNT && b->prefix_size && bytes[10] == b->prefix_size;
    if (prefix) {
        expected[8] = (uint8_t)b->prefix_schema;
        expected[9] = (uint8_t)(b->prefix_schema >> 8);
        expected[10] = expected[11] = b->prefix_size;
    }
    if (legacy) {
        expected[8] = (uint8_t)b->legacy_schema;
        expected[9] = (uint8_t)(b->legacy_schema >> 8);
        expected[10] = expected[11] = b->legacy_size;
    }
    if (memcmp(expected, bytes, HEADER)) return PRESET_INCOMPATIBLE;
    if (n != (size_t)HEADER + expected[11] + CHECK) return PRESET_CORRUPT;
    record_put32(check, record_checksum(bytes, n - CHECK));
    if (memcmp(check, bytes + n - CHECK, CHECK)) return PRESET_CORRUPT;
    if (legacy || prefix) memset(data, 0, b->size);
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
    record_put32(bytes + HEADER + length, record_checksum(bytes, HEADER + length));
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

static preset_result commit_record(preset_bank *b, unsigned slot, const uint8_t *data) {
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

preset_result preset_save(preset_bank *b, unsigned slot, const void *data, size_t size) {
    if (!configured(b) || !data || size != b->size || slot >= PRESET_COUNT) return PRESET_INVALID;
    if (slot < PRESET_USER) return PRESET_READ_ONLY;
    if (!b->valid(data)) return PRESET_INVALID;
    if (!b->store) return PRESET_IO;
    return commit_record(b, slot, data);
}

preset_result preset_import(preset_bank *b, const uint8_t mask[8],
                            const uint8_t *records, size_t size) {
    if (!configured(b) || !b->store || !mask || !records ||
        size != (PRESET_COUNT-PRESET_USER)*b->size) return PRESET_INVALID;
    uint8_t catalog[CATALOG];
    preset_result result = catalog_read(b,catalog);
    if (result != PRESET_OK) return result;
    unsigned count = 0;
    for (unsigned i=0; i<PRESET_COUNT-PRESET_USER; i++) {
        if (!(mask[i/8] & (1u << (i%8)))) continue;
        if (!b->valid(records+i*b->size)) return PRESET_INVALID;
        count++;
    }
    if (!count) return PRESET_EMPTY;
    for (unsigned i=0; i<PRESET_COUNT-PRESET_USER; i++) {
        unsigned bit = 1u << (i%8);
        if (!(mask[i/8] & bit)) continue;
        catalog[i/8] |= bit;
        catalog[COPY+i/8] ^= bit;
        if (catalog[LAST]==PRESET_NONE) catalog[LAST]=PRESET_USER+i;
        if (!write_file(b,key_for(catalog,PRESET_USER+i),records+i*b->size)) return PRESET_IO;
    }
    return write_file(b,PRESET_COUNT,catalog) ? PRESET_OK : PRESET_IO;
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

void preset_session_open(preset_session *s, preset_bank *bank) {
    s->bank = bank;
    s->target = s->remember = PRESET_NONE;
    s->stopping = s->switched = false;
    s->active = NULL;
    uint8_t catalog[CATALOG];
    preset_result metadata = configured(bank) ? catalog_read(bank, catalog) : PRESET_INVALID;
    for (unsigned i = 0; i < PRESET_COUNT - PRESET_USER; ++i) {
        preset_result result = metadata;
        if (result == PRESET_OK) result = load(bank, PRESET_USER + i, catalog, s->records[i]);
        if (result == PRESET_OK && !bank->valid(s->records[i])) result = PRESET_CORRUPT;
        s->status[i] = result;
    }
}

preset_result preset_cached_get(const preset_session *s, unsigned slot, uint8_t *data, size_t size) {
    if (slot >= PRESET_COUNT || !data || size != s->bank->size) return PRESET_INVALID;
    if (slot < PRESET_USER) return preset_get(s->bank, slot, data, s->bank->size);
    unsigned i = slot - PRESET_USER;
    if (s->status[i] == PRESET_OK) memcpy(data, s->records[i], s->bank->size);
    return s->status[i];
}

preset_result preset_cached_recall(preset_session *s, unsigned slot) {
    if (slot >= PRESET_COUNT) return PRESET_INVALID;
    if (s->stopping || slot == s->target) return PRESET_BUSY;
    uint8_t data[PRESET_MAX];
    preset_result r = preset_cached_get(s, slot, data, s->bank->size);
    if (r != PRESET_OK) return r;
    r = s->bank->apply(data);
    if (r == PRESET_LOST) {
        s->bank->selected = PRESET_NONE;
        s->switched = true;
    }
    if (r == PRESET_OK) {
        s->bank->selected = slot;
        s->switched = true; // Includes returning to the same slot during Save.
        if (s->bank->store) s->remember = slot;
    }
    return r;
}

preset_result preset_submit(preset_session *s, unsigned slot, const void *data, size_t size,
                            bool overwrite) {
    const preset_bank *b = s->bank;
    if (s->stopping || s->target != PRESET_NONE) return PRESET_BUSY;
    if (!configured(b) || !data || size != b->size || slot >= PRESET_COUNT ||
        b->selected == PRESET_NONE || !b->valid(data)) return PRESET_INVALID;
    if (slot < PRESET_USER) return PRESET_READ_ONLY;
    preset_result status = s->status[slot - PRESET_USER];
    if (!b->store || status == PRESET_IO || (!overwrite && status != PRESET_EMPTY)) return PRESET_IO;
    memcpy(s->snapshot, data, size);
    s->target = slot;
    s->switched = false;
    return PRESET_OK;
}

bool preset_dispatch(preset_session *s, preset_job *job) {
    if (!job || s->active) return false;
    bool save = s->target != PRESET_NONE;
    if (!save && s->remember == PRESET_NONE) return false;
    s->active = job;
    job->bank = *s->bank;
    job->save = save;
    job->slot = save ? s->target : s->remember;
    job->data = save ? s->snapshot : NULL;
    if (!save) s->remember = PRESET_NONE;
    return true;
}

void preset_execute(preset_job *job) {
    preset_bank *b = &job->bank;
    if (job->save) {
        job->result = commit_record(b, job->slot, job->data);
        return;
    }
    uint8_t catalog[CATALOG];
    job->result = catalog_read(b, catalog);
    if (job->result != PRESET_OK || catalog[LAST] == job->slot) return;
    if (job->slot >= PRESET_USER && !occupied(catalog, job->slot)) {
        job->result = PRESET_EMPTY;
        return;
    }
    catalog[LAST] = (uint8_t)job->slot;
    if (!write_file(b, PRESET_COUNT, catalog)) job->result = PRESET_IO;
}

bool preset_complete(preset_session *s, const preset_job *job) {
    if (!job || s->active != job || s->bank->identity != job->bank.identity ||
        s->bank->schema != job->bank.schema || s->bank->size != job->bank.size ||
        s->bank->store != job->bank.store) return false;
    s->active = NULL;
    if (!job->save || s->target != job->slot) return false;
    s->target = PRESET_NONE;
    if (job->result != PRESET_OK) return false;
    unsigned i = job->slot - PRESET_USER;
    memcpy(s->records[i], job->data, s->bank->size);
    s->status[i] = PRESET_OK;
    if (s->switched) return false;
    s->bank->selected = job->slot;
    s->remember = PRESET_NONE;
    return true;
}
