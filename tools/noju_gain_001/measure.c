/* SPDX-License-Identifier: MIT */
/* Offline assessment driver. Reuse the checked-core harness and native MIDI route. */
#define main noju_regression_main
#include "../test_amy_core.c"
#undef main
#include "win_noju.h"
#include <math.h>
#define clipping_lookup_table assessment_clip_table
#include "clipping_lookup_table.h"
#undef clipping_lookup_table

enum { SAMPLE_COUNT = AMY_BLOCK_SIZE * AMY_NCHANS };
static SAMPLE bus_samples[SAMPLE_COUNT];
static int64_t bus_peak, oscillator_peak;
static unsigned bus_calls;
static uint64_t soft_samples, hard_samples, rails, mismatches;
static unsigned peak[AMY_NCHANS], pre_peak;
static double held_squares[AMY_NCHANS], early_squares[AMY_NCHANS];

static void capture_bus(uint16_t bus, SAMPLE *samples, uint16_t frames) {
    if (bus != 0) return;
    assert(frames == AMY_BLOCK_SIZE);
    memcpy(bus_samples, samples, sizeof(bus_samples));
    ++bus_calls;
}

static uint8_t observe_oscillator(uint16_t osc, SAMPLE *samples, uint16_t frames) {
    (void)osc;
    for (unsigned i = 0; i < frames; ++i) {
        int64_t magnitude = llabs((int64_t)samples[i]);
        if (magnitude > oscillator_peak) oscillator_peak = magnitude;
    }
    return 0; // Leave the native mix path enabled.
}

static void set_checked(noju_parameter_id id, int value) {
    assert(set_parameter(id, value) == NOJU_PARAM_OK);
    unsigned actual;
    assert(modula_noju_get_parameter(id, &actual) && actual == (unsigned)value);
}

static void setup(const char *mode, unsigned cutoff) {
    if (!strcmp(mode, "factory")) return;
    for (unsigned tone = 0; tone < 2; ++tone)
        set_checked(NOJU_PARAM_TONE_A_LEVEL + tone, 40);
    if (!strcmp(mode, "levels")) return;
    for (unsigned tone = 0; tone < 2; ++tone) {
        unsigned initial_cutoff;
        assert(modula_noju_get_parameter(NOJU_PARAM_TONE_A_CUTOFF_HZ + tone, &initial_cutoff));
        assert(initial_cutoff >= 100 && initial_cutoff <= 8000);
        if (modula_noju_filters() & (1u << tone)) {
            if (cutoff) set_checked(NOJU_PARAM_TONE_A_CUTOFF_HZ + tone, cutoff);
            set_checked(NOJU_PARAM_TONE_A_RESONANCE_Q100 + tone, 120);
        } else {
            set_checked(NOJU_PARAM_TONE_A_RESONANCE_Q100 + tone, 120);
            assert(!(modula_noju_filters() & (1u << tone)));
        }
        if (!strcmp(mode, "maxq")) continue;
        bool sine = !strcmp(mode, "sine");
        assert(sine || !strcmp(mode, "pulse"));
        set_checked(NOJU_PARAM_TONE_A_WAVEFORM + tone, sine ? NOJU_WAVE_SINE : NOJU_WAVE_PULSE);
        set_checked(NOJU_PARAM_TONE_A_ATTACK_MS + tone, 1);
        set_checked(NOJU_PARAM_TONE_A_DECAY_MS + tone, 10);
        set_checked(NOJU_PARAM_TONE_A_SUSTAIN + tone, 100);
    }
    if (strcmp(mode, "maxq"))
        for (unsigned tone = 0; tone < 2; ++tone) set_checked(NOJU_PARAM_TONE_A_PAN + tone, 0);
}

static void notes(const uint8_t *pitches, unsigned voices, unsigned velocity) {
    for (unsigned i = 0; i < voices; ++i) {
        uint8_t message[] = {velocity ? 0x90 : 0x80, pitches[i], velocity};
        tulip_win_midi_route(message, sizeof(message));
    }
}

static void verify_voices(unsigned expected, unsigned velocity) {
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    unsigned active = 0;
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned i = 0; i < NOJU_VOICE_COUNT; ++i) {
        struct synthinfo *osc = synth[voice_to_base_osc[voices[i]]];
        if (AMY_IS_SET(osc->note_on_clock)) {
            ++active;
            if (velocity == 127) assert(osc->velocity == 1.0f);
        }
    }
    assert(active == expected);
}

