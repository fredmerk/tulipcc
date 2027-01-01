/* SPDX-License-Identifier: MIT */
#include "r11_loader.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include <string.h>

#include "image.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static bool owner(void) {
    return xPortGetCoreID() == 0 && xTaskGetCoreID(NULL) == 0;
}

bool modula_r11_open(modula_r11_image *out, const unsigned char *src, size_t size, size_t offset)
{
    mx_header h;
    if (!out || out->allocation || out->data || !owner() ||
        !mx_validate(&h, src, size, offset)) return false;
    void *ram = NULL;
    if (h.init + h.zero) {
        ram = heap_caps_aligned_alloc(16, h.init + h.zero, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!ram) return false;
    }
    /* IDF may prepend a DRAM alias word to an EXEC block. Preserve that
     * original pointer for free and align the linked image inside it. */
    void *allocation = heap_caps_malloc(h.code + 16,
        MALLOC_CAP_INTERNAL | MALLOC_CAP_EXEC | MALLOC_CAP_32BIT);
    if (!allocation || !esp_ptr_executable(allocation)) {
        heap_caps_free(allocation);
        heap_caps_free(ram);
        return false;
    }
    uintptr_t base = ((uintptr_t)allocation + 15u) & ~(uintptr_t)15;
    mx_copy(&h, src, (volatile uint32_t *)base, ram, base, (uintptr_t)ram);
    __asm__ volatile("memw; isync" ::: "memory");
    out->entry = (modula_entry_v1)(base + offset);
    out->allocation = allocation;
    out->data = ram;
    return true;
}

bool modula_r11_close(modula_r11_image *image)
{
    /* Only after STOP and confirmed quiescence on both cores. */
    if (!image || !image->allocation || !owner()) return false;
    heap_caps_free(image->data);
    heap_caps_free(image->allocation);
    *image = (modula_r11_image){0};
    return true;
}
