/* SPDX-License-Identifier: MIT */
// Volatile trials only. Run on the existing control owner, never on an audio task.
#pragma once
#include <stdio.h>
void sound_probe_midi(const uint8_t *msg);
static enum { WAIT_KEY, PREPARE, SETTLE, SWEEP, PREVIEW, RELEASE_WAIT, CHECK_TAIL, FINISHED } trial_phase;
static uint32_t trial_time;
static unsigned trial_step;

static void trial_chord(bool on) {
    static const uint8_t keys[] = {38, 45, 53, 60, 64, 69};
    for (unsigned i = 0; i < sizeof(keys); ++i) {
        uint8_t msg[] = {on ? 0x90 : 0x80, keys[i], on ? 97 : 0};
        route_voice_message(msg, sizeof(msg), 1, owner_program);
        sound_probe_midi(msg);
    }
}

static bool trial_cutoff(unsigned hz) {
    if (modula_noju_set_parameter(NOJU_PARAM_TONE_A_CUTOFF_HZ, hz) != NOJU_PARAM_OK) return false;
    noju_control_snapshot state = published;
    state.midi = true;
    publish(&state);
    return true;
}

#ifdef MODULA_LIVE_TRIAL
void sound_probe_next(void);
void sound_probe_tail(bool enable);
static unsigned pass, preview;
static unsigned retries[2], latest_ms[2], accepted[2];
static bool retry_cutoff;
unsigned play_trial_wait_ms(void) { return retry_cutoff ? 1 : 5; }
void play_trial_report(void) {
    for (unsigned i = 0; i < 2; ++i)
        printf("Sound sweep pass=%u accepted=%u retries=%u latest_ms=%u\n",
               i, accepted[i], retries[i], latest_ms[i]);
}
static void preview_note(bool on) {
    uint8_t msg[] = {on ? 0x90 : 0x80, 60, on ? 97 : 0};
    route_voice_message(msg, sizeof(msg), 1, owner_program);
}
#endif

static void trial_service(uint32_t now) {
    if (trial_phase == PREPARE) {
        if (modula_noju_current_preset() != NOJU_PRESET_COPPER)
            owner_program(NOJU_PRESET_COPPER - NOJU_PRESET_INIT);
        if (modula_noju_current_preset() != NOJU_PRESET_COPPER ||
            modula_noju_set_parameter(NOJU_PARAM_TONE_A_RESONANCE_Q100, 105) != NOJU_PARAM_OK ||
            !trial_cutoff(350)) return;
        trial_time = now;
#ifdef MODULA_LIVE_TRIAL
        if (!preview) {
            trial_phase = PREVIEW;
            return;
        }
        if (!modula_noju_noise_percent(pass ? 0 : 3)) return;
#endif
        trial_phase = SETTLE;
#ifdef MODULA_LIVE_TRIAL
    } else if (trial_phase == PREVIEW && now - trial_time >= (preview ? 1200 : 500)) {
        if (!preview) preview_note(true);
        else if (preview == 3) {
            preview_note(false);
            trial_phase = RELEASE_WAIT;
        } else if (!modula_noju_noise_percent(preview == 1 ? 3 : 0)) return;
        ++preview;
        trial_time = now;
    } else if (trial_phase == RELEASE_WAIT && now - trial_time >= 1200) {
        if (!trial_step) trial_phase = PREPARE;
        else {
            sound_probe_tail(true);
            trial_time = now;
            trial_phase = CHECK_TAIL;
        }
    } else if (trial_phase == CHECK_TAIL && now - trial_time >= 250) {
        sound_probe_tail(false);
        if (!pass && trial_step == 200) {
            sound_probe_next();
            trial_step = 0;
            pass = 1;
            trial_phase = PREPARE;
        } else trial_phase = FINISHED;
#endif
    } else if (trial_phase == SETTLE && now - trial_time >= 500) {
        trial_chord(true);
        trial_time = now;
        trial_phase = SWEEP;
    } else if (trial_phase == SWEEP) {
        unsigned elapsed = now - trial_time;
#ifdef MODULA_LIVE_TRIAL
        retry_cutoff = false;
#endif
        if (elapsed >= 10000) {
            trial_chord(false);
#ifdef MODULA_LIVE_TRIAL
            trial_time = now;
            trial_phase = RELEASE_WAIT;
#else
            trial_phase = FINISHED;
#endif
        } else if (trial_step < 200 && elapsed >= 50 * trial_step) {
            unsigned p = trial_step % 100;
            unsigned hz = 180 + 4920 * (p <= 50 ? p : 100 - p) / 50;
            if (trial_cutoff(hz)) {
#ifdef MODULA_LIVE_TRIAL
                unsigned lag = elapsed - 50 * trial_step;
                if (lag > latest_ms[pass]) latest_ms[pass] = lag;
                ++accepted[pass];
#endif
                ++trial_step;
            }
#ifdef MODULA_LIVE_TRIAL
            else {
                ++retries[pass];
                retry_cutoff = true;
            }
#endif
        }
    }
}
