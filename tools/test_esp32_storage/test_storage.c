/* SPDX-License-Identifier: MIT */
#include "esp_partition.h"
#include "native_storage.h"
#include "lfs2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BLOCK_SIZE = 4096, VOLUME_COUNT = 2 };

typedef struct {
    esp_partition_t partition;
    uint8_t *bytes;
    bool missing;
    bool fail_read;
    bool fail_write;
    unsigned write_calls;
    unsigned erase_calls;
} image;

static image images[VOLUME_COUNT] = {
    {.partition = {0x730000, 0x300000, BLOCK_SIZE, "system"}},
    {.partition = {0xa30000, 0x1230000, BLOCK_SIZE, "vfs"}},
};

static image *get_image(const esp_partition_t *partition) {
    for (unsigned i = 0; i < VOLUME_COUNT; ++i) {
        if (&images[i].partition == partition) return &images[i];
    }
    abort();
}

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *label) {
    assert(type == ESP_PARTITION_TYPE_DATA && subtype == ESP_PARTITION_SUBTYPE_DATA_FAT);
    for (unsigned i = 0; i < VOLUME_COUNT; ++i) {
        if (!images[i].missing && strcmp(images[i].partition.label, label) == 0) {
            return &images[i].partition;
        }
    }
    return NULL;
}

esp_err_t esp_partition_read(const esp_partition_t *partition, size_t offset,
                            void *buffer, size_t size) {
    image *img = get_image(partition);
    assert(offset <= partition->size && size <= partition->size - offset);
    assert(offset % 32 == 0 && size % 32 == 0);
    if (img->fail_read) return ESP_FAIL;
    memcpy(buffer, img->bytes + offset, size);
    return ESP_OK;
}

esp_err_t esp_partition_write(const esp_partition_t *partition, size_t offset,
                             const void *buffer, size_t size) {
    image *img = get_image(partition);
    assert(offset <= partition->size && size <= partition->size - offset);
    assert(offset % 32 == 0 && size % 32 == 0);
    ++img->write_calls;
    if (img->fail_write) return ESP_FAIL;
    const uint8_t *data = buffer;
    for (size_t i = 0; i < size; ++i) {
        // NOR programming can clear bits but only an erase can set them.
        assert((img->bytes[offset + i] & data[i]) == data[i]);
        img->bytes[offset + i] = data[i];
    }
    return ESP_OK;
}

esp_err_t esp_partition_erase_range(const esp_partition_t *partition, size_t offset,
                                   size_t size) {
    image *img = get_image(partition);
    assert(offset % BLOCK_SIZE == 0 && size == BLOCK_SIZE);
    assert(offset <= partition->size && size <= partition->size - offset);
    ++img->erase_calls;
    if (img->fail_write) return ESP_FAIL;
    memset(img->bytes + offset, 0xff, size);
    return ESP_OK;
}

/* Independent direct-LittleFS fixture writer and reader. Images use the
 * generator's actual partition geometry and v2.0 disk version, or v2.1 for
 * already-written media. No production mount API is used for formatting. */
static int fixture_read(const struct lfs2_config *c, lfs2_block_t block,
                        lfs2_off_t off, void *buffer, lfs2_size_t size) {
    return esp_partition_read(c->context, block * BLOCK_SIZE + off, buffer, size);
}
static int fixture_prog(const struct lfs2_config *c, lfs2_block_t block,
                        lfs2_off_t off, const void *buffer, lfs2_size_t size) {
    return esp_partition_write(c->context, block * BLOCK_SIZE + off, buffer, size);
}
static int fixture_erase(const struct lfs2_config *c, lfs2_block_t block) {
    return esp_partition_erase_range(c->context, block * BLOCK_SIZE, BLOCK_SIZE);
}
static int fixture_sync(const struct lfs2_config *c) {
    (void)c;
    return 0;
}

static const char fixture_text[] = "# Existing boot or system file\n";
static uint8_t fixture_read_buffer[128], fixture_prog_buffer[128];
static _Alignas(4) uint8_t fixture_lookahead[32];

