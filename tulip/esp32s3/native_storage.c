/* SPDX-License-Identifier: MIT */
#include "native_storage.h"
#include "../shared/modula/preset.h"
#include "esp_partition.h"
#include "lfs2.h"

#if !defined(LFS2_MULTIVERSION) || !defined(LFS2_NO_MALLOC)
#error "Native storage requires LittleFS multiversion support and static buffers"
#endif

enum { BLOCK_SIZE = 4096, IO_SIZE = 32, CACHE_SIZE = 128, LOOKAHEAD_SIZE = 32 };

typedef struct {
    const esp_partition_t *partition;
    bool mounted;
    lfs2_t fs;
    struct lfs2_config config;
    uint8_t read_buffer[CACHE_SIZE];
    uint8_t prog_buffer[CACHE_SIZE];
    _Alignas(4) uint8_t lookahead_buffer[LOOKAHEAD_SIZE];
} storage_volume;

typedef struct {
    int32_t handle;
    int flags;
    storage_volume *volume;
    lfs2_file_t file;
    struct lfs2_file_config config;
    uint8_t buffer[CACHE_SIZE];
} storage_file;

// R11's two data/fat partitions. The subtype is historical; the contents
// are LittleFS, and the addresses/sizes match the 32 MB partition table.
static const struct {
    const char *label;
    uint32_t address;
    uint32_t size;
} layout[] = {
    [MODULA_STORAGE_SYSTEM] = {"system", 0x730000, 0x300000},
    [MODULA_STORAGE_USER] = {"vfs", 0xa30000, 0x1230000},
};

static storage_volume volumes[sizeof(layout) / sizeof(layout[0])];
static storage_file files[MODULA_STORAGE_MAX_FILES];
static int32_t next_handle = 1;

static storage_volume *get_volume(modula_storage_volume id) {
    if ((unsigned)id >= sizeof(volumes) / sizeof(volumes[0])) return NULL;
    return &volumes[id];
}

static storage_file *get_file(int32_t handle) {
    if (handle <= 0) return NULL;
    for (unsigned i = 0; i < MODULA_STORAGE_MAX_FILES; ++i) {
        if (files[i].handle == handle) return &files[i];
    }
    return NULL;
}

static bool valid_region(const struct lfs2_config *c, lfs2_block_t block,
                         lfs2_off_t off, lfs2_size_t size) {
    return block < c->block_count && off <= BLOCK_SIZE && size <= BLOCK_SIZE - off;
}

static int block_read(const struct lfs2_config *c, lfs2_block_t block,
                      lfs2_off_t off, void *buffer, lfs2_size_t size) {
    storage_volume *volume = c->context;
    if (!valid_region(c, block, off, size)) return LFS2_ERR_INVAL;
    return esp_partition_read(volume->partition, block * BLOCK_SIZE + off,
                              buffer, size) == ESP_OK ? 0 : LFS2_ERR_IO;
}

static int block_prog(const struct lfs2_config *c, lfs2_block_t block,
                      lfs2_off_t off, const void *buffer, lfs2_size_t size) {
    storage_volume *volume = c->context;
    if (!volume->mounted) return LFS2_ERR_IO;
    if (!valid_region(c, block, off, size)) return LFS2_ERR_INVAL;
    return esp_partition_write(volume->partition, block * BLOCK_SIZE + off,
                               buffer, size) == ESP_OK ? 0 : LFS2_ERR_IO;
}

static int block_erase(const struct lfs2_config *c, lfs2_block_t block) {
    storage_volume *volume = c->context;
    if (!volume->mounted) return LFS2_ERR_IO;
    if (block >= c->block_count) return LFS2_ERR_INVAL;
    return esp_partition_erase_range(volume->partition, block * BLOCK_SIZE,
                                    BLOCK_SIZE) == ESP_OK ? 0 : LFS2_ERR_IO;
}

static int block_sync(const struct lfs2_config *c) {
    // ESP partition writes and erases complete synchronously.
    (void)c;
    return 0;
}

