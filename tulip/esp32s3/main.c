/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * Development of the code in this file was sponsored by Microbric Pty Ltd
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2016 Damien P. George
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "esp_task.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_psram.h"

#include "py/stackctrl.h"
#include "py/nlr.h"
#include "py/compile.h"
#include "py/runtime.h"
#include "py/persistentcode.h"
#include "py/repl.h"
#include "py/gc.h"
#include "py/mphal.h"
#include "shared/readline/readline.h"
#include "shared/runtime/pyexec.h"
#include "uart.h"


#include "usb.h"
#include "usb_serial_jtag.h"
#include "modmachine.h"
#include "modnetwork.h"
#include "mpthreadport.h"
#ifdef TDECK
#include "tdeck_display.h"
#include "tdeck_keyboard.h"
#endif

#include "tsequencer.h"
#include "vm_callbacks.h"


#if MICROPY_BLUETOOTH_NIMBLE
#include "extmod/modbluetooth.h"
#endif

#if MICROPY_ESPNOW
#include "modespnow.h"
#endif

// Settings for memory-mapped location of SPIRAM.
#if CONFIG_IDF_TARGET_ESP32 || CONFIG_IDF_TARGET_ESP32S2
#define IDF_TARGET_PSRAM_ADDR_START (SOC_EXTRAM_DATA_LOW)
#define IDF_TARGET_PSRAM_SIZE (SOC_EXTRAM_DATA_SIZE)
#elif CONFIG_IDF_TARGET_ESP32S3
#define IDF_TARGET_PSRAM_ADDR_START (SOC_DROM_HIGH)
#define IDF_TARGET_PSRAM_SIZE (SOC_EXTRAM_DATA_HIGH - IDF_TARGET_PSRAM_ADDR_START)
#endif

// MicroPython runs as a task under FreeRTOS
#define MP_TASK_PRIORITY        (ESP_TASK_PRIO_MIN + 1)

// Set the margin for detecting stack overflow, depending on the CPU architecture.
#if CONFIG_IDF_TARGET_ESP32C3
#define MP_TASK_STACK_LIMIT_MARGIN (2048)
#else
#define MP_TASK_STACK_LIMIT_MARGIN (1024)
#endif

#include "display.h"
#include "tasks.h"

#ifdef TULIP_DIY
#include "ft5x06_touchscreen.h"
void ft5x06_init(void);
void run_ft5x06(void *param);
#elif defined(MAKERFABS) || defined(TDECK)
#include "gt911_touchscreen.h"
#endif
#ifdef TDECK
#include "tdeck_keyboard.h"
#else
#include "usb_host.h"
#endif

TaskHandle_t display_handle;
TaskHandle_t usb_handle;
TaskHandle_t touchscreen_handle;
TaskHandle_t tulip_mp_handle;
TaskHandle_t idle_0_handle;
TaskHandle_t idle_1_handle;
TaskHandle_t sequencer_handle;

// For CPU usage
unsigned long last_task_counters[MAX_TASKS];


typedef void (*esp_alloc_failed_hook_t) (size_t size, uint32_t caps, const char * function_name);
#include "esp_heap_caps.h"

void esp_alloc_failed(size_t size, uint32_t caps, const char *function_name) {
    printf("alloc failed size %d function %s caps: ", size, function_name);
    if(caps & MALLOC_CAP_SPIRAM) printf("spiram ");
    if(caps & MALLOC_CAP_INTERNAL) printf("internal ");
    if(caps & MALLOC_CAP_32BIT) printf("32bit ");
    if(caps & MALLOC_CAP_DEFAULT) printf("default ");
    if(caps & MALLOC_CAP_IRAM_8BIT) printf("iram8bit ");
    if(caps & MALLOC_CAP_RTCRAM) printf("rtcram ");
    if(caps & MALLOC_CAP_8BIT) printf("8bit ");
    if(caps & MALLOC_CAP_EXEC) printf("exec ");
    if(caps & MALLOC_CAP_DMA) printf("dma ");
    printf("\n");
}



