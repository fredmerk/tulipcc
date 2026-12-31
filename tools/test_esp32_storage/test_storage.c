/* SPDX-License-Identifier: MIT */
#include "esp_partition.h"
#include "native_storage.h"
#include "../../tulip/shared/modula/preset.h"
extern const preset_store native_preset_store;
#include "lfs2.h"
#include <assert.h>
#ifdef NDEBUG
#error "Host storage fixtures require assertions"
#endif
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef MODULA_TEST_AMY_STORAGE
#include "native_amy_storage.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <errno.h>
#endif

enum { BLOCK_SIZE = 4096, VOLUME_COUNT = 2 };

typedef struct {
    esp_partition_t partition;
    uint8_t *bytes;
    bool missing;
    bool fail_read;
    bool fail_write;
    unsigned read_calls;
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
    ++img->read_calls;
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

#ifdef MODULA_TEST_AMY_STORAGE
// Simulate the existing FreeRTOS task identity and ISR check. No real tasks
// or concurrent filesystem access are created by the host harness.
static int control_task, other_task;
static TaskHandle_t current_task;
static bool in_isr;

BaseType_t xPortInIsrContext(void) {
    return in_isr;
}

TaskHandle_t xTaskGetCurrentTaskHandle(void) {
    assert(!in_isr);
    return current_task;
}

static void unrelated_hook(const char *code) {
    (void)code;
    abort();
}

static void test_amy_storage(void) {
    amy_config_t config = {0};
    config.amy_external_exec_hook = unrelated_hook;
    assert(modula_amy_storage_register(NULL) == -EINVAL);
    assert(modula_amy_storage_register(&config) == -EPERM);
    current_task = &control_task;
    in_isr = true;
    assert(modula_amy_storage_register(&config) == -EPERM);
    assert(config.amy_external_fopen_hook == NULL);
    in_isr = false;
    assert(modula_amy_storage_register(&config) == 0);
    assert(config.amy_external_exec_hook == unrelated_hook);
    assert(config.amy_external_file_transfer_done_hook == NULL);
    assert(config.amy_external_fopen_hook("/user/boot.py", "rb") == HANDLE_INVALID);
    assert(modula_amy_storage_last_error() == MODULA_STORAGE_NO_DEVICE);
    assert(modula_storage_mount(MODULA_STORAGE_SYSTEM) == 0);
    assert(modula_storage_mount(MODULA_STORAGE_USER) == 0);

    // The system and user partitions can hold different files at the same
    // relative path. Relative paths use the boot-time /user root.
    uint8_t sys_byte = 'S', user_byte = 'U', data[8];
    uint32_t handle = config.amy_external_fopen_hook("/sys/hook-route", "wb");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fwrite_hook(handle, &sys_byte, 1) == 1);
    config.amy_external_fclose_hook(handle);
    assert(modula_amy_storage_last_error() == 0);
    handle = config.amy_external_fopen_hook("/user/hook-route", "w");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fwrite_hook(handle, &user_byte, 1) == 1);
    config.amy_external_fclose_hook(handle);
    assert(modula_amy_storage_last_error() == 0);
    handle = config.amy_external_fopen_hook("/sys/hook-route", "r");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fread_hook(handle, data, sizeof(data)) == 1 && data[0] == sys_byte);
    config.amy_external_fclose_hook(handle);
    handle = config.amy_external_fopen_hook("./hook-route", "rb");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fread_hook(handle, data, sizeof(data)) == 1 && data[0] == user_byte);
    assert(config.amy_external_fread_hook(handle, data, 1) == 0);
    assert(modula_amy_storage_last_error() == 0);
    config.amy_external_fclose_hook(handle);
    assert(config.amy_external_fopen_hook("/user/missing", "rb") == HANDLE_INVALID);
    assert(modula_amy_storage_last_error() == LFS2_ERR_NOENT);
    assert(config.amy_external_fopen_hook("/sys-other/hook-route", "r") == HANDLE_INVALID);
    assert(modula_amy_storage_last_error() == LFS2_ERR_INVAL);
    assert(config.amy_external_fopen_hook("/user/../sys/hook-route", "r") == HANDLE_INVALID);
    assert(config.amy_external_fopen_hook("../sys/hook-route", "r") == HANDLE_INVALID);
    assert(config.amy_external_fopen_hook("/user/", "r") == HANDLE_INVALID);
    assert(config.amy_external_fopen_hook(NULL, "r") == HANDLE_INVALID);
    assert(config.amy_external_fopen_hook("hook-route", "w+") == HANDLE_INVALID);
    assert(config.amy_external_fopen_hook("hook-route", NULL) == HANDLE_INVALID);
    assert(modula_amy_storage_last_error() == LFS2_ERR_INVAL);

    uint8_t payload[] = {0, 1, 2, 3, 4, 5};
    handle = config.amy_external_fopen_hook("/user/presets/hook", "wb");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fwrite_hook(handle, payload, sizeof(payload)) == sizeof(payload));
    assert(config.amy_external_fread_hook(handle, data, 1) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_BADF);
    config.amy_external_fclose_hook(handle);
    handle = config.amy_external_fopen_hook("presets/hook", "ab");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fwrite_hook(handle, &user_byte, 1) == 1);
    config.amy_external_fclose_hook(handle);
    handle = config.amy_external_fopen_hook("/user/presets/hook", "rb+");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fread_hook(handle, data, sizeof(data)) == 7);
    assert(memcmp(data, payload, sizeof(payload)) == 0 && data[6] == user_byte);
    assert(config.amy_external_fread_hook(handle, data, 1) == 0);
    assert(modula_amy_storage_last_error() == 0);
    config.amy_external_fseek_hook(handle, 2);
    assert(modula_amy_storage_last_error() == 0);
    assert(config.amy_external_fread_hook(handle, data, 2) == 2 && data[0] == 2 && data[1] == 3);
    config.amy_external_fseek_hook(handle, UINT32_MAX);
    assert(modula_amy_storage_last_error() == LFS2_ERR_INVAL);
    assert(config.amy_external_fread_hook(handle, data, 1) == 1 && data[0] == 4);
    assert(config.amy_external_fread_hook(handle, NULL, 1) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_INVAL);
    assert(config.amy_external_fread_hook(handle, data, UINT32_MAX) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_INVAL);
    config.amy_external_fclose_hook(handle);
    assert(config.amy_external_fread_hook(handle, data, 1) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_BADF);
    assert(config.amy_external_fwrite_hook(UINT32_MAX, data, 1) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_BADF);
    config.amy_external_fseek_hook(HANDLE_INVALID, 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_BADF);
    config.amy_external_fclose_hook(UINT32_MAX);
    assert(modula_amy_storage_last_error() == LFS2_ERR_BADF);

    // Direct storage handles and AMY handles share the same eight slots.
    int32_t handles[MODULA_STORAGE_MAX_FILES - 1];
    for (unsigned i = 0; i < MODULA_STORAGE_MAX_FILES - 1; ++i) {
        handles[i] = modula_storage_open(MODULA_STORAGE_SYSTEM, "boot.py", MODULA_STORAGE_READ);
        assert(handles[i] > 0);
    }
    handle = config.amy_external_fopen_hook("/user/boot.py", "rb");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fopen_hook("/user/boot.py", "rb") == HANDLE_INVALID);
    assert(modula_amy_storage_last_error() == MODULA_STORAGE_TOO_MANY_FILES);
    assert(modula_storage_open(MODULA_STORAGE_USER, "boot.py", MODULA_STORAGE_READ) == MODULA_STORAGE_TOO_MANY_FILES);
    config.amy_external_fclose_hook(handle);
    int32_t reused = modula_storage_open(MODULA_STORAGE_USER, "boot.py", MODULA_STORAGE_READ);
    assert(reused > 0 && (uint32_t)reused != handle);
    assert(config.amy_external_fread_hook(handle, data, 1) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_BADF);
    assert(modula_storage_close(reused) == 0);
    for (unsigned i = 0; i < MODULA_STORAGE_MAX_FILES - 1; ++i) assert(modula_storage_close(handles[i]) == 0);

    // A non-owner can neither read/write nor alter the file position or close
    // a live handle, including when its call comes from an interrupt.
    handle = config.amy_external_fopen_hook("/user/presets/hook", "r+");
    assert(handle != HANDLE_INVALID);
    config.amy_external_fseek_hook(handle, 1);
    assert(modula_amy_storage_last_error() == 0);
    image *img = &images[MODULA_STORAGE_USER];
    unsigned reads = img->read_calls, writes = img->write_calls, erases = img->erase_calls;
    current_task = &other_task;
    amy_config_t other = {0};
    assert(modula_amy_storage_register(&other) == -EPERM && other.amy_external_fopen_hook == NULL);
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        assert(config.amy_external_fopen_hook("/user/no-touch", "wb") == HANDLE_INVALID);
        assert(config.amy_external_fread_hook(handle, data, 1) == 0);
        assert(config.amy_external_fwrite_hook(handle, &user_byte, 1) == 0);
        config.amy_external_fseek_hook(handle, 0);
        config.amy_external_fclose_hook(handle);
        assert(modula_amy_storage_last_error() == -EPERM);
        assert(img->read_calls == reads && img->write_calls == writes && img->erase_calls == erases);
        current_task = &control_task;
        in_isr = true;
    }
    in_isr = false;
    assert(modula_amy_storage_last_error() == 0);
    assert(config.amy_external_fread_hook(handle, data, 1) == 1 && data[0] == 1);
    config.amy_external_fclose_hook(handle);
    assert(config.amy_external_fopen_hook("/user/no-touch", "rb") == HANDLE_INVALID);
    assert(modula_amy_storage_last_error() == LFS2_ERR_NOENT);

    handle = config.amy_external_fopen_hook("/user/presets/binary", "rb");
    assert(handle != HANDLE_INVALID);
    img->fail_read = true;
    assert(config.amy_external_fread_hook(handle, data, sizeof(data)) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_IO);
    img->fail_read = false;
    config.amy_external_fclose_hook(handle);
    handle = config.amy_external_fopen_hook("/user/presets/write-error", "wb");
    assert(handle != HANDLE_INVALID);
    uint8_t large[512] = {0};
    img->fail_write = true;
    assert(config.amy_external_fwrite_hook(handle, large, sizeof(large)) == 0);
    assert(modula_amy_storage_last_error() == LFS2_ERR_IO);
    img->fail_write = false;
    config.amy_external_fclose_hook(handle);
    handle = config.amy_external_fopen_hook("/user/presets/close-error", "wb");
    assert(handle != HANDLE_INVALID);
    assert(config.amy_external_fwrite_hook(handle, payload, sizeof(payload)) == sizeof(payload));
    img->fail_write = true;
    config.amy_external_fclose_hook(handle);
    assert(modula_amy_storage_last_error() == LFS2_ERR_IO);
    img->fail_write = false;
    config.amy_external_fclose_hook(handle);
    assert(modula_amy_storage_last_error() == LFS2_ERR_BADF);
    assert(modula_storage_unmount(MODULA_STORAGE_SYSTEM) == 0);
    assert(modula_storage_unmount(MODULA_STORAGE_USER) == 0);
    puts("AMY hooks: paths, modes, short reads, EOF, seek, shared handles, task ownership and I/O failures passed");
}
#endif

