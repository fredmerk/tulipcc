/* SPDX-License-Identifier: MIT */
#include "modula/module.h"
#include "modula/noju_parameters.h"
#include "modula/noju_presets.h"
#include "amy.h"
#include <stdio.h>

enum { JUNO_CHANNEL = 1 };
enum { JUNO_OSCS_PER_VOICE = 6 };
enum { NOJU_MAX_PATCH_DELTAS = 96 };
extern uint16_t *voice_to_base_osc;
extern struct delta *free_deltas_pool;
extern bool modula_amy_instrument_idle(int instrument_number);
extern bool modula_amy_try_grab_queue_lock(void);
extern void add_deltas_to_queue_with_baseosc(struct delta *delta, int base,
                                             uint16_t oscs, struct delta **queue,
                                             uint32_t time);
/* Far above one render block on either target, but bounded for the control
 * owner when a render worker stalls while holding the render lock. */
enum { JUNO_LOCK_TIMEOUT_MS = 100 };

typedef struct {
    unsigned wave, hz, gain, pan, cutoff;
} noju_tone;

typedef struct {
    const char *name;
    unsigned attack, decay, sustain, release;
    noju_tone tones[2];
} noju_patch;

/* Original Modula patches, MIT. Times are milliseconds, gain/pan/sustain
 * are percentages, and cutoff 0 bypasses the filter. Each tone is confined
 * to oscillator 0 or 5 within the existing six-oscillator voice. */
static const noju_patch noju_bank[] = {
    [NOJU_PRESET_INIT] = {
        "Init", 12, 90, 78, 110, {{SINE, 440, 30, 50, 0}, {SINE, 440, 0, 50, 0}},
    },
    [NOJU_PRESET_BASS] = {
        "Bass", 7, 140, 66, 85, {{TRIANGLE, 440, 28, 50, 980}, {SINE, 220, 21, 50, 0}},
    },
    [NOJU_PRESET_PLUCK] = {
        "Pluck", 3, 155, 0, 75, {{PULSE, 440, 23, 42, 3400}, {TRIANGLE, 880, 10, 58, 0}},
    },
    [NOJU_PRESET_PAD] = {
        "Pad", 480, 730, 73, 820, {{TRIANGLE, 439, 21, 19, 1900}, {TRIANGLE, 442, 19, 81, 2300}},
    },
};

static noju_preset_id current_preset;
static uint8_t current_pan[2];

static const noju_patch *noju_find_patch(noju_preset_id id) {
    if ((unsigned)id >= sizeof(noju_bank) / sizeof(noju_bank[0]) || !noju_bank[id].name)
        return NULL;
    return &noju_bank[id];
}

const char *modula_noju_preset_name(noju_preset_id id) {
    const noju_patch *patch = noju_find_patch(id);
    return patch ? patch->name : NULL;
}

noju_preset_id modula_noju_current_preset(void) {
    return current_preset;
}

bool modula_noju_get_parameter(noju_parameter_id id, unsigned *percent) {
    unsigned tone = (unsigned)id - NOJU_PARAM_TONE_A_PAN;
    if (tone >= sizeof(current_pan) || !percent || current_preset == NOJU_PRESET_NONE)
        return false;
    *percent = current_pan[tone];
    return true;
}

bool modula_noju_is_edited(void) {
    const noju_patch *preset = noju_find_patch(current_preset);
    return preset && (current_pan[0] != preset->tones[0].pan ||
                      current_pan[1] != preset->tones[1].pan);
}

static bool juno_init(unsigned char *state) {
    *state = JUNO_CHANNEL;
    current_preset = NOJU_PRESET_NONE;
    return true;
}