float compute_cpu_usage(uint8_t debug) {
    TaskStatus_t *pxTaskStatusArray;
    volatile UBaseType_t uxArraySize, x, i;

    const char* const tasks[] = {
         "IDLE0", "IDLE1", "Tmr Svc", "ipc0", "ipc1", "main", "wifi", "esp_timer", "sys_evt", "tiT",
         DISPLAY_TASK_NAME, USB_TASK_NAME, TOUCHSCREEN_TASK_NAME, TULIP_MP_TASK_NAME, 
         AMY_RENDER_TASK_NAME, AMY_FILL_BUFFER_TASK_NAME, SEQUENCER_TASK_NAME, 0
    };
    const uint8_t cores[] = {0, 1, 0, 0, 1, 0, 0, 0, 1, 0, DISPLAY_TASK_COREID, USB_TASK_COREID, TOUCHSCREEN_TASK_COREID, TULIP_MP_TASK_COREID,
        AMY_RENDER_TASK_COREID, AMY_FILL_BUFFER_TASK_COREID,  SEQUENCER_TASK_COREID};

    uxArraySize = uxTaskGetNumberOfTasks();
    pxTaskStatusArray = pvPortMalloc( uxArraySize * sizeof( TaskStatus_t ) );
    uxArraySize = uxTaskGetSystemState( pxTaskStatusArray, uxArraySize, NULL );
//15 tasks running now
//_tulip_mp_task_ _IDLE0_ _IDLE1_ _usb_task_ _tscreen_task_ _display_task_ _tiT_ _amy_fb_task_ _amy_midi_task_ _sys_evt_ _ipc1_ _ipc0_ _amy_r_task_ _esp_timer_ _Tmr Svc_ 
    if(debug) {
        printf("%d tasks running now\n", uxArraySize);
        for(x=0; x<uxArraySize; x++) { // for each task
            printf("_%s_ ", pxTaskStatusArray[x].pcTaskName);
        }
        printf("\n");
    }
    
    unsigned long counter_since_last[MAX_TASKS];
    unsigned long ulTotalRunTime_per_core[2];
    ulTotalRunTime_per_core[0] = 0;
    ulTotalRunTime_per_core[1] = 0;

    // We have to check for the names we want to track
    for(i=0;i<MAX_TASKS;i++) { // for each name
        counter_since_last[i] = 0;
        for(x=0; x<uxArraySize; x++) { // for each task
            if(tasks[i] !=0 && strlen(tasks[i])) {
                if(strcmp(pxTaskStatusArray[x].pcTaskName, tasks[i])==0) {
                    counter_since_last[i] = pxTaskStatusArray[x].ulRunTimeCounter - last_task_counters[i];
                    last_task_counters[i] = pxTaskStatusArray[x].ulRunTimeCounter;
                    ulTotalRunTime_per_core[cores[i]]= ulTotalRunTime_per_core[cores[i]] + counter_since_last[i];
                }
            }
        }
    }
    if(debug) {
        printf("------ CPU usage since last call to tulip.cpu()\n");
        for(i=0;i<MAX_TASKS;i++) {
            if(tasks[i] !=0 && strlen(tasks[i])) {
                printf("%d %-15s\t%-15ld\t\t%2.2f%%\n", cores[i], tasks[i], counter_since_last[i], ((float)counter_since_last[i])/ulTotalRunTime_per_core[cores[i]] * 100.0);
            }
        }   
    }
    vPortFree(pxTaskStatusArray);

    // Also print heap info
    if(debug){
        fprintf(stderr, "SPIRAM:\n "); fflush(stderr);
        heap_caps_print_heap_info(MALLOC_CAP_SPIRAM);

        fprintf(stderr, "INTERNAL:\n "); fflush(stderr);
        heap_caps_print_heap_info(MALLOC_CAP_INTERNAL);
    }

    unsigned long freeTime = counter_since_last[0] + counter_since_last[1]; // add IDLE0 + IDLE1 
    unsigned long ulTotalRunTime = ulTotalRunTime_per_core[0] + ulTotalRunTime_per_core[1]; // add total counts 
    return 100.0 - (((float)freeTime/(float)ulTotalRunTime) * 100.0); // return CPU usage

}


