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
#include <pthread.h>
#include <windows.h>

#define SDL_MAIN_HANDLED
#include <SDL.h>


#include "genhdr/build_identity.h"
#include "display.h"
#include "amy.h"
#include "win_console.h"
#include "win_midi.h"
#include "modula/module.h"
#include "native_storage.h"

// Command line options, with their defaults
static int win_exit_code = 0;
static int capture_device_id = -1;
static int playback_device_id = -1;
static int midi_input_id = -1;
static int midi_output_id = -1;
enum run_mode { RUN_NATIVE_MIDI, RUN_NATIVE_TEST };
static enum run_mode run_mode = RUN_NATIVE_MIDI;
bool native_lvgl_init(bool report_volume);
enum { AUDIO_STARTING, AUDIO_READY, AUDIO_FAILED };
static volatile LONG audio_status = AUDIO_STARTING;
static HANDLE audio_stop_event;
static volatile LONG audio_stop_requested;
static volatile LONG shutdown_requested = 0;

static LONG audio_status_get(void) {
    return InterlockedCompareExchange(&audio_status, AUDIO_STARTING, AUDIO_STARTING);
}

int tulip_win_shutdown_requested(void) {
    return InterlockedCompareExchange(&shutdown_requested, 0, 0) != 0;
}
extern void run_amy(uint8_t capture_device_id, uint8_t playback_device_id);

extern int unix_display_draw(void);
extern void unix_display_init(void);
extern void destroy_window(void);
extern int8_t unix_display_flag;
extern SDL_Window *window; // global in unix_display.c; NULL when headless