static struct lfs2_config fixture_config(image *img, uint32_t version) {
    return (struct lfs2_config) {
        .context = &img->partition,
        .read = fixture_read, .prog = fixture_prog, .erase = fixture_erase, .sync = fixture_sync,
        .read_size = 32, .prog_size = 32, .block_size = BLOCK_SIZE,
        .block_count = img->partition.size / BLOCK_SIZE, .block_cycles = 100,
        .cache_size = 128, .lookahead_size = 32, .disk_version = version,
        .read_buffer = fixture_read_buffer, .prog_buffer = fixture_prog_buffer,
        .lookahead_buffer = fixture_lookahead,
    };
}

static void create_fixture(image *img, uint32_t version) {
    struct lfs2_config cfg = fixture_config(img, version);
    lfs2_t fs;
    assert(lfs2_format(&fs, &cfg) == 0);
    assert(lfs2_mount(&fs, &cfg) == 0);
    assert(lfs2_mkdir(&fs, "presets") == 0);
    uint8_t cache[128];
    const struct lfs2_file_config file_cfg = {.buffer = cache};
    lfs2_file_t file;
    assert(lfs2_file_opencfg(&fs, &file, "boot.py", LFS2_O_WRONLY | LFS2_O_CREAT,
                            &file_cfg) == 0);
    assert(lfs2_file_write(&fs, &file, fixture_text, sizeof(fixture_text)) == sizeof(fixture_text));
    assert(lfs2_file_close(&fs, &file) == 0);
    // MicroPython stores its mtime in a custom attribute. Preserve an
    // existing attribute through reads and unrelated native writes.
    const uint8_t attribute[] = {1, 2, 3, 4, 5, 6, 7, 8};
    assert(lfs2_setattr(&fs, "boot.py", 1, attribute, sizeof(attribute)) == 0);
    assert(lfs2_unmount(&fs) == 0);
}

static void verify_fixture(image *img, uint32_t version, const uint8_t *expected, size_t size) {
    // Zero disk_version is the legacy firmware's default (accept up to 2.1).
    struct lfs2_config cfg = fixture_config(img, 0);
    lfs2_t fs;
    struct lfs2_fsinfo info;
    assert(lfs2_mount(&fs, &cfg) == 0);
    assert(lfs2_fs_stat(&fs, &info) == 0);
    assert(info.disk_version == version);
    assert(info.block_size == BLOCK_SIZE && info.block_count == img->partition.size / BLOCK_SIZE);
    uint8_t attribute[8];
    const uint8_t original_attribute[] = {1, 2, 3, 4, 5, 6, 7, 8};
    assert(lfs2_getattr(&fs, "boot.py", 1, attribute, sizeof(attribute)) == sizeof(attribute));
    assert(memcmp(attribute, original_attribute, sizeof(attribute)) == 0);
    uint8_t cache[128];
    const struct lfs2_file_config file_cfg = {.buffer = cache};
    lfs2_file_t file;
    assert(lfs2_file_opencfg(&fs, &file, "boot.py", LFS2_O_RDONLY, &file_cfg) == 0);
    char boot[sizeof(fixture_text)];
    assert(lfs2_file_read(&fs, &file, boot, sizeof(boot)) == sizeof(boot));
    assert(memcmp(boot, fixture_text, sizeof(boot)) == 0);
    assert(lfs2_file_close(&fs, &file) == 0);
    assert(lfs2_file_opencfg(&fs, &file, "presets/binary", LFS2_O_RDONLY, &file_cfg) == 0);
    uint8_t *readback = malloc(size);
    assert(readback);
    assert(lfs2_file_read(&fs, &file, readback, (lfs2_size_t)size) == (int32_t)size);
    assert(memcmp(readback, expected, size) == 0);
    assert(lfs2_file_read(&fs, &file, cache, 1) == 0);
    free(readback);
    assert(lfs2_file_close(&fs, &file) == 0);
    assert(lfs2_unmount(&fs) == 0);
}