int modula_storage_mount(modula_storage_volume id) {
    storage_volume *volume = get_volume(id);
    if (!volume) return LFS2_ERR_INVAL;
    if (volume->mounted) return MODULA_STORAGE_BUSY;

    const esp_partition_t *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, layout[id].label);
    if (!partition) return MODULA_STORAGE_NO_DEVICE;
    if (partition->address != layout[id].address || partition->size != layout[id].size
        || partition->erase_size != BLOCK_SIZE) return LFS2_ERR_INVAL;

    volume->partition = partition;
    volume->config = (struct lfs2_config) {
        .context = volume,
        .read = block_read, .prog = block_prog, .erase = block_erase, .sync = block_sync,
        .read_size = IO_SIZE, .prog_size = IO_SIZE,
        .block_size = BLOCK_SIZE, .block_count = partition->size / BLOCK_SIZE,
        .block_cycles = 100, .cache_size = CACHE_SIZE, .lookahead_size = LOOKAHEAD_SIZE,
        .read_buffer = volume->read_buffer, .prog_buffer = volume->prog_buffer,
        .lookahead_buffer = volume->lookahead_buffer,
    };

    int result = lfs2_mount(&volume->fs, &volume->config);
    if (result == 0) {
        // LittleFS 2.8 would upgrade a 2.0 superblock on the first write.
        // Discover the existing version with writes disabled, then remount
        // with that version if needed. Both mounts are read-only at the
        // block callback level until all checks succeed.
        struct lfs2_fsinfo info;
        result = lfs2_fs_stat(&volume->fs, &info);
        if (result == 0 && info.disk_version != 0x00020000
            && info.disk_version != LFS2_DISK_VERSION) result = LFS2_ERR_INVAL;
        if (result < 0 || info.disk_version != LFS2_DISK_VERSION) {
            int unmount_result = lfs2_unmount(&volume->fs);
            if (result == 0) result = unmount_result;
            if (result == 0) {
                volume->config.disk_version = info.disk_version;
                result = lfs2_mount(&volume->fs, &volume->config);
            }
        }
    }
    if (result < 0) {
        volume->partition = NULL;
        return result;
    }
    volume->mounted = true;
    return 0;
}

int modula_storage_unmount(modula_storage_volume id) {
    storage_volume *volume = get_volume(id);
    if (!volume) return LFS2_ERR_INVAL;
    if (!volume->mounted) return MODULA_STORAGE_NO_DEVICE;
    for (unsigned i = 0; i < MODULA_STORAGE_MAX_FILES; ++i) {
        if (files[i].handle && files[i].volume == volume) return MODULA_STORAGE_BUSY;
    }
    int result = lfs2_unmount(&volume->fs);
    if (result == 0) {
        volume->mounted = false;
        volume->partition = NULL;
    }
    return result;
}

int32_t modula_storage_open(modula_storage_volume id, const char *path,
                            modula_storage_mode mode) {
    static const int flags[] = {
        [MODULA_STORAGE_READ] = LFS2_O_RDONLY,
        [MODULA_STORAGE_WRITE] = LFS2_O_WRONLY | LFS2_O_CREAT | LFS2_O_TRUNC,
        [MODULA_STORAGE_READ_WRITE] = LFS2_O_RDWR,
        [MODULA_STORAGE_APPEND] = LFS2_O_WRONLY | LFS2_O_CREAT | LFS2_O_APPEND,
    };
    storage_volume *volume = get_volume(id);
    if (!volume || !path || !*path || (unsigned)mode >= sizeof(flags) / sizeof(flags[0])) {
        return LFS2_ERR_INVAL;
    }
    if (!volume->mounted) return MODULA_STORAGE_NO_DEVICE;
    if (next_handle == INT32_MAX) return MODULA_STORAGE_TOO_MANY_FILES;
    for (unsigned i = 0; i < MODULA_STORAGE_MAX_FILES; ++i) {
        storage_file *slot = &files[i];
        if (slot->handle) continue;
        slot->config = (struct lfs2_file_config){.buffer = slot->buffer};
        int result = lfs2_file_opencfg(&volume->fs, &slot->file, path, flags[mode], &slot->config);
        if (result < 0) return result;
        slot->volume = volume;
        slot->flags = flags[mode];
        slot->handle = next_handle++;
        return slot->handle;
    }
    return MODULA_STORAGE_TOO_MANY_FILES;
}

