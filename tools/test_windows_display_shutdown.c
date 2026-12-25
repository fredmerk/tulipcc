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
