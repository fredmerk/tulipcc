/* SPDX-License-Identifier: MIT */
#ifndef MODULA_AMY_VOICE_CONTROL_H
#define MODULA_AMY_VOICE_CONTROL_H

#include <stdint.h>
#include <stdbool.h>

/* One prepared AMY core, one serialized control owner. Static layout for
 * the lifetime of the binding. Offsets select editable oscillators within
 * each allocated voice. Trusted wire templates only, at most 96 deltas. */
enum { AMY_EDIT_VOICES = 6, AMY_EDIT_SLOTS = 2 };
enum { AMY_WIRE_LPF = 1, AMY_WIRE_LPF24 = 4 };
// Optional gain-only lane. Tone recall and tuning retain their two-slot ABI.
enum { AMY_GAIN_SLOTS = AMY_EDIT_SLOTS + 1 };
typedef struct {
    uint8_t channel, voices, stride, offsets[AMY_GAIN_SLOTS];
    uint8_t lowpass;
    bool auxiliary; // extra gain-only slot at offsets[AMY_EDIT_SLOTS]
    uint16_t smooth_ms, filter_smooth_ms;
} amy_voice_layout;

// Public AMY wire waveform numbers supported by this patch editor.
typedef enum { AMY_WIRE_SINE = 0, AMY_WIRE_PULSE = 1, AMY_WIRE_TRIANGLE = 4,
               AMY_WIRE_NOISE = 5 } amy_wire_wave; // Noise is patch-only.

typedef enum {
    // Smoothed once per render block
    AMY_GAIN, AMY_LPF_HZ, AMY_LPF_Q, AMY_GLIDE_HZ, AMY_DUTY,
    // Timed queue
    AMY_PAN,
    // Tune immediately when silent, glide during playback. Live LUT and ADSR edits.
    AMY_TUNE_HZ, AMY_WAVE, AMY_ATTACK_MS, AMY_DECAY_MS, AMY_SUSTAIN, AMY_RELEASE_MS
} amy_voice_field;

typedef struct {
    amy_voice_field field;
    unsigned slot;
    amy_wire_wave expected_wave;
    float value; // Hz, Q, milliseconds or normalized coefficient
    int cents;   // relative to value for tune/glide
    amy_wire_wave wave; // replacement for AMY_WAVE
} amy_voice_edit;

typedef enum {
    AMY_EDIT_OK, AMY_EDIT_BUSY, AMY_EDIT_FULL, AMY_EDIT_FAILED,
    AMY_EDIT_LOST // destructive replay failure, still close to release the core pin
} amy_edit_result;

/* Keep relative tuning exact. Converting through decimal Hz would
 * round through AMY's frequency table a second time. */
typedef struct {
    char wire[320];
    float auxiliary_gain;
    int16_t cents[AMY_EDIT_SLOTS];
} amy_voice_patch;

/* Call outside engine locks. Open/recall consume writable scratch wire.
 * Apply is zero-wait and allocation-free for validated instrument values.
 * Failed close retains ownership for retry. */
bool amy_voice_open(const amy_voice_layout *layout, amy_voice_patch *patch);
// Complete targets in engine units, one per owned lane.
typedef struct {
    amy_wire_wave wave;
    int cents;
    float gain, hz, duty, pan, cutoff, q, attack, decay, sustain, release;
    bool filter;
} amy_voice_target;
amy_edit_result amy_voice_recall(amy_voice_patch *patch, const amy_voice_target targets[AMY_EDIT_SLOTS]);
amy_edit_result amy_voice_filter(unsigned lane, bool enabled);
amy_edit_result amy_voice_apply(const amy_voice_edit *edit);
/* Any producer may latch a cut. Only the serialized owner services it,
 * after fencing stale input. Retry on contention before admitting fresh notes. */
void amy_voice_request_panic(void);
bool amy_voice_panic_pending(void);
bool amy_voice_service_panic(void);
bool amy_voice_close(void);

#endif
