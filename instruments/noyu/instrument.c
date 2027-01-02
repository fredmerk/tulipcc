/* SPDX-License-Identifier: MIT */
#include "module_v1.h"
#include "panel.h"
#define MODULA_SERVICE_CLIENT
#include "services.h"

enum { LIGHT, WARMTH, GRAIN, DRIFT, AIR, YANCHA, BLOOM, FADE, CONTROL_COUNT };
static const char *const names[] = {
    "LIGHT", "WARMTH", "GRAIN", "DRIFT", "AIR", "YANCHA", "BLOOM", "FADE"
};
static const uint8_t factory_sounds[][CONTROL_COUNT] = {
    {14, 78, 16, 24, 55, 12, 53, 64}, /* Dream */
    {90, 5, 56, 19, 94, 0, 15, 36}, /* Silver Air */
    {46, 69, 86, 61, 73, 76, 68, 86}, /* Afterglow */
};
static const char *const factory_names[] = {"Dream", "Silver Air", "Afterglow"};
enum { PRESET_NAME = 12, RECORD_SIZE = CONTROL_COUNT + PRESET_NAME };
typedef struct {
    uint8_t values[CONTROL_COUNT];
    char name[PRESET_NAME + 1];
} noyu_state;
static noyu_state *active;
static const modula_host_v1 *owner;
static const amy_voice_layout layout = {
    .channel = 1, .voices = 6, .stride = 8, .offsets = {0, 1, 2},
    .lowpass = AMY_WIRE_LPF, .auxiliary = true,
    .smooth_ms = 100, .filter_smooth_ms = 120
};

static bool named(const char *name) {
    if (!*name || *name == ' ') return false;
    for (unsigned i = 0; i <= PRESET_NAME; i++) {
        unsigned char c = name[i];
        if (!c) return name[i-1] != ' ';
        if (c < ' ' || c > '~' || c == '*') return false;
    }
    return false;
}

static void write_name(uint8_t *bytes, const char *name) {
    unsigned i = 0;
    for (; i < PRESET_NAME && name[i]; i++) bytes[CONTROL_COUNT+i] = name[i];
    for (; i < PRESET_NAME; i++) bytes[CONTROL_COUNT+i] = 0;
}

static void read_name(char name[PRESET_NAME + 1], const uint8_t *bytes) {
    for (unsigned i = 0; i < PRESET_NAME; i++) name[i] = bytes[CONTROL_COUNT+i];
    name[PRESET_NAME] = 0;
}

static bool factory(unsigned slot, uint8_t *bytes) {
    if (slot >= sizeof(factory_sounds) / sizeof(factory_sounds[0])) return false;
    for (unsigned i = 0; i < CONTROL_COUNT; i++) bytes[i] = factory_sounds[slot][i];
    write_name(bytes, factory_names[slot]);
    return true;
}
static bool valid(const uint8_t *bytes) {
    for (unsigned i = 0; i < CONTROL_COUNT; i++) if (bytes[i] > 100) return false;
    char name[PRESET_NAME + 1];
    read_name(name, bytes);
    if (!named(name)) return false;
    for (unsigned i = strlen(name); i < PRESET_NAME; i++)
        if (bytes[CONTROL_COUNT+i]) return false;
    return true;
}
static bool upgrade(unsigned slot, uint8_t *bytes) {
    char name[PRESET_NAME + 1];
    if (slot < sizeof(factory_names) / sizeof(factory_names[0]))
        write_name(bytes, factory_names[slot]);
    else {
        snprintf(name, sizeof(name), "User %03u", slot+1);
        write_name(bytes, name);
    }
    return valid(bytes);
}
static void capture_sound(uint8_t *bytes, const char *name) {
    for (unsigned i = 0; i < CONTROL_COUNT; i++) bytes[i] = active->values[i];
    write_name(bytes, name);
}

/* Keep the operator feedback fixed and fade in its output through the
 * gain-only lane. The dry voices keep their pitch and articulation. */
