/* SPDX-License-Identifier: MIT */
#ifndef MODULA_WIN_AUDIO_PROGRESS_H
#define MODULA_WIN_AUDIO_PROGRESS_H
#include <stdbool.h>
#include <windows.h>

// One device, one renderer. Only a completed block extends the deadline.
// A late callback must not revive a failed session or replay the output ring.
enum { AUDIO_STALL_MS = 500 };
extern volatile LONG64 win_audio_deadline;

static inline void win_audio_arm(void) {
    InterlockedExchange64(&win_audio_deadline, GetTickCount64() + AUDIO_STALL_MS);
}

static inline bool win_audio_progress(bool completed) {
    LONG64 deadline = InterlockedCompareExchange64(&win_audio_deadline, 0, 0);
    if (deadline <= 0) return deadline == 0; // Not started, or terminal fault.
    LONG64 now = (LONG64)GetTickCount64();
    if (now >= deadline) {
        // The owner may have sampled an old deadline just as a block finished.
        LONG64 previous = InterlockedCompareExchange64(&win_audio_deadline, -1, deadline);
        return previous != deadline && previous > 0;
    }
    if (completed)
        return InterlockedCompareExchange64(&win_audio_deadline, now + AUDIO_STALL_MS, deadline) == deadline;
    return true;
}
#endif
