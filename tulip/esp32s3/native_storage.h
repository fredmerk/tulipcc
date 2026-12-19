/* SPDX-License-Identifier: MIT */
#ifndef MODULA_ESP32_NATIVE_STORAGE_H
#define MODULA_ESP32_NATIVE_STORAGE_H

#include <stdint.h>

typedef enum {
    MODULA_STORAGE_SYSTEM,
    MODULA_STORAGE_USER,
} modula_storage_volume;

typedef enum {
    MODULA_STORAGE_READ,
    MODULA_STORAGE_WRITE,       // Create or truncate.
    MODULA_STORAGE_READ_WRITE,  // Open an existing file.
    MODULA_STORAGE_APPEND,      // Create or append.
} modula_storage_mode;

typedef enum {
    MODULA_STORAGE_SEEK_SET,
    MODULA_STORAGE_SEEK_CUR,
    MODULA_STORAGE_SEEK_END,
} modula_storage_origin;

enum {
    MODULA_STORAGE_MAX_FILES = 8,
    MODULA_STORAGE_BUSY = -16,
    MODULA_STORAGE_NO_DEVICE = -19,
    MODULA_STORAGE_TOO_MANY_FILES = -24,
};

/* One serialized, non-audio control context owns this interface. The caller
 * must own the partitions exclusively. Volume-relative paths use LittleFS
 * syntax. Mount never formats, and unmount rejects open files. Errors are
 * negative LittleFS codes or the additional codes above. Open returns a
 * positive handle; read, write and seek return byte counts or positions.
 * Close invalidates the handle even if committing pending writes fails. */
int modula_storage_mount(modula_storage_volume volume);
int modula_storage_unmount(modula_storage_volume volume);
int32_t modula_storage_open(modula_storage_volume volume, const char *path,
                            modula_storage_mode mode);
int32_t modula_storage_read(int32_t handle, void *buffer, uint32_t size);
int32_t modula_storage_write(int32_t handle, const void *buffer, uint32_t size);
int32_t modula_storage_seek(int32_t handle, int32_t offset, modula_storage_origin origin);
int modula_storage_sync(int32_t handle);
int modula_storage_close(int32_t handle);
int modula_storage_mkdir(modula_storage_volume volume, const char *path);
int modula_storage_remove(modula_storage_volume volume, const char *path);

#endif