static bool make_patch(const uint8_t *v, amy_voice_patch *patch,
                       amy_voice_target targets[AMY_EDIT_SLOTS]) {
    unsigned grit = v[GRAIN];
    unsigned yancha = v[YANCHA];
    unsigned fm_gain = (yancha * (70 + yancha)) / 65;
    if (yancha > 45) fm_gain += 12 * (yancha - 45);
    unsigned body = 470 - 26 * v[LIGHT] / 10 - fm_gain / 17;
    unsigned color = 38 + 48 * v[LIGHT] / 10 + grit;
    unsigned cutoff = 300 + 20 * v[LIGHT] + 42 * (100 - v[WARMTH]);
    if (grit >= 56) color = color * 84 / 100;
    else if (grit >= 50) {
        /* Near the switch, a bright filter exposes more of the pulse's
         * energy. Trim that onset and return to the original gain at 56. */
        unsigned excess = cutoff > 2500 ? cutoff - 2500 : 0;
        if (excess > 3500) excess = 3500;
        unsigned onset = 92 - 24 * excess / 3500;
        unsigned blend = grit - 50;
        color = color * (onset * (6 - blend) + 84 * blend) / 600;
    }
    /* At the top of the control, make room for the moving layer. */
    if (yancha > 70) {
        unsigned dry_mix = 100 - (yancha - 70);
        body = body * dry_mix / 100;
        color = color * dry_mix / 100;
    }
    unsigned spread = v[AIR] * 42 / 100;
    unsigned attack = 85 + 15 * v[BLOOM];
    unsigned release = 180 + 25 * v[FADE];
    unsigned duty = 49 - grit / 10;
    unsigned wave = grit < 50 ? AMY_WIRE_TRIANGLE : AMY_WIRE_PULSE;

    patch->cents[0] = 0;
    patch->cents[1] = 1 + v[DRIFT] / 5;
    patch->auxiliary_gain = fm_gain / 1000.0f;
    for (unsigned i = 0; i < AMY_EDIT_SLOTS; i++) {
        targets[i] = (amy_voice_target) {
            .wave = i ? wave : AMY_WIRE_SINE,
            .cents = patch->cents[i], .gain = (i ? color : body) / 1000.0f,
            .hz = 440, .duty = duty / 100.0f,
            .pan = (i ? 50 + spread : 50 - spread) / 100.0f,
            .cutoff = cutoff, .q = 0.72f, .attack = attack + 70 * i,
            .decay = 1200, .sustain = 0.75f,
            .release = release, .filter = true
        };
    }

    /* Algorithm 5 feeds the self-modulating operator 6 into carrier 5.
     * LFO 4 moves pitch and pan on the FM layer. It also varies the
     * rate and depth of LFO 6, which makes smooth dips in FM gain.
     * The dry path sustains underneath. There is no random timer. */
    int length = snprintf(patch->wire, sizeof(patch->wire),
        "v0w0f440,1a.%03uQ.%02uG1F%uR.72A%u,1,1200,.75,%u,0Z"
        "v1w%uL4f440,1,,,,-.009,1a.%03uQ.%02uG1F%uR.72d.%02uA%u,1,1200,.75,%u,0Z"
        "v2w8o5O5,7b.78L4,6f440,1,,,,.023a.%03u,,,,,,,,,.24G1F2400R.60Q.53,,,,,.32A520,1,900,.7,1250,0Z"
        "v3w5a.008G1F1500Z"
        "v4w0f.37a1,0,0Zv5w0I.731a.94,0,0Zv6w0L4f2,,,,,.23a.52,,,,,.085Zv7w0I1.49a.98,0,0Z",
        body, 50-spread, cutoff, attack, release,
        wave, color, 50+spread, cutoff, duty, attack+70, release, fm_gain);
    return length > 0 && (size_t)length < sizeof(patch->wire);
}

static preset_result apply_values(const uint8_t *bytes) {
    /* MIDI, presets and the panel all commit through this control-owner path.
     * Publish values only after the public voice service accepts the target. */
    amy_voice_patch patch;
    amy_voice_target targets[AMY_EDIT_SLOTS];
    if (!active || !make_patch(bytes, &patch, targets) ||
        amy_voice_recall(&patch, targets) != AMY_EDIT_OK) return PRESET_FAILED;
    for (unsigned i = 0; i < CONTROL_COUNT; i++) active->values[i] = bytes[i];
    return PRESET_OK;
}
static preset_result apply(const uint8_t *bytes) {
    if (!valid(bytes)) return PRESET_INVALID;
    preset_result result = apply_values(bytes);
    if (result == PRESET_OK) read_name(active->name, bytes);
    return result;
}
static preset_bank bank = {
    .identity = MODULA_BANK_ID, .schema = 1, .size = RECORD_SIZE,
    .factory = factory, .valid = valid, .apply = apply, .selected = PRESET_NONE,
    .legacy_schema = 1, .legacy_size = CONTROL_COUNT, .upgrade = upgrade
};
#include "bank_ops.h"

