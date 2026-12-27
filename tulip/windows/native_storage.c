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

static wchar_t preset_dir[MAX_PATH];

static bool preset_path(wchar_t path[MAX_PATH], const char *name) {
    int n = swprintf(path, MAX_PATH, L"%ls\\%hs", preset_dir, name);
    return n > 0 && n < MAX_PATH;
}

static preset_result read_preset(const char *name, uint8_t *data, size_t capacity, size_t *length) {
    wchar_t path[MAX_PATH];
    if (!preset_path(path, name)) return PRESET_IO;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? PRESET_EMPTY : PRESET_IO;
    DWORD n = 0;
    BOOL ok = ReadFile(file, data, (DWORD)capacity, &n, NULL);
    *length = n;
    return CloseHandle(file) && ok ? PRESET_OK : PRESET_IO;
}

static bool replace_preset(const char *name, const uint8_t *data, size_t length) {
    wchar_t path[MAX_PATH], temp[MAX_PATH];
    if (!preset_path(path, name) || !preset_path(temp, "modula-preset.tmp")) return false;
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD n;
    bool ok = WriteFile(file, data, (DWORD)length, &n, NULL) && n == length && FlushFileBuffers(file);
    return CloseHandle(file) && ok &&
           MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

const preset_store *native_preset_store(const wchar_t *directory) {
    static const preset_store store = {read_preset, replace_preset};
    if (!directory || wcslen(directory) >= MAX_PATH) return NULL;
    wcscpy(preset_dir, directory);
    return &store;
}
