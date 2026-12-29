/* SPDX-License-Identifier: MIT */
/* Link against the Windows Debug simulator objects. Faults stay in this executable. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <mmsystem.h>
#include "amy.h"
#include "win_noju.h"
#include "win_midi.h"
#include "native_storage.h"
#include "../tulip/shared/modula/module.h"

int __real_SDL_LockTexture(SDL_Texture *texture, const SDL_Rect *rect, void **pixels, int *pitch);
void __real_amy_stop(void);
void __real_display_teardown(void);
bool __real_native_lvgl_init(bool report_volume);
modula_module_result __real_modula_module_activate(void);
modula_module_result __real_modula_module_unload(void);
extern BOOL (WINAPI *__real___imp_SetEvent)(HANDLE);
extern BOOL (WINAPI *__real___imp_CloseHandle)(HANDLE);
extern void (WINAPI *__real___imp_Sleep)(DWORD);
extern DWORD (WINAPI *__real___imp_MsgWaitForMultipleObjectsEx)(DWORD, const HANDLE *, DWORD, DWORD, DWORD);
extern SDL_Window *window;

static DWORD test_main_thread;
static HWND test_window;
static HANDLE cancel_gate;
static HANDLE midi_close_gate;
static volatile LONG audio_torn_down, midi_closing;
static volatile LONG midi_worker_id;
static bool retention_handle_close_failed;
static unsigned retention_wait_failures, retention_backoffs;
static _Thread_local bool close_on_failure_signal;

static bool case_is(const char *name) {
    const char *test = getenv("MODULA_TEST_WINDOWS_LIFECYCLE");
    return test && !strcmp(test, name);
}

// Run the native MIDI entry point with the normal owner, simulated audio
// callback and an isolated bank. Hold publication across the real stop timeout.
static bool stalled_save(void) {
    return case_is("preset-stall") || case_is("settings-stall");
}

static HANDLE publishing, resume_write, writer;
static const preset_store *disk;
static unsigned commits, drains, unloads;
extern bool modula_amy_instrument_idle(int instrument_number);
const preset_store *__real_native_preset_store(const wchar_t *directory);
bool __real_win_noju_started(void);
bool __real_win_noju_stop(DWORD timeout);

static bool delayed_write(const char *name, const uint8_t *data, size_t size) {
    bool block = case_is("settings-stall") ? !strcmp(name, MIDI_SETTINGS_FILE) : strstr(name, "-128") != NULL;
    if (block && publishing) {
        assert(!writer);
        writer = OpenThread(SYNCHRONIZE, FALSE, GetCurrentThreadId());
        assert(writer && SetEvent(publishing));
        assert(WaitForSingleObject(resume_write, 5000) == WAIT_OBJECT_0);
        ++commits;
    }
    return disk->replace(name, data, size);
}

const preset_store *__wrap_native_preset_store(const wchar_t *directory) {
    if (!stalled_save()) return __real_native_preset_store(directory);
    _set_error_mode(_OUT_TO_STDERR);
    const wchar_t *bank = _wgetenv(L"MODULA_TEST_BANK");
    assert(bank);
    disk = __real_native_preset_store(bank);
    assert(disk);
    if (case_is("settings-stall")) {
        midi_settings saved = {.channel = 16};
        assert(midi_settings_write(disk, &saved));
    }
    static preset_store store;
    store = (preset_store){disk->read, delayed_write};
    return &store;
}

static bool pcm_audible(void) {
    const int16_t *pcm = amy_simple_fill_buffer();
    assert(pcm);
    for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i)
        if (pcm[i]) return true;
    return false;
}

bool __wrap_win_noju_started(void) {
    bool started = __real_win_noju_started();
    if (!stalled_save()) return started;
    assert(started && win_midi_is_ready());
    // Advance the native startup bleep before attributing PCM to NOJU.
    for (unsigned i = 0; i < 400; ++i) pcm_audible();
    assert(!pcm_audible() && modula_amy_instrument_idle(1));
    noju_control_request edit = {.edits = 4, .values = {[2] = 31}, .token = 1};
    win_noju_submit(&edit);
    win_noju_service();
    noju_control_snapshot state;
    assert(win_noju_read(0, &state) && state.edited && state.values[2] == 31);
    if (case_is("settings-stall")) {
        assert(win_midi_channel() == 16);
        win_midi_request_channel(0);
        win_midi_service_channel();
        assert(win_midi_channel() == 0);
    }
    uint8_t notes[][3] = {{0x90,60,100}, {0xb0,64,127}, {0x80,60,0}, {0x90,67,100}};
    for (unsigned i = 0; i < 4; ++i) {
        tulip_win_midi_route(notes[i], 3);
        // Keep the released key under pedal beyond the Init release tail.
        unsigned blocks = i == 2 ? 200 : 8;
        for (unsigned block = 0; block < blocks; ++block) pcm_audible();
        assert(pcm_audible() && !modula_amy_instrument_idle(1));
    }
    publishing = CreateEvent(NULL, TRUE, FALSE, NULL);
    resume_write = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(publishing && resume_write);
    noju_control_request save = {.operation = NOJU_SAVE, .token = 2, .recall = 64,
        .generation = state.generation, .source_revision = state.revision, .name = "Shutdown"};
    win_noju_submit(&save);
    win_noju_service();
    assert(WaitForSingleObject(publishing, 2000) == WAIT_OBJECT_0 && pcm_audible());
    puts("Held and sustained PCM audible during blocked Save");
    return true;
}

bool __wrap_win_noju_stop(DWORD timeout) {
    if (!stalled_save()) return __real_win_noju_stop(timeout);
    bool retry = GetCurrentThreadId() == test_main_thread;
    assert(!win_midi_is_ready() && !win_midi_refresh_inputs());
    if (!retry) {
        assert(!drains && timeout > 0);
        unsigned audible = 0;
        for (unsigned i = 0; i < 6; ++i) audible += pcm_audible();
        fprintf(stderr, "Shutdown before drain: %u/6 audible blocks\n", audible);
        if (audible || !modula_amy_instrument_idle(1)) exit(2);
        assert(!__real_win_noju_stop(timeout));
        ++drains;
        return false;
    }
    assert(drains);
    if (drains == 1) {
        fflush(stderr); // Publish the owner timeout before the main-thread retry markers.
        noju_control_snapshot state;
        assert(win_noju_read(0, &state) && state.saving && !state.save_completed);
        assert(amy_global.running && !audio_torn_down && !unloads && !commits);
        assert(WaitForSingleObject(writer, 0) == WAIT_TIMEOUT);
        assert(!__real_win_noju_started() && modula_module_activate() == MODULA_MODULE_BAD_STATE);
        for (unsigned i = 0; i < 32; ++i) assert(!pcm_audible());
        puts("Silent through storage timeout, restart refused");
        assert(SetEvent(resume_write));
    }
    ++drains;
    if (!__real_win_noju_stop(timeout)) return false;
    assert(WaitForSingleObject(writer, 0) == WAIT_OBJECT_0 && commits == 1);
    noju_control_snapshot state;
    assert(win_noju_read(0, &state) && !state.saving && state.save_completed == 2 &&
           state.save_result == PRESET_OK && !state.edited && state.preset == 64);
    noju_entry entry;
    modula_noju_entry(64, &entry); // Session detached, read back through the disk catalog.
    assert(entry.status == PRESET_OK && !strcmp(entry.name, "Shutdown"));
    assert(CloseHandle(writer) && CloseHandle(publishing) && CloseHandle(resume_write));
    if (case_is("settings-stall")) {
        midi_settings saved;
        assert(midi_settings_load(disk, &saved) == PRESET_OK && !saved.channel && !saved.id[0]);
        puts("Durable Omni verified after settings stall");
    }
    puts("Worker joined and durable Save verified");
    return true;
}

bool __wrap_native_lvgl_init(bool report_volume) {
    if (!__real_native_lvgl_init(report_volume)) return false;
    test_main_thread = GetCurrentThreadId();
    if (case_is("quit-startup") || case_is("late-readiness") || case_is("cancel-then-corrupt") ||
        case_is("cancel-then-rollback-fault") || case_is("fatal-then-cancel") || case_is("midi-quit-startup")) {
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        assert(SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_WINDOWS);
        test_window = info.info.win.window;
    }
    if (test_window || case_is("startup-timeout") || case_is("midi-startup-timeout")) {
        cancel_gate = CreateEvent(NULL, TRUE, FALSE, NULL);
        assert(cancel_gate);
    }
    if (case_is("midi-shutdown-timeout")) {
        midi_close_gate = CreateEvent(NULL, TRUE, FALSE, NULL);
        assert(midi_close_gate);
    }
    return true;
}

static void close_during_startup(void) {
    assert(PostMessageW(test_window, WM_CLOSE, 0, 0));
    // The startup owner must process WM_CLOSE while this worker is parked.
    assert(WaitForSingleObject(cancel_gate, 2000) == WAIT_OBJECT_0);
    puts("Startup close acknowledged before the owner returned");
}

static BOOL WINAPI test_set_event(HANDLE event) {
    if (GetCurrentThreadId() == test_main_thread) {
        if (cancel_gate) assert(__real___imp_SetEvent(cancel_gate));
        if (case_is("stop-signal-failure")) {
            SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
    } else if (close_on_failure_signal) {
        // The worker recorded the failure. Queue quit before waking the readiness wait.
        close_on_failure_signal = false;
        close_during_startup();
    }
    return __real___imp_SetEvent(event);
}

BOOL (WINAPI *__wrap___imp_SetEvent)(HANDLE) = test_set_event;

static MMRESULT WINAPI test_midi_out_open(LPHMIDIOUT port, UINT id, DWORD_PTR callback,
                                          DWORD_PTR instance, DWORD flags) {
    assert(id == 0 && !callback && !instance && flags == CALLBACK_NULL);
    InterlockedExchange(&midi_worker_id, (LONG)GetCurrentThreadId());
    if (case_is("midi-quit-startup")) close_during_startup();
    if (case_is("midi-startup-timeout")) {
        assert(WaitForSingleObject(cancel_gate, 8000) == WAIT_OBJECT_0);
        puts("MIDI startup timeout requested stop before the driver returned");
    }
    *port = (HMIDIOUT)(UINT_PTR)1;
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI test_midi_out_reset(HMIDIOUT port) {
    assert(port == (HMIDIOUT)(UINT_PTR)1);
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI test_midi_out_close(HMIDIOUT port) {
    assert(port == (HMIDIOUT)(UINT_PTR)1);
    if (midi_close_gate) {
        assert(InterlockedCompareExchange(&audio_torn_down, 0, 0));
        InterlockedExchange(&midi_closing, 1);
        puts("Holding MIDI worker inside port close");
        fflush(stdout);
        assert(WaitForSingleObject(midi_close_gate, 8000) == WAIT_OBJECT_0);
    }
    puts("MIDI port closed");
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI test_midi_out_send(HMIDIOUT port, DWORD message) {
    assert(port == (HMIDIOUT)(UINT_PTR)1);
    (void)message;
    return MMSYSERR_NOERROR;
}

static DWORD WINAPI test_message_wait(DWORD count, const HANDLE *handles, DWORD timeout, DWORD mask, DWORD flags) {
    if (midi_close_gate && GetCurrentThreadId() == test_main_thread && timeout == INFINITE) {
        // Release the mock only when main enters its terminal wait after the actual deadline.
        assert(InterlockedCompareExchange(&midi_closing, 0, 0));
        assert(__real___imp_SetEvent(midi_close_gate));
    }
    if (GetCurrentThreadId() == test_main_thread && retention_handle_close_failed) {
        assert(count == 0 && !handles);
        assert(retention_wait_failures == retention_backoffs);
        ++retention_wait_failures;
        SetLastError(ERROR_INVALID_HANDLE);
        return WAIT_FAILED;
    }
    return __real___imp_MsgWaitForMultipleObjectsEx(count, handles, timeout, mask, flags);
}

static BOOL WINAPI test_close_handle(HANDLE handle) {
    if (case_is("midi-retention-wait-failure") && GetCurrentThreadId() == test_main_thread) {
        DWORD id = (DWORD)InterlockedCompareExchange(&midi_worker_id, 0, 0);
        if (id && GetThreadId(handle) == id) {
            assert(WaitForSingleObject(handle, 0) == WAIT_OBJECT_0);
            fflush(stdout);
            retention_handle_close_failed = true;
            SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
    }
    return __real___imp_CloseHandle(handle);
}

static void WINAPI test_sleep(DWORD milliseconds) {
    if (GetCurrentThreadId() == test_main_thread && retention_handle_close_failed) {
        assert(milliseconds == 100 && retention_wait_failures == retention_backoffs + 1);
        if (++retention_backoffs == 3) {
            // Bound the intentionally retained child without changing app behavior.
            puts("Three retained wait failures each requested a sleep fallback");
            exit(77);
        }
    }
    __real___imp_Sleep(milliseconds);
}

MMRESULT (WINAPI *__wrap___imp_midiOutOpen)(LPHMIDIOUT, UINT, DWORD_PTR, DWORD_PTR, DWORD) = test_midi_out_open;
MMRESULT (WINAPI *__wrap___imp_midiOutReset)(HMIDIOUT) = test_midi_out_reset;
MMRESULT (WINAPI *__wrap___imp_midiOutClose)(HMIDIOUT) = test_midi_out_close;
MMRESULT (WINAPI *__wrap___imp_midiOutShortMsg)(HMIDIOUT, DWORD) = test_midi_out_send;
DWORD (WINAPI *__wrap___imp_MsgWaitForMultipleObjectsEx)(DWORD, const HANDLE *, DWORD, DWORD, DWORD) = test_message_wait;
BOOL (WINAPI *__wrap___imp_CloseHandle)(HANDLE) = test_close_handle;
void (WINAPI *__wrap___imp_Sleep)(DWORD) = test_sleep;

/* Keep the real AMY core and startup owner, with no audio device callback. */
void __wrap_miniaudio_start(void) {
    assert(AMY_HAS_AUDIO_IN == (case_is("default-capture") || case_is("indexed-capture")));
    assert(amy_global.config.capture_device_id == (case_is("indexed-capture") ? 4 : -1));
    assert(amy_global.config.playback_device_id == (case_is("output-only") || case_is("indexed-capture") ? 7 : -1));
    if (case_is("delayed-readiness")) {
        Sleep(300);
        puts("Delayed audio backend ready");
    } else if (case_is("startup-timeout")) {
        assert(WaitForSingleObject(cancel_gate, 8000) == WAIT_OBJECT_0);
        puts("Startup timeout requested stop before the owner returned");
    } else if (case_is("quit-startup")) {
        close_during_startup();
    }
    amy_global.running = 1;
}

