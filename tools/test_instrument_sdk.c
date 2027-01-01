/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <errno.h>
#include <windows.h>
#include <stdio.h>
#include "amy.h"
#include "modula/module.h"
#include "windows_loader.h"
#include "services.h"
#include "amy_midi.h"
#include "image.h"
#include "modula/noju_parameters.h"

static preset_result read_file(const char *path, uint8_t *dst, size_t cap, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return errno == ENOENT ? PRESET_EMPTY : PRESET_IO;
    *len = fread(dst, 1, cap, f);
    int error = ferror(f);
    return fclose(f) || error ? PRESET_IO : PRESET_OK;
}

static bool fail_save;
static bool replace_file(const char *path, const uint8_t *src, size_t len) {
    if (fail_save) return false;
    FILE *f = fopen("save.tmp", "wb");
    if (!f) return false;
    bool ok = fwrite(src, 1, len, f) == len;
    return !fclose(f) && ok && MoveFileExA("save.tmp", path, MOVEFILE_REPLACE_EXISTING);
}

static const preset_store store = {read_file, replace_file};

#include "probe_voice.h"
#include "switch.h"
#include "session.h"

static void noju(void)
{
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(amy_simple_fill_buffer());
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
}

typedef struct {
    mx_switch control;
    modula_windows_image image;
    modula_host_v1 host;
    _Alignas(16) unsigned char state[MODULA_STATE_MAX];
    wchar_t *paths[33];
    unsigned calls, recalls;
    bool fail, busy;
} player;

static bool available(void *ctx, unsigned bank) {
    player *p = ctx;
    return bank <= 32 && p->paths[bank];
}

static bool drain(void *ctx) {
    player *p = ctx;
    assert(!mx_admit(&p->control, p->control.epoch));
    assert(!mx_select(&p->control, 2, MX_LOCAL));
    return !p->busy && p->image.entry(&p->host, p->state, MODULA_MODULE_STOP, 0, 0) == 0;
}

static bool release(void *ctx) {
    player *p = ctx;
    return modula_windows_close(&p->image);
}

static bool recall(void *ctx, unsigned program) {
    player *p = ctx;
    p->recalls++;
    return p->image.entry(&p->host, p->state, MODULA_MODULE_PROGRAM, program, 0) == 0;
}

static mx_start start(void *ctx, unsigned bank, unsigned program) {
    player *p = ctx;
    p->calls++;
    assert(!p->image.library && p->control.mode == MX_STARTING);
    assert(!mx_admit(&p->control, p->control.epoch));
    if (p->fail) { p->fail = false; return MX_REFUSED; }
    if (!modula_windows_open(&p->image, p->paths[bank])) return MX_REFUSED;
    int size = p->image.entry(&p->host, NULL, MODULA_MODULE_PROBE, 0, 0);
    memset(p->state, 0, sizeof(p->state));
    if (size <= 0 || size > MODULA_STATE_MAX ||
        p->image.entry(&p->host, p->state, MODULA_MODULE_START, 0, 0))
        return release(p) ? MX_REFUSED : MX_UNSAFE;
    if (program == MX_LOCAL || recall(p, program)) return MX_STARTED;
    return drain(p) && release(p) ? MX_REFUSED : MX_UNSAFE;
}