int vprintf_null(const char *format, va_list ap) {
    // do nothing: this is used as a log target during raw repl mode
    return 0;
}

static _Noreturn void restart_system(void) {
    tulip_vm_callbacks_enable(false);
    // Restart stops both cores and peripherals. Keep VM and driver state alive
    // through reset because producers can still be completing a callback.
    esp_restart();
}

static void mp_task(void *heap) {
    void *sp = esp_cpu_get_sp();
    #if MICROPY_PY_THREAD
    mp_thread_init(pxTaskGetStackStart(NULL), TULIP_MP_TASK_STACK_SIZE / sizeof(uintptr_t));
    #endif

    machine_init();
    mp_stack_set_top(sp);
    mp_stack_set_limit(TULIP_MP_TASK_STACK_SIZE - MP_TASK_STACK_LIMIT_MARGIN);

    gc_init(heap, (uint8_t *)heap + MP_TASK_HEAP_SIZE);
    mp_init();

    // Console receive interrupts can schedule a VM keyboard interrupt.
    #if CONFIG_USB_ENABLED
    usb_init();
    #elif CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    #ifdef TDECK
    fprintf(stderr, "init jtag\n");
    usb_serial_jtag_init();
    #endif
    #endif

    #if MICROPY_HW_ENABLE_UART_REPL
    fprintf(stderr, "init uart repl\n");
    uart_stdout_init();
    #endif
    mp_obj_list_append(mp_sys_path, MP_OBJ_NEW_QSTR(MP_QSTR__slash_lib));

    readline_init0();

    setup_lvgl(); // LVGL allocates from the MicroPython heap.
    tsequencer_init();
    
    MP_STATE_PORT(native_code_pointers) = MP_OBJ_NULL;
    
    // initialise peripherals
    machine_pins_init();
    #if MICROPY_PY_MACHINE_I2S
    //machine_i2s_init0();
    #endif
    
    // run boot-up scripts
    pyexec_frozen_module("_boot.py", false);
    tulip_vm_callbacks_enable(true);

    pyexec_file_if_exists("boot.py");
    
    if (pyexec_mode_kind == PYEXEC_MODE_FRIENDLY_REPL) {
            int ret = pyexec_file_if_exists("main.py");
            if (ret & PYEXEC_FORCED_EXIT) {
                goto soft_reset_exit;
        }
    }

    for (;;) {
        if (pyexec_mode_kind == PYEXEC_MODE_RAW_REPL) {
            //vprintf_like_t vprintf_log = esp_log_set_vprintf(vprintf_null);
            if (pyexec_raw_repl() != 0) {
                break;
            }
            //esp_log_set_vprintf(vprintf_log);
        } else {
            if (pyexec_friendly_repl() != 0) {
                break;
            }
        }
    }

soft_reset_exit:
    mp_hal_stdout_tx_str("MPY: soft reboot\r\n");
    fflush(stdout);
    restart_system();
}

static esp_err_t init_nvs(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase();
        if (err == ESP_OK) err = nvs_flash_init();
    }
    return err;
}

void boardctrl_startup(void) {
    ESP_ERROR_CHECK(init_nvs());
}