void __wrap_miniaudio_stop(void) {
    if (case_is("shutdown-timeout")) {
        puts("Holding audio owner inside teardown");
        fflush(stdout);
        Sleep(6000);
    }
    amy_global.running = 0;
}

modula_module_result __wrap_modula_module_activate(void) {
    if (case_is("cancel-then-corrupt")) {
        close_during_startup();
        return MODULA_MODULE_CORRUPT;
    }
    if (case_is("fatal-then-cancel")) {
        close_on_failure_signal = true;
        return MODULA_MODULE_CORRUPT;
    }
    if (case_is("cancel-then-rollback-fault")) return MODULA_MODULE_ACTIVATE_FAILED;
    modula_module_result result = __real_modula_module_activate();
    if (case_is("late-readiness")) {
        assert(result == MODULA_MODULE_OK);
        close_during_startup();
    }
    return result;
}

modula_module_result __wrap_modula_module_unload(void) {
    modula_module_result result = __real_modula_module_unload();
    if (stalled_save()) {
        assert(result == MODULA_MODULE_OK && ++unloads == 1);
        puts("Retained instrument unloaded");
    }
    if (!case_is("cancel-then-rollback-fault")) return result;
    assert(result == MODULA_MODULE_OK);
    close_during_startup();
    return MODULA_MODULE_BAD_STATE;
}

int __wrap_SDL_LockTexture(SDL_Texture *texture, const SDL_Rect *rect, void **pixels, int *pitch) {
    static bool close_queued;
    if (case_is("texture-fault")) {
        return SDL_SetError("injected texture lock failure");
    }

    int status = __real_SDL_LockTexture(texture, rect, pixels, pitch);
    if (status == 0 && !close_queued) {
        SDL_Event quit = {.type = SDL_QUIT};
        int queued = SDL_PushEvent(&quit);
        assert(queued == 1);
        close_queued = true;
    }
    return status;
}

void __wrap_amy_stop(void) {
    if (stalled_save()) assert(unloads == 1 && !audio_torn_down);
    __real_amy_stop();
    assert(!amy_global.running && !amy_global.delta_queue);
    puts("Audio teardown complete");
    InterlockedExchange(&audio_torn_down, 1);
}

void __wrap_display_teardown(void) {
    __real_display_teardown();
    assert(!SDL_WasInit(SDL_INIT_VIDEO));
    if (cancel_gate) CloseHandle(cancel_gate);
    if (midi_close_gate) CloseHandle(midi_close_gate);
    puts("Display teardown complete");
}
