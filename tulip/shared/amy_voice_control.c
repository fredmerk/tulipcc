/* SPDX-License-Identifier: MIT */
/* Shared extension of the prepared AMY core. All mutable binding and
 * coefficient state below is protected by the engine render lock. */
#include "amy_voice_control.h"
#include "amy.h"
#include <string.h>
#include <math.h>

_Static_assert(AMY_WIRE_SINE == SINE && AMY_WIRE_PULSE == PULSE &&
               AMY_WIRE_TRIANGLE == TRIANGLE && AMY_WIRE_NOISE == NOISE &&
               AMY_WIRE_LPF == FILTER_LPF && AMY_WIRE_LPF24 == FILTER_LPF24, "AMY wire format changed");
enum { MAX_PATCH_DELTAS = 96 };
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
enum { LOCK_TIMEOUT_MS = 100 };

static const amy_voice_layout *layout;
static unsigned ramp_blocks, filter_blocks;
static unsigned blocks_for_ms(uint16_t ms) {
    return (ms * (unsigned)AMY_SAMPLE_RATE + 1000 * AMY_BLOCK_SIZE - 1) / (1000 * AMY_BLOCK_SIZE);
}
static inline unsigned duration_blocks(unsigned field) {
    return field == AMY_LPF_HZ || field == AMY_LPF_Q ? filter_blocks : ramp_blocks;
}
static const uint16_t coefficients[] = {
    [AMY_GAIN] = AMP + COEF_CONST, [AMY_LPF_HZ] = FILTER_FREQ + COEF_CONST,
    [AMY_LPF_Q] = RESONANCE, [AMY_GLIDE_HZ] = FREQ + COEF_CONST,
    [AMY_DUTY] = DUTY + COEF_CONST
};
static struct {
    float from, to;
    unsigned remaining;
} ramps[AMY_DUTY + 1][AMY_GAIN_SLOTS];
static uint16_t ramp_bases[AMY_EDIT_VOICES];
static uint16_t ramp_voices[AMY_EDIT_VOICES];

static bool voice_bases(uint16_t bases[AMY_EDIT_VOICES]) {
    uint8_t channel = layout->channel;
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    if (instrument_get_num_voices(channel, voices) != layout->voices) return false;
    // osc_to_voice is allocated by AMY's patch init and cleared on its deinit.
    if (osc_to_voice == NULL || voice_to_base_osc == NULL ||
        instrument_get_oscs_per_voice(channel) != layout->stride) return false;

    // AMY can register a voice even when no oscillator block was available for it.
    for (size_t voice = 0; voice < layout->voices; ++voice) {
        uint16_t id = voices[voice];
        if (id >= amy_global.config.max_voices) return false;
        for (size_t prior = 0; prior < voice; ++prior) {
            if (voices[prior] == id) return false;
        }
        size_t base = voice_to_base_osc[id];
        if (base + layout->stride > AMY_OSCS) return false;
        for (size_t osc = 0; osc < AMY_OSCS; ++osc) {
            bool in_block = osc >= base && osc < base + layout->stride;
            if ((osc_to_voice[osc] == id) != in_block) return false;
        }
        bases[voice] = (uint16_t)base;
    }
    return true;
}

static bool control_targets(const amy_voice_edit *edit, uint16_t oscs[AMY_EDIT_VOICES]) {
    if (!voice_bases(oscs)) return false;
    for (unsigned voice = 0; voice < layout->voices; ++voice) {
        if (oscs[voice] != ramp_bases[voice] || osc_to_voice[oscs[voice]] != ramp_voices[voice])
            return false;
        oscs[voice] += layout->offsets[edit->slot];
        const struct synthinfo *osc = synth[oscs[voice]];
        if (!osc || !msynth[oscs[voice]] || osc->wave != edit->expected_wave) return false;
        if (edit->field >= AMY_ATTACK_MS &&
            (osc->max_num_breakpoints[0] < 4 || !osc->breakpoint_times[0] || !osc->breakpoint_values[0] ||
             !AMY_IS_SET(osc->breakpoint_times[0][2]) || AMY_IS_SET(osc->breakpoint_times[0][3]) ||
             osc->breakpoint_values[0][2] != 0.0f)) return false;
    }
    return true;
}