static void test_mount_failure(void) {
    image *img = &images[MODULA_STORAGE_USER];
    memset(img->bytes, 0xff, img->partition.size);
    img->write_calls = img->erase_calls = 0;
    assert(modula_storage_mount(MODULA_STORAGE_USER) < 0);
    assert(modula_storage_open(MODULA_STORAGE_USER, "x", MODULA_STORAGE_READ) == MODULA_STORAGE_NO_DEVICE);
    assert(img->write_calls == 0 && img->erase_calls == 0);
    for (size_t i = 0; i < img->partition.size; ++i) assert(img->bytes[i] == 0xff);
    memset(img->bytes, 0x35, img->partition.size);
    assert(modula_storage_mount(MODULA_STORAGE_USER) < 0);
    assert(img->write_calls == 0 && img->erase_calls == 0);
    for (size_t i = 0; i < img->partition.size; ++i) assert(img->bytes[i] == 0x35);
    img->missing = true;
    assert(modula_storage_mount(MODULA_STORAGE_USER) == MODULA_STORAGE_NO_DEVICE);
    img->missing = false;
    img->partition.address += BLOCK_SIZE;
    assert(modula_storage_mount(MODULA_STORAGE_USER) == LFS2_ERR_INVAL);
    img->partition.address -= BLOCK_SIZE;
    img->partition.size -= BLOCK_SIZE;
    assert(modula_storage_mount(MODULA_STORAGE_USER) == LFS2_ERR_INVAL);
    img->partition.size += BLOCK_SIZE;
    img->fail_read = true;
    assert(modula_storage_mount(MODULA_STORAGE_USER) == LFS2_ERR_IO);
    img->fail_read = false;
    assert(img->write_calls == 0 && img->erase_calls == 0);
    assert(modula_storage_unmount(MODULA_STORAGE_USER) == MODULA_STORAGE_NO_DEVICE);
    puts("Blank/corrupt/missing/wrong geometry/read failure mount cases passed without writes or erases");
}

static void test_files(modula_storage_volume volume, uint32_t version) {
    image *img = &images[volume];
    create_fixture(img, version);
    img->write_calls = img->erase_calls = 0;
    img->fail_read = true;
    assert(modula_storage_mount(volume) == LFS2_ERR_IO);
    img->fail_read = false;
    assert(img->write_calls == 0 && img->erase_calls == 0);
    assert(modula_storage_mount(volume) == 0);
    assert(img->write_calls == 0 && img->erase_calls == 0);
    assert(modula_storage_mount(volume) == MODULA_STORAGE_BUSY);
    assert(modula_storage_open(volume, "missing", MODULA_STORAGE_READ) == LFS2_ERR_NOENT);
    int32_t handle = modula_storage_open(volume, "boot.py", MODULA_STORAGE_READ);
    assert(handle > 0);
    char buffer[sizeof(fixture_text)];
    assert(modula_storage_read(handle, buffer, sizeof(buffer)) == sizeof(buffer));
    assert(memcmp(buffer, fixture_text, sizeof(buffer)) == 0);
    assert(modula_storage_read(handle, buffer, 1) == 0);
    assert(modula_storage_write(handle, buffer, 1) == LFS2_ERR_BADF);
    assert(modula_storage_close(handle) == 0);
    assert(img->write_calls == 0 && img->erase_calls == 0);

    uint8_t payload[5001];
    for (size_t i = 0; i < sizeof(payload); ++i) payload[i] = (uint8_t)(i * 23u);
    handle = modula_storage_open(volume, "presets/binary", MODULA_STORAGE_WRITE);
    assert(handle > 0);
    assert(modula_storage_read(handle, buffer, 1) == LFS2_ERR_BADF);
    assert(modula_storage_write(handle, payload, sizeof(payload) - 1) == sizeof(payload) - 1);
    assert(modula_storage_sync(handle) == 0);
    assert(modula_storage_close(handle) == 0);
    handle = modula_storage_open(volume, "presets/binary", MODULA_STORAGE_READ_WRITE);
    assert(handle > 0);
    assert(modula_storage_seek(handle, -2, MODULA_STORAGE_SEEK_END) == 4998);
    assert(modula_storage_seek(handle, INT32_MAX, MODULA_STORAGE_SEEK_CUR) == LFS2_ERR_INVAL);
    assert(modula_storage_seek(handle, -4999, MODULA_STORAGE_SEEK_CUR) == LFS2_ERR_INVAL);
    assert(modula_storage_seek(handle, -1, MODULA_STORAGE_SEEK_SET) == LFS2_ERR_INVAL);
    uint8_t change = 17;
    payload[4998] = change;
    assert(modula_storage_write(handle, &change, 1) == 1);
    assert(modula_storage_close(handle) == 0);
    handle = modula_storage_open(volume, "presets/binary", MODULA_STORAGE_APPEND);
    assert(handle > 0);
    assert(modula_storage_write(handle, payload + 5000, 1) == 1);
    assert(modula_storage_close(handle) == 0);

    int32_t handles[MODULA_STORAGE_MAX_FILES];
    for (unsigned i = 0; i < MODULA_STORAGE_MAX_FILES; ++i) {
        handles[i] = modula_storage_open(volume, "boot.py", MODULA_STORAGE_READ);
        assert(handles[i] > 0);
    }
    assert(modula_storage_open(volume, "presets/no-space", MODULA_STORAGE_WRITE) == MODULA_STORAGE_TOO_MANY_FILES);
    assert(modula_storage_unmount(volume) == MODULA_STORAGE_BUSY);
    for (unsigned i = 0; i < MODULA_STORAGE_MAX_FILES; ++i) assert(modula_storage_close(handles[i]) == 0);
    assert(modula_storage_open(volume, "presets/no-space", MODULA_STORAGE_READ) == LFS2_ERR_NOENT);
    handle = modula_storage_open(volume, "boot.py", MODULA_STORAGE_READ);
    assert(handle > 0 && handle != handles[0]);
    assert(modula_storage_read(handles[0], buffer, 1) == LFS2_ERR_BADF);
    assert(modula_storage_close(handle) == 0);

    assert(modula_storage_mkdir(volume, "tmp") == 0);
    handle = modula_storage_open(volume, "tmp/error", MODULA_STORAGE_WRITE);
    assert(handle > 0);
    assert(modula_storage_write(handle, "data", 4) == 4);
    img->fail_write = true;
    assert(modula_storage_close(handle) == LFS2_ERR_IO);
    img->fail_write = false;
    assert(modula_storage_close(handle) == LFS2_ERR_BADF);
    assert(modula_storage_unmount(volume) == 0);
    verify_fixture(img, version, payload, sizeof(payload));
    assert(modula_storage_mount(volume) == 0);
    assert(modula_storage_remove(volume, "tmp/error") == 0);
    assert(modula_storage_remove(volume, "tmp") == 0);
    assert(modula_storage_open(volume, "tmp/error", MODULA_STORAGE_READ) == LFS2_ERR_NOENT);
    assert(modula_storage_unmount(volume) == 0);
    verify_fixture(img, version, payload, sizeof(payload));
    printf("%s disk version %08lx file I/O, stale/bounded handles, cleanup and remount passed\n",
           img->partition.label, (unsigned long)version);
}