static void switching(wchar_t **argv) {
    static const mx_ops ops = {available, drain, release, start, recall};
    player p = {.paths = {[1] = argv[3], [2] = argv[2], [32] = argv[1]},
                .host = {MODULA_ABI_V1, sizeof(modula_host_v1), NULL,
                         open_voice, set_level, note, close_voice, &modula_services, &store}};
    mx_switch *s = &p.control;
    *s = (mx_switch){.ops = &ops, .ctx = &p, .mode = MX_MAINTENANCE, .bank = 1};
    mx_route(s, 2, 1);
    assert(mx_exit(s) && s->bank == 1);
    uint32_t old = s->epoch;
    uint8_t msb[] = {0xb0, 0, 0}, lsb[] = {0xb0, 32, 31}, pc[] = {0xc0, 0};
    assert(mx_midi(s, old, 2, msb, 3) && mx_midi(s, old, 2, lsb, 3));
    assert(!mx_midi(s, old, 3, pc, 2));
    assert(mx_midi(s, old, 2, pc, 2) && s->bank == 32 && p.recalls == 1);
    assert(!mx_admit(s, old) && !mx_midi(s, old, 2, pc, 2));
    assert(mx_midi(s, s->epoch, 2, pc, 2) && p.calls == 2 && p.recalls == 2);
    for (unsigned i = 0; i < 2; i++) {
        lsb[2] = i ? 32 : 4;
        assert(mx_midi(s, s->epoch, 2, msb, 3) && mx_midi(s, s->epoch, 2, lsb, 3));
        assert(!mx_midi(s, s->epoch, 2, pc, 2) && p.calls == 2 && p.recalls == 2);
    }
    p.fail = true;
    assert(!mx_select(s, 2, MX_LOCAL) && s->mode == MX_PLAY && s->bank == 32);
    assert(mx_select(s, 1, MX_LOCAL));
    assert(!mx_gear_release(s, 1999, false) && !mx_confirm(s, true));
    assert(mx_gear_release(s, 2000, false) && !mx_confirm(s, false) && s->mode == MX_PLAY);
    assert(mx_gear_release(s, 2000, false) && mx_confirm(s, true));
    assert(!p.image.library && !mx_midi(s, s->epoch, 2, pc, 2));
    s->writing = true;
    assert(!mx_exit(s));
    s->writing = false;
    assert(mx_exit(s) && s->bank == 1);
    p.busy = true;
    assert(!mx_select(s, 32, MX_LOCAL) && s->mode == MX_RETAINED && p.image.library);
    p.busy = false;
    assert(drain(&p) && release(&p));
    puts("PASS: DLL switching, CC0/32, PC, maintenance, generation fence, recovery");
}