static float applied(unsigned control, const struct synthinfo *osc) {
    if (control == AMY_GAIN) return osc->amp_coefs[COEF_CONST];
    if (control == AMY_LPF_HZ) return osc->filter_logfreq_coefs[COEF_CONST];
    if (control == AMY_GLIDE_HZ) return osc->logfreq_coefs[COEF_CONST];
    if (control == AMY_DUTY) return osc->duty_coefs[COEF_CONST];
    return osc->resonance;
}

static unsigned panic_requested;
#if defined(__XTENSA__)
// The S3 compiler cannot promise every atomic operation is lock-free.
// Use only aligned word loads/stores (l32i/s32i with memw), never RMW.
_Static_assert(sizeof(unsigned) == 4 && _Alignof(unsigned) >= 4, "PANIC needs aligned words");
#else
_Static_assert(__atomic_always_lock_free(sizeof(unsigned), 0), "PANIC must be lock free");
#endif

void amy_voice_request_panic(void) {
    __atomic_store_n(&panic_requested, 1, __ATOMIC_RELEASE);
}

bool amy_voice_panic_pending(void) {
    return __atomic_load_n(&panic_requested, __ATOMIC_ACQUIRE) != 0;
}

// Render lock held. Cut tails even when the owner is still in storage.
// Some positions in a reserved block may have no allocated oscillator.
static void silence_voices(void) {
    for (unsigned v = 0; v < layout->voices; ++v) {
        if (voice_to_base_osc[ramp_voices[v]] != ramp_bases[v]) continue;
        for (unsigned i = 0; i < layout->stride; ++i) {
            unsigned id = ramp_bases[v] + i;
            struct synthinfo *s = synth[id];
            if (!s || osc_to_voice[id] != ramp_voices[v]) continue;
            s->status = SYNTH_OFF;
            AMY_UNSET(s->note_on_clock);
            AMY_UNSET(s->note_off_clock);
            s->velocity = 0;
            s->phase = 0;
            s->live_stage = LIVE_NATIVE;
            s->fade_wave = 0;
            if (s->filter_fade < 0) s->filter_type = FILTER_NONE;
            s->filter_fade = 0;
            msynth[id]->amp = msynth[id]->last_amp = 0;
            reset_filter(id);
        }
    }
}

bool amy_voice_service_panic(void) {
    if (!amy_voice_panic_pending()) return true;
    if (!layout) {
        __atomic_store_n(&panic_requested, 0, __ATOMIC_RELEASE);
        return true;
    }
    if (!amy_try_grab_render_lock(0)) return false;
    if (!modula_amy_try_grab_queue_lock()) {
        amy_release_render_lock();
        return false;
    }
    // A later press stays latched. No renderer or other control producer
    // can intervene until the allocator and its pending attacks agree.
    __atomic_store_n(&panic_requested, 0, __ATOMIC_RELEASE);
    uint16_t voices[AMY_EDIT_VOICES];
    instrument_sustain(layout->channel, false, voices);
    instrument_all_notes_off(layout->channel, voices);
    struct delta **link = &amy_global.delta_queue;
    while (*link) {
        struct delta *d = *link;
        bool discard = false;
        if (d->param == VELOCITY || d->param == MIDI_NOTE || d->param == NOTE_SOURCE_CHANNEL)
            for (unsigned v = 0; v < layout->voices; ++v)
                if (d->osc >= ramp_bases[v] && d->osc < ramp_bases[v] + layout->stride)
                    discard = true;
        if (discard) {
            *link = delta_release(d);
            --amy_global.delta_qsize;
        } else link = &d->next;
    }
    silence_voices();
    amy_release_lock();
    amy_release_render_lock();
    return !amy_voice_panic_pending();
}

