/* SPDX-License-Identifier: MIT */
#define NOJU_SOUND_DRIVER
#include "../noju_gain_001/measure.c"

// Lab only. Switch a silent oscillator before the first note, never mid-fade.
extern void play_delta(struct delta *delta);
static void saw(void) {
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    assert(instrument_get_num_voices(1, voices) == 6);
    for (unsigned v = 0; v < 6; v++) {
        struct delta d = {.osc = voice_to_base_osc[voices[v]], .param = WAVE};
        d.data.i = SAW_DOWN;
        play_delta(&d);
        assert(synth[d.osc]->wave == SAW_DOWN);
    }
}

static void resonance(float q) {
    amy_voice_edit edit = {.field = AMY_LPF_Q, .expected_wave = AMY_WIRE_PULSE, .value = q};
    assert(amy_voice_apply(&edit) == AMY_EDIT_OK);
}

static void silent(void) {
    const int16_t *p = amy_simple_fill_buffer();
    for (unsigned i = 0; i < SAMPLE_COUNT; i++) assert(abs(p[i]) <= 1);
}

static const uint8_t chord[] = {38, 45, 53, 60, 64, 69};

static void stress(const char *variant) {
    bool steep = !strcmp(variant, "fast24") || !strcmp(variant, "lpf24");
    bool fast = !strcmp(variant, "fast24") || !strcmp(variant, "fast");
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    assert(instrument_get_num_voices(1, voices) == 6);
    unsigned osc = voice_to_base_osc[voices[0]];
    unsigned type = steep ? FILTER_LPF24 : FILTER_LPF;
    assert(recall(NOJU_PRESET_COPPER) == NOJU_RECALL_OK);
    assert(synth[osc]->filter_type == type);
    assert(modula_noju_filter(0, false) && synth[osc]->filter_type == FILTER_NONE);
    assert(modula_noju_filter(0, true) && synth[osc]->filter_type == type);
    set_checked(NOJU_PARAM_TONE_A_RESONANCE_Q100, 120);
    render_blocks(fast ? 3 : 17);
    assert(synth[osc]->resonance < 1.2f);
    render_blocks(1);
    assert(fabsf(synth[osc]->resonance - 1.2f) < 0.0001f);
    for (unsigned id = 1; id <= 16; ++id) {
        assert(recall(id) == NOJU_RECALL_OK);
        setup("maxq", 100);
        render_blocks(24);
        notes(chord, 6, 127);
        for (int i = 0; i < 150; i++) {
            if (!(i % 15)) {
                for (int lane = 0; lane < 2; ++lane)
                    set_checked(NOJU_PARAM_TONE_A_CUTOFF_HZ + lane, (i / 15) % 2 ? 100 : 8000);
            }
            measure(false, false, NULL);
            if (i == 4) verify_voices(6, 127);
        }
        uint8_t pedal[] = {0xb0, 64, 127};
        tulip_win_midi_route(pedal, 3);
        notes(chord, 6, 0);
        render_blocks(8);
        assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
        render_blocks(12);
        assert(synth[osc]->filter_type == type);
        pedal[2] = 0;
        tulip_win_midi_route(pedal, 3);
        amy_voice_request_panic();
        assert(amy_voice_service_panic());
        render_blocks(2);
        silent();
    }
    // Above the saved/UI range. Drive the extended Q through the same ramp
    // with six notes at maximum velocity, then let the envelopes finish.
    assert(recall(NOJU_PRESET_COPPER) == NOJU_RECALL_OK);
    setup("maxq", 100);
    resonance(1.60f);
    render_blocks(24);
    notes(chord, 6, 127);
    for (unsigned i = 0; i < 360; ++i) {
        if (i == 180) notes(chord, 6, 0);
        if (i < 180 && !(i % 4))
            set_checked(NOJU_PARAM_TONE_A_CUTOFF_HZ, (i / 4) % 2 ? 8000 : 100);
        measure(false, false, NULL);
    }
    silent();
}