static bool juno_voice_bases(uint8_t channel, uint16_t bases[NOJU_VOICE_COUNT]) {
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    if (instrument_get_num_voices(channel, voices) != NOJU_VOICE_COUNT) return false;
    // osc_to_voice is allocated by AMY's patch init and cleared on its deinit.
    if (osc_to_voice == NULL || voice_to_base_osc == NULL ||
        instrument_get_oscs_per_voice(channel) != JUNO_OSCS_PER_VOICE) return false;

    // AMY can register a voice even when no oscillator block was available for it.
    for (size_t voice = 0; voice < NOJU_VOICE_COUNT; ++voice) {
        uint16_t id = voices[voice];
        if (id >= amy_global.config.max_voices) return false;
        for (size_t prior = 0; prior < voice; ++prior) {
            if (voices[prior] == id) return false;
        }
        size_t base = voice_to_base_osc[id];
        if (base + JUNO_OSCS_PER_VOICE > AMY_OSCS) return false;
        for (size_t osc = 0; osc < AMY_OSCS; ++osc) {
            bool in_block = osc >= base && osc < base + JUNO_OSCS_PER_VOICE;
            if ((osc_to_voice[osc] == id) != in_block) return false;
        }
        bases[voice] = (uint16_t)base;
    }
    return true;
}

static bool noju_pan_targets(unsigned tone, uint16_t oscs[NOJU_VOICE_COUNT]) {
    if (!juno_voice_bases(JUNO_CHANNEL, oscs)) return false;
    for (unsigned voice = 0; voice < NOJU_VOICE_COUNT; ++voice) {
        oscs[voice] += tone * (JUNO_OSCS_PER_VOICE - 1);
        if (!synth[oscs[voice]]) return false;
    }
    return true;
}

/* The caller holds render and queue locks, in that order. Populate a complete
 * batch from the existing free list before linking it into the live queue. */
static bool noju_queue_pan(const uint16_t oscs[NOJU_VOICE_COUNT], unsigned percent) {
    struct delta *first = free_deltas_pool;
    struct delta **after = &free_deltas_pool;
    for (unsigned voice = 0; voice < NOJU_VOICE_COUNT; ++voice) {
        if (!*after) return false;
        after = &(*after)->next;
    }

    uint32_t now = amy_sysclock();
    struct delta **insert = &amy_global.delta_queue;
    while (*insert && AMY_TIME_GEQ(now, (*insert)->time)) insert = &(*insert)->next;

    float pan = (float)percent / 100.0f;
    struct delta *entry = first;
    for (unsigned voice = 0; voice < NOJU_VOICE_COUNT; ++voice) {
        entry->time = now;
        entry->osc = oscs[voice];
        entry->param = PAN + COEF_CONST;
        entry->data.f = pan;
        entry = entry->next;
    }
    free_deltas_pool = *after;
    *after = *insert;
    *insert = first;
    amy_global.delta_qsize += NOJU_VOICE_COUNT;
    return true;
}

noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int percent) {
    unsigned tone = (unsigned)id - NOJU_PARAM_TONE_A_PAN;
    if (tone >= sizeof(current_pan) || percent < 0 || percent > 100) return NOJU_PARAM_INVALID;
    if (current_preset == NOJU_PRESET_NONE) return NOJU_PARAM_INACTIVE;
    if (!amy_try_grab_render_lock(0)) return NOJU_PARAM_BUSY;

    uint16_t oscs[NOJU_VOICE_COUNT];
    noju_parameter_result result = NOJU_PARAM_FAILED;
    if (noju_pan_targets(tone, oscs)) {
        result = NOJU_PARAM_BUSY;
        if (modula_amy_try_grab_queue_lock()) {
            result = NOJU_PARAM_QUEUE_FULL;
            if (noju_queue_pan(oscs, (unsigned)percent)) {
                current_pan[tone] = (uint8_t)percent;
                result = NOJU_PARAM_OK;
            }
            amy_release_lock();
        }
    }
    amy_release_render_lock();
    return result;
}

static void juno_release(uint8_t channel) {
    amy_event event = amy_default_event();
    event.synth = channel;
    event.num_voices = 0;
    amy_add_event(&event);
}