/* Runs once per block before either render core reads the oscillators. The
 * preflight prevents play_delta from allocating or altering a recycled voice. */
static void advance_ramps(void) {
    if (amy_voice_panic_pending()) silence_voices();
    for (unsigned lane = 0; lane < AMY_GAIN_SLOTS; ++lane) {
        bool active = false;
        for (unsigned slot = 0; slot <= AMY_DUTY; ++slot)
            active |= ramps[slot][lane].remaining != 0;
        if (!active) continue;
        if (!osc_to_voice || !voice_to_base_osc) return;
        unsigned offset = layout->offsets[lane];
        bool valid = true;
        for (unsigned v = 0; v < layout->voices; ++v) {
            unsigned osc = ramp_bases[v] + offset;
            if (voice_to_base_osc[ramp_voices[v]] != ramp_bases[v] ||
                osc_to_voice[osc] != ramp_voices[v] || !synth[osc]) {
                valid = false;
                break;
            }
        }
        if (!valid) continue;

        for (unsigned slot = AMY_GAIN; slot <= AMY_DUTY; ++slot) {
            if (!ramps[slot][lane].remaining) continue;
            unsigned remaining = --ramps[slot][lane].remaining;
            float from = ramps[slot][lane].from;
            float to = ramps[slot][lane].to;
            unsigned duration = duration_blocks(slot);
            float fraction = (float)(duration - remaining) / duration;
            // Ease through hard mute, where AMY skips the lane's renderer.
            if (slot == AMY_GAIN && from == 0) fraction *= fraction;
            else if (slot == AMY_GAIN && to == 0)
                fraction = 1.0f - (1.0f - fraction) * (1.0f - fraction);
            struct delta delta = {.param = coefficients[slot]};
            delta.data.f = remaining ? from + (to - from) * fraction : to;
            for (unsigned v = 0; v < layout->voices; ++v) {
                delta.osc = ramp_bases[v] + offset;
                play_delta(&delta);
                // Triangle and pulse cache a band-limited table for the note.
                if (slot == AMY_GLIDE_HZ && synth[delta.osc]->wave != SINE)
                    synth[delta.osc]->lut = NULL;
            }
        }
    }
}

/* The caller holds render and queue locks, in that order. Preflight every
 * node and publish the entire edit while the consumer is excluded. */
static amy_edit_result queue_pan(const uint16_t oscs[AMY_EDIT_VOICES], float value) {
    struct delta *first = free_deltas_pool;
    struct delta **after = &free_deltas_pool;
    for (unsigned node = 0; node < layout->voices; ++node) {
        if (!*after) return AMY_EDIT_FULL;
        after = &(*after)->next;
    }

    struct delta *entry = first;
    struct delta **tail = &first;
    uint32_t time = amy_sysclock();
    free_deltas_pool = *after;
    for (unsigned voice = 0; voice < layout->voices; ++voice) {
        entry->time = time;
        entry->osc = oscs[voice];
        entry->param = PAN + COEF_CONST;
        entry->data.f = value;
        tail = &entry->next;
        entry = entry->next;
    }
    struct delta **insert = &amy_global.delta_queue;
    while (*insert && AMY_TIME_GEQ(time, (*insert)->time)) insert = &(*insert)->next;
    *tail = *insert;
    *insert = first;
    amy_global.delta_qsize += layout->voices;
    return AMY_EDIT_OK;
}

static float tuning(const amy_voice_edit *edit) {
    return logfreq_of_freq(edit->value) + edit->cents / 1200.0f;
}