static void measure(bool held, bool early, FILE *pcm) {
    unsigned previous_calls = bus_calls;
    const int16_t *samples = amy_simple_fill_buffer();
    assert(samples && bus_calls == previous_calls + 1);
    assert(amy_global.highest_bus == 0 && amy_global.bus[0]->volume_step == 0);
    SAMPLE scale = amy_global.bus[0]->volume_scale;
    for (unsigned frame = 0; frame < AMY_BLOCK_SIZE; ++frame) {
        for (unsigned channel = 0; channel < AMY_NCHANS; ++channel) {
            SAMPLE bus = bus_samples[channel * AMY_BLOCK_SIZE + frame];
            int64_t magnitude = llabs((int64_t)bus);
            if (magnitude > bus_peak) bus_peak = magnitude;
            SAMPLE mixed = MUL8_SS(scale, bus);
            assert(mixed != INT32_MIN);
            unsigned pre = S2L(mixed < 0 ? -mixed : mixed);
            if (pre > pre_peak) pre_peak = pre;
            int predicted = (int)pre;
            if (pre >= FIRST_HARDCLIP) {
                ++hard_samples;
                predicted = SAMPLE_MAX;
            } else if (pre >= FIRST_NONLIN) {
                ++soft_samples;
                predicted = assessment_clip_table[pre - FIRST_NONLIN];
            }
            int result = samples[frame * AMY_NCHANS + channel];
            mismatches += result != (mixed < 0 ? -predicted : predicted);
            rails += result == 32767 || result == -32768 || result == -32767;
            unsigned amplitude = abs(result);
            if (peak[channel] < amplitude) peak[channel] = amplitude;
            if (held) held_squares[channel] += (double)result * result;
            if (early) early_squares[channel] += (double)result * result;
        }
    }
    if (pcm) assert(fwrite(samples, sizeof(*samples), SAMPLE_COUNT, pcm) == SAMPLE_COUNT);
}

