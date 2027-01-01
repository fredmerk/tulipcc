/*
 * Tulip Desktop — Windows (MinGW) entry point.
 *
 * Derived from tulip/linux/main.c. Differences for Windows:
 *   - SDL_MAIN_HANDLED + SDL_SetMainReady() (Tulip provides its own main()).
 * This file is part of the MicroPython project, http://micropython.org/
 * The MIT License (MIT)  Copyright (c) 2013-2017 the MicroPython authors.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <unistd.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <process.h>
#include <windows.h>

#define SDL_MAIN_HANDLED
#include <SDL.h>


#include "genhdr/build_identity.h"
#include "display.h"
#include "amy.h"
#include "win_console.h"
#include "win_audio_progress.h"
#include "win_midi.h"
#include "amy_voice_control.h"
#include "win_noju.h"
#ifdef MODULA_PRODUCT
#include "product.h"
extern void win_module_route(midi_settings *,bool);
extern bool win_module_capture(bool);
extern void win_capture_poll(void);
#endif
#include "modula/module.h"
#include "native_storage.h"
#include "modula/noju_presets.h"

// Command line options, with their defaults
static int win_exit_code = 0;
static bool capture_requested;
static int capture_device_id = -1;
static int playback_device_id = -1;
static int midi_input_id = -1;
static int midi_output_id = -1;
enum run_mode { RUN_NATIVE_MIDI, RUN_NATIVE_TEST };
static enum run_mode run_mode = RUN_NATIVE_MIDI;
bool native_lvgl_init(bool report_volume);
enum { AUDIO_STARTING, AUDIO_READY, AUDIO_START_FAILED, AUDIO_CANCELLED };
enum { AUDIO_STARTUP_MS = 5000, AUDIO_SHUTDOWN_MS = 5000, STOP_CHECK_MS = 100 };
enum { MIDI_STARTUP_MS = 5000, MIDI_SHUTDOWN_MS = 5000 };
static volatile LONG audio_status = AUDIO_STARTING;
static volatile LONG audio_failed;
static HANDLE audio_stop_event;
static HANDLE audio_ready_event;
static HANDLE audio_control_event;
static const preset_store *control_store;
static bool preset_retained; // Read by main only after joining the control owner.
static volatile LONG audio_stop_requested;
static volatile LONG shutdown_requested = 0;

static LONG audio_status_get(void) {
    return InterlockedCompareExchange(&audio_status, AUDIO_STARTING, AUDIO_STARTING);
}

static bool audio_has_failed(void) {
    return InterlockedCompareExchange(&audio_failed, 0, 0) != 0;
}

int tulip_win_shutdown_requested(void) {
    return InterlockedCompareExchange(&shutdown_requested, 0, 0) != 0;
}
extern void run_amy(bool capture_requested, int8_t capture_device_id, int8_t playback_device_id);

extern int unix_display_draw(void);
extern void unix_display_init(void);
extern void destroy_window(void);
extern int8_t unix_display_flag;

// The control owner is the only Windows performance producer. Check before
// each bounded batch: a fast source can exhaust the pool well before 500 ms.
static bool service_native_controls(void) {
    enum { QUEUE_LIMIT = 4096 }; // 1/8 of the pinned pool, above normal bursts.
    amy_grab_lock();
    unsigned queued = amy_global.delta_qsize;
    amy_release_lock();
    if (queued >= QUEUE_LIMIT || !win_audio_progress(false)) {
        InterlockedExchange64(&win_audio_deadline, -1);
        fprintf(stderr, "Audio output stalled or overloaded (%u pending deltas). Stopping.\n", queued);
        win_midi_request_panic();
        InterlockedExchange(&audio_failed, 1);
        InterlockedExchange(&shutdown_requested, 1);
        return false;
    }
    win_midi_service_channel();
#ifndef MODULA_PRODUCT
    if (!amy_voice_panic_pending()) win_noju_service();
#endif
    return true;
}
extern SDL_Window *window; // global in unix_display.c; NULL when headless

// A failed wait returns immediately, so it is reported once from this control thread (never the render
// callback) and recorded as fatal before requesting shutdown.
static DWORD wait_audio_stop(DWORD timeout_ms) {
    const HANDLE events[] = {audio_stop_event, audio_control_event};
    const ULONGLONG start = GetTickCount64();
    DWORD wait;
    for (;;) {
        if (InterlockedCompareExchange(&audio_stop_requested, 0, 0)) return WAIT_OBJECT_0;
        if (!service_native_controls()) return WAIT_FAILED;
        ULONGLONG elapsed = GetTickCount64() - start;
        if (elapsed >= timeout_ms) return WAIT_TIMEOUT;
        wait = WaitForMultipleObjects(2, events, FALSE, timeout_ms - (DWORD)elapsed);
        if (wait != WAIT_OBJECT_0 + 1) break;
    }
    if (InterlockedCompareExchange(&audio_stop_requested, 0, 0)) return WAIT_OBJECT_0;
    if (wait == WAIT_FAILED) {
        DWORD error = GetLastError();
        fprintf(stderr, "Native audio control wait failed (%lu)\n", (unsigned long)error);
        InterlockedExchange(&audio_failed, 1);
        InterlockedExchange(&shutdown_requested, 1);
    }
    return wait;
}

static void play_test_notes(void) {
    enum { NOTE_ON = 0x90, NOTE_OFF = 0x80, MIDDLE_C = 60, VELOCITY = 90,
           STARTUP_SETTLE_MS = 900, HELD_MS = 1100, RELEASE_MS = 850 };
    uint8_t on[] = {NOTE_ON, MIDDLE_C, VELOCITY};
    uint8_t off[] = {NOTE_OFF, MIDDLE_C, 0};
    DWORD wait = wait_audio_stop(STARTUP_SETTLE_MS);
    if (wait != WAIT_TIMEOUT) return;
    tulip_win_midi_route(on, sizeof(on));
    puts("Native MIDI Note On");
    fflush(stdout);
    wait = wait_audio_stop(HELD_MS);
    if (wait != WAIT_TIMEOUT) return;
    tulip_win_midi_route(off, sizeof(off));
    puts("Native MIDI Note Off");
    fflush(stdout);
    wait = wait_audio_stop(RELEASE_MS);
    if (wait != WAIT_TIMEOUT) return;
    tulip_win_midi_route(on, sizeof(on));
    wait = wait_audio_stop(HELD_MS);
    if (wait != WAIT_TIMEOUT) return;
    tulip_win_midi_release_notes();
    puts("Native MIDI release recovery");
    fflush(stdout);
    wait_audio_stop(RELEASE_MS);
}

static void audio_start_failed(const char *message, int result, bool fatal_after_cancel) {
    LONG prior = InterlockedCompareExchange(&audio_status, AUDIO_START_FAILED, AUDIO_STARTING);
    if (prior != AUDIO_STARTING && !fatal_after_cancel) return;
    // Cancellation arbitrates readiness. Integrity and rollback failures still determine the exit status.
    InterlockedExchange(&audio_failed, 1);
    if (result) fprintf(stderr, "%s (module result %d)\n", message, result);
    else fprintf(stderr, "%s\n", message);
    // A failed signal still leaves the thread handle and startup deadline.
    SetEvent(audio_ready_event);
}

#ifdef MODULA_PRODUCT
static bool product_start(void) {
    run_amy(capture_requested,capture_device_id,playback_device_id);
    return amy_global.running;
}
static bool product_stop(void) {
    amy_stop();
    return !amy_global.running;
}
static void product_fence(void) {
    win_midi_request_panic();
    win_midi_service_channel();
}
static unsigned __stdcall run_native_audio(void *unused) {
    (void)unused;
    const mx_device device={product_start,product_stop,product_fence,win_module_route,audio_control_event,mx_screen_detach,win_module_capture};
    win_midi_load_settings(control_store,audio_control_event);
    if (!mx_boot(control_store,&device)) {
        audio_start_failed("Modular start failed",0,true);
        return 0;
    }
    if (InterlockedCompareExchange(&audio_status,AUDIO_READY,AUDIO_STARTING)==AUDIO_STARTING)
        SetEvent(audio_ready_event);
    bool admitted=false;
    while (!InterlockedCompareExchange(&audio_stop_requested,0,0)) {
        if (mx_playing() && mx_screen_ready()) {
            if (!admitted) product_fence();
            admitted=true;
            if (!service_native_controls()) break;
            if (!amy_voice_panic_pending()) tulip_win_midi_drain();
        } else {
            admitted=false;
            if (mx_learning()) win_capture_poll();
        }
        mx_tick();
        if (WaitForSingleObject(audio_stop_event,2)!=WAIT_TIMEOUT) break;
    }
    if (!mx_shutdown()) InterlockedExchange(&audio_failed,1);
    return 0;
}
#else
static unsigned __stdcall run_native_audio(void *unused) {
    (void)unused;
    if (audio_status_get() == AUDIO_CANCELLED) return 0;
    // Open the audio backend in a separate COM apartment from the SDL window.
    run_amy(capture_requested, capture_device_id, playback_device_id);
    if (!amy_global.running) {
        audio_start_failed("Unable to start native audio", 0, false);
        amy_stop();
        return 0;
    }
    if (audio_status_get() == AUDIO_CANCELLED) {
        amy_stop();
        return 0;
    }
    const size_t startup_instrument = 0;
    const char *failure_message = "Unable to start native instrument";
    bool rollback_failed = false;
    modula_module_result result = modula_module_load(startup_instrument);
    if (result == MODULA_MODULE_OK) result = modula_module_activate();
    if (result == MODULA_MODULE_ACTIVATE_FAILED) {
        modula_module_result cleanup = modula_module_unload();
        if (cleanup != MODULA_MODULE_OK) {
            result = cleanup;
            rollback_failed = true;
            failure_message = "Unable to roll back native instrument";
        }
    }
    if (result != MODULA_MODULE_OK) {
        audio_start_failed(failure_message, result, rollback_failed || result == MODULA_MODULE_CORRUPT);
        amy_stop();
        return 0;
    }
    if (control_store && audio_status_get() == AUDIO_STARTING) {
        // Startup only, covered by the audio readiness deadline. Discovery
        // and any preferred-device open continue on the WinMM owner.
        win_midi_request_channel(win_midi_load_settings(control_store, audio_control_event));
        win_midi_service_channel();
    }
    if (!win_noju_started()) {
        audio_start_failed("Unable to start preset storage", MODULA_MODULE_INIT_FAILED, false);
        goto stop_instrument;
    }
    if (InterlockedCompareExchange(&audio_status, AUDIO_READY, AUDIO_STARTING) != AUDIO_STARTING)
        goto stop_instrument;
    if (run_mode == RUN_NATIVE_TEST) {
        printf("Native instrument %s active (channel 1, initialization patch, voices %d)\n",
               modula_module_at(startup_instrument)->identifier,
               instrument_get_num_voices(1, NULL));
    }
    if (!SetEvent(audio_ready_event)) {
        fprintf(stderr, "Unable to signal native audio readiness (%lu)\n", (unsigned long)GetLastError());
        InterlockedExchange(&audio_failed, 1);
        InterlockedExchange(&shutdown_requested, 1);
        goto wait_for_stop;
    }
    if (run_mode == RUN_NATIVE_TEST) {
        play_test_notes();
        InterlockedExchange(&shutdown_requested, 1);
    }
    if (!audio_has_failed()) {
        if (win_midi_has_rx_wake()) {
            for (;;) {
                if (InterlockedCompareExchange(&audio_stop_requested, 0, 0)) break;
                if (!service_native_controls()) break;
                DWORD wait = win_midi_wait_control(audio_stop_event, &audio_stop_requested,
                                                   audio_control_event, win_noju_retry_pending());
                if (wait == WAIT_OBJECT_0) break;
                if (wait == WAIT_TIMEOUT || wait == WAIT_OBJECT_0 + 2) continue;
                if (wait == WAIT_OBJECT_0 + 1) {
                    tulip_win_midi_drain();
                    continue;
                }
                DWORD error = GetLastError();
                fprintf(stderr, "Native MIDI RX wait failed (%lu)\n", (unsigned long)error);
                tulip_win_midi_release_notes();
                InterlockedExchange(&audio_failed, 1);
                InterlockedExchange(&shutdown_requested, 1);
                break;
            }
        } else {
            while (wait_audio_stop(STOP_CHECK_MS) == WAIT_TIMEOUT) { }
        }
    }
wait_for_stop:
    // A failed event wait still has to preserve the UI shutdown order.
    while (!InterlockedCompareExchange(&audio_stop_requested, 0, 0)) {
        if (WaitForSingleObject(audio_stop_event, STOP_CHECK_MS) == WAIT_FAILED)
            Sleep(STOP_CHECK_MS);
    }
stop_instrument:
    // Silence held and sustained notes before storage can stall. If the
    // render lock is busy, the pending PANIC also silences the next block.
    win_midi_request_panic();
    win_midi_service_channel();
    if (!win_noju_stop(1000)) {
        preset_retained = true;
        fprintf(stderr, "Preset storage shutdown unconfirmed. Retaining session.\n");
        InterlockedExchange(&audio_failed, 1);
        return 0;
    }
    result = modula_module_deactivate();
    if (result == MODULA_MODULE_OK) result = modula_module_unload();
    if (result != MODULA_MODULE_OK) {
        fprintf(stderr, "Unable to stop native instrument (module result %d)\n", result);
        InterlockedExchange(&audio_failed, 1);
    } else if (run_mode == RUN_NATIVE_TEST) {
        printf("Native instrument unloaded (channel 1 voices %d)\n", instrument_get_num_voices(1, NULL));
    }
    amy_stop();
    return 0;
}

#endif

enum startup_wait { STARTUP_READY_EVENT, STARTUP_CANCELLED, STARTUP_OWNER_EXIT, STARTUP_WAIT_FAILED };

static enum startup_wait wait_for_ready_event(HANDLE ready, HANDLE thread, DWORD budget, const char *name) {
    const HANDLE events[] = { ready, thread };
    const ULONGLONG started = GetTickCount64();
    bool signaled = false;
    for (;;) {
        // Leave other SDL events queued until the audio owner can accept UI input.
        SDL_PumpEvents();
        SDL_Event quit;
        int pending_quit = SDL_PeepEvents(&quit, 1, SDL_GETEVENT, SDL_QUIT, SDL_QUIT);
        if (pending_quit < 0) {
            fprintf(stderr, "Unable to check native startup events: %s\n", SDL_GetError());
            break;
        }
        if (pending_quit || tulip_win_shutdown_requested()) return STARTUP_CANCELLED;
        ULONGLONG elapsed = GetTickCount64() - started;
        if (elapsed >= budget) {
            fprintf(stderr, "%s startup timed out (%lu ms)\n", name, (unsigned long)budget);
            fflush(stderr);
            break;
        }
        if (signaled) return STARTUP_READY_EVENT;
        DWORD remaining = budget - (DWORD)elapsed;
        // The short fallback observes console cancellation, which need not
        // post an SDL event. Window messages and readiness wake immediately.
        DWORD wait = MsgWaitForMultipleObjectsEx(2, events,
            remaining < STOP_CHECK_MS ? remaining : STOP_CHECK_MS, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait == WAIT_OBJECT_0) signaled = true;
        else if (wait == WAIT_OBJECT_0 + 1) return STARTUP_OWNER_EXIT;
        else if (wait == WAIT_FAILED) {
            fprintf(stderr, "%s readiness wait failed (%lu)\n", name, (unsigned long)GetLastError());
            break;
        }
    }
    return STARTUP_WAIT_FAILED;
}

static bool wait_for_audio_ready(HANDLE thread) {
    enum startup_wait result = wait_for_ready_event(audio_ready_event, thread, AUDIO_STARTUP_MS, "Native audio");
    if (result == STARTUP_READY_EVENT) return audio_status_get() == AUDIO_READY && !audio_has_failed();
    if (result == STARTUP_CANCELLED) return false;
    if (result == STARTUP_OWNER_EXIT && !audio_has_failed())
        fprintf(stderr, "Native audio owner exited before readiness\n");
    win_exit_code = 1;
    return false;
}

static DWORD wait_for_owner_exit(HANDLE thread, DWORD timeout) {
    const ULONGLONG started = GetTickCount64();
    for (;;) {
        ULONGLONG elapsed = GetTickCount64() - started;
        DWORD remaining = timeout == INFINITE ? INFINITE :
                          elapsed < timeout ? timeout - (DWORD)elapsed : 0;
        DWORD wait = MsgWaitForMultipleObjectsEx(1, &thread, remaining, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait != WAIT_OBJECT_0 + 1) return wait;
        if (!remaining) return WAIT_TIMEOUT;
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    }
}

static void stop_audio_owner(HANDLE thread) {
    InterlockedCompareExchange(&audio_status, AUDIO_CANCELLED, AUDIO_STARTING);
    InterlockedExchange(&audio_stop_requested, 1);
    if (!SetEvent(audio_stop_event)) {
        fprintf(stderr, "Unable to signal native audio stop event (%lu)\n", (unsigned long)GetLastError());
        win_exit_code = 1;
    }
    DWORD wait = wait_for_owner_exit(thread, AUDIO_SHUTDOWN_MS);
    if (wait != WAIT_OBJECT_0) {
        fprintf(stderr, "Native audio shutdown unconfirmed (%u ms); retaining resources until the owner exits\n",
                AUDIO_SHUTDOWN_MS);
        fflush(stderr);
        win_exit_code = 1;
        // Terminal retention: keep pumping window messages without UI work.
        // No teardown is safe until the thread handle signals completion.
        if (wait_for_owner_exit(thread, INFINITE) != WAIT_OBJECT_0 &&
            WaitForSingleObject(thread, INFINITE) != WAIT_OBJECT_0) {
            fprintf(stderr, "Unable to verify native audio owner exit; retaining process resources\n");
            fflush(stderr);
            for (;;) Sleep(INFINITE);
        }
    }
    CloseHandle(thread);
}

static bool wait_for_midi_ready(HANDLE readiness, HANDLE thread) {
    if (!thread) return true;
    enum startup_wait result = wait_for_ready_event(readiness, thread, MIDI_STARTUP_MS, "MIDI");
    if (result == STARTUP_READY_EVENT && win_midi_is_ready()) return true;
    if (result == STARTUP_CANCELLED) return false;
    if (result == STARTUP_READY_EVENT) fprintf(stderr, "Could not start requested MIDI ports\n");
    if (result == STARTUP_OWNER_EXIT) fprintf(stderr, "MIDI worker exited before readiness\n");
    win_exit_code = 1;
    return false;
}

static void stop_midi_owner(HANDLE thread) {
    win_midi_request_stop();
    if (thread && wait_for_owner_exit(thread, MIDI_SHUTDOWN_MS) != WAIT_OBJECT_0) {
        fprintf(stderr, "MIDI shutdown unconfirmed (%u ms); retaining the session until the worker exits\n",
                MIDI_SHUTDOWN_MS);
        fflush(stderr);
        win_exit_code = 1;
        // A failed message wait must still leave the window responsive.
        while (wait_for_owner_exit(thread, INFINITE) != WAIT_OBJECT_0) {
            if (WaitForSingleObject(thread, 0) == WAIT_OBJECT_0) break;
            SDL_PumpEvents();
            SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
            Sleep(STOP_CHECK_MS);
        }
    }
    if (!win_midi_finish_stop()) {
        fprintf(stderr, "Unable to confirm MIDI session release; retaining process resources\n");
        fflush(stderr);
        win_exit_code = 1;
        for (;;) {
            SDL_PumpEvents();
            SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
            if (MsgWaitForMultipleObjectsEx(0, NULL, STOP_CHECK_MS, QS_ALLINPUT,
                                            MWMO_INPUTAVAILABLE) == WAIT_FAILED) Sleep(STOP_CHECK_MS);
        }
    }
}


// Attach to the parent console or allocate one for --console.
static void win_console_setup(int argc, char **argv) {
    bool want_console = false;
    for (int a = 1; a < argc; a++) {
        if (strcmp(argv[a], "--console") == 0) want_console = true;
    }
    tulip_win_console_attach(want_console ? 1 : 0);
}

static BOOL WINAPI stop_native_on_console_event(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
    InterlockedExchange(&shutdown_requested, 1);
    return TRUE;
}

static void draw_frame(void) {
    int ticks = unix_display_draw();
    if (ticks < 0) {
        win_exit_code = 1;
        return;
    }
    int sleep_ms_for_frame = (int)((1000.0 / TARGET_DESKTOP_FPS) - ticks);
    if (sleep_ms_for_frame > 0) {
        usleep(1000 * sleep_ms_for_frame);
    }
}

int main(int argc, char **argv) {
    win_console_setup(argc, argv);

    if (argc == 2 && strcmp(argv[1], "--build-info") == 0) {
        puts(MODULA_BUILD_IDENTITY);
        return 0;
    }

    bool storage_test = false;
    // Minimal arg handling (no getopt dependency).
    for (int a = 1; a < argc; a++) {
        if (strcmp(argv[a], "-c") == 0) {
            fprintf(stderr, "Incompatible native execution options\n");
            return 2;
        } else if (strcmp(argv[a], "--native-midi") == 0) {
            run_mode = RUN_NATIVE_MIDI;
        } else if (strcmp(argv[a], "--native-midi-test") == 0) {
            run_mode = RUN_NATIVE_TEST;
        } else if (strcmp(argv[a], "--native-storage-test") == 0) {
            if (argc != 2) {
                fprintf(stderr, "Run --native-storage-test by itself\n");
                return 2;
            }
            storage_test = true;
        } else if (strcmp(argv[a], "-l") == 0) {
            amy_print_devices();
            return 0;
        } else if (strcmp(argv[a], "--midi-list") == 0) {
            win_midi_list();
            return 0;
        } else if (!strcmp(argv[a], "-d") || !strcmp(argv[a], "-C") ||
                   !strcmp(argv[a], "--midi-in") || !strcmp(argv[a], "--midi-out")) {
            bool audio = argv[a][1] != '-';
            int *id = audio ? (argv[a][1] == 'd' ? &playback_device_id : &capture_device_id) :
                              (!strcmp(argv[a], "--midi-in") ? &midi_input_id : &midi_output_id);
            if (++a == argc) return 2;
            errno = 0;
            char *end;
            long value = strtol(argv[a], &end, 10);
            // AMY stores signed 8-bit device indices. Only -1 selects the default.
            if (end == argv[a] || *end || errno || value < (audio ? -1 : 0) ||
                value > (audio ? INT8_MAX : INT_MAX)) {
                fprintf(stderr, "Invalid device index\n");
                return 2;
            }
            *id = (int)value;
            if (id == &capture_device_id) capture_requested = true;
        } else if (strcmp(argv[a], "-h") == 0) {
            fprintf(stderr, "usage: tulip ["
                    "--native-storage-test | "
                    "--native-midi | --native-midi-test] "
                    "[-d playback_id] [-C capture_id] [-l] [--midi-list] [--midi-in id] [--midi-out id]\n"
                    "Playback only by default. -C enables duplex. -1 selects the default device.\n");
            return 0;
        }
    }
    if (run_mode == RUN_NATIVE_TEST && midi_input_id >= 0) {
        fprintf(stderr, "Incompatible native execution options\n");
        return 2;
    }
    wchar_t storage_directory[MAX_PATH];
    if (!native_storage_init(storage_directory)) {
        fprintf(stderr, "Unable to initialize native storage directory (Windows error %lu)\n",
                (unsigned long)GetLastError());
        return 1;
    }
    if (storage_test) {
        if (!native_storage_test(storage_directory)) {
            fprintf(stderr, "Native storage check failed\n");
            return 1;
        }
        puts("Native storage check passed");
        return 0;
    }
#ifdef MODULA_PRODUCT
    mx_directory(storage_directory);
    control_store = native_preset_store(storage_directory);
    if (run_mode == RUN_NATIVE_TEST) return 2;
#else
    if (run_mode == RUN_NATIVE_MIDI) {
        control_store = native_preset_store(storage_directory);
        modula_noju_storage(control_store);
    }
#endif
    if (!SetConsoleCtrlHandler(stop_native_on_console_event, TRUE)) {
        fprintf(stderr, "Unable to register native console shutdown\n");
        return 1;
    }

    // Tulip owns main(), so tell SDL not to expect its own entry point.
    SDL_SetMainReady();

    if (!display_init()) {
        fprintf(stderr, "Unable to allocate native display buffers\n");
        win_exit_code = 1;
        goto display_exit;
    }
    unix_display_init(); // over a headless session this leaves `window` == NULL

    if (!window || !native_lvgl_init(run_mode == RUN_NATIVE_TEST)) {
        fprintf(stderr, "Unable to initialize native LVGL display\n");
        win_exit_code = 1;
        goto display_exit;
    }

    HANDLE midi_ready, midi_thread;
    bool midi_ports_requested = midi_input_id >= 0 || midi_output_id >= 0;
    if (!win_midi_begin(midi_input_id, midi_output_id, true, &midi_ready, &midi_thread) && midi_ports_requested) {
        fprintf(stderr, "Could not start requested MIDI ports\n");
        win_exit_code = 1;
        goto midi_exit;
    }
    // Discovery alone is optional. Only requested ports gate audio startup.
    if (midi_ports_requested && !wait_for_midi_ready(midi_ready, midi_thread)) goto midi_exit;
    audio_control_event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!audio_control_event) {
        fprintf(stderr, "Unable to create native audio control event (%lu)\n", (unsigned long)GetLastError());
        win_exit_code = 1;
        goto midi_exit;
    }
#ifndef MODULA_PRODUCT
    win_noju_bind_wake(audio_control_event);
#endif
    win_midi_bind_control(audio_control_event);
    audio_stop_event = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!audio_stop_event) {
        DWORD error = GetLastError();
        fprintf(stderr, "Unable to create native audio stop event (%lu)\n", (unsigned long)error);
        win_exit_code = 1;
        goto midi_exit;
    }
    audio_ready_event = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!audio_ready_event) {
        fprintf(stderr, "Unable to create native audio readiness event (%lu)\n", (unsigned long)GetLastError());
        win_exit_code = 1;
        CloseHandle(audio_stop_event);
        goto midi_exit;
    }
    HANDLE audio_thread = (HANDLE)_beginthreadex(NULL, 0, run_native_audio, NULL, 0, NULL);
    if (!audio_thread) {
        fprintf(stderr, "Unable to create native audio thread (%d)\n", errno);
        win_exit_code = 1;
        CloseHandle(audio_ready_event);
        CloseHandle(audio_stop_event);
        goto midi_exit;
    }
    if (!wait_for_audio_ready(audio_thread)) goto audio_exit;
    // Pump SDL on the main thread.
    puts("Native MIDI ready");
    fflush(stdout);
    while (!tulip_win_shutdown_requested() && unix_display_flag != -1) {
        if (window) draw_frame();
        else Sleep(10);
    }

audio_exit:
#ifdef MODULA_PRODUCT
    mx_screen_finish();
#endif
    win_midi_quiesce();
    stop_audio_owner(audio_thread);
#ifndef MODULA_PRODUCT
    if (preset_retained) {
        // The control thread has exited. Keep the store and wake handles alive
        // while main owns the final drain, including any newer selection.
        while (!win_noju_stop(STOP_CHECK_MS)) SDL_PumpEvents();
        if (modula_module_deactivate() == MODULA_MODULE_OK) modula_module_unload();
        amy_stop();
    }
#endif
    CloseHandle(audio_ready_event);
    CloseHandle(audio_stop_event);
    if (audio_has_failed()) win_exit_code = 1;

midi_exit:
#ifndef MODULA_PRODUCT
    win_noju_bind_wake(NULL);
#endif
    win_midi_bind_control(NULL);
    if (audio_control_event) CloseHandle(audio_control_event);
    stop_midi_owner(midi_thread);
    if (midi_ports_requested) {
        win_midi_stats stats = win_midi_get_stats();
        fprintf(stderr, "MIDI: input_dropped=%u output_dropped=%u sent=%u driver_errors=%u\n",
                stats.input_dropped, stats.output_dropped, stats.output_sent, stats.driver_errors);
        if (stats.driver_errors && !win_exit_code) win_exit_code = 1;
    }

display_exit:
    if (lv_is_initialized()) {
        lv_deinit();
        if (run_mode == RUN_NATIVE_TEST) puts("Native LVGL stopped");
    }
    destroy_window();
    display_teardown();
    SetConsoleCtrlHandler(stop_native_on_console_event, FALSE);
    if (InterlockedCompareExchange64(&win_audio_deadline, 0, 0) < 0) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Modula - Audio stopped",
            "Audio output stopped responding or was overloaded.\n"
            "Check the audio device and close competing applications before restarting Modula.", NULL);
        win_exit_code = 1;
    }
    return win_exit_code;
}
