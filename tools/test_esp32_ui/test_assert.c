/* SPDX-License-Identifier: MIT */
#include "misc/lv_assert.h"
#include <signal.h>
#include <stdlib.h>
#if LV_USE_LOG
void _lv_log_add(lv_log_level_t level, const char *file, int line,
                 const char *func, const char *format, ...) {
    (void)level; (void)file; (void)line; (void)func; (void)format;
}
#endif

static void aborted(int sig) {
    (void)sig;
    _Exit(73);
}

int main(void) {
    signal(SIGABRT, aborted);
    LV_ASSERT_MALLOC(NULL);
    return 0;
}
