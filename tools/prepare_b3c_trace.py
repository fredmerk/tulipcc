"""Add validation-only timing probes at pinned ESP-IDF boundaries."""

from pathlib import Path
import sys

from prepare_idf_i2s import PIN, blob_id, git


def insert(source, marker, added, *, before=False):
    if source.count(marker) != 1:
        raise RuntimeError(f"Unexpected qualification trace boundary: {marker}")
    replacement = added + marker if before else marker + added
    return source.replace(marker, replacement, 1)


def checked_source(sdk, name):
    data = (sdk / name).read_bytes()
    expected = git(sdk, "rev-parse", f"{PIN}:{name}").decode().strip()
    if blob_id(data) != expected:
        data = data.replace(b"\r\n", b"\n")
    if blob_id(data) != expected:
        raise RuntimeError(f"SDK source differs from the pin: {name}")
    return data.decode()


def stage(output, name, source):
    output.mkdir(parents=True, exist_ok=True)
    data = ('#include "native_qualification_trace.h"\n' + source).encode()
    path = output / name
    if not path.exists() or path.read_bytes() != data:
        path.write_bytes(data)


def prepare(sdk, backport, output):
    if git(sdk, "rev-parse", "HEAD").decode().strip() != PIN:
        raise RuntimeError(f"B3C qualification trace requires ESP-IDF {PIN}")
    cache = checked_source(sdk, "components/esp_mm/esp_cache.c")
    cache = insert(cache, "    // Value unused if asserts are disabled\n",
                   "    #if CONFIG_ESP_MM_CACHE_MSYNC_C2M_CHUNKED_OPS\n"
                   '    #error "B3C qualification requires the pinned unchunked C2M path"\n'
                   "    #endif\n")
    start = "        esp_os_enter_critical_safe(&s_spinlock);\n        valid = cache_hal_writeback_addr(vaddr, size);\n"
    cache = insert(cache, start,
                   "        unsigned core = xPortGetCoreID();\n"
                   "        qualification_cache_lock[core] = &s_spinlock;\n", before=True)
    cache = insert(cache, "        valid = cache_hal_writeback_addr(vaddr, size);\n"
                   "        esp_os_exit_critical_safe(&s_spinlock);\n",
                   "        qualification_cache_lock[core] = NULL;\n")
    stage(output, "esp_cache.c", cache)

    port = checked_source(sdk, "components/freertos/FreeRTOS-Kernel/portable/xtensa/port.c")
    port = insert(port, "    BaseType_t xOldInterruptLevel = portSET_INTERRUPT_MASK_FROM_ISR();\n",
                  "    if (mux == qualification_cache_lock[xPortGetCoreID()]) {\n"
                  "        qualification_mask_start[xPortGetCoreID()] = esp_cpu_get_cycle_count();\n    }\n")
    port = insert(port, "            portCLEAR_INTERRUPT_MASK_FROM_ISR(port_uxOldInterruptState[coreID]);\n",
                  "            if (mux == qualification_cache_lock[coreID]) {\n"
                  "                uint32_t elapsed = esp_cpu_get_cycle_count() - qualification_mask_start[coreID];\n"
                  "                qualification_record(&qualification_mask[coreID], elapsed);\n"
                  "            }\n", before=True)
    stage(output, "port.c", port)

    i2s = (backport / "i2s_common.c").read_text(encoding="utf-8")
    start = i2s.index("static bool IRAM_ATTR i2s_dma_tx_callback(")
    end = i2s.index("\n}\n", start) + 3
    callback = insert(i2s[start:end], "{\n    i2s_chan_handle_t handle = (i2s_chan_handle_t)user_data;\n",
                      "    uint32_t now = esp_cpu_get_cycle_count();\n"
                      "    if (qualification_i2s_last_irq) {\n"
                      "        qualification_record(&qualification_i2s_irq_gap, now - qualification_i2s_last_irq);\n"
                      "    }\n    qualification_i2s_last_irq = now;\n")
    clear = "    if (handle->dma.auto_clear_after_cb) {\n"
    callback = insert(callback, clear, "        uint32_t clear_start = esp_cpu_get_cycle_count();\n")
    callback = insert(callback, "    }\n    xQueueSendFromISR(handle->msg_queue, &(finish_desc->buf), &need_yield2);",
                      "        qualification_record(&qualification_i2s_clear, esp_cpu_get_cycle_count() - clear_start);\n",
                      before=True)
    stage(output, "i2s_common.c", i2s[:start] + callback + i2s[end:])


if __name__ == "__main__":
    prepare(*(Path(arg).resolve() for arg in sys.argv[1:]))