int wmain(int argc, wchar_t **argv)
{
    assert(argc == 7);
    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_NONE;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = 0;
    config.platform.multithread = 0;
    config.features.default_synths = 0;
    config.features.startup_bleep = 0;
    assert(amy_core_init(config) == AMY_OK);
    noju();

    for (int pass = 0; pass < 2; pass++)
    for (int index = 1; index <= 3; index++) {
        modula_windows_image image = {0};
        assert(modula_windows_open(&image, argv[index]));
        modula_sound_v1 sound = {0};
        modula_host_v1 host = {MODULA_ABI_V1 + 1, sizeof(host), NULL,
                              open_voice, set_level, note, close_voice, &modula_services, &store, &sound};
        assert(image.entry(&host, NULL, MODULA_MODULE_PROBE, 0, 0) < 0);
        host.abi = MODULA_ABI_V1;
        int32_t size = image.entry(&host, NULL, MODULA_MODULE_PROBE, 0, 0);
        assert(size > 0 && size <= MODULA_STATE_MAX);
        _Alignas(16) unsigned char state[MODULA_STATE_MAX] = {0};
        assert(image.entry(&host, state, MODULA_MODULE_START, 0, 0) == 0);
        unsigned param = index == 3 ? NOJU_PARAM_TONE_A_LEVEL : 0;
        int expected = index == 3 ? 19 : 250 + index;
        if (pass) {
            assert(image.entry(&host, state, MODULA_MODULE_PROGRAM, 68, 0) == 0);
            assert(image.entry(&host, state, MODULA_MODULE_READ, param, 0) == expected);
        }
        if (index == 3) {
            assert(image.entry(&host, state, MODULA_MODULE_PROGRAM, 1, 0) == 0);
            assert(image.entry(&host, state, MODULA_MODULE_PARAMETER, NOJU_PARAM_TONE_A_LEVEL, 19) == 0);
            assert(image.entry(&host, state, MODULA_MODULE_READ, NOJU_PARAM_TONE_A_LEVEL, 0) == 19);
            assert(image.entry(&host, state, MODULA_MODULE_PARAMETER, NOJU_PARAM_TONE_A_LEVEL, 41) < 0);
        } else {
            assert(image.entry(&host, state, MODULA_MODULE_LEVEL, expected, 0) == 0 && level == (unsigned)expected);
            int32_t parameter = image.entry(&host, state, MODULA_MODULE_PARAMETER, 7, 0);
            assert(index == 2 ? parameter == 0 : parameter < 0);
        }
        mx_mapping map = {.route = {.channel = index, .r11_source = MIDI_R11_TRS}};
        map.controls[21] = 1;
        if (index == 3)
            assert(image.entry(&host, state, MODULA_MODULE_PARAMETER, NOJU_PARAM_NOISE, 3) == 0);
        assert(image.entry(&host, state, MODULA_MODULE_CAPTURE, 0, 0) == 0);
        if (!pass) {
            assert(mx_save_session(&store, &map, &sound));
            map.route.channel = 12;
            fail_save = true;
            assert(!mx_save_session(&store, &map, &sound));
            fail_save = false;
            assert(image.entry(&host, state, MODULA_MODULE_SAVE, 68, 0) == 0);
        } else {
            assert(image.entry(&host, state, MODULA_MODULE_PROGRAM, 0, 0) == 0);
            assert(mx_load_session(&store, &map, &sound, sound.identity));
            assert(map.route.channel == index && map.controls[21] == 1);
            sound.schema++;
            assert(image.entry(&host, state, MODULA_MODULE_RESTORE, 0, 0) < 0);
            sound.schema--;
            assert(image.entry(&host, state, MODULA_MODULE_RESTORE, 0, 0) == 0);
            assert(image.entry(&host, state, MODULA_MODULE_READ, param, 0) == expected);
            if (index == 3)
                assert(image.entry(&host, state, MODULA_MODULE_READ, NOJU_PARAM_NOISE, 0) == 3);
        }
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
        if (index != 3) {
            block_close = true;
            assert(image.entry(&host, state, MODULA_MODULE_STOP, 0, 0) < 0 && voice);
            block_close = false;
        }
        assert(image.entry(&host, state, MODULA_MODULE_STOP, 0, 0) == 0 && !voice);
        assert(modula_windows_close(&image));
        noju();
    }
    for (int i = 4; i < argc; i++) {
        static unsigned char raw[MX_LIMIT];
        static uint32_t code[16384], data[16384];
        FILE *file = _wfopen(argv[i], L"rb");
        assert(file);
        size_t n = fread(raw, 1, sizeof(raw), file);
        fclose(file);
        mx_header h;
        uint32_t entry = mx_get(raw + 16);
        assert(mx_validate(&h, raw, n, entry));
        assert(!mx_validate(&h, raw, n - 1, entry));
        assert(!mx_validate(&h, raw, n, entry + 4));
        memset(data, 0xaa, sizeof(data));
        mx_copy(&h, raw, code, data, 0x40380000, 0x3fc90000);
        for (unsigned j = h.init / 4; j < (h.init + h.zero) / 4; j++) assert(!data[j]);
        for (unsigned j = 0; j < h.count; j++) {
            uint32_t site = mx_get(raw + n - 4 * (j + 1));
            uint32_t target = mx_get(raw + sizeof(h) + site);
            uint32_t actual = site < h.code ? code[site / 4] : data[(site - h.code) / 4];
            assert(actual == (target < MX_RAM ? 0x40380000 + target : 0x3fc90000 + target - MX_RAM));
        }
        printf("MX01 code=%u init=%u bss=%u fixups=%u\n", h.code, h.init, h.zero, h.count);
        if (h.count) {
            raw[n - 1] = 0xff;
            assert(!mx_validate(&h, raw, n, entry));
        }
    }
    switching(argv);
    assert(amy_core_deinit() == AMY_OK);
    puts("PASS: independent DLLs, ABI rejection, AMY PCM, stop retention and return to static NOJU");
    return 0;
}
