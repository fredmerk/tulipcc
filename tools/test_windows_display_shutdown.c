/* SPDX-License-Identifier: MIT */
/* Link against the Windows Debug simulator objects. Faults stay in this executable. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include "amy.h"
#include "../tulip/shared/modula/module.h"

int __real_SDL_LockTexture(SDL_Texture *texture, const SDL_Rect *rect, void **pixels, int *pitch);
void __real_amy_stop(void);
void __real_display_teardown(void);
bool __real_native_lvgl_init(bool report_volume);
modula_module_result __real_modula_module_activate(void);
modula_module_result __real_modula_module_unload(void);
extern BOOL (WINAPI *__real___imp_SetEvent)(HANDLE);
extern SDL_Window *window;

static DWORD test_main_thread;
static HWND test_window;
static HANDLE cancel_gate;
static _Thread_local bool close_on_failure_signal;

static bool case_is(const char *name) {
    const char *test = getenv("MODULA_TEST_WINDOWS_LIFECYCLE");
    return test && !strcmp(test, name);
}

bool __wrap_native_lvgl_init(bool report_volume) {
    if (!__real_native_lvgl_init(report_volume)) return false;
    test_main_thread = GetCurrentThreadId();
    if (case_is("quit-startup") || case_is("late-readiness") || case_is("cancel-then-corrupt") ||
        case_is("cancel-then-rollback-fault") || case_is("fatal-then-cancel")) {
        SDL_SysWMinfo info;
        SDL_VERSION(&info.version);
        assert(SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_WINDOWS);
        test_window = info.info.win.window;
    }
    if (test_window || case_is("startup-timeout")) {
        cancel_gate = CreateEvent(NULL, TRUE, FALSE, NULL);
        assert(cancel_gate);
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
}

void __wrap_display_teardown(void) {
    __real_display_teardown();
    assert(!SDL_WasInit(SDL_INIT_VIDEO));
    if (cancel_gate) CloseHandle(cancel_gate);
    puts("Display teardown complete");
}