static bool noju_format_patch(const noju_patch *patch, char *wire, size_t capacity) {
    if (patch->attack > 5000 || patch->decay > 5000 || patch->release > 5000 ||
        patch->sustain > 99) return false;
    for (unsigned i = 0; i < 2; ++i) {
        const noju_tone *tone = &patch->tones[i];
        if (tone->wave > TRIANGLE || tone->hz < 20 || tone->hz > 20000 ||
            tone->gain > 99 || tone->pan > 100 || tone->cutoff > 20000) return false;
        int length = snprintf(wire, capacity,
            "v%uw%uf%u,1,0,0,0,0,1a0.%02u,0,%u,%uQ%u.%02uG%uF%uA%u,1,%u,0.%02u,%u,0Z",
            i * (JUNO_OSCS_PER_VOICE - 1u), tone->wave, tone->hz,
            tone->gain, tone->gain ? 1u : 0u, tone->gain ? 1u : 0u,
            tone->pan / 100, tone->pan % 100,
            tone->cutoff ? 1u : 0u, tone->cutoff ? tone->cutoff : 1000u,
            patch->attack, patch->decay, patch->sustain, patch->release);
        if (length < 0 || (size_t)length >= capacity) return false;
        wire += length;
        capacity -= (size_t)length;
    }
    /* Synth Note On fans out to the whole block. Default oscillators are
     * sine waves, so explicitly mute every reserved, unused oscillator. */
    int length = snprintf(wire, capacity, "v1a0,0,0,0Zv2a0,0,0,0Zv3a0,0,0,0Zv4a0,0,0,0Z");
    return length >= 0 && (size_t)length < capacity;
}

static bool juno_recall_idle(const uint16_t bases[NOJU_VOICE_COUNT]) {
    amy_grab_lock();
    bool empty = amy_global.delta_queue == NULL;
    amy_release_lock();
    if (!empty || !modula_amy_instrument_idle(JUNO_CHANNEL)) return false;
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        for (unsigned i = 0; i < JUNO_OSCS_PER_VOICE; ++i) {
            const struct synthinfo *osc = synth[bases[v] + i];
            if (osc && osc->status == SYNTH_AUDIBLE) return false;
        }
    }
    return true;
}

static bool noju_delta_capacity(void) {
    /* Reserve enough existing pool entries for the temporary patch, six
     * replays and voice resets or frees. Never grow AMY's delta pool here. */
    unsigned needed = NOJU_MAX_PATCH_DELTAS * (1 + NOJU_VOICE_COUNT) +
                      2 * JUNO_OSCS_PER_VOICE * NOJU_VOICE_COUNT;
    amy_grab_lock();
    const struct delta *free_delta = free_deltas_pool;
    while (free_delta && needed) {
        free_delta = free_delta->next;
        --needed;
    }
    amy_release_lock();
    return needed == 0;
}

/* Always called with the serialized owner and render lock. Store a trusted
 * wire template in AMY's scratch space, then replay it into the owned blocks. */
