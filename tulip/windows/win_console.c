/* SPDX-License-Identifier: MIT */
/* Console attachment extracted from the Tulip Windows MicroPython HAL. */
#include "win_console.h"
#include <stdio.h>
#include <windows.h>

static int std_handle_is_live(DWORD which) {
    HANDLE h = GetStdHandle(which);
    return h != NULL && h != INVALID_HANDLE_VALUE;
}

// Rebind missing CRT streams when the GUI executable gains a console.
int tulip_win_console_attach(int alloc_new) {
    int in_live = std_handle_is_live(STD_INPUT_HANDLE);
    int out_live = std_handle_is_live(STD_OUTPUT_HANDLE);
    int err_live = std_handle_is_live(STD_ERROR_HANDLE);
    BOOL ok = alloc_new ? AllocConsole() : AttachConsole(ATTACH_PARENT_PROCESS);
    if (!ok && GetConsoleWindow() == NULL) return 0;

    if (!in_live) {
        freopen("CONIN$", "r", stdin);
        SetStdHandle(STD_INPUT_HANDLE, CreateFile("CONIN$", GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, 0));
    }
    if (!out_live) {
        freopen("CONOUT$", "w", stdout);
        setvbuf(stdout, NULL, _IONBF, 0);
    }
    if (!err_live) {
        freopen("CONOUT$", "w", stderr);
        setvbuf(stderr, NULL, _IONBF, 0);
    }
    HANDLE hout = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD outmode = 0;
    if (hout && hout != INVALID_HANDLE_VALUE && GetConsoleMode(hout, &outmode)) {
        SetConsoleMode(hout, outmode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    return 1;
}
