/* SPDX-License-Identifier: MIT */
/* Included by a module with a private preset_bank named bank. */
static int32_t bank_operation(const modula_host_v1 *host, unsigned op, unsigned slot) {
    modula_sound_v1 *s = host->sound;
    if (!s || slot >= PRESET_COUNT || bank.size > sizeof(s->bytes)) return -1;
    if (op == MODULA_MODULE_FETCH) {
        s->identity = bank.identity;
        s->schema = bank.schema;
        s->program = slot;
        s->size = bank.size;
        preset_result r = preset_get(&bank, slot, s->bytes, bank.size);
        return r == PRESET_OK ? 0 : r == PRESET_EMPTY ? 1 : -1;
    }
    if (s->identity != bank.identity || s->schema != bank.schema ||
        s->size != bank.size || !bank.valid(s->bytes)) return -1;
    if (op == MODULA_MODULE_VALIDATE) return 0;
    if (op != MODULA_MODULE_PUT || slot < PRESET_USER) return -1;
    return preset_save(&bank, slot, s->bytes, bank.size) == PRESET_OK ? 0 : -1;
}
