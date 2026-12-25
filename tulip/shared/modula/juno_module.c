/* SPDX-License-Identifier: MIT */
#include "modula/module.h"
#include "modula/noju_parameters.h"
#include "modula/noju_presets.h"
#include "amy.h"
#include <stdio.h>
#include <string.h>

enum { JUNO_CHANNEL = 1 };
enum { JUNO_OSCS_PER_VOICE = 6 };
enum { NOJU_MAX_PATCH_DELTAS = 96 };
#ifndef NOJU_SMOOTH_MS
#define NOJU_SMOOTH_MS 100  /* Alternate durations for offline comparison. */
#endif
enum { NOJU_RAMP_BLOCKS = (NOJU_SMOOTH_MS * AMY_SAMPLE_RATE + 1000 * AMY_BLOCK_SIZE - 1) /
                          (1000 * AMY_BLOCK_SIZE) };
_Static_assert(NOJU_RAMP_BLOCKS > 0, "NOJU smoothing requires a render block");
extern uint16_t *voice_to_base_osc;
extern struct delta *free_deltas_pool;
extern bool modula_amy_instrument_idle(int instrument_number);
extern bool modula_amy_try_grab_queue_lock(void);
extern void play_delta(struct delta *delta);
extern void add_deltas_to_queue_with_baseosc(struct delta *delta, int base,
                                             uint16_t oscs, struct delta **queue,
                                             uint32_t time);
/* Far above one render block on either target, but bounded for the control
 * owner when a render worker stalls while holding the render lock. */
enum { JUNO_LOCK_TIMEOUT_MS = 100 };

typedef struct {
    unsigned wave, hz, gain, pan, cutoff;
} noju_tone;

enum {
    TONE_PAN, TONE_LEVEL, TONE_CUTOFF, TONE_RESONANCE, TONE_DETUNE, TONE_WIDTH,
    TONE_PITCH, TONE_WAVE, TONE_ATTACK, TONE_DECAY, TONE_SUSTAIN, TONE_RELEASE, TONE_CONTROL_COUNT
};

static const struct {
    unsigned min, max;
    uint16_t delta;
} noju_controls[TONE_CONTROL_COUNT] = {
    [TONE_PAN] = {0, 100, PAN + COEF_CONST},
    [TONE_LEVEL] = {0, 40, AMP + COEF_CONST},
    [TONE_CUTOFF] = {100, 8000, FILTER_FREQ + COEF_CONST},
    [TONE_RESONANCE] = {50, 120, RESONANCE},
    [TONE_DETUNE] = {0, 100, FREQ + COEF_CONST},
    [TONE_WIDTH] = {10, 90, DUTY + COEF_CONST},
    [TONE_PITCH] = {0, 24, FREQ + COEF_CONST},
    [TONE_WAVE] = {NOJU_WAVE_SINE, NOJU_WAVE_PULSE, WAVE},
    [TONE_ATTACK] = {1, 5000, 0},
    [TONE_DECAY] = {1, 5000, 0},
    [TONE_SUSTAIN] = {0, 100, 0},
    [TONE_RELEASE] = {1, 5000, 0},
};
enum { NOJU_DEFAULT_RESONANCE = 70, NOJU_DEFAULT_WIDTH = 50 };
static const uint16_t noju_waves[] = {SINE, TRIANGLE, PULSE};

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
static uint16_t current_targets[TONE_CONTROL_COUNT][2];
/* Accessed only under AMY's render lock. Each slot represents a whole tone. */
static struct {
    float from, to;
    unsigned remaining;
} ramps[TONE_WIDTH][2];
static uint16_t ramp_bases[NOJU_VOICE_COUNT];
static uint16_t ramp_voices[NOJU_VOICE_COUNT];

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

bool modula_noju_get_parameter(noju_parameter_id id, unsigned *value) {
    unsigned field = (unsigned)id - NOJU_PARAM_TONE_A_PAN;
    if (field >= 2 * TONE_CONTROL_COUNT || !value || current_preset == NOJU_PRESET_NONE)
        return false;
    *value = current_targets[field / 2][field % 2];
    return true;
}

