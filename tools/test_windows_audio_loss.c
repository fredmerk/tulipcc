/* SPDX-License-Identifier: MIT */
/* Device-free, single control owner. Inject callback cadence at the real RX wait. */
#include <assert.h>
#include <windows.h>
#include <psapi.h>
#include "win_miniaudio.c"
#include "win_midi.h"
#include "win_noju.h"
#define SDL_MAIN_HANDLED
#include <SDL.h>

static unsigned ticks, offered, callbacks, peak, generated, consumed, blocks;
static ULONGLONG started;
static int16_t samples_out[AMY_BLOCK_SIZE * AMY_NCHANS];
extern int next_delta_block;
static bool mode(const char *s) { return !strcmp(getenv("AUDIO_CASE"), s); }

static void render(void) {
    unsigned before = amy_global.delta_qsize;
    unsigned prior = amy_global.total_blocks;
    data_callback(NULL, samples_out, NULL, AMY_BLOCK_SIZE);
    ++callbacks;
    if (amy_global.total_blocks != prior) ++blocks;
    if (before > amy_global.delta_qsize) consumed += before - amy_global.delta_qsize;
}

void __wrap_miniaudio_start(void) {
#ifdef MODULA_WIN_AUDIO_PROGRESS_H
    win_audio_arm();
#endif
    amy_global.running = 1;
}

static void report(void) {
    PROCESS_MEMORY_COUNTERS_EX m = {0};
    assert(GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&m, sizeof(m)));
    FILETIME a,b,k,u;
    assert(GetProcessTimes(GetCurrentProcess(), &a,&b,&k,&u));
    printf("case=%s elapsed=%llu ms cpu=%lu ms private=%zu ticks=%u messages=%u callbacks=%u blocks=%u "
           "added=%u consumed=%u peak=%u queue=%u pool=%d free=%d\n",getenv("AUDIO_CASE"),
           (unsigned long long)(GetTickCount64()-started),(k.dwLowDateTime+u.dwLowDateTime)/10000,
           (size_t)m.PrivateUsage,ticks,offered,callbacks,blocks,generated,consumed,peak,
           (unsigned)amy_global.delta_qsize,next_delta_block*2048,delta_num_free());
    fflush(stdout);
}

static void late_callback(void) {
    unsigned prior = blocks;
    memset(samples_out, 1, sizeof(samples_out));
    render();
    assert(prior == blocks);
    for (size_t i = 0; i < sizeof(samples_out)/sizeof(samples_out[0]); ++i)
        assert(!samples_out[i]);
    puts("Late callback silent");
}

bool __real_win_noju_stop(DWORD ms);
bool __wrap_win_noju_stop(DWORD ms) {
    report();
#ifdef MODULA_WIN_AUDIO_PROGRESS_H
    if (!win_audio_progress(false)) late_callback();
#endif
    return __real_win_noju_stop(ms);
}

void __wrap_miniaudio_stop(void) {
    amy_global.running = 0;
    puts("Device stopped");
}

int __wrap_SDL_ShowSimpleMessageBox(Uint32 flags, const char *title, const char *message, SDL_Window *parent) {
    assert(!amy_global.running && flags == SDL_MESSAGEBOX_ERROR && strstr(message, "Audio output"));
    puts("Visible error requested");
    return 0;
}

bool __wrap_win_midi_has_rx_wake(void) { return true; }

DWORD __wrap_win_midi_wait_control(HANDLE stop, volatile LONG *requested, HANDLE control, bool retry) {
    if (!ticks) {
        for (unsigned i = 0; i < 160; ++i) render();
        started = GetTickCount64();
        callbacks = blocks = consumed = 0;
    }
    if (ticks == 256 || amy_global.delta_qsize >= 30000 || (mode("close") && ticks == 4)) {
        report();
        SDL_Event quit = {.type=SDL_QUIT};
        assert(SDL_PushEvent(&quit)==1);
        return WAIT_OBJECT_0;
    }
    ++ticks;
    unsigned before = amy_global.delta_qsize;
    unsigned count = mode("quiet") || mode("idle-loss") ? 0 : mode("trickle") ? 2 : 32;
    // End mid-chord with sustain down for late return and user close.
    if (mode("late") || (mode("close") && ticks == 4)) count = 6;
    for (unsigned n = 0; n < count; ++n) {
        unsigned i = offered % 16;
        uint8_t msg[] = {0x90, (uint8_t)(60 + i % 7), 100};
        if (i == 0 || i == 15) {
            msg[0]=0xb0; msg[1]=64; msg[2]=i ? 0 : 127;
        } else if (i >= 8) msg[0]=0x80;
        tulip_win_midi_route(msg,3);
        ++offered;
    }
    unsigned pending = amy_global.delta_qsize;
    generated += pending - before;
    if (pending > peak) peak = pending;
    if (mode("late")) {
        Sleep(600);
        late_callback();
    } else if (mode("quiet") || mode("normal") || (mode("slow") && ticks%8==0) || (mode("return") && ticks>40))
        render();
    if (ticks % 64 == 0 || ticks == 11) report();
    Sleep(5);
    return WAIT_TIMEOUT;
}