int main(int argc, char **argv) {
    assert(argc == 4);
    const char *scene = argv[1], *variant = argv[2];
    amy_config_t config = offline_config();
    config.amy_external_bus_postprocess_hook = capture_bus;
    assert(amy_core_init(config) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK && modula_module_activate() == MODULA_MODULE_OK);
    bool bass = !strcmp(scene, "bass"), pad = !strcmp(scene, "pad");
    bool sweep = !strcmp(scene, "sweep"), final = !strcmp(scene, "final");
    assert(recall(bass ? NOJU_PRESET_BASS : pad ? NOJU_PRESET_PAD :
                  sweep || final ? NOJU_PRESET_COPPER : NOJU_PRESET_PLUCK) == NOJU_RECALL_OK);
    HANDLE wake = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(wake);
    win_noju_bind_wake(wake);
    win_noju_started();
    win_noju_submit(&(noju_control_request){.edits = NOJU_MASTER_EDIT, .master = 100});
    win_noju_service();
    if (!strcmp(variant, "saw")) saw();
    if (!strcmp(variant, "chorus")) config_chorus(0, 0.14f, 512, 0.38f, 0.32f);
    if (!strcmp(variant, "balance")) {
        set_checked(NOJU_PARAM_TONE_A_LEVEL, 23);
        set_checked(NOJU_PARAM_TONE_B_LEVEL, 28);
    }
    if (sweep || final) {
        set_checked(NOJU_PARAM_TONE_A_RESONANCE_Q100, 105);
        set_checked(NOJU_PARAM_TONE_A_CUTOFF_HZ, 350);
    }
    render_blocks(32);
#ifdef MODULA_LIVE_TRIAL
    assert(!modula_noju_noise_percent(6));
    notes(chord, 6, 97);
    render_blocks(40);
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    assert(instrument_get_num_voices(1, voices) == 6);
    for (unsigned step = 0; step < 3; ++step) {
        unsigned level = step == 1 ? 3 : 0;
        assert(modula_noju_noise_percent(level));
        render_blocks(32);
        for (unsigned i = 0; i < 6; ++i) {
            unsigned base = voice_to_base_osc[voices[i]];
            assert(synth[base+1]->wave == NOISE && synth[base+1]->filter_type == FILTER_LPF);
            assert(fabsf(synth[base+1]->amp_coefs[COEF_CONST] - level / 100.f) < .00001f);
            assert(msynth[base]->amp && msynth[base+5]->amp);
        }
    }
    notes(chord, 6, 0);
    render_blocks(240);
    silent();
    assert(recall(NOJU_PRESET_COPPER) == NOJU_RECALL_OK);
    set_checked(NOJU_PARAM_TONE_A_LEVEL, 0);
    set_checked(NOJU_PARAM_TONE_B_LEVEL, 0);
    render_blocks(200);
    notes(chord, 6, 97);
    render_blocks(40);
    silent();
    assert(modula_noju_noise_percent(3));
    render_blocks(40);
    const int16_t *pcm = amy_simple_fill_buffer();
    int peak = 0;
    for (unsigned i = 0; i < SAMPLE_COUNT; ++i) if (abs(pcm[i]) > peak) peak = abs(pcm[i]);
    assert(peak > 1);
    assert(modula_noju_noise_percent(0));
    render_blocks(200);
    silent();
    assert(modula_noju_noise_percent(5));
    render_blocks(24);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    render_blocks(32);
    assert(synth[voice_to_base_osc[voices[0]]+1]->amp_coefs[COEF_CONST] == 0);
    notes(chord, 6, 0);
    render_blocks(900);
    silent();
    printf("PASS live noise peak=%d\n", peak);
#else
    if (!strcmp(scene, "stress")) stress(variant);
    else {
        FILE *out = fopen(argv[3], "wb");
        assert(out);
        const uint8_t riff[] = {38, 45, 41, 36, 38};
        const unsigned velocity[] = {109, 83, 102, 88, 116};
        unsigned lead = final ? 400 : 0;
        unsigned total = (bass || !strcmp(scene, "attack")) ? 550 : lead + 910;
        for (unsigned i = 0; i < total; i++) {
            if (i < lead || total == 550) {
                unsigned j = i / 80;
                if (j < 5 && i % 80 == 8) notes(riff + j, 1, velocity[j]);
                if (j < 5 && i % 80 == 61) notes(riff + j, 1, 0);
            } else {
                unsigned b = i - lead;
                if (b == 16) notes(chord, 6, 97);
                if (b == 24) verify_voices(6, 97);
                if (b == 580) notes(chord, 6, 0);
                if ((sweep || final) && b >= 48 && b <= 528 && b % 4 == 0) {
                    unsigned step = (b - 48) / 4;
                    unsigned hz = 180 + 82 * (step <= 60 ? step : 120 - step);
                    set_checked(NOJU_PARAM_TONE_A_CUTOFF_HZ, hz);
                }
                if (sweep && (b == 48 || b == 208 || b == 368)) {
                    unsigned q = b == 48 ? 100 : b == 208 ? 110 : 120;
                    if (!strcmp(variant, "resonance")) resonance((q + (q - 100) * 2) / 100.f);
                    else set_checked(NOJU_PARAM_TONE_A_RESONANCE_Q100, q);
                }
            }
            measure(false, false, out);
        }
        assert(!fclose(out));
        silent();
    }
#endif
    printf("audio %u %u %u %u %llu %llu %llu %llu\n", AMY_SAMPLE_RATE, AMY_NCHANS,
           AMY_BLOCK_SIZE, pre_peak, soft_samples, hard_samples, rails, mismatches);
    assert(!mismatches && !hard_samples && !rails && !amy_get_oom_count());
    assert(modula_module_deactivate() == MODULA_MODULE_OK && modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    CloseHandle(wake);
    return 0;
}
