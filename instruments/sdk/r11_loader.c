/* SPDX-License-Identifier: MIT */
#include "r11_loader.h"
#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include <string.h>

enum { R11_CODE_MAX = 16 * 1024 };

bool modula_r11_open(modula_r11_image *out, const unsigned char *code, size_t size, size_t offset)
{
    if (!out || out->allocation || !code || size < 4 || size > R11_CODE_MAX ||
        size % 4 || offset % 4 || offset > size - 4)
        return false;
    void *allocation = heap_caps_aligned_alloc(4, size, MALLOC_CAP_EXEC | MALLOC_CAP_32BIT);
    if (!allocation) return false;
    if (!esp_ptr_executable(allocation)) {
        heap_caps_free(allocation);
        return false;
    }

    /* IRAM may permit word access only. Copy from arbitrary byte alignment
     * using a normal temporary. The executable allocation is internal IRAM. */
    volatile uint32_t *words = allocation;
    for (size_t index = 0; index < size / 4; index++) {
        uint32_t word;
        memcpy(&word, code + index * 4, sizeof(word));
        words[index] = word;
    }
    __asm__ volatile("memw; isync" ::: "memory");
    out->entry = (modula_entry_v1)((uintptr_t)allocation + offset);
    out->allocation = allocation;
    return true;
}

bool modula_r11_close(modula_r11_image *image)
{
    /* Only after STOP and confirmed quiescence on both cores. */
    if (!image || !image->allocation) return false;
    heap_caps_free(image->allocation);
    *image = (modula_r11_image){0};
    return true;
}