// A failed wait returns immediately, so it is reported once from this control thread (never the render
// callback) and converted into AUDIO_FAILED plus a normal shutdown request.
static DWORD wait_audio_stop(DWORD timeout_ms) {
    DWORD wait = WaitForSingleObject(audio_stop_event, timeout_ms);
    if (wait == WAIT_TIMEOUT && InterlockedCompareExchange(&audio_stop_requested, 0, 0)) {
        return WAIT_OBJECT_0;
    }
    if (wait == WAIT_FAILED) {
        DWORD error = GetLastError();
        fprintf(stderr, "Native audio control wait failed (%lu)\n", (unsigned long)error);
        InterlockedExchange(&audio_status, AUDIO_FAILED);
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

static void *run_native_audio(void *unused) {
    (void)unused;
    // Open the audio backend in a separate COM apartment from the SDL window.
    run_amy(capture_device_id, playback_device_id);
    if (!amy_global.running) {
        fprintf(stderr, "Unable to start native audio\n");
        amy_stop();
        InterlockedExchange(&audio_status, AUDIO_FAILED);
        return NULL;
    }
    const size_t startup_instrument = 0;
    modula_module_result result = modula_module_load(startup_instrument);
    if (result == MODULA_MODULE_OK) result = modula_module_activate();
    if (result == MODULA_MODULE_ACTIVATE_FAILED) {
        modula_module_result cleanup = modula_module_unload();
        if (cleanup != MODULA_MODULE_OK) result = cleanup;
    }
    if (result != MODULA_MODULE_OK) {
        fprintf(stderr, "Unable to start native instrument (module result %d)\n", result);
        amy_stop();
        InterlockedExchange(&audio_status, AUDIO_FAILED);
        return NULL;
    }
    if (run_mode == RUN_NATIVE_TEST) {
        printf("Native instrument %s active (channel 1, patch %d, voices %d)\n",
               modula_module_at(startup_instrument)->identifier,
               instrument_get_patch_number(1), instrument_get_num_voices(1, NULL));
    }
    InterlockedExchange(&audio_status, AUDIO_READY);
    if (run_mode == RUN_NATIVE_TEST) {
        play_test_notes();
        InterlockedExchange(&shutdown_requested, 1);
    }
    if (audio_status_get() != AUDIO_FAILED) {
        if (midi_input_id >= 0) {
            for (;;) {
                DWORD wait = win_midi_wait_rx(audio_stop_event, &audio_stop_requested);
                if (wait == WAIT_OBJECT_0) break;
                if (wait == WAIT_TIMEOUT) continue;
                if (wait == WAIT_OBJECT_0 + 1) {
                    tulip_win_midi_drain();
                    continue;
                }
                DWORD error = GetLastError();
                fprintf(stderr, "Native MIDI RX wait failed (%lu)\n", (unsigned long)error);
                tulip_win_midi_release_notes();
                InterlockedExchange(&audio_status, AUDIO_FAILED);
                InterlockedExchange(&shutdown_requested, 1);
                break;
            }
        } else {
            while (wait_audio_stop(100) == WAIT_TIMEOUT) { }
        }
    }
    // A failed event wait still has to preserve the UI shutdown order.
    while (!InterlockedCompareExchange(&audio_stop_requested, 0, 0)) Sleep(1);
    result = modula_module_deactivate();
    if (result == MODULA_MODULE_OK) result = modula_module_unload();
    if (result != MODULA_MODULE_OK) {
        fprintf(stderr, "Unable to stop native instrument (module result %d)\n", result);
        InterlockedExchange(&audio_status, AUDIO_FAILED);
    } else if (run_mode == RUN_NATIVE_TEST) {
        printf("Native instrument unloaded (channel 1 voices %d)\n", instrument_get_num_voices(1, NULL));
    }
    amy_stop();
    return NULL;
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
        } else if (strcmp(argv[a], "-d") == 0 && a + 1 < argc) {
            playback_device_id = atoi(argv[a + 1]);
            a++;
        } else if (strcmp(argv[a], "-C") == 0 && a + 1 < argc) {
            capture_device_id = atoi(argv[a + 1]);
            a++;
        } else if (strcmp(argv[a], "--midi-list") == 0) {
            win_midi_list();
            return 0;
        } else if (strcmp(argv[a], "--midi-in") == 0 || strcmp(argv[a], "--midi-out") == 0) {
            int *id = strcmp(argv[a], "--midi-in") == 0 ? &midi_input_id : &midi_output_id;
            char *end;
            if (++a == argc) return 2;
            errno = 0;
            long value = strtol(argv[a], &end, 10);
            if (end == argv[a] || *end || errno || value < 0 || value > INT_MAX) return 2;
            *id = value;
        } else if (strcmp(argv[a], "-h") == 0) {
            fprintf(stderr, "usage: tulip ["
                    "--native-storage-test | "
                    "--native-midi | --native-midi-test] "
                    "[-d playback_id] [-C capture_id] [-l] [--midi-list] [--midi-in id] [--midi-out id]\n");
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

    if (!win_midi_start(midi_input_id, midi_output_id)) {
        fprintf(stderr, "Could not start requested MIDI ports\n");
        win_exit_code = 1;
        goto display_exit;
    }
    audio_stop_event = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!audio_stop_event) {
        DWORD error = GetLastError();
        fprintf(stderr, "Unable to create native audio stop event (%lu)\n", (unsigned long)error);
        win_exit_code = 1;
        win_midi_stop();
        goto display_exit;
    }
    pthread_t audio_thread;
    int thread_error = pthread_create(&audio_thread, NULL, run_native_audio, NULL);
    if (thread_error != 0) {
        fprintf(stderr, "Unable to create native audio thread (%d)\n", thread_error);
        win_exit_code = 1;
        CloseHandle(audio_stop_event);
        win_midi_stop();
        goto display_exit;
    }
    while (audio_status_get() == AUDIO_STARTING) Sleep(1);

    if (audio_status_get() == AUDIO_FAILED) goto audio_exit;
    // Pump SDL on the main thread.
    puts("Native MIDI ready");
    fflush(stdout);
    while (!tulip_win_shutdown_requested() && unix_display_flag != -1) {
        if (window) draw_frame();
        else Sleep(10);
    }

audio_exit:
    InterlockedExchange(&audio_stop_requested, 1);
    if (!SetEvent(audio_stop_event)) {
        DWORD error = GetLastError();
        fprintf(stderr, "Unable to signal native audio stop event (%lu)\n", (unsigned long)error);
        win_exit_code = 1;
    }
    pthread_join(audio_thread, NULL);
    CloseHandle(audio_stop_event);
    win_midi_stop();
    if (audio_status_get() == AUDIO_FAILED) win_exit_code = 1;

    if (midi_input_id >= 0 || midi_output_id >= 0) {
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
    return win_exit_code;
}