static amy_edit_result retarget(const uint16_t *oscs, const amy_voice_edit *edit) {
    unsigned control = edit->field, lane = edit->slot;
    float from = applied(control, synth[oscs[0]]);
    for (unsigned v = 1; v < layout->voices; ++v)
        if (applied(control, synth[oscs[v]]) != from) return AMY_EDIT_FAILED;
    float to = edit->value;
    if (control == AMY_LPF_HZ) to = logfreq_of_freq(to);
    if (control == AMY_GLIDE_HZ) to = tuning(edit);
    if (ramps[control][lane].remaining && ramps[control][lane].to == to)
        return AMY_EDIT_OK;
    ramps[control][lane].from = from;
    ramps[control][lane].to = to;
    ramps[control][lane].remaining = from == to ? 0 : duration_blocks(control);
    return AMY_EDIT_OK;
}

/* Destructive replay is reserved for a quiet instrument. */
static bool is_idle(const uint16_t bases[AMY_EDIT_VOICES]) {
    if (amy_global.delta_queue || !modula_amy_instrument_idle(layout->channel)) return false;
    for (unsigned v = 0; v < layout->voices; ++v)
        for (unsigned i = 0; i < layout->stride; ++i) {
            const struct synthinfo *osc = synth[bases[v] + i];
            if (osc && osc->status == SYNTH_AUDIBLE) return false;
        }
    return true;
}

// Retiming consumes only the unplayed fraction. Keep the native envelope
// curve and at least one block of amplitude interpolation at an edit boundary.
static uint32_t retime(uint32_t remaining, uint32_t old, uint32_t target) {
    // A previous sub-block edit may have been extended to one block.
    uint32_t samples = remaining < old ? (uint32_t)((uint64_t)remaining * target / old) : target;
    return samples < AMY_BLOCK_SIZE ? AMY_BLOCK_SIZE : samples;
}

static void anchor(uint16_t id, unsigned stage, uint32_t now, uint32_t duration) {
    struct synthinfo *s = synth[id];
    s->live_from = compute_breakpoint_scale(id, 0, 0);
    s->live_stage = stage;
    s->live_start = now;
    s->live_duration = duration;
}

// EG0 is attack to one, decay to sustain and release to zero. Breakpoints
// always hold the next note's settings. A live anchor belongs to this key only.
static void envelope_edit(uint16_t id, const amy_voice_edit *edit) {
    struct synthinfo *s = synth[id];
    uint32_t *times = s->breakpoint_times[0];
    float *values = s->breakpoint_values[0];
    unsigned field = edit->field;
    unsigned segment = field == AMY_ATTACK_MS ? 0 : field == AMY_RELEASE_MS ? 2 : 1;
    uint32_t target = field == AMY_SUSTAIN ? times[1] : ms_to_samples((unsigned)edit->value);
    if (field == AMY_SUSTAIN ? values[1] == edit->value : times[segment] == target) return;

    if (s->status == SYNTH_AUDIBLE && AMY_IS_SET(s->note_on_clock)) {
        uint32_t now = amy_global.total_samples - s->note_on_clock + 1;
        uint32_t attack = s->live_stage == LIVE_ATTACK ? s->live_start + s->live_duration : times[0];
        bool decay = s->live_stage == LIVE_DECAY || s->live_stage == LIVE_HOLD;
        uint32_t elapsed = now - (decay ? s->live_start : attack);
        uint32_t duration = decay ? s->live_duration : times[1];
        if (!decay && now < attack) {
            if (field == AMY_ATTACK_MS)
                anchor(id, LIVE_ATTACK, now, retime(attack - now, times[0], target));
        } else if (field == AMY_ATTACK_MS && s->live_stage == LIVE_NATIVE) {
            // Seal the completed attack so extending it cannot replay it.
            s->live_stage = LIVE_ATTACK;
            s->live_start = 0;
            s->live_duration = attack;
        } else if (elapsed < duration && s->live_stage != LIVE_HOLD) {
            if (field == AMY_DECAY_MS || field == AMY_SUSTAIN)
                anchor(id, LIVE_DECAY, now, retime(duration - elapsed, times[1], target));
        } else if (field == AMY_SUSTAIN) {
            anchor(id, LIVE_HOLD, now, 4 * AMY_BLOCK_SIZE);
        } else if (field == AMY_DECAY_MS && s->live_stage != LIVE_HOLD) {
            anchor(id, LIVE_HOLD, now, 0);
        }
    } else if (field == AMY_RELEASE_MS && s->status == SYNTH_AUDIBLE &&
               AMY_IS_SET(s->note_off_clock)) {
        uint32_t now = amy_global.total_samples - s->note_off_clock;
        bool edited = s->live_stage == LIVE_RELEASE;
        uint32_t elapsed = edited ? now - s->live_start : now;
        uint32_t duration = edited ? s->live_duration : times[2];
        anchor(id, LIVE_RELEASE, now, elapsed < duration ?
               retime(duration - elapsed, times[2], target) : 0);
    }
    if (field == AMY_SUSTAIN) values[1] = edit->value;
    else times[segment] = target;
}