int main(void) {
    for (unsigned i = 0; i < VOLUME_COUNT; ++i) {
        images[i].bytes = malloc(images[i].partition.size);
        assert(images[i].bytes);
        memset(images[i].bytes, 0xff, images[i].partition.size);
    }
    test_mount_failure();
    test_files(MODULA_STORAGE_SYSTEM, 0x00020000);
    test_files(MODULA_STORAGE_USER, 0x00020000);
    test_files(MODULA_STORAGE_USER, 0x00020001);
    // Both volumes may be mounted by the same native owner at once.
    assert(modula_storage_mount(MODULA_STORAGE_SYSTEM) == 0);
    assert(modula_storage_mount(MODULA_STORAGE_USER) == 0);
    int32_t system = modula_storage_open(MODULA_STORAGE_SYSTEM, "boot.py", MODULA_STORAGE_READ);
    int32_t user = modula_storage_open(MODULA_STORAGE_USER, "boot.py", MODULA_STORAGE_READ);
    assert(system > 0 && user > 0 && system != user);
    assert(modula_storage_close(system) == 0);
    assert(modula_storage_unmount(MODULA_STORAGE_SYSTEM) == 0);
    assert(modula_storage_unmount(MODULA_STORAGE_USER) == MODULA_STORAGE_BUSY);
    assert(modula_storage_close(user) == 0);
    assert(modula_storage_unmount(MODULA_STORAGE_USER) == 0);
    for (unsigned i = 0; i < VOLUME_COUNT; ++i) free(images[i].bytes);
    puts("Native storage tests passed");
    return 0;
}
