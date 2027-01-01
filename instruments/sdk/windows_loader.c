/* SPDX-License-Identifier: MIT */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "module_v1.h"
#include "windows_loader.h"

bool modula_windows_open(modula_windows_image *out, const wchar_t *absolute_path)
{
    if (!out || out->library || !absolute_path ||
        !absolute_path[0] || absolute_path[1] != L':' || absolute_path[2] != L'\\')
        return false;
    /* Limit dependency lookup to the system directory. A trusted DLL can
     * execute code on load and owns no sandbox. */
    HMODULE library = LoadLibraryExW(absolute_path, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) return false;
    FARPROC entry = GetProcAddress(library, "modula_instrument_v1");
    if (!entry) {
        FreeLibrary(library);
        return false;
    }
    out->entry = (modula_entry_v1)(void *)entry;
    out->library = library;
    return true;
}

bool modula_windows_close(modula_windows_image *image)
{
    /* The caller must have confirmed STOP before dropping the reference. */
    if (!image || !image->library || !FreeLibrary(image->library)) return false;
    *image = (modula_windows_image){0};
    return true;
}