static amy_edit_result apply_live(const uint16_t *oscs, const amy_voice_edit *edit) {
    if (edit->field <= AMY_DUTY) return retarget(oscs, edit);
    if (edit->field == AMY_TUNE_HZ) {
        for (unsigned v = 0; v < layout->voices; ++v) {
            if (synth[oscs[v]]->status == SYNTH_AUDIBLE) {
                amy_voice_edit glide = *edit;
                glide.field = AMY_GLIDE_HZ;
                return retarget(oscs, &glide);
            }
        }
        ramps[AMY_GLIDE_HZ][edit->slot].remaining = 0;
    }
    for (unsigned v = 0; v < layout->voices; ++v) {
        uint16_t id = oscs[v];
        struct synthinfo *s = synth[id];
        if (edit->field == AMY_TUNE_HZ) {
            s->logfreq_coefs[COEF_CONST] = tuning(edit);
            s->lut = NULL;
        } else if (edit->field == AMY_WAVE) {
            if (s->wave == edit->wave) continue;
            // Multiple requests before rendering keep the last audible source.
            if (!s->fade_wave && s->status == SYNTH_AUDIBLE && msynth[id]->amp != 0)
                s->fade_wave = s->wave + 1;
            struct delta d = {.osc = id, .param = WAVE};
            d.data.i = edit->wave;
            play_delta(&d);
        } else {
            envelope_edit(id, edit);
        }
    }
    return AMY_EDIT_OK;
}

amy_edit_result amy_voice_apply(const amy_voice_edit *edit) {
    if (!layout || !edit || (unsigned)edit->field > AMY_RELEASE_MS ||
        edit->slot >= (edit->field == AMY_GAIN && layout->auxiliary ? AMY_GAIN_SLOTS : AMY_EDIT_SLOTS))
        return AMY_EDIT_FAILED;
    // The instrument supplies the musical range. Protect engine conversions.
    if (!isfinite(edit->value) ||
        (edit->field == AMY_SUSTAIN && (edit->value < 0 || edit->value > 1)) ||
        (edit->field == AMY_WAVE && edit->wave != AMY_WIRE_SINE &&
         edit->wave != AMY_WIRE_TRIANGLE && edit->wave != AMY_WIRE_PULSE) ||
        ((edit->field == AMY_ATTACK_MS || edit->field == AMY_DECAY_MS ||
          edit->field == AMY_RELEASE_MS) &&
         (edit->value < 0 || edit->value > UINT32_MAX / AMY_SAMPLE_RATE)))
        return AMY_EDIT_FAILED;
    if (!amy_try_grab_render_lock(0)) return AMY_EDIT_BUSY;
    uint16_t oscs[AMY_EDIT_VOICES];
    amy_edit_result result = AMY_EDIT_FAILED;
    if (control_targets(edit, oscs)) {
        if (edit->field != AMY_PAN) {
            result = apply_live(oscs, edit);
        } else if (modula_amy_try_grab_queue_lock()) {
            result = queue_pan(oscs, edit->value);
            amy_release_lock();
        } else {
            result = AMY_EDIT_BUSY;
        }
    }
    amy_release_render_lock();
    return result;
}