static noju_recall_result noju_apply(noju_preset_id id, const noju_patch *patch, bool startup) {
    uint16_t bases[NOJU_VOICE_COUNT];
    if (!startup) {
        if (!juno_voice_bases(JUNO_CHANNEL, bases)) return NOJU_RECALL_FAILED;
        if (!juno_recall_idle(bases)) return NOJU_RECALL_BUSY;
        for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
            for (unsigned i = 0; i < JUNO_OSCS_PER_VOICE; ++i) {
                if (!synth[bases[v] + i]) return NOJU_RECALL_FAILED;
            }
        }
    } else {
        amy_settle_deltas();
    }

    char wire[256];
    if (!noju_format_patch(patch, wire, sizeof(wire)) || !noju_delta_capacity())
        return NOJU_RECALL_FAILED;
    uint32_t oom = amy_get_oom_count();
    uint32_t now = amy_sysclock();
    amy_event saved = amy_default_event();
    saved.synth = JUNO_CHANNEL;
    saved.time = now;
    patches_store_patch(&saved, wire);
    if (!AMY_IS_SET(saved.patch_number)) return NOJU_RECALL_FAILED;
    struct delta **stored = queue_for_patch_number(saved.patch_number);
    int32_t count = stored ? delta_list_len(*stored) : 0;
    if (count <= 0 || count > NOJU_MAX_PATCH_DELTAS || amy_get_oom_count() != oom) {
        patches_reset_patch(saved.patch_number);
        return NOJU_RECALL_FAILED;
    }

    if (startup) {
        amy_event allocate = amy_default_event();
        allocate.synth = JUNO_CHANNEL;
        allocate.num_voices = NOJU_VOICE_COUNT;
        allocate.oscs_per_voice = JUNO_OSCS_PER_VOICE;
        allocate.time = now;
        patches_load_patch(&allocate);
        if (!juno_voice_bases(JUNO_CHANNEL, bases)) goto failed;
        amy_settle_deltas();
    }
    const uint16_t bus = (uint16_t)instrument_get_bus(JUNO_CHANNEL);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        for (unsigned i = 0; i < JUNO_OSCS_PER_VOICE; ++i)
            reset_osc(bases[v] + i);
        add_deltas_to_queue_with_baseosc(*stored, bases[v], JUNO_OSCS_PER_VOICE,
                                        &amy_global.delta_queue, now);
    }
    amy_settle_deltas();
    if (amy_get_oom_count() != oom || !juno_voice_bases(JUNO_CHANNEL, bases)) goto failed;
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        for (unsigned i = 0; i < JUNO_OSCS_PER_VOICE; ++i) {
            if (!synth[bases[v] + i]) goto failed;
            synth[bases[v] + i]->bus = bus;
        }
    }
    patches_reset_patch(saved.patch_number);
    current_pan[0] = (uint8_t)patch->tones[0].pan;
    current_pan[1] = (uint8_t)patch->tones[1].pan;
    current_preset = id;
    return NOJU_RECALL_OK;

failed:
    patches_reset_patch(saved.patch_number);
    if (instrument_number_exists(JUNO_CHANNEL, NULL)) juno_release(JUNO_CHANNEL);
    amy_settle_deltas();
    current_preset = NOJU_PRESET_NONE;
    return NOJU_RECALL_FAILED;
}

noju_recall_result modula_noju_recall(noju_preset_id id) {
    const noju_patch *patch = noju_find_patch(id);
    if (!patch) return NOJU_RECALL_INVALID;
    if (current_preset == NOJU_PRESET_NONE) return NOJU_RECALL_INACTIVE;
    if (!amy_try_grab_render_lock(JUNO_LOCK_TIMEOUT_MS)) return NOJU_RECALL_BUSY;
    noju_recall_result result = noju_apply(id, patch, false);
    amy_release_render_lock();
    return result;
}

static bool juno_activate(unsigned char *state) {
    uint8_t channel = *state;
    // The render lock exists only while the core is initialized. The pin
    // keeps ESP core teardown away until this instrument is released.
    if (amy_core_pin() != AMY_OK) return false;
    if (!amy_try_grab_render_lock(JUNO_LOCK_TIMEOUT_MS)) {
        amy_core_unpin();
        return false;
    }
    bool activated = !instrument_number_exists(channel, NULL) &&
        noju_apply(NOJU_PRESET_INIT, noju_find_patch(NOJU_PRESET_INIT), true) == NOJU_RECALL_OK;
    amy_release_render_lock();
    if (!activated) amy_core_unpin();
    return activated;
}

static bool juno_deactivate(unsigned char *state) {
    // The active pin keeps the core and its render lock valid here.
    if (!amy_try_grab_render_lock(JUNO_LOCK_TIMEOUT_MS)) return false;
    if (instrument_number_exists(*state, NULL)) juno_release(*state);
    current_preset = NOJU_PRESET_NONE;
    amy_release_render_lock();
    amy_core_unpin();
    return true;
}

static void juno_deinit(unsigned char *state) {
    (void)state;
}

const modula_module_descriptor modula_juno_module = {
    .identifier = "juno",
    .name = "Juno-6",
    .version = "1",
    .state_size = sizeof(unsigned char),
    .state_alignment = 1,
    .init = juno_init,
    .deinit = juno_deinit,
    .activate = juno_activate,
    .deactivate = juno_deactivate,
};