#ifdef MODULA_PLAY_WRITES
#include "../../tulip/shared/modula/midi_settings.h"
#include "../../tulip/shared/modula/record.h"

static void protect(const char *name, const char *target, const uint8_t *record, size_t length) {
    uint8_t bytes[32];
    size_t n;
    int fd = modula_storage_open(MODULA_STORAGE_USER, name, MODULA_STORAGE_WRITE);
    assert(fd > 0 && modula_storage_write(fd, "foreign", 7) == 7 && !modula_storage_close(fd));
    assert(!native_preset_store.replace(target, record, length));
    assert(native_preset_store.read(name, bytes, sizeof(bytes), &n) == PRESET_OK);
    assert(n == 7 && !memcmp(bytes, "foreign", 7));
}
#endif

static void test_preset_storage(void) {
    const char *name = "p4e4f4a55-128";
    uint8_t record[80] = {1}, bytes[81];
    size_t n;
    assert(modula_storage_mount(MODULA_STORAGE_USER) == 0);
    assert(native_preset_store.read(name, bytes, sizeof(bytes), &n) == PRESET_EMPTY);
#ifdef MODULA_PLAY_WRITES
    record[11] = sizeof(record) - 16;
    record_put32(record + sizeof(record) - 4, record_checksum(record, sizeof(record) - 4));
    assert(native_preset_store.replace(name, record, sizeof(record)));
    record[12] = 2;
    record_put32(record + sizeof(record) - 4, record_checksum(record, sizeof(record) - 4));
#else
    assert(native_preset_store.replace(name, record, sizeof(record)));
    record[0] = 2;
#endif
    assert(native_preset_store.replace(name, record, sizeof(record)));
    images[MODULA_STORAGE_USER].fail_write = true;
#ifndef MODULA_PLAY_WRITES
    record[0] = 3;
#endif
    assert(!native_preset_store.replace(name, record, sizeof(record)));
    images[MODULA_STORAGE_USER].fail_write = false;
    assert(modula_storage_unmount(MODULA_STORAGE_USER) == 0);
    assert(modula_storage_mount(MODULA_STORAGE_USER) == 0);
    assert(native_preset_store.read(name, bytes, sizeof(bytes), &n) == PRESET_OK);
#ifdef MODULA_PLAY_WRITES
    assert(n == sizeof(record) && bytes[12] == 2);
    midi_settings saved = {.channel = 16}, restored;
    assert(midi_settings_write(&native_preset_store, &saved));
    assert(midi_settings_load(&native_preset_store, &restored) == PRESET_OK && restored.channel == 16);
    assert(restored.r11_source == MIDI_R11_DEFAULT);
    saved.r11_source = MIDI_R11_USB;
    assert(midi_settings_write(&native_preset_store, &saved));
    assert(modula_storage_unmount(MODULA_STORAGE_USER) == 0);
    assert(modula_storage_mount(MODULA_STORAGE_USER) == 0);
    assert(midi_settings_load(&native_preset_store, &restored) == PRESET_OK &&
           restored.r11_source == MIDI_R11_USB && restored.channel == 16);
    midi_preferences p = {.current = restored, .pending = true};
    assert(midi_preferences_stage(&p));
    p.current.r11_source = MIDI_R11_UNASSIGNED;
    p.pending = p.ok = true;
    midi_preferences_complete(&p);
    assert(p.pending);
    saved.r11_source = 99;
    assert(!midi_settings_write(&native_preset_store, &saved));
    saved.id[0] = 'W';
    strcpy(saved.label, "WinMM");
    saved.r11_source = MIDI_R11_TRS;
    assert(!midi_settings_write(&native_preset_store, &saved));
    saved.r11_source = MIDI_R11_DEFAULT;
    assert(midi_settings_write(&native_preset_store, &saved));
    assert(!midi_settings_write(&native_preset_store, &restored));
    assert(midi_settings_load(&native_preset_store, &restored) == PRESET_OK && restored.id[0] == 'W');
    for (unsigned version = 1; version <= 2; ++version) {
        const char *slot = version == 1 ? "p4e4f4a55-002" : "p4e4f4a55-003";
        uint8_t copy[81] = {'M','P',1,version+1,0x55,0x4a,0x4f,0x4e,version,0};
        copy[10] = copy[11] = version == 1 ? 52 : 64;
        size_t size = 16 + copy[10];
        record_put32(copy + size - 4, record_checksum(copy, size - 4));
        assert(native_preset_store.replace(slot, copy, size));
        copy[8] = 4;
        copy[10] = copy[11] = 65;
        record_put32(copy + 77, record_checksum(copy, 77));
        assert(!native_preset_store.replace(slot, copy, sizeof(copy)));
        copy[8] = 3;
        record_put32(copy + 77, record_checksum(copy, 77));
        assert(native_preset_store.replace(slot, copy, sizeof(copy)));
    }
    protect("p4e4f4a55-001", "p4e4f4a55-001", record, sizeof(record));
    protect("modula-preset.tmp", name, record, sizeof(record));
    puts("PASS: playable foreign file, temp and preference protection");
#else
    assert(n == sizeof(record) && bytes[0] == 2);
#endif
    assert(modula_storage_unmount(MODULA_STORAGE_USER) == 0);
    puts("PASS: LittleFS preset replacement and failed write across remount");
}