static void release_instrument(uint8_t channel) {
    amy_event event = amy_default_event();
    event.synth = channel;
    event.num_voices = 0;
    amy_add_event(&event);
}

static bool delta_capacity(void) {
    /* Reserve enough existing pool entries for the temporary patch, voice
     * replays and voice resets or frees. Never grow AMY's delta pool here. */
    unsigned needed = MAX_PATCH_DELTAS * (1 + layout->voices) +
                      2 * layout->stride * layout->voices;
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
static amy_edit_result replay(amy_voice_patch *patch, bool startup) {
    uint16_t bases[AMY_EDIT_VOICES];
    if (!startup) {
        if (!voice_bases(bases)) return AMY_EDIT_FAILED;
        amy_grab_lock();
        bool idle = is_idle(bases);
        amy_release_lock();
        if (!idle) return AMY_EDIT_BUSY;
        for (unsigned v = 0; v < layout->voices; ++v) {
            for (unsigned i = 0; i < layout->stride; ++i) {
                if (!synth[bases[v] + i]) return AMY_EDIT_FAILED;
            }
        }
    } else {
        amy_settle_deltas();
    }

    if (!delta_capacity()) return AMY_EDIT_FAILED;
    uint32_t oom = amy_get_oom_count();
    uint32_t now = amy_sysclock();
    amy_event saved = amy_default_event();
    saved.synth = layout->channel;
    saved.time = now;
    patches_store_patch(&saved, patch->wire);
    if (!AMY_IS_SET(saved.patch_number)) return AMY_EDIT_FAILED;
    struct delta **stored = queue_for_patch_number(saved.patch_number);
    int32_t count = stored ? delta_list_len(*stored) : 0;
    if (count <= 0 || count > MAX_PATCH_DELTAS || amy_get_oom_count() != oom) {
        patches_reset_patch(saved.patch_number);
        return AMY_EDIT_FAILED;
    }

    if (startup) {
        amy_event allocate = amy_default_event();
        allocate.synth = layout->channel;
        allocate.num_voices = layout->voices;
        allocate.oscs_per_voice = layout->stride;
        allocate.time = now;
        patches_load_patch(&allocate);
        if (!voice_bases(bases)) goto failed;
        amy_settle_deltas();
    }
    const uint16_t bus = (uint16_t)instrument_get_bus(layout->channel);
    for (unsigned v = 0; v < layout->voices; ++v) {
        for (unsigned i = 0; i < layout->stride; ++i)
            reset_osc(bases[v] + i);
        add_deltas_to_queue_with_baseosc(*stored, bases[v], layout->stride,
                                        &amy_global.delta_queue, now);
    }
    amy_settle_deltas();
    if (amy_get_oom_count() != oom || !voice_bases(bases)) goto failed;
    for (unsigned v = 0; v < layout->voices; ++v) {
        for (unsigned i = 0; i < layout->stride; ++i) {
            if (!synth[bases[v] + i]) goto failed;
            synth[bases[v] + i]->bus = bus;
        }
        for (unsigned slot = 0; slot < AMY_EDIT_SLOTS; ++slot) {
            if (!patch->cents[slot]) continue;
            struct delta tune = {.osc = bases[v] + layout->offsets[slot], .param = FREQ + COEF_CONST};
            tune.data.f = applied(AMY_GLIDE_HZ, synth[tune.osc]) + patch->cents[slot] / 1200.0f;
            play_delta(&tune);
        }
    }
    patches_reset_patch(saved.patch_number);
    memset(ramps, 0, sizeof(ramps));
    for (unsigned v = 0; v < layout->voices; ++v) {
        ramp_bases[v] = bases[v];
        ramp_voices[v] = osc_to_voice[bases[v]];
    }
    return AMY_EDIT_OK;

failed:
    memset(ramps, 0, sizeof(ramps));
    patches_reset_patch(saved.patch_number);
    if (instrument_number_exists(layout->channel, NULL)) release_instrument(layout->channel);
    amy_settle_deltas();
    return AMY_EDIT_LOST;
}

static void filter_target(unsigned id, bool enabled) {
    const unsigned lowpass = layout->lowpass;
    struct synthinfo *s = synth[id];
    bool wet = s->filter_fade ? s->filter_fade < 0 : s->filter_type == lowpass;
    bool fade = wet != enabled && s->status == SYNTH_AUDIBLE && msynth[id]->amp != 0;
    s->filter_fade = fade ? (enabled ? 1 : -1) : 0;
    unsigned type = enabled || fade ? lowpass : FILTER_NONE;
    if (type != s->filter_type) {
        struct delta d = {.osc = id, .param = FILTER_TYPE};
        d.data.i = type;
        play_delta(&d);
    }
}

amy_edit_result amy_voice_filter(unsigned lane, bool enabled) {
    if (!layout || lane >= AMY_EDIT_SLOTS) return AMY_EDIT_FAILED;
    if (!amy_try_grab_render_lock(0)) return AMY_EDIT_BUSY;
    uint16_t ids[AMY_EDIT_VOICES];
    bool valid = voice_bases(ids);
    for (unsigned v = 0; valid && v < layout->voices; ++v) {
        unsigned id = ids[v] + layout->offsets[lane];
        valid = ids[v] == ramp_bases[v] && synth[id] && msynth[id];
    }
    if (valid)
        for (unsigned v = 0; v < layout->voices; ++v)
            filter_target(ids[v] + layout->offsets[lane], enabled);
    amy_release_render_lock();
    return valid ? AMY_EDIT_OK : AMY_EDIT_FAILED;
}

// Both locks held. Preflight every operation that can reject before touching
// either lane. No delta reservation, voice reset or event dispatch here.
static amy_edit_result transition(const amy_voice_target *targets, float auxiliary_gain) {
    uint16_t ids[AMY_EDIT_SLOTS][AMY_EDIT_VOICES];
    for (unsigned lane = 0; lane < AMY_EDIT_SLOTS; ++lane) {
        unsigned first = ramp_bases[0] + layout->offsets[lane];
        if (!synth[first]) return AMY_EDIT_FAILED;
        amy_voice_edit check = {.field = AMY_ATTACK_MS, .slot = lane, .expected_wave = synth[first]->wave};
        if (!control_targets(&check, ids[lane])) return AMY_EDIT_FAILED;
        for (unsigned field = AMY_GAIN; field <= AMY_DUTY; ++field)
            for (unsigned v = 1; v < layout->voices; ++v)
                if (applied(field, synth[ids[lane][v]]) != applied(field, synth[first]))
                    return AMY_EDIT_FAILED;
    }
    if (layout->auxiliary) {
        uint16_t aux[AMY_EDIT_VOICES];
        unsigned first = ramp_bases[0] + layout->offsets[AMY_EDIT_SLOTS];
        if (!synth[first]) return AMY_EDIT_FAILED;
        amy_voice_edit gain = {.field = AMY_GAIN, .slot = AMY_EDIT_SLOTS,
                               .expected_wave = synth[first]->wave, .value = auxiliary_gain};
        if (!control_targets(&gain, aux) || retarget(aux, &gain) != AMY_EDIT_OK)
            return AMY_EDIT_FAILED;
    }
    for (unsigned lane = 0; lane < AMY_EDIT_SLOTS; ++lane) {
        const amy_voice_target *t = &targets[lane];
        float values[] = {[AMY_GAIN] = t->gain, [AMY_LPF_HZ] = t->cutoff, [AMY_LPF_Q] = t->q,
            [AMY_GLIDE_HZ] = t->hz, [AMY_DUTY] = t->duty, [AMY_ATTACK_MS] = t->attack,
            [AMY_DECAY_MS] = t->decay, [AMY_SUSTAIN] = t->sustain, [AMY_RELEASE_MS] = t->release};
        for (unsigned field = AMY_GAIN; field <= AMY_RELEASE_MS; ++field) {
            if (field == AMY_PAN || field == AMY_TUNE_HZ) continue;
            amy_voice_edit edit = {.slot = lane, .field = field, .wave = t->wave,
                                   .value = values[field], .cents = t->cents};
            apply_live(ids[lane], &edit);
        }
        for (unsigned v = 0; v < layout->voices; ++v) {
            unsigned id = ids[lane][v];
            filter_target(id, t->filter);
            synth[id]->pan_coefs[COEF_CONST] = t->pan;
            // Supersede already queued pan edits without reordering MIDI.
            for (struct delta *d = amy_global.delta_queue; d; d = d->next)
                if (d->osc == id && d->param == PAN + COEF_CONST) d->data.f = t->pan;
        }
    }
    return AMY_EDIT_OK;
}

amy_edit_result amy_voice_recall(amy_voice_patch *patch, const amy_voice_target targets[AMY_EDIT_SLOTS]) {
    if (!layout || !patch || !targets) return AMY_EDIT_FAILED;
    if (!amy_try_grab_render_lock(LOCK_TIMEOUT_MS)) return AMY_EDIT_BUSY;
    amy_edit_result result = AMY_EDIT_BUSY;
    if (modula_amy_try_grab_queue_lock()) {
        bool idle = is_idle(ramp_bases);
        if (!idle) result = transition(targets, layout->auxiliary ? patch->auxiliary_gain : 0);
        amy_release_lock();
        if (idle) result = replay(patch, false);
    }
    amy_release_render_lock();
    return result;
}

bool amy_voice_open(const amy_voice_layout *request, amy_voice_patch *patch) {
    if (!request || !patch || !request->voices || request->voices > AMY_EDIT_VOICES ||
        (request->lowpass != AMY_WIRE_LPF && request->lowpass != AMY_WIRE_LPF24) ||
        (request->auxiliary && (request->offsets[2] >= request->stride ||
         request->offsets[2] == request->offsets[0] || request->offsets[2] == request->offsets[1])) ||
        !request->smooth_ms || !request->filter_smooth_ms || request->offsets[0] >= request->stride ||
        request->offsets[1] >= request->stride || request->offsets[0] == request->offsets[1])
        return false;
    // The render lock exists only while the core is initialized. The pin
    // keeps ESP core teardown away until this instrument is released.
    if (amy_core_pin() != AMY_OK) return false;
    if (!amy_try_grab_render_lock(LOCK_TIMEOUT_MS)) {
        amy_core_unpin();
        return false;
    }
    bool activated = false;
    if (!layout && request->channel < instruments_max_instruments() &&
        !amy_global.config.amy_external_pre_render_hook &&
        !instrument_number_exists(request->channel, NULL)) {
        layout = request;
        ramp_blocks = blocks_for_ms(layout->smooth_ms);
        filter_blocks = blocks_for_ms(layout->filter_smooth_ms);
        activated = replay(patch, true) == AMY_EDIT_OK;
        if (activated) amy_global.config.amy_external_pre_render_hook = advance_ramps;
        else layout = NULL;
    }
    amy_release_render_lock();
    if (!activated) amy_core_unpin();
    return activated;
}

bool amy_voice_close(void) {
    if (!layout || !amy_try_grab_render_lock(LOCK_TIMEOUT_MS)) return false;
    amy_global.config.amy_external_pre_render_hook = NULL;
    memset(ramps, 0, sizeof(ramps));
    if (instrument_number_exists(layout->channel, NULL)) release_instrument(layout->channel);
    layout = NULL;
    __atomic_store_n(&panic_requested, 0, __ATOMIC_RELEASE);
    amy_release_render_lock();
    amy_core_unpin();
    return true;
}
