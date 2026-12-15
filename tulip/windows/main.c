/*
 * Tulip Desktop — Windows (MinGW) entry point.
 *
 * Derived from tulip/linux/main.c. Differences for Windows:
 *   - SDL_MAIN_HANDLED + SDL_SetMainReady() (Tulip provides its own main()).
 *   - MicroPython runs on a winpthread; threads are OFF in the port (see
 *     mpconfigport.h + win_mphal.c's mutex-backed atomic section).
 *   - The display loop only runs if an SDL window was actually created; over a
 *     headless session (e.g. ssh) SDL video init fails, `window` stays NULL,
 *     and we simply wait on the MicroPython thread so the REPL / `-c` still runs.
 *   - A minimal `-c "<code>"` fast path so boot can be proven headlessly:
 *     `tulip.exe -c "import tulip; print(tulip.board())"`.
 *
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

#ifndef MODULA_NATIVE_LVGL
#include "py/compile.h"
#include "py/runtime.h"
#include "py/builtin.h"
#include "py/repl.h"
#include "py/gc.h"
#include "py/objstr.h"
#include "py/cstack.h"
#include "py/mphal.h"
#include "extmod/misc.h"
#include "extmod/modplatform.h"
#include "extmod/vfs.h"
#include "extmod/vfs_posix.h"
#include "genhdr/mpversion.h"
#include "input.h"
#include "shared/runtime/pyexec.h"
#include "tsequencer.h"
#include "vm_callbacks.h"
#endif

#include "genhdr/build_identity.h"
#include "display.h"
#include "amy.h"
#include "win_console.h"
#include "win_midi.h"
#ifdef MODULA_NATIVE_LVGL
#include "modula/module.h"
#include "native_storage.h"
#endif

// Command line options, with their defaults
// If a `-c "<code>"` was passed, run it after _boot and then exit.
static const char *win_exec_cmd = NULL;
static int win_exit_code = 0;
static int capture_device_id = -1;
static int playback_device_id = -1;
static int midi_input_id = -1;
static int midi_output_id = -1;
enum run_mode { RUN_VM, RUN_NATIVE_MIDI, RUN_NATIVE_TEST };
#ifdef MODULA_NATIVE_LVGL
static enum run_mode run_mode = RUN_NATIVE_MIDI;
bool native_lvgl_init(bool report_volume);
#else
static enum run_mode run_mode = RUN_VM;
static bool compile_only = false;
static uint emit_opt = MP_EMIT_OPT_NONE;
static volatile LONG vm_exiting = 0;
static volatile LONG vm_ready = 0;
static volatile LONG rendering_stopped = 0;
static volatile LONG vm_quiesced = 0;
static volatile LONG native_stopped = 0;
#endif
enum { AUDIO_STARTING, AUDIO_READY, AUDIO_FAILED };
static volatile LONG audio_status = AUDIO_STARTING;
static HANDLE audio_stop_event;
static volatile LONG audio_stop_requested;
static volatile LONG shutdown_requested = 0;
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
    enum { MIDI_POLL_MS = 2 };
    (void)unused;
    // Open the audio backend in a separate COM apartment from the SDL window.
    run_amy(capture_device_id, playback_device_id);
    if (!amy_global.running) {
        fprintf(stderr, "Unable to start native audio\n");
        amy_stop();
        InterlockedExchange(&audio_status, AUDIO_FAILED);
        return NULL;
    }
#ifdef MODULA_NATIVE_LVGL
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
#endif
    InterlockedExchange(&audio_status, AUDIO_READY);
    if (run_mode == RUN_NATIVE_TEST) {
        play_test_notes();
        InterlockedExchange(&shutdown_requested, 1);
    }
    DWORD wait_ms = midi_input_id >= 0 ? MIDI_POLL_MS : 100;
    if (InterlockedCompareExchange(&audio_status, 0, 0) != AUDIO_FAILED) {
        while (wait_audio_stop(wait_ms) == WAIT_TIMEOUT) {
            if (midi_input_id >= 0) tulip_win_midi_poll();
        }
    }
    // A failed event wait still has to preserve the UI and VM shutdown order.
    while (!InterlockedCompareExchange(&audio_stop_requested, 0, 0)) Sleep(1);
#ifdef MODULA_NATIVE_LVGL
    result = modula_module_deactivate();
    if (result == MODULA_MODULE_OK) result = modula_module_unload();
    if (result != MODULA_MODULE_OK) {
        fprintf(stderr, "Unable to stop native instrument (module result %d)\n", result);
        InterlockedExchange(&audio_status, AUDIO_FAILED);
    } else if (run_mode == RUN_NATIVE_TEST) {
        printf("Native instrument unloaded (channel 1 voices %d)\n", instrument_get_num_voices(1, NULL));
    }
#endif
    amy_stop();
    return NULL;
}

#ifndef MODULA_NATIVE_LVGL
#if MICROPY_ENABLE_GC
long heap_size = 4 * 1024 * 1024 * (sizeof(mp_uint_t) / 4);
#endif

#define FORCED_EXIT (0x100)
static int handle_uncaught_exception(mp_obj_base_t *exc) {
    if (mp_obj_is_subclass_fast(MP_OBJ_FROM_PTR(exc->type), MP_OBJ_FROM_PTR(&mp_type_SystemExit))) {
        mp_obj_t exit_val = mp_obj_exception_get_value(MP_OBJ_FROM_PTR(exc));
        mp_int_t val = 0;
        if (exit_val != mp_const_none && !mp_obj_get_int_maybe(exit_val, &val)) {
            val = 1;
        }
        return FORCED_EXIT | (val & 255);
    }
    mp_obj_print_exception(&mp_stderr_print, MP_OBJ_FROM_PTR(exc));
    return 1;
}

#define LEX_SRC_STR (1)
#define LEX_SRC_VSTR (2)
#define LEX_SRC_FILENAME (3)
#define LEX_SRC_STDIN (4)

static int execute_from_lexer(int source_kind, const void *source, mp_parse_input_kind_t input_kind, bool is_repl) {
    mp_hal_set_interrupt_char(CHAR_CTRL_C);

    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_lexer_t *lex;
        if (source_kind == LEX_SRC_STR) {
            const char *line = source;
            lex = mp_lexer_new_from_str_len(MP_QSTR__lt_stdin_gt_, line, strlen(line), false);
        } else if (source_kind == LEX_SRC_VSTR) {
            const vstr_t *vstr = source;
            lex = mp_lexer_new_from_str_len(MP_QSTR__lt_stdin_gt_, vstr->buf, vstr->len, false);
        } else if (source_kind == LEX_SRC_FILENAME) {
            const char *filename = (const char *)source;
            lex = mp_lexer_new_from_file(qstr_from_str(filename));
        } else {
            lex = mp_lexer_new_from_fd(MP_QSTR__lt_stdin_gt_, 0, false);
        }

        qstr source_name = lex->source_name;

        #if MICROPY_PY___FILE__
        if (input_kind == MP_PARSE_FILE_INPUT) {
            mp_store_global(MP_QSTR___file__, MP_OBJ_NEW_QSTR(source_name));
        }
        #endif

        mp_parse_tree_t parse_tree = mp_parse(lex, input_kind);
        mp_obj_t module_fun = mp_compile(&parse_tree, source_name, is_repl);

        if (!compile_only) {
            mp_call_function_0(module_fun);
        }

        mp_hal_set_interrupt_char(-1);
        mp_handle_pending(true);
        nlr_pop();
        return 0;
    } else {
        mp_hal_set_interrupt_char(-1);
        mp_handle_pending(false);
        return handle_uncaught_exception(nlr.ret_val);
    }
}

#if MICROPY_USE_READLINE == 1
#include "shared/readline/readline.h"
#endif

static int do_repl(void) {
    mp_hal_stdout_tx_str(MICROPY_BANNER_NAME_AND_VERSION);
    mp_hal_stdout_tx_str("; " MICROPY_BANNER_MACHINE);
    mp_hal_stdout_tx_str("\n");

    vstr_t line;
    vstr_init(&line, 16);
    for (;;) {
        mp_hal_stdio_mode_raw();

    input_restart:
        vstr_reset(&line);
        int ret = readline(&line, mp_repl_get_ps1());
        mp_parse_input_kind_t parse_input_kind = MP_PARSE_SINGLE_INPUT;

        if (ret == CHAR_CTRL_C) {
            mp_hal_stdout_tx_str("\r\n");
            goto input_restart;
        } else if (ret == CHAR_CTRL_D) {
            mp_hal_stdout_tx_str("\n");
            mp_hal_stdio_mode_orig();
            vstr_clear(&line);
            return 0;
        } else if (ret == CHAR_CTRL_E) {
            mp_hal_stdout_tx_str("\npaste mode; Ctrl-C to cancel, Ctrl-D to finish\n=== ");
            vstr_reset(&line);
            for (;;) {
                char c = mp_hal_stdin_rx_chr();
                if (c == CHAR_CTRL_C) {
                    mp_hal_stdout_tx_str("\n");
                    goto input_restart;
                } else if (c == CHAR_CTRL_D) {
                    mp_hal_stdout_tx_str("\n");
                    break;
                } else {
                    vstr_add_byte(&line, c);
                    if (c == '\r') {
                        mp_hal_stdout_tx_str("\n=== ");
                    } else {
                        mp_hal_stdout_tx_strn(&c, 1);
                    }
                }
            }
            parse_input_kind = MP_PARSE_FILE_INPUT;
        } else if (line.len == 0) {
            if (ret != 0) {
                mp_hal_stdout_tx_str("\n");
            }
            goto input_restart;
        } else {
            while (mp_repl_continue_with_input(vstr_null_terminated_str(&line))) {
                vstr_add_byte(&line, '\n');
                ret = readline(&line, mp_repl_get_ps2());
                if (ret == CHAR_CTRL_C) {
                    mp_hal_stdout_tx_str("\n");
                    goto input_restart;
                } else if (ret == CHAR_CTRL_D) {
                    break;
                }
            }
        }

        mp_hal_stdio_mode_orig();

        ret = execute_from_lexer(LEX_SRC_VSTR, &line, parse_input_kind, true);
        if (ret & FORCED_EXIT) {
            return ret;
        }
    }
}

static int do_str(const char *str) {
    return execute_from_lexer(LEX_SRC_STR, str, MP_PARSE_FILE_INPUT, false);
}

static MP_NOINLINE void *run_vm(void *vargs) {
    (void)vargs;

    mp_uint_t stack_size = 40000 * (sizeof(void *) / 4);
    mp_cstack_init_with_sp_here(stack_size);

    #ifdef SIGPIPE
    signal(SIGPIPE, SIG_IGN);
    #endif

    #if MICROPY_ENABLE_GC
    char *heap = malloc(heap_size);
    if (heap == NULL) {
        fprintf(stderr, "Unable to allocate the MicroPython heap\n");
        win_exit_code = 1;
        InterlockedExchange(&vm_exiting, 1);
        InterlockedExchange(&vm_quiesced, 1);
        return NULL;
    }
    gc_init(heap, heap + heap_size);
    #endif

    // The windows port enables MICROPY_ENABLE_PYSTACK; without this pool the
    // VM's first bytecode frame raises "pystack exhausted".
    #if MICROPY_ENABLE_PYSTACK
    static mp_obj_t pystack[1024];
    mp_pystack_init(pystack, &pystack[MP_ARRAY_SIZE(pystack)]);
    #endif

    mp_init();
    tsequencer_init();

    nlr_buf_t run_nlr;
    if (nlr_push(&run_nlr) != 0) {
        win_exit_code = tulip_win_shutdown_requested() ? 0 :
            (handle_uncaught_exception(run_nlr.ret_val) & 255);
        goto vm_exit;
    }

    #if MICROPY_EMIT_NATIVE
    MP_STATE_VM(default_emit_opt) = emit_opt;
    #else
    (void)emit_opt;
    #endif

    setup_lvgl();

    #if MICROPY_VFS_POSIX
    {
        mp_obj_t args[2] = {
            MP_OBJ_TYPE_GET_SLOT(&mp_type_vfs_posix, make_new)(&mp_type_vfs_posix, 0, 0, NULL),
            MP_OBJ_NEW_QSTR(MP_QSTR__slash_),
        };
        mp_vfs_mount(2, args, (mp_map_t *)&mp_const_empty_map);
        MP_STATE_VM(vfs_cur) = MP_STATE_VM(vfs_mount_table);
    }
    #endif

    // sys.path = [".frozen", ""] — frozen firmware first.
    mp_sys_path = mp_obj_new_list(0, NULL);
    mp_obj_list_append(mp_sys_path, MP_OBJ_NEW_QSTR(MP_QSTR__dot_frozen));
    mp_obj_list_append(mp_sys_path, MP_OBJ_NEW_QSTR(MP_QSTR_));
    mp_obj_list_init(MP_OBJ_TO_PTR(mp_sys_argv), 0);

    pyexec_frozen_module("_boot.py", false);
    tulip_vm_callbacks_enable(true);
    InterlockedExchange(&vm_ready, 1);
    pyexec_file_if_exists("boot.py");

    if (win_exec_cmd != NULL) {
        // Headless proof / scripted run: exec the -c string and exit.
        win_exit_code = do_str(win_exec_cmd) & 255;
    } else {
        if (pyexec_mode_kind == PYEXEC_MODE_FRIENDLY_REPL) {
            int r = pyexec_file_if_exists("main.py");
            if (r & PYEXEC_FORCED_EXIT) {
                win_exit_code = r & 255;
                nlr_pop();
                goto vm_exit;
            }
        }
        prompt_read_history();
        win_exit_code = do_repl() & 255;
        prompt_write_history();
    }
    nlr_pop();

vm_exit:
    InterlockedExchange(&vm_exiting, 1);
    while (!InterlockedCompareExchange(&rendering_stopped, 0, 0)) Sleep(1);
    #if MICROPY_PY_SYS_ATEXIT
    if (mp_obj_is_callable(MP_STATE_VM(sys_exitfunc))) {
        // Exit callbacks may still use AMY. Keep it alive, but guarantee cleanup
        // even when the callback raises.
        nlr_buf_t exit_nlr;
        if (nlr_push(&exit_nlr) == 0) {
            mp_call_function_0(MP_STATE_VM(sys_exitfunc));
            nlr_pop();
        } else {
            win_exit_code = handle_uncaught_exception(exit_nlr.ret_val) & 255;
        }
    }
    #endif

    tulip_vm_callbacks_enable(false);
    InterlockedExchange(&vm_quiesced, 1);
    // Retain the VM heap until the main thread has joined native producers.
    while (!InterlockedCompareExchange(&native_stopped, 0, 0)) Sleep(1);

    mp_deinit();

    #if MICROPY_ENABLE_GC
    free(heap);
    #endif
    return NULL;
}
#endif

// Built as a GUI-subsystem app (-mwindows): no console window opens on a
// normal double-click launch — the REPL lives on the Tulip screen, same as
// the mac desktop app. A console is still available when wanted:
//   - launched from a terminal (cmd/ssh): attach to it so -c / -l / REPL
//     mirroring keep working for scripts and CI;
//   - `--console` flag: open a fresh console window (debug);
//   - tulip.win_console() from Python opens one at runtime (see win_mphal.c).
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

#ifdef MODULA_NATIVE_LVGL
    bool storage_test = false;
#endif
    // Minimal arg handling (no getopt dependency).
    for (int a = 1; a < argc; a++) {
        if (strcmp(argv[a], "-c") == 0 && a + 1 < argc) {
            win_exec_cmd = argv[a + 1];
            a++;
        } else if (strcmp(argv[a], "--native-midi") == 0) {
            run_mode = RUN_NATIVE_MIDI;
        } else if (strcmp(argv[a], "--native-midi-test") == 0) {
            run_mode = RUN_NATIVE_TEST;
#ifdef MODULA_NATIVE_LVGL
        } else if (strcmp(argv[a], "--native-storage-test") == 0) {
            if (argc != 2) {
                fprintf(stderr, "Run --native-storage-test by itself\n");
                return 2;
            }
            storage_test = true;
#endif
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
#ifndef MODULA_NATIVE_LVGL
                    "-c \"code\" | "
#else
                    "--native-storage-test | "
#endif
                    "--native-midi | --native-midi-test] "
                    "[-d playback_id] [-C capture_id] [-l] [--midi-list] [--midi-in id] [--midi-out id]\n");
            return 0;
        }
    }
    if ((run_mode != RUN_VM && win_exec_cmd != NULL) ||
            (run_mode == RUN_NATIVE_TEST && midi_input_id >= 0)) {
        fprintf(stderr, "Incompatible native execution options\n");
        return 2;
    }
#ifdef MODULA_NATIVE_LVGL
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
#endif
    if (run_mode != RUN_VM && !SetConsoleCtrlHandler(stop_native_on_console_event, TRUE)) {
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

#ifdef MODULA_NATIVE_LVGL
    if (!window || !native_lvgl_init(run_mode == RUN_NATIVE_TEST)) {
        fprintf(stderr, "Unable to initialize native LVGL display\n");
        win_exit_code = 1;
        goto display_exit;
    }
#endif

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
    while (InterlockedCompareExchange(&audio_status, AUDIO_STARTING, AUDIO_STARTING) == AUDIO_STARTING) Sleep(1);

#ifndef MODULA_NATIVE_LVGL
    pthread_t mp_thread_id;
    bool vm_started = false;
#endif
    if (InterlockedCompareExchange(&audio_status, AUDIO_STARTING, AUDIO_STARTING) == AUDIO_FAILED) goto audio_exit;
#ifndef MODULA_NATIVE_LVGL
    if (run_mode == RUN_VM) vm_started = pthread_create(&mp_thread_id, NULL, run_vm, NULL) == 0;
#endif
    if (run_mode != RUN_VM) {
        // Pump SDL on the main thread. The callback gate stays closed.
        puts("Native MIDI ready (VM disabled)");
        fflush(stdout);
        while (!tulip_win_shutdown_requested() && unix_display_flag != -1) {
            if (window) draw_frame();
            else Sleep(10);
        }
    }
#ifndef MODULA_NATIVE_LVGL
    else if (!vm_started) {
        fprintf(stderr, "Unable to create VM thread\n");
        win_exit_code = 1;
    }

    if (vm_started) {
        if (window != NULL) {
            while (!InterlockedCompareExchange(&vm_ready, 0, 0)
                   && !InterlockedCompareExchange(&vm_exiting, 0, 0)) Sleep(1);

            while (window != NULL && unix_display_flag != -1 && !tulip_win_shutdown_requested()
                   && !InterlockedCompareExchange(&vm_exiting, 0, 0)) {
                draw_frame();
            }
            if (!InterlockedCompareExchange(&vm_exiting, 0, 0)) {
                InterlockedExchange(&shutdown_requested, 1);
                mp_sched_keyboard_interrupt();
            }
        }
        // No more rendering or SDL callbacks can enter the VM.
        InterlockedExchange(&rendering_stopped, 1);
        while (!InterlockedCompareExchange(&vm_quiesced, 0, 0)) Sleep(1);
    }
#endif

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
#ifndef MODULA_NATIVE_LVGL
    InterlockedExchange(&native_stopped, 1);
    if (vm_started) {
        pthread_join(mp_thread_id, NULL);
    }
#endif
    if (InterlockedCompareExchange(&audio_status, AUDIO_STARTING, AUDIO_STARTING) == AUDIO_FAILED) win_exit_code = 1;

    if (midi_input_id >= 0 || midi_output_id >= 0) {
        win_midi_stats stats = win_midi_get_stats();
        fprintf(stderr, "MIDI: input_dropped=%u output_dropped=%u sent=%u driver_errors=%u\n",
                stats.input_dropped, stats.output_dropped, stats.output_sent, stats.driver_errors);
        if (stats.driver_errors && !win_exit_code) win_exit_code = 1;
    }

display_exit:
#ifdef MODULA_NATIVE_LVGL
    if (lv_is_initialized()) {
        lv_deinit();
        if (run_mode == RUN_NATIVE_TEST) puts("Native LVGL stopped");
    }
#endif
    destroy_window();
    display_teardown();
    if (run_mode != RUN_VM) SetConsoleCtrlHandler(stop_native_on_console_event, FALSE);
    return win_exit_code;
}
