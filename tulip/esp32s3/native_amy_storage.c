/* SPDX-License-Identifier: MIT */
#include "native_amy_storage.h"
#include "native_storage.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <errno.h>

// Published once by the serialized native startup path, before AMY starts.
static TaskHandle_t owner;
static int last_error;

static bool on_owner(void) {
    return !xPortInIsrContext() && owner != NULL && xTaskGetCurrentTaskHandle() == owner;
}

static uint32_t count_result(int32_t result) {
    last_error = result < 0 ? result : 0;
    return result < 0 ? 0 : (uint32_t)result;
}

static int32_t storage_handle(uint32_t handle) {
    // Storage handles are positive int32_t values, with zero reserved by AMY.
    // Pass an invalid signed handle to storage for out-of-range inputs.
    return handle <= INT32_MAX ? (int32_t)handle : -1;
}

static bool file_path(const char *filename, modula_storage_volume *volume, const char **path) {
    if (!filename || !*filename) return false;
    *volume = MODULA_STORAGE_USER;
    *path = filename;
    if (filename[0] == '/') {
        if (strncmp(filename, "/sys/", 5) == 0) {
            *volume = MODULA_STORAGE_SYSTEM;
            *path = filename + 5;
        } else if (strncmp(filename, "/user/", 6) == 0) {
            *path = filename + 6;
        } else {
            return false;
        }
    }
    // The host VFS could resolve parent components across mount points.
    // Require volume-local paths here; absolute /sys and /user are explicit.
    for (const char *component = *path; *component;) {
        const char *end = strchr(component, '/');
        size_t length = end ? (size_t)(end - component) : strlen(component);
        if (length == 2 && component[0] == '.' && component[1] == '.') return false;
        if (!end) break;
        component = end + 1;
    }
    return **path != '\0';
}

static int open_mode(const char *mode) {
    if (!mode) return -1;
    if (strcmp(mode, "r") == 0 || strcmp(mode, "rb") == 0) return MODULA_STORAGE_READ;
    if (strcmp(mode, "w") == 0 || strcmp(mode, "wb") == 0) return MODULA_STORAGE_WRITE;
    if (strcmp(mode, "a") == 0 || strcmp(mode, "ab") == 0) return MODULA_STORAGE_APPEND;
    if (strcmp(mode, "r+") == 0 || strcmp(mode, "r+b") == 0 || strcmp(mode, "rb+") == 0) {
        return MODULA_STORAGE_READ_WRITE;
    }
    return -1;
}

static uint32_t file_open(char *filename, const char *mode) {
    if (!on_owner()) return HANDLE_INVALID;
    modula_storage_volume volume;
    const char *path;
    int flags = open_mode(mode);
    if (flags < 0 || !file_path(filename, &volume, &path)) {
        last_error = -EINVAL;
        return HANDLE_INVALID;
    }
    return count_result(modula_storage_open(volume, path, (modula_storage_mode)flags));
}

static uint32_t file_read(uint32_t handle, uint8_t *bytes, uint32_t len) {
    if (!on_owner()) return 0;
    return count_result(modula_storage_read(storage_handle(handle), bytes, len));
}

static uint32_t file_write(uint32_t handle, uint8_t *bytes, uint32_t len) {
    if (!on_owner()) return 0;
    return count_result(modula_storage_write(storage_handle(handle), bytes, len));
}

static void file_seek(uint32_t handle, uint32_t pos) {
    if (!on_owner()) return;
    if (pos > INT32_MAX) {
        last_error = -EINVAL;
        return;
    }
    (void)count_result(modula_storage_seek(storage_handle(handle), (int32_t)pos,
                                          MODULA_STORAGE_SEEK_SET));
}

static void file_close(uint32_t handle) {
    if (!on_owner()) return;
    last_error = modula_storage_close(storage_handle(handle));
}

int modula_amy_storage_register(amy_config_t *config) {
    if (!config) return -EINVAL;
    if (xPortInIsrContext()) return -EPERM;
    TaskHandle_t task = xTaskGetCurrentTaskHandle();
    if (!task || (owner && task != owner)) return -EPERM;
    if (!owner) owner = task;

    config->amy_external_fopen_hook = file_open;
    config->amy_external_fread_hook = file_read;
    config->amy_external_fwrite_hook = file_write;
    config->amy_external_fseek_hook = file_seek;
    config->amy_external_fclose_hook = file_close;
    return 0;
}

int modula_amy_storage_last_error(void) {
    return on_owner() ? last_error : -EPERM;
}