#ifndef NOJU_SOUND_DRIVER
// Original NOJU comparison phrase. Times are exact engine blocks.
static void audition(FILE *pcm) {
    static const struct {
        unsigned start, duration, count;
        uint8_t keys[NOJU_VOICE_COUNT];
    } phrase[] = {
        {16, 94, 1, {36}}, {164, 94, 1, {55}}, {312, 94, 1, {72}},
        {472, 380, 1, {57}},
        {962, 48, 1, {50}}, {1026, 28, 1, {57}}, {1066, 62, 1, {65}},
        {1150, 38, 1, {60}}, {1202, 90, 1, {64}},
        {1392, 226, 3, {45, 55, 64}}, {1760, 410, 6, {38, 45, 53, 60, 64, 69}},
    };
    for (unsigned block = 0; block < 2600; ++block) {
        for (unsigned j = 0; j < sizeof(phrase) / sizeof(phrase[0]); ++j) {
            if (block == phrase[j].start) notes(phrase[j].keys, phrase[j].count, 100);
            if (block == phrase[j].start + phrase[j].duration) notes(phrase[j].keys, phrase[j].count, 0);
        }
        measure(true, false, pcm);
    }
    assert(!soft_samples && !hard_samples && !rails && !mismatches && !amy_global.delta_queue);
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--catalog")) {
        for (unsigned i = 0; i < PRESET_USER; ++i) {
            const char *name = modula_noju_preset_name(i + NOJU_PRESET_INIT);
            if (name) printf("%03u %s\n", i, name);
        }
        return 0;
    }
    assert(argc == 7 || argc == 8);
    static const uint8_t voicings[][NOJU_VOICE_COUNT] = {
        {60}, {48, 55, 60, 64, 67, 72}, {32, 33, 34, 35, 36, 37},
        {58, 59, 60, 61, 62, 63}, {82, 83, 84, 85, 86, 87}, {24, 36, 48, 60, 72, 84},
        {48, 60, 67, 72, 76, 79}
    };
    noju_preset_id id = atoi(argv[1]);
    unsigned voicing = atoi(argv[3]), velocity = atoi(argv[4]), cutoff = atoi(argv[5]);
    unsigned master = atoi(argv[6]), voices = voicing ? NOJU_VOICE_COUNT : 1;
    assert(voicing < sizeof(voicings) / sizeof(voicings[0]) && velocity > 0 && velocity <= 127 && master <= 100);
    FILE *pcm = argc == 8 ? fopen(argv[7], "wb") : NULL;
    assert(argc == 7 || pcm);
    amy_config_t config = offline_config();
    config.amy_external_bus_postprocess_hook = capture_bus;
    config.amy_external_render_hook = observe_oscillator;
    assert(amy_core_init(config) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(recall(id) == NOJU_RECALL_OK);
    assert(instrument_get_bus(1) == 0 && instrument_get_level(1) == 1.0f);

    bool listen = !strcmp(argv[2], "listen");
    if (!listen) setup(argv[2], cutoff);
    noju_control_request request = {.edits = NOJU_MASTER_EDIT, .master = master};
    HANDLE wake = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(wake);
    win_noju_bind_wake(wake);
    win_noju_started();
    win_noju_submit(&request);
    win_noju_service();
    render_blocks(32);
    assert(amy_global.volume[0] == (float)master / 100);
    uint16_t allocated[MAX_VOICES_PER_INSTRUMENT];
    assert(instrument_get_num_voices(1, allocated) == NOJU_VOICE_COUNT);
    for (unsigned voice = 0; voice < NOJU_VOICE_COUNT; ++voice) {
        unsigned base = voice_to_base_osc[allocated[voice]];
        for (unsigned tone = 0; tone < 2; ++tone) {
            struct synthinfo *osc = synth[base + 5 * tone];
            unsigned level, resonance;
            assert(modula_noju_get_parameter(NOJU_PARAM_TONE_A_LEVEL + tone, &level));
            assert(modula_noju_get_parameter(NOJU_PARAM_TONE_A_RESONANCE_Q100 + tone, &resonance));
            assert(fabsf(osc->amp_coefs[COEF_CONST] - level / 100.0f) < 0.0001f);
            if (osc->filter_type == FILTER_LPF)
                assert(fabsf(osc->resonance - resonance / 100.0f) < 0.0001f);
        }
    }
    oscillator_peak = 0;

    if (listen) {
        assert(pcm && master == 100);
        audition(pcm);
        assert(fclose(pcm) == 0);
        printf("audition %u %u %u %u\n", AMY_SAMPLE_RATE, AMY_NCHANS, peak[0], peak[1]);
    } else {
        const unsigned hold = (2 * AMY_SAMPLE_RATE + AMY_BLOCK_SIZE - 1) / AMY_BLOCK_SIZE;
        const unsigned early = (AMY_SAMPLE_RATE / 5 + AMY_BLOCK_SIZE - 1) / AMY_BLOCK_SIZE;
        const unsigned release = (3 * AMY_SAMPLE_RATE / 2 + AMY_BLOCK_SIZE - 1) / AMY_BLOCK_SIZE;
        notes(voicings[voicing], voices, velocity);
        for (unsigned i = 0; i < hold; ++i) {
            measure(true, i < early, pcm);
            if (i == 3) verify_voices(voices, velocity);
        }
        notes(voicings[voicing], voices, 0);
        for (unsigned i = 0; i < release; ++i) measure(false, false, pcm);
        if (pcm) assert(fclose(pcm) == 0);
        printf("gain %u %u %u %u %u %u %u %u %.17g %.17g %.17g %.17g %.17g %.17g %.17g %llu %llu %llu %llu\n",
               AMY_SAMPLE_RATE, AMY_NCHANS, hold * AMY_BLOCK_SIZE, early * AMY_BLOCK_SIZE,
               (hold + release) * AMY_BLOCK_SIZE, peak[0], peak[1], pre_peak,
               sqrt(held_squares[0] / (hold * AMY_BLOCK_SIZE)),
               sqrt(held_squares[1] / (hold * AMY_BLOCK_SIZE)),
               sqrt(early_squares[0] / (early * AMY_BLOCK_SIZE)),
               sqrt(early_squares[1] / (early * AMY_BLOCK_SIZE)),
               ldexp((double)bus_peak, -S_FRAC_BITS), ldexp((double)oscillator_peak, -S_FRAC_BITS),
               ldexp((double)amy_global.bus[0]->volume_scale, -S_FRAC_BITS),
               (unsigned long long)soft_samples, (unsigned long long)hard_samples,
               (unsigned long long)rails, (unsigned long long)mismatches);
    }
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    CloseHandle(wake);
    return 0;
}
#endif