int32_t modula_storage_read(int32_t handle, void *buffer, uint32_t size) {
    storage_file *slot = get_file(handle);
    if (!slot || !(slot->flags & LFS2_O_RDONLY)) return LFS2_ERR_BADF;
    if ((!buffer && size) || size > INT32_MAX) return LFS2_ERR_INVAL;
    if (size == 0) return 0;
    return lfs2_file_read(&slot->volume->fs, &slot->file, buffer, size);
}

int32_t modula_storage_write(int32_t handle, const void *buffer, uint32_t size) {
    storage_file *slot = get_file(handle);
    if (!slot || !(slot->flags & LFS2_O_WRONLY)) return LFS2_ERR_BADF;
    if ((!buffer && size) || size > INT32_MAX) return LFS2_ERR_INVAL;
    if (size == 0) return 0;
    return lfs2_file_write(&slot->volume->fs, &slot->file, buffer, size);
}

int32_t modula_storage_seek(int32_t handle, int32_t offset, modula_storage_origin origin) {
    storage_file *slot = get_file(handle);
    if (!slot) return LFS2_ERR_BADF;
    lfs2_t *fs = &slot->volume->fs;
    int32_t base = 0;
    switch (origin) {
        case MODULA_STORAGE_SEEK_SET: break;
        case MODULA_STORAGE_SEEK_CUR: base = lfs2_file_tell(fs, &slot->file); break;
        case MODULA_STORAGE_SEEK_END: base = lfs2_file_size(fs, &slot->file); break;
        default: return LFS2_ERR_INVAL;
    }
    if (base < 0) return base;
    int64_t position = (int64_t)base + offset;
    if (position < 0 || position > INT32_MAX) return LFS2_ERR_INVAL;
    return lfs2_file_seek(fs, &slot->file, (int32_t)position, LFS2_SEEK_SET);
}

int modula_storage_sync(int32_t handle) {
    storage_file *slot = get_file(handle);
    if (!slot) return LFS2_ERR_BADF;
    return lfs2_file_sync(&slot->volume->fs, &slot->file);
}

int modula_storage_close(int32_t handle) {
    storage_file *slot = get_file(handle);
    if (!slot) return LFS2_ERR_BADF;
    int result = lfs2_file_close(&slot->volume->fs, &slot->file);
    slot->handle = 0;
    slot->volume = NULL;
    return result;
}

int modula_storage_mkdir(modula_storage_volume id, const char *path) {
    storage_volume *volume = get_volume(id);
    if (!volume || !path || !*path) return LFS2_ERR_INVAL;
    if (!volume->mounted) return MODULA_STORAGE_NO_DEVICE;
    return lfs2_mkdir(&volume->fs, path);
}

int modula_storage_remove(modula_storage_volume id, const char *path) {
    storage_volume *volume = get_volume(id);
    if (!volume || !path || !*path) return LFS2_ERR_INVAL;
    if (!volume->mounted) return MODULA_STORAGE_NO_DEVICE;
    return lfs2_remove(&volume->fs, path);
}


static preset_result read_preset(const char *name, uint8_t *data, size_t capacity, size_t *length) {
    int fd = modula_storage_open(MODULA_STORAGE_USER, name, MODULA_STORAGE_READ);
    if (fd < 0) return fd == LFS2_ERR_NOENT ? PRESET_EMPTY : PRESET_IO;
    int n = modula_storage_read(fd, data, capacity);
    if (modula_storage_close(fd) || n < 0) return PRESET_IO;
    *length = (size_t)n;
    return PRESET_OK;
}

#ifdef MODULA_PLAY_WRITES
#include <string.h>
#include "../shared/modula/record.h"
#include "../shared/modula/noju_presets.h"
#include "../shared/modula/midi_settings.h"

