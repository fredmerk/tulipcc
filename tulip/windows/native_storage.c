/* SPDX-License-Identifier: MIT */
#include "native_storage.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

bool native_storage_init(wchar_t directory[MAX_PATH]) {
    static const wchar_t suffix[] = L"\\data";
    DWORD length = GetModuleFileNameW(NULL, directory, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return false;

    wchar_t *separator = wcsrchr(directory, L'\\');
    if (!separator || separator > directory + MAX_PATH - _countof(suffix)) {
        SetLastError(ERROR_FILENAME_EXCED_RANGE);
        return false;
    }
    wcscpy(separator, suffix);

    if (CreateDirectoryW(directory, NULL)) return true;
    if (GetLastError() != ERROR_ALREADY_EXISTS) return false;

    DWORD attributes = GetFileAttributesW(directory);
    if (attributes == INVALID_FILE_ATTRIBUTES) return false;
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) return true;
    SetLastError(ERROR_DIRECTORY);
    return false;
}

bool native_storage_test(const wchar_t *directory) {
    static const unsigned char expected[] = {0x00, 0x0d, 0x0a, 0x1a, 0xff};
    wchar_t path[MAX_PATH];
    if (!GetTempFileNameW(directory, L"mdl", 0, path)) return false;

    FILE *file = _wfopen(path, L"wb");
    bool ok = false;
    if (file) {
        ok = fwrite(expected, 1, sizeof(expected), file) == sizeof(expected);
        if (fclose(file) != 0) ok = false;
    }
    if (ok) {
        unsigned char actual[sizeof(expected) + 1];
        file = _wfopen(path, L"rb");
        ok = false;
        if (file) {
            ok = fread(actual, 1, sizeof(actual), file) == sizeof(expected)
                && feof(file) && !ferror(file)
                && memcmp(actual, expected, sizeof(expected)) == 0;
            if (fclose(file) != 0) ok = false;
        }
    }

    if (!DeleteFileW(path) || !ok) return false;
    file = _wfopen(path, L"rb");
    if (!file) return errno == ENOENT;
    fclose(file);
    return false;
}
