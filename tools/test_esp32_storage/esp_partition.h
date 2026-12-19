/* SPDX-License-Identifier: MIT */
#ifndef TEST_ESP_PARTITION_H
#define TEST_ESP_PARTITION_H

#include <stddef.h>
#include <stdint.h>

/* Only the ESP-IDF partition API surface used by native_storage.c.
 * The test implements it against disposable, in-memory NOR images. */
typedef int esp_err_t;
enum { ESP_OK = 0, ESP_FAIL = -1, ESP_PARTITION_TYPE_DATA = 1,
       ESP_PARTITION_SUBTYPE_DATA_FAT = 0x81 };
typedef struct {
    uint32_t address;
    uint32_t size;
    uint32_t erase_size;
    char label[17];
} esp_partition_t;

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *label);
esp_err_t esp_partition_read(const esp_partition_t *partition, size_t offset,
                            void *buffer, size_t size);
esp_err_t esp_partition_write(const esp_partition_t *partition, size_t offset,
                             const void *buffer, size_t size);
esp_err_t esp_partition_erase_range(const esp_partition_t *partition, size_t offset,
                                   size_t size);

#endif