// A vacant catalog slot can still collide with a file in the inactive copy.
// Fail closed on unknown bytes, including a pre-existing temporary file.
static bool compatible_target(const char *name, const uint8_t *data, size_t length) {
#ifdef MODULA_PRODUCT
    /* Private, fixed names from the serialized maintenance owner. Preserve
     * any unknown pre-existing file instead of replacing it. */
    if (!strncmp(name,"mx-",3) || !strncmp(name,"ms-",3)) {
        uint8_t prefix[8]={0};
        size_t n=0;
        preset_result r=read_preset(name,prefix,sizeof(prefix),&n);
        if (r==PRESET_EMPTY) return true;
        if (r!=PRESET_OK || n<4 || length<4) return false;
        if (!strcmp(name,"mx-last")) return !memcmp(prefix,"MXL1",4) && !memcmp(data,"MXL1",4);
        if (!strncmp(name,"ms-",3)) return n==8 && length>=8 && !memcmp(prefix,data,8);
        return (!memcmp(prefix,"MXR1",4) || !memcmp(prefix,"MX00",4)) &&
               (!memcmp(data,"MXR1",4) || !memcmp(data,"MX00",4));
    }
#endif
    if (!strcmp(name, MIDI_SETTINGS_FILE)) {
        midi_settings existing;
        preset_store reader = {.read = read_preset};
        preset_result result = midi_settings_load(&reader, &existing);
        return result == PRESET_EMPTY || (result == PRESET_OK && !existing.id[0]);
    }
    uint8_t old[12 + PRESET_MAX + 4 + 1], check[4];
    size_t n = 0;
    preset_result result = read_preset(name, old, sizeof(old), &n);
    if (result == PRESET_EMPTY) return true;
    if (result != PRESET_OK || n < 16 || n >= sizeof(old) || n != 16u + old[11] ||
        length < 16 || memcmp(old, data, 8)) return false;
    record_put32(check, record_checksum(old, n - 4));
    if (memcmp(old + n - 4, check, 4)) return false;
    if (!memcmp(old + 8, data + 8, 4)) return true;
    // Explicit Save can rotate onto a checksummed earlier NOJU copy.
    // Never authorize a catalog change or an unknown schema by size alone.
    uint8_t identity[4];
    record_put32(identity, NOJU_BANK_ID);
    return !memcmp(old, "MP\1", 3) && old[3] < PRESET_COUNT && !memcmp(old + 4, identity, 4) &&
           length == 16 + NOJU_V3_SIZE && data[8] == 3 && !data[9] &&
           data[10] == NOJU_V3_SIZE && data[11] == NOJU_V3_SIZE &&
           !old[9] && old[10] == old[11] &&
           ((old[8] == 1 && old[10] == NOJU_V1_SIZE) || (old[8] == 2 && old[10] == NOJU_V2_SIZE));
}
#endif

static bool replace_preset(const char *name, const uint8_t *data, size_t length) {
    const char *temp = "modula-preset.tmp";
#ifdef MODULA_PLAY_WRITES
    struct lfs2_info info;
    if (lfs2_stat(&get_volume(MODULA_STORAGE_USER)->fs, temp, &info) != LFS2_ERR_NOENT ||
        !compatible_target(name, data, length)) return false;
#endif
    int fd = modula_storage_open(MODULA_STORAGE_USER, temp, MODULA_STORAGE_WRITE);
    if (fd < 0) return false;
    bool ok = modula_storage_write(fd, data, length) == (int32_t)length && !modula_storage_sync(fd);
    bool committed = !modula_storage_close(fd) && ok &&
                     !lfs2_rename(&get_volume(MODULA_STORAGE_USER)->fs, temp, name);
#ifdef MODULA_PLAY_WRITES
    if (!committed) lfs2_remove(&get_volume(MODULA_STORAGE_USER)->fs, temp);
#endif
    return committed;
}

const preset_store native_preset_store = {read_preset, replace_preset};