// Host only. Reload the exported bytes, then mutate only the RAM copy.
static void empty_volume(unsigned volume, bool generate) {
    image *img = &images[volume];
    const char *name = volume == MODULA_STORAGE_SYSTEM ? "system.bin" : "vfs.bin";
    size_t size = img->partition.size;
    struct lfs2_config cfg = fixture_config(img, 0x00020000);
    lfs2_t fs;
    if (generate) {
        assert(lfs2_format(&fs, &cfg) == 0);
#ifdef _WIN32
        // This host CRT does not implement the C11 exclusive fopen mode.
        int fd = _open(name, _O_BINARY | _O_WRONLY | _O_CREAT | _O_EXCL, _S_IREAD | _S_IWRITE);
        assert(fd >= 0);
        FILE *out = _fdopen(fd, "wb");
#else
        FILE *out = fopen(name, "wbx");
#endif
        assert(out && fwrite(img->bytes, 1, size, out) == size);
        assert(fclose(out) == 0);
    }
    FILE *in = fopen(name, "rb");
    assert(in && fread(img->bytes, 1, size, in) == size);
    assert(fgetc(in) == EOF && !ferror(in));
    assert(fclose(in) == 0);
    for (int pass = 0; pass < 2; ++pass) {
        cfg.disk_version = 0;
        struct lfs2_fsinfo info;
        assert(lfs2_mount(&fs, &cfg) == 0);
        assert(lfs2_fs_stat(&fs, &info) == 0 && info.disk_version == 0x00020000);
        assert(info.block_size == BLOCK_SIZE && info.block_count == size / BLOCK_SIZE);
        if (!pass) {
            lfs2_dir_t dir;
            struct lfs2_info entry;
            assert(lfs2_dir_open(&fs, &dir, "/") == 0);
            assert(lfs2_dir_read(&fs, &dir, &entry) == 1 && !strcmp(entry.name, "."));
            assert(lfs2_dir_read(&fs, &dir, &entry) == 1 && !strcmp(entry.name, ".."));
            assert(lfs2_dir_read(&fs, &dir, &entry) == 0);
            assert(lfs2_dir_close(&fs, &dir) == 0);
        }
        assert(lfs2_unmount(&fs) == 0);
        assert(modula_storage_mount(volume) == 0);
        int32_t fd = modula_storage_open(volume, "probe", pass ? MODULA_STORAGE_READ : MODULA_STORAGE_WRITE);
        assert(fd > 0);
        char byte = 0;
        if (pass) {
            assert(modula_storage_read(fd, &byte, 1) == 1 && byte == 'x');
        } else {
            assert(modula_storage_write(fd, "x", 1) == 1);
        }
        assert(modula_storage_close(fd) == 0);
        assert(modula_storage_unmount(volume) == 0);
    }
}

