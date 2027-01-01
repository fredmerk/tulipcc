/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include "amy.h"
#include "modula/module.h"
#include "windows_loader.h"

static uint32_t wave, level, key, velocity;
static bool voice, block_close;

static int32_t open_voice(void *context, uint32_t shape, uint32_t initial)
{
    (void)context;
    if (voice || shape != MODULA_WAVE_SINE) return -1;
    voice = true;
    wave = SINE;
    level = initial;
    return 0;
}

static void render_target(void)
{
    amy_event event = amy_default_event();
    event.osc = 0;
    event.wave = wave;
    event.midi_note = key;
    event.amp_coefs[0] = level / 1000.f;
    event.velocity = velocity / 127.f;
    amy_add_event(&event);
}

static int32_t set_level(void *context, uint32_t value)
{
    (void)context;
    if (!voice || value > 1000) return -1;
    level = value;
    return 0;
}

static int32_t note(void *context, uint32_t next, uint32_t strength)
{
    (void)context;
    if (!voice || next > 127 || strength > 127) return -1;
    key = next;
    velocity = strength;
    render_target();
    return 0;
}

static int32_t close_voice(void *context)
{
    (void)context;
    if (block_close || !amy_reset_oscs()) return -1;
    voice = false;
    return 0;
}

static void noju(void)
{
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(amy_simple_fill_buffer());
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
}

int wmain(int argc, wchar_t **argv)
{
    assert(argc == 3);
    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_NONE;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = 0;
    config.platform.multithread = 0;
    config.features.default_synths = 0;
    config.features.startup_bleep = 0;
    assert(amy_core_init(config) == AMY_OK);
    noju();

    for (int index = 1; index < argc; index++) {
        modula_windows_image image = {0};
        assert(modula_windows_open(&image, argv[index]));
        modula_host_v1 host = {MODULA_ABI_V1 + 1, sizeof(host), NULL,
                              open_voice, set_level, note, close_voice};
        assert(image.entry(&host, NULL, MODULA_MODULE_PROBE, 0, 0) < 0);
        host.abi = MODULA_ABI_V1;
        int32_t size = image.entry(&host, NULL, MODULA_MODULE_PROBE, 0, 0);
        assert(size > 0 && size <= MODULA_STATE_MAX);
        _Alignas(16) unsigned char state[MODULA_STATE_MAX] = {0};
        assert(image.entry(&host, state, MODULA_MODULE_START, 0, 0) == 0);
        assert(image.entry(&host, state, MODULA_MODULE_LEVEL, 250, 0) == 0 && level == 250);
        int32_t parameter = image.entry(&host, state, MODULA_MODULE_PARAMETER, 7, 0);
        assert(index == 2 ? parameter == 0 : parameter < 0);
        assert(image.entry(&host, state, MODULA_MODULE_NOTE, 60, 100) == 0);
        assert(key == (index == 2 ? 67U : 60U));
        bool audible = false;
        for (int block = 0; block < 8; block++) {
            const int16_t *pcm = amy_simple_fill_buffer();
            assert(pcm);
            for (int i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; i++) audible |= pcm[i] != 0;
        }
        assert(audible);
        assert(image.entry(&host, state, MODULA_MODULE_NOTE, 60, 0) == 0);
        block_close = true;
        assert(image.entry(&host, state, MODULA_MODULE_STOP, 0, 0) < 0 && voice);
        block_close = false;
        assert(image.entry(&host, state, MODULA_MODULE_STOP, 0, 0) == 0 && !voice);
        assert(modula_windows_close(&image));
        noju();
    }
    assert(amy_core_deinit() == AMY_OK);
    puts("PASS: independent DLLs, ABI rejection, AMY PCM, stop retention and return to static NOJU");
    return 0;
}