static void start_native_services(void) {
    MICROPY_BOARD_STARTUP();
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    idle_0_handle = xTaskGetIdleTaskHandleForCPU(0);
    idle_1_handle = xTaskGetIdleTaskHandleForCPU(1);

    #ifdef TDECK
    // Allow the powered peripherals to settle.
    gpio_config_t peri_gpio_config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << TDECK_PERI_GPIO
    };
    ESP_ERROR_CHECK(gpio_config(&peri_gpio_config));
    ESP_ERROR_CHECK(gpio_set_level(TDECK_PERI_GPIO, 1));
    delay_ms(500);
    #endif

    TaskHandle_t startup_task = xTaskGetCurrentTaskHandle();
    #ifdef TDECK
    TaskFunction_t display_task = run_tdeck_display;
    #else
    TaskFunction_t display_task = run_esp32s3_display;
    #endif
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(display_task, DISPLAY_TASK_NAME, DISPLAY_TASK_STACK_SIZE,
        startup_task, DISPLAY_TASK_PRIORITY, &display_handle, DISPLAY_TASK_COREID) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    extern int run_amy(uint8_t midi_out_pin);
    ESP_ERROR_CHECK(run_amy(MIDI_OUT_PIN) == 0 ? ESP_OK : ESP_ERR_NO_MEM);

    // USB can now deliver MIDI to AMY and input to the initialized display.
    #if !defined(TULIP4_R10_V0) && !defined(TDECK)
    if (xTaskCreatePinnedToCore(run_usb, USB_TASK_NAME, USB_TASK_STACK_SIZE,
            NULL, USB_TASK_PRIORITY, &usb_handle, USB_TASK_COREID) != pdPASS) {
        ESP_LOGE("tulip", "Unable to start USB host task");
    }
    #endif

    #if defined(TULIP_DIY) || defined(MAKERFABS) || defined(TDECK)
    #ifdef TULIP_DIY
    ft5x06_init();
    TaskFunction_t touch_task = run_ft5x06;
    #else
    TaskFunction_t touch_task = run_gt911;
    #endif
    if (xTaskCreatePinnedToCore(touch_task, TOUCHSCREEN_TASK_NAME, TOUCHSCREEN_TASK_STACK_SIZE,
            NULL, TOUCHSCREEN_TASK_PRIORITY, &touchscreen_handle, TOUCHSCREEN_TASK_COREID) != pdPASS) {
        ESP_LOGE("tulip", "Unable to start touchscreen task");
    }
    #endif
}

void app_main(void) {
    heap_caps_register_failed_alloc_callback(esp_alloc_failed);
    void *heap = heap_caps_malloc(MP_TASK_HEAP_SIZE, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    if (!heap) {
        ESP_LOGE("tulip", "Unable to allocate the MicroPython heap");
        return;
    }
    if (!display_init()) {
        heap_caps_free(heap);
        ESP_LOGE("tulip", "Unable to allocate native display buffers");
        return;
    }

    start_native_services();

    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(mp_task, TULIP_MP_TASK_NAME, TULIP_MP_TASK_STACK_SIZE,
        heap, TULIP_MP_TASK_PRIORITY, &tulip_mp_handle, TULIP_MP_TASK_COREID) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    #ifdef TDECK
    delay_ms(3000); // Allow the touchscreen to initialize its I2C bus.
    if (xTaskCreatePinnedToCore(run_tdeck_keyboard, USB_TASK_NAME, USB_TASK_STACK_SIZE,
            NULL, USB_TASK_PRIORITY, &usb_handle, USB_TASK_COREID) != pdPASS) {
        ESP_LOGE("tulip", "Unable to start T-Deck keyboard task");
    }
    #endif
}

void nlr_jump_fail(void *val) {
    printf("NLR jump failed, val=%p\n", val);
    restart_system();
}

// modussl_mbedtls uses this function but it's not enabled in ESP IDF
void mbedtls_debug_set_threshold(int threshold) {
    (void)threshold;
}

void *esp_native_code_commit(void *buf, size_t len, void *reloc) {
    len = (len + 3) & ~3;
    uint32_t *p = heap_caps_malloc(len, MALLOC_CAP_EXEC);
    if (p == NULL) {
        m_malloc_fail(len);
    }
    if (MP_STATE_PORT(native_code_pointers) == MP_OBJ_NULL) {
        MP_STATE_PORT(native_code_pointers) = mp_obj_new_list(0, NULL);
    }
    mp_obj_list_append(MP_STATE_PORT(native_code_pointers), MP_OBJ_TO_PTR(p));
    if (reloc) {
        mp_native_relocate(reloc, buf, (uintptr_t)p);
    }
    memcpy(p, buf, len);
    return p;
}

MP_REGISTER_ROOT_POINTER(mp_obj_t native_code_pointers);