// Read only the two LittleFS ranges into RAM. Never run the write fixtures
// on these buffers, or print filenames and contents from a private capture.
static void check_snapshot(const char *path) {
    FILE *in = fopen(path, "rb");
    assert(in && !fseek(in, 0, SEEK_END) && ftell(in) == 0x2000000);
    for (unsigned i = 0; i < VOLUME_COUNT; ++i) {
        image *img = &images[i];
        size_t size = img->partition.size;
        img->fail_write = true;
        img->bytes = malloc(size);
        assert(img->bytes && !fseek(in, img->partition.address, SEEK_SET));
        assert(fread(img->bytes, 1, size, in) == size);
        assert(!modula_storage_mount(i));
        if (i == MODULA_STORAGE_USER) {
            uint8_t byte;
            size_t length;
            assert(native_preset_store.read("modula-preset.tmp", &byte, 1, &length) == PRESET_EMPTY);
        }
        assert(!modula_storage_unmount(i));
        assert(!img->write_calls && !img->erase_calls);
        free(img->bytes);
    }
    assert(!fclose(in));
    puts("PASS: both snapshot volumes mounted without writes, no pending preset replacement");
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--snapshot")) {
        check_snapshot(argv[2]);
        return 0;
    }
    assert(argc == 1 || (argc == 2 && (!strcmp(argv[1], "--empty") || !strcmp(argv[1], "--verify"))));
    for (unsigned i = 0; i < VOLUME_COUNT; ++i) {
        images[i].bytes = malloc(images[i].partition.size);
        assert(images[i].bytes);
        memset(images[i].bytes, 0xff, images[i].partition.size);
    }
    if (argc == 2) {
        for (unsigned i = 0; i < VOLUME_COUNT; ++i) {
            empty_volume(i, !strcmp(argv[1], "--empty"));
            free(images[i].bytes);
        }
        puts("Empty LittleFS 2.0 volumes and disposable native write/remount passed");
        return 0;
    }
    test_mount_failure();
    test_files(MODULA_STORAGE_SYSTEM, 0x00020000);
    test_files(MODULA_STORAGE_USER, 0x00020000);
    test_files(MODULA_STORAGE_USER, 0x00020001);
    test_preset_storage();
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
#ifdef MODULA_TEST_AMY_STORAGE
    test_amy_storage();
#endif
    for (unsigned i = 0; i < VOLUME_COUNT; ++i) free(images[i].bytes);
    puts("Native storage tests passed");
    return 0;
}
