/* SPDX-License-Identifier: MIT */
#ifndef TULIP_VM_CALLBACKS_H
#define TULIP_VM_CALLBACKS_H

#include <stdbool.h>

#if defined(MODULA_NATIVE_LVGL)
static inline bool tulip_vm_callbacks_ready(void) {
    return false;
}
#elif defined(TULIP_WINDOWS_PORT) || (defined(ESP_PLATFORM) && defined(TULIP))
#include <stdatomic.h>

extern atomic_uint tulip_vm_callbacks_enabled;

static inline bool tulip_vm_callbacks_ready(void) {
    return atomic_load_explicit(&tulip_vm_callbacks_enabled, memory_order_acquire);
}

static inline void tulip_vm_callbacks_enable(bool enabled) {
    atomic_store_explicit(&tulip_vm_callbacks_enabled, enabled, memory_order_release);
}
#else
static inline bool tulip_vm_callbacks_ready(void) {
    return true;
}
#endif

#endif