static unsigned noju_preset_default(const noju_patch *patch, unsigned control, unsigned tone) {
    const noju_tone *osc = &patch->tones[tone];
    switch (control) {
    case TONE_PAN: return osc->pan;
    case TONE_LEVEL: return osc->gain;
    case TONE_CUTOFF: return osc->cutoff;
    case TONE_RESONANCE: return NOJU_DEFAULT_RESONANCE;
    case TONE_DETUNE: return NOJU_DETUNE_CENTER;
    case TONE_WIDTH: return NOJU_DEFAULT_WIDTH;
    case TONE_PITCH: return NOJU_PITCH_CENTER;
    case TONE_WAVE:
        if (osc->wave == PULSE) return NOJU_WAVE_PULSE;
        if (osc->wave == TRIANGLE) return NOJU_WAVE_TRIANGLE;
        return NOJU_WAVE_SINE;
    case TONE_ATTACK: return patch->attack;
    case TONE_DECAY: return patch->decay;
    case TONE_SUSTAIN: return patch->sustain;
    default: return patch->release;
    }
}

bool modula_noju_is_edited(void) {
    const noju_patch *preset = noju_find_patch(current_preset);
    if (!preset) return false;
    for (unsigned control = 0; control < TONE_CONTROL_COUNT; ++control)
        for (unsigned tone = 0; tone < 2; ++tone)
            if (current_targets[control][tone] != noju_preset_default(preset, control, tone))
                return true;
    return false;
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

static bool noju_control_targets(unsigned tone, unsigned control, uint16_t oscs[NOJU_VOICE_COUNT]) {
    if (!juno_voice_bases(JUNO_CHANNEL, oscs)) return false;
    for (unsigned voice = 0; voice < NOJU_VOICE_COUNT; ++voice) {
        if (oscs[voice] != ramp_bases[voice] || osc_to_voice[oscs[voice]] != ramp_voices[voice])
            return false;
        oscs[voice] += tone * (JUNO_OSCS_PER_VOICE - 1);
        const struct synthinfo *osc = synth[oscs[voice]];
        if (!osc || osc->wave != noju_waves[current_targets[TONE_WAVE][tone]]) return false;
        if ((control == TONE_CUTOFF || control == TONE_RESONANCE) && osc->filter_type != FILTER_LPF)
            return false;
        if (control >= TONE_ATTACK &&
            (osc->max_num_breakpoints[0] < 4 || !osc->breakpoint_times[0] || !osc->breakpoint_values[0] ||
             !AMY_IS_SET(osc->breakpoint_times[0][2]) || AMY_IS_SET(osc->breakpoint_times[0][3]) ||
             osc->breakpoint_values[0][2] != 0.0f)) return false;
    }
    return true;
}

static float noju_tuning(unsigned tone, unsigned control, unsigned value) {
    int pitch = control == TONE_PITCH ? (int)value : current_targets[TONE_PITCH][tone];
    int detune = control == TONE_DETUNE ? (int)value : current_targets[TONE_DETUNE][tone];
    int cents = 100 * (pitch - NOJU_PITCH_CENTER) + detune - NOJU_DETUNE_CENTER;
    return logfreq_of_freq((float)noju_find_patch(current_preset)->tones[tone].hz) + cents / 1200.0f;
}

static float noju_delta_value(unsigned control, unsigned tone, unsigned value) {
    if (control == TONE_CUTOFF) return logfreq_of_freq((float)value);
    if (control == TONE_DETUNE) return noju_tuning(tone, control, value);
    return (float)value / 100.0f;
}

static float noju_applied(unsigned control, const struct synthinfo *osc) {
    if (control == TONE_LEVEL) return osc->amp_coefs[COEF_CONST];
    if (control == TONE_CUTOFF) return osc->filter_logfreq_coefs[COEF_CONST];
    if (control == TONE_DETUNE) return osc->logfreq_coefs[COEF_CONST];
    if (control == TONE_WIDTH) return osc->duty_coefs[COEF_CONST];
    return osc->resonance;
}

/* Runs once per block before either render core reads the oscillators. The
 * preflight prevents play_delta from allocating or altering a recycled voice. */
static void noju_advance_ramps(void) {
    for (unsigned tone = 0; tone < 2; ++tone) {
        bool active = false;
        for (unsigned slot = 0; slot < TONE_WIDTH; ++slot)
            active |= ramps[slot][tone].remaining != 0;
        if (!active) continue;
        if (!osc_to_voice || !voice_to_base_osc) return;
        unsigned offset = tone * (JUNO_OSCS_PER_VOICE - 1);
        bool valid = true;
        for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
            unsigned osc = ramp_bases[v] + offset;
            if (voice_to_base_osc[ramp_voices[v]] != ramp_bases[v] ||
                osc_to_voice[osc] != ramp_voices[v] || !synth[osc]) {
                valid = false;
                break;
            }
        }
        if (!valid) continue;

        for (unsigned control = TONE_LEVEL; control <= TONE_WIDTH; ++control) {
            unsigned slot = control - 1;
            if (!ramps[slot][tone].remaining) continue;
            unsigned remaining = --ramps[slot][tone].remaining;
            float from = ramps[slot][tone].from;
            float to = ramps[slot][tone].to;
            float fraction = (float)(NOJU_RAMP_BLOCKS - remaining) / NOJU_RAMP_BLOCKS;
            // Ease through hard mute, where AMY skips the tone's renderer.
            if (control == TONE_LEVEL && from == 0) fraction *= fraction;
            else if (control == TONE_LEVEL && to == 0)
                fraction = 1.0f - (1.0f - fraction) * (1.0f - fraction);
            struct delta delta = {.param = noju_controls[control].delta};
            delta.data.f = remaining ? from + (to - from) * fraction : to;
            for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
                delta.osc = ramp_bases[v] + offset;
                play_delta(&delta);
            }
        }
    }
}