#ifdef MX_PANEL_CLIENT
#include "panel_impl.h"
#endif

MODULA_EXPORT int32_t modula_instrument_v1(const modula_host_v1 *host, void *storage,
                                          uint32_t op, uint32_t id, uint32_t value) {
    if (!host || host->abi != MODULA_ABI_V1 || host->bytes < sizeof(*host) ||
        !host->services || host->services->bytes < sizeof(*services) || !host->note)
        return -1;
    if (op == MODULA_MODULE_PROBE) return sizeof(noyu_state);
    if (op == MODULA_MODULE_BANK && !storage && host->preset && !active) {
        services = host->services;
        bank.store = host->storage;
        *host->preset = &bank;
        return 0;
    }
    if (!storage) return -1;
    noyu_state *state = storage;
    if (op == MODULA_MODULE_START) {
        if (active) return -1;
        amy_voice_patch patch;
        amy_voice_target targets[AMY_EDIT_SLOTS];
        services = host->services;
        uint8_t initial[RECORD_SIZE];
        if (!factory(0, initial) || !make_patch(initial, &patch, targets) ||
            !amy_voice_open(&layout, &patch)) {
            services = NULL;
            return -1;
        }
        for (unsigned i = 0; i < CONTROL_COUNT; i++) state->values[i] = initial[i];
        read_name(state->name, initial);
        active = state;
        owner = host;
        bank.store = host->storage;
        bank.selected = 0;
        return 0;
    }
    if (state != active || host != owner) return -1;
    switch (op) {
    case MODULA_MODULE_DESCRIBE:
    case MODULA_MODULE_DETAIL: {
        modula_detail_v1 *d = host->detail;
        if (!d || (op == MODULA_MODULE_DETAIL && (!id || id > CONTROL_COUNT))) return -1;
        d->identity = bank.identity;
        d->schema = bank.schema;
        d->count = CONTROL_COUNT;
        if (op == MODULA_MODULE_DETAIL) {
            d->low = 0;
            d->high = 100;
            d->initial = factory_sounds[0][id-1];
            d->default_cc = 0;
            strcpy(d->label, names[id-1]);
        } else {
            if (host->preset) *host->preset = &bank;
#ifdef MX_PANEL_CLIENT
            if (host->panel) *host->panel = &noyu_panel;
#endif
        }
        return 0;
    }
    case MODULA_MODULE_READ:
        return id && id <= CONTROL_COUNT ? state->values[id-1] : -1;
    case MODULA_MODULE_PARAMETER: {
        if (!id || id > CONTROL_COUNT || value > 100) return -1;
        noyu_state next = *state;
        next.values[id-1] = value;
        return apply_values(next.values) == PRESET_OK ? 0 : -1;
    }
    case MODULA_MODULE_NOTE:
        return id < 128 && value < 128 ? host->note(host->context, id, value) : -1;
    case MODULA_MODULE_PROGRAM:
        return preset_recall(&bank, id) == PRESET_OK ? 0 : -1;
    case MODULA_MODULE_CAPTURE:
        if (!host->sound || bank.selected >= PRESET_COUNT) return -1;
        host->sound->identity = bank.identity;
        host->sound->schema = bank.schema;
        host->sound->program = bank.selected;
        host->sound->size = bank.size;
        capture_sound(host->sound->bytes, state->name);
        return 0;
    case MODULA_MODULE_RESTORE: {
        const modula_sound_v1 *snapshot = host->sound;
        if (!snapshot || snapshot->identity != bank.identity || snapshot->schema != bank.schema ||
            snapshot->program >= PRESET_COUNT) return -1;
        if (snapshot->size == CONTROL_COUNT) {
            uint8_t legacy[RECORD_SIZE];
            for (unsigned i = 0; i < CONTROL_COUNT; i++) legacy[i] = snapshot->bytes[i];
            if (!upgrade(snapshot->program, legacy) || apply(legacy) != PRESET_OK) return -1;
        } else if (snapshot->size != bank.size || apply(snapshot->bytes) != PRESET_OK) return -1;
        bank.selected = snapshot->program;
        return 0;
    }
    case MODULA_MODULE_STOP:
        if (!amy_voice_close()) return -1;
        active = NULL;
        owner = NULL;
        services = NULL;
        bank.store = NULL;
        bank.selected = PRESET_NONE;
        return 0;
    default:
        return op >= MODULA_MODULE_FETCH ? bank_operation(host, op, id) : -1;
    }
}
