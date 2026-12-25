/* SPDX-License-Identifier: MIT */
/* Link against the Windows Debug simulator objects. Faults stay in this executable. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>
#include "amy.h"

int __real_SDL_LockTexture(SDL_Texture *texture, const SDL_Rect *rect, void **pixels, int *pitch);
void __real_amy_stop(void);
void __real_display_teardown(void);

/* Keep the real AMY core and startup owner, with no audio device callback. */
void __wrap_miniaudio_start(void) {
    amy_global.running = 1;
}

void __wrap_miniaudio_stop(void) {
    amy_global.running = 0;
}

int __wrap_SDL_LockTexture(SDL_Texture *texture, const SDL_Rect *rect, void **pixels, int *pitch) {
    static bool close_queued;
    if (getenv("MODULA_TEST_TEXTURE_LOCK_FAILURE")) {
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
    puts("Display teardown complete");
}