/* The caller holds render and queue locks, in that order. Preflight every
 * node and publish the entire edit while the consumer is excluded. */
static noju_parameter_result noju_queue_pan(const uint16_t oscs[NOJU_VOICE_COUNT], unsigned value) {
    struct delta *first = free_deltas_pool;
    struct delta **after = &free_deltas_pool;
    for (unsigned node = 0; node < NOJU_VOICE_COUNT; ++node) {
        if (!*after) return NOJU_PARAM_QUEUE_FULL;
        after = &(*after)->next;
    }

    struct delta *entry = first;
    struct delta **tail = &first;
    uint32_t time = amy_sysclock();
    free_deltas_pool = *after;
    for (unsigned voice = 0; voice < NOJU_VOICE_COUNT; ++voice) {
        entry->time = time;
        entry->osc = oscs[voice];
        entry->param = PAN + COEF_CONST;
        entry->data.f = (float)value / 100.0f;
        tail = &entry->next;
        entry = entry->next;
    }
    struct delta **insert = &amy_global.delta_queue;
    while (*insert && AMY_TIME_GEQ(time, (*insert)->time)) insert = &(*insert)->next;
    *tail = *insert;
    *insert = first;
    amy_global.delta_qsize += NOJU_VOICE_COUNT;
    return NOJU_PARAM_OK;
}

static noju_parameter_result noju_retarget(const uint16_t oscs[NOJU_VOICE_COUNT],
                                           unsigned control, unsigned tone, unsigned value) {
    float from = noju_applied(control, synth[oscs[0]]);
    for (unsigned v = 1; v < NOJU_VOICE_COUNT; ++v)
        if (noju_applied(control, synth[oscs[v]]) != from) return NOJU_PARAM_FAILED;
    float to = noju_delta_value(control, tone, value);
    if (ramps[control - 1][tone].remaining && ramps[control - 1][tone].to == to)
        return NOJU_PARAM_OK;
    ramps[control - 1][tone].from = from;
    ramps[control - 1][tone].to = to;
    ramps[control - 1][tone].remaining = from == to ? 0 : NOJU_RAMP_BLOCKS;
    return NOJU_PARAM_OK;
}

/* The caller holds the render and queue locks. The owner has already
 * validated all six tone oscillators and their existing envelope storage. */
static bool juno_idle(const uint16_t bases[NOJU_VOICE_COUNT]) {
    if (amy_global.delta_queue || !modula_amy_instrument_idle(JUNO_CHANNEL)) return false;
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v)
        for (unsigned i = 0; i < JUNO_OSCS_PER_VOICE; ++i) {
            const struct synthinfo *osc = synth[bases[v] + i];
            if (osc && osc->status == SYNTH_AUDIBLE) return false;
        }
    return true;
}

static noju_parameter_result noju_set_idle(const uint16_t oscs[NOJU_VOICE_COUNT],
                                           unsigned control, unsigned tone, unsigned value) {
    if (!juno_idle(ramp_bases)) return NOJU_PARAM_BUSY;
    bool tuning = control == TONE_PITCH || control == TONE_DETUNE;
    struct delta delta = {.param = noju_controls[control].delta};
    if (tuning) {
        delta.data.f = noju_tuning(tone, control, value);
        ramps[TONE_DETUNE - 1][tone].remaining = 0;
    } else if (control == TONE_WAVE) {
        // A subsequent note starts with the accepted tuning/duty. Wait for
        // related live edits to settle before switching the cached waveform.
        if (ramps[TONE_DETUNE - 1][tone].remaining || ramps[TONE_WIDTH - 1][tone].remaining)
            return NOJU_PARAM_BUSY;
        delta.data.i = noju_waves[value];
    }
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        delta.osc = oscs[v];
        struct synthinfo *osc = synth[delta.osc];
        if (control == TONE_SUSTAIN) {
            osc->breakpoint_values[0][1] = (float)value / 100.0f;
        } else if (control >= TONE_ATTACK) {
            unsigned segment = control == TONE_ATTACK ? 0 : control == TONE_DECAY ? 1 : 2;
            osc->breakpoint_times[0][segment] = ms_to_samples(value);
        } else {
            play_delta(&delta);
        }
    }
    return NOJU_PARAM_OK;
}

noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int value) {
    unsigned field = (unsigned)id - NOJU_PARAM_TONE_A_PAN;
    unsigned tone = field % 2, control = field / 2;
    if (control >= TONE_CONTROL_COUNT || (unsigned)value < noju_controls[control].min ||
        (unsigned)value > noju_controls[control].max) return NOJU_PARAM_INVALID;
    if (current_preset == NOJU_PRESET_NONE) return NOJU_PARAM_INACTIVE;
    if ((control == TONE_CUTOFF || control == TONE_RESONANCE) && current_targets[TONE_CUTOFF][tone] == 0)
        return NOJU_PARAM_BYPASSED;
    unsigned wave = current_targets[TONE_WAVE][tone];
    if (control == TONE_WIDTH && wave != NOJU_WAVE_PULSE) return NOJU_PARAM_INAPPLICABLE;
    if (!amy_try_grab_render_lock(0)) return NOJU_PARAM_BUSY;

    uint16_t oscs[NOJU_VOICE_COUNT];
    noju_parameter_result result = NOJU_PARAM_FAILED;
    if (noju_control_targets(tone, control, oscs)) {
        bool live = control != TONE_PAN && control <= TONE_WIDTH &&
                    (control != TONE_DETUNE || wave == NOJU_WAVE_SINE);
        if (live) {
            result = noju_retarget(oscs, control, tone, (unsigned)value);
        } else if (modula_amy_try_grab_queue_lock()) {
            result = control == TONE_PAN ? noju_queue_pan(oscs, (unsigned)value) :
                                          noju_set_idle(oscs, control, tone, (unsigned)value);
            amy_release_lock();
        } else {
            result = NOJU_PARAM_BUSY;
        }
        if (result == NOJU_PARAM_OK) current_targets[control][tone] = (uint16_t)value;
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
            tone->gain > noju_controls[TONE_LEVEL].max || tone->pan > 100 ||
            (tone->cutoff && (tone->cutoff < noju_controls[TONE_CUTOFF].min ||
                             tone->cutoff > noju_controls[TONE_CUTOFF].max))) return false;
        int length = snprintf(wire, capacity,
            "v%uw%uf%u,1,0,0,0,0,1a0.%02u,0,1,1Q%u.%02uG%uF%uR0.%02uA%u,1,%u,0.%02u,%u,0Z",
            i * (JUNO_OSCS_PER_VOICE - 1u), tone->wave, tone->hz,
            tone->gain,
            tone->pan / 100, tone->pan % 100,
            tone->cutoff ? 1u : 0u, tone->cutoff ? tone->cutoff : 1000u,
            NOJU_DEFAULT_RESONANCE,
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
        amy_grab_lock();
        bool idle = juno_idle(bases);
        amy_release_lock();
        if (!idle) return NOJU_RECALL_BUSY;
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
    memset(ramps, 0, sizeof(ramps));
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        ramp_bases[v] = bases[v];
        ramp_voices[v] = osc_to_voice[bases[v]];
    }
    for (unsigned control = 0; control < TONE_CONTROL_COUNT; ++control)
        for (unsigned tone = 0; tone < 2; ++tone)
            current_targets[control][tone] = (uint16_t)noju_preset_default(patch, control, tone);
    current_preset = id;
    return NOJU_RECALL_OK;

failed:
    memset(ramps, 0, sizeof(ramps));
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
    bool activated = amy_global.config.amy_external_pre_render_hook == NULL &&
        !instrument_number_exists(channel, NULL) &&
        noju_apply(NOJU_PRESET_INIT, noju_find_patch(NOJU_PRESET_INIT), true) == NOJU_RECALL_OK;
    if (activated) amy_global.config.amy_external_pre_render_hook = noju_advance_ramps;
    amy_release_render_lock();
    if (!activated) amy_core_unpin();
    return activated;
}

static bool juno_deactivate(unsigned char *state) {
    // The active pin keeps the core and its render lock valid here.
    if (!amy_try_grab_render_lock(JUNO_LOCK_TIMEOUT_MS)) return false;
    amy_global.config.amy_external_pre_render_hook = NULL;
    memset(ramps, 0, sizeof(ramps));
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
