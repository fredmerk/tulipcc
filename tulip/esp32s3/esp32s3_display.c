#include "esp32s3_display.h"
#ifdef MODULA_NATIVE_QUALIFICATION
#include "native_qualification.h"
#endif
#ifdef MODULA_NATIVE_LVGL
#include "native_ui.h"
#endif
#ifdef MODULA_REFILL_PROBE
#include "native_display_refill.h"
#endif
#ifdef MODULA_SCANOUT_DIAGNOSTICS
#include "native_validation.h"
#endif
#ifdef MODULA_DIRECT_PSRAM
#include "esp_memory_utils.h"
#endif

esp_lcd_panel_handle_t panel_handle;
esp_lcd_rgb_panel_config_t panel_config;
esp_lcd_rgb_panel_event_callbacks_t panel_callbacks;


void set_pin(uint16_t pin, uint8_t value) {
    gpio_config_t peri_gpio_config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << pin
    };
    gpio_config(&peri_gpio_config);
    gpio_set_level(pin, value);
}

void esp32s3_display_restart() {
    esp32s3_display_stop();
    esp32s3_display_start();
}

// This gets called at vsync / frame done
static bool display_frame_done(esp_lcd_panel_handle_t panel_io, const esp_lcd_rgb_panel_event_data_t *edata, void *user_ctx)   {
    #ifdef MODULA_NATIVE_LVGL
    display_frame_done_generic();
#ifdef MODULA_SCANOUT_DIAGNOSTICS
    native_validation_scanout_event(false);
#endif
    return false;
    #else
    TaskHandle_t task_to_notify = (TaskHandle_t)user_ctx;
    BaseType_t high_task_wakeup = pdFALSE;
    display_frame_done_generic();
    vTaskNotifyGiveFromISR(task_to_notify, &high_task_wakeup);
    return high_task_wakeup;
    #endif
}

#ifdef MODULA_SCANOUT_DIAGNOSTICS
static bool IRAM_ATTR scanout_frame_buffer_event(esp_lcd_panel_handle_t panel,
        const esp_lcd_rgb_panel_event_data_t *event, void *user_ctx) {
    native_validation_scanout_event(true);
    return false;
}
#endif

void esp32s3_display_stop() {
    #ifdef TULIP_DIY
    gpio_set_level(PIN_NUM_BK_LIGHT, !BK_LIGHT_ON_LEVEL);
    #endif
    esp_lcd_panel_del(panel_handle);
}

bool IRAM_ATTR esp32s3_display_bounce_empty(esp_lcd_panel_handle_t panel_io, void *bounce_buf, int pos_px, int len_bytes, void *user_ctx) {
#ifdef MODULA_BACKGROUND_REFILL
    display_bounce_background(bounce_buf, pos_px, len_bytes);
    return false;
#else
    return display_bounce_empty(bounce_buf, pos_px, len_bytes, user_ctx);
#endif
}

#ifdef MODULA_REFILL_PROBE
static bool IRAM_ATTR timed_bounce_empty(esp_lcd_panel_handle_t panel_io, void *buffer,
                                       int pos_px, int len_bytes, void *user_ctx) {
    native_display_refill(buffer, pos_px, len_bytes, user_ctx);
    return false;
}
#endif

void esp32s3_display_start() {
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&panel_config, &panel_handle));
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &panel_callbacks, display_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
    display_brightness(brightness); 
    #ifdef TULIP_DIY
    gpio_set_level(PIN_NUM_BK_LIGHT, BK_LIGHT_ON_LEVEL);
    #endif

}

void esp_display_set_clock(uint8_t mhz) {  
        PIXEL_CLOCK_MHZ = mhz;
        esp_lcd_rgb_panel_set_pclk(panel_handle, mhz*1000*1000);
}






static esp_err_t display_pwm_setup(void) {
    ledc_timer_config_t ledc_timer = {
        .speed_mode       = LEDC_LOW_SPEED_MODE,
        .timer_num        = LEDC_TIMER_1,
        .duty_resolution  = LEDC_TIMER_13_BIT,
        .freq_hz          = 300,  // Set output frequency at 300Hz
        .clk_cfg          = LEDC_AUTO_CLK
    };
    esp_err_t result = ledc_timer_config(&ledc_timer);
    if (result != ESP_OK) return result;

    // Prepare and then apply the LEDC PWM channel configuration
    ledc_channel_config_t ledc_channel = {
        .speed_mode     = LEDC_LOW_SPEED_MODE,
        .channel        = LEDC_CHANNEL_1,
        .timer_sel      = LEDC_TIMER_1,
        .intr_type      = LEDC_INTR_DISABLE,
        .gpio_num       = PIN_NUM_BK_PWM,
        .duty           = 4095, // Set duty to 50%
        .hpoint         = 0
    };
    return ledc_channel_config(&ledc_channel);
}


void display_brightness(uint8_t amount) {
    if(amount > 9) amount = 9;
    brightness = amount;
    uint16_t duty = brightness == 0 ? (1 << 13) : (9-brightness)*1000;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1) ;
}


#ifndef MODULA_NATIVE_LVGL
extern int64_t bounce_time;
extern uint32_t bounce_count ;
#endif

static void configure_panel(void) {
    panel_handle = NULL;
    panel_config.data_width = BYTES_PER_PIXEL*8; 
    panel_config.psram_trans_align = 64;
    panel_config.clk_src = LCD_CLK_SRC_DEFAULT;
    panel_config.disp_gpio_num = PIN_NUM_DISP_EN;
    panel_config.pclk_gpio_num = PIN_NUM_PCLK;
    panel_config.vsync_gpio_num = PIN_NUM_VSYNC;
    panel_config.hsync_gpio_num = PIN_NUM_HSYNC;
    panel_config.de_gpio_num = PIN_NUM_DE;

    panel_config.data_gpio_nums[0] = PIN_B6;
    panel_config.data_gpio_nums[1] = PIN_B7;
    panel_config.data_gpio_nums[2] = PIN_G5;
    panel_config.data_gpio_nums[3] = PIN_G6;
    panel_config.data_gpio_nums[4] = PIN_G7;
    panel_config.data_gpio_nums[5] = PIN_R5;
    panel_config.data_gpio_nums[6] = PIN_R6;
    panel_config.data_gpio_nums[7] = PIN_R7;
    
    // Even though we'll only use 8 pins for RGB332 we keep the others to set them low
    panel_config.data_gpio_nums[8] = PIN_B3;
    panel_config.data_gpio_nums[9] = PIN_B4;
    panel_config.data_gpio_nums[10] = PIN_B5;
    panel_config.data_gpio_nums[11] = PIN_G2;
    panel_config.data_gpio_nums[12] = PIN_G3;
    panel_config.data_gpio_nums[13] = PIN_G4;
    panel_config.data_gpio_nums[14] = PIN_R3;
    panel_config.data_gpio_nums[15] = PIN_R4;

    // Set all lower 8 pins off for MATOUCH and DIY and first rev R10
    #if defined (MATOUCH7) || defined (TULIP_DIY) || defined(TULIP4_R10_V0)
    set_pin(PIN_B3, 0);
    set_pin(PIN_B4, 0);
    set_pin(PIN_B5, 0);
    set_pin(PIN_G2, 0);
    set_pin(PIN_G3, 0);
    set_pin(PIN_G4, 0);
    set_pin(PIN_R3, 0);
    set_pin(PIN_R4, 0);
    #endif

    // Set all but G2 and B3 off for R10 (i2s using G2, B3)
    #ifdef TULIP4_R11
    set_pin(PIN_B4, 0);
    set_pin(PIN_B5, 0);
    set_pin(PIN_G3, 0);
    set_pin(PIN_G4, 0);
    set_pin(PIN_R3, 0);
    set_pin(PIN_R4, 0);
    #endif


    panel_config.timings.pclk_hz = PIXEL_CLOCK_MHZ*1000*1000;
    panel_config.timings.h_res = H_RES;
    panel_config.timings.v_res = V_RES;
    panel_config.timings.hsync_back_porch = HSYNC_BACK_PORCH;
    panel_config.timings.hsync_front_porch = HSYNC_FRONT_PORCH;
    panel_config.timings.hsync_pulse_width = HSYNC_PULSE_WIDTH;
    panel_config.timings.vsync_back_porch = VSYNC_BACK_PORCH;
    panel_config.timings.vsync_front_porch = VSYNC_FRONT_PORCH;
    panel_config.timings.vsync_pulse_width = VSYNC_PULSE_WIDTH;

    panel_config.flags.refresh_on_demand = 0;
    panel_config.flags.bb_invalidate_cache = 0;
#ifdef MODULA_DIRECT_PSRAM
    panel_config.num_fbs = 1;
    panel_config.flags.fb_in_psram = 1;
    panel_config.flags.no_fb = 0;
    panel_config.bounce_buffer_size_px = 0;
#else
    panel_config.num_fbs = 0; // we do this ourselves
    panel_config.flags.fb_in_psram = 0;
    panel_config.flags.no_fb = 1;
    panel_config.bounce_buffer_size_px = BOUNCE_BUFFER_SIZE_PX;
#endif
    brightness = DEFAULT_BRIGHTNESS;

    panel_callbacks.on_vsync = display_frame_done;
#ifdef MODULA_SCANOUT_DIAGNOSTICS
    panel_callbacks.on_frame_buf_complete = scanout_frame_buffer_event;
#endif
#if defined(MODULA_DIRECT_PSRAM)
    panel_callbacks.on_bounce_empty = NULL;
#elif defined(MODULA_REFILL_PROBE)
    panel_callbacks.on_bounce_empty = timed_bounce_empty;
#else
    panel_callbacks.on_bounce_empty = esp32s3_display_bounce_empty;
#endif
}

#ifdef MODULA_NATIVE_LVGL
esp_err_t native_display_start(void) {
#ifdef MODULA_DIRECT_PSRAM
    if (panel_handle || bg) return ESP_ERR_INVALID_STATE;
#else
    if (panel_handle || !bg) return ESP_ERR_INVALID_STATE;
#endif
#ifndef MODULA_DISPLAY_NO_OVERLAYS
    if (!bg_tfb) return ESP_ERR_INVALID_STATE;
#endif
    configure_panel();
    esp_err_t result = esp_lcd_new_rgb_panel(&panel_config, &panel_handle);
    if (result != ESP_OK) return result;
#ifdef MODULA_DIRECT_PSRAM
    void *framebuffer = NULL;
    // The v5.4.1 getter advances the variadic list after the last result.
    result = esp_lcd_rgb_panel_get_frame_buffer(panel_handle, 1, &framebuffer, (void **)NULL);
    if (result != ESP_OK) return result;
    if (!framebuffer || !esp_ptr_external_ram(framebuffer) ||
        !esp_ptr_external_ram((uint8_t *)framebuffer + H_RES * V_RES - 1)) return ESP_ERR_INVALID_STATE;
    if (!display_bind_scanout_buffer(framebuffer)) return ESP_FAIL;
#endif
    result = esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &panel_callbacks, NULL);
    if (result != ESP_OK) return result;
    result = esp_lcd_panel_reset(panel_handle);
    if (result != ESP_OK) return result;
    result = esp_lcd_panel_init(panel_handle);
    if (result != ESP_OK) return result;
    result = display_pwm_setup();
    if (result != ESP_OK) return result;
    display_brightness(brightness);
    return ESP_OK;
}

esp_err_t native_display_stop(void) {
    if (!panel_handle) return ESP_OK;
#ifdef MODULA_NATIVE_QUALIFICATION
    if (native_qualification_fail_panel_delete()) return ESP_FAIL;
#endif
    // Delete on the core that allocated the LCD/GDMA interrupt. Keep the
    // shared surfaces alive until the SDK has destroyed the panel.
    esp_err_t result = esp_lcd_panel_del(panel_handle);
    if (result == ESP_OK) {
        panel_handle = NULL;
#ifdef MODULA_DIRECT_PSRAM
        bg = NULL;
#endif
    }
    return result;
}

void run_esp32s3_display(void *startup_task) {
    native_ui_run((TaskHandle_t)startup_task);
    vTaskDelete(NULL);
}
#else
// Legacy display task processes frame done notifications.
void run_esp32s3_display(void *startup_task) {
    configure_panel();

    // Start the RGB panel
    ESP_ERROR_CHECK(esp_lcd_new_rgb_panel(&panel_config, &panel_handle));
    ESP_ERROR_CHECK(esp_lcd_rgb_panel_register_event_callbacks(panel_handle, &panel_callbacks, display_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
    ESP_ERROR_CHECK(display_pwm_setup());
    display_brightness(brightness); 
    #ifdef TULIP_DIY
    gpio_set_level(PIN_NUM_BK_LIGHT, BK_LIGHT_ON_LEVEL);
    #endif
    xTaskNotifyGive((TaskHandle_t)startup_task);
    
    // Time the frame sync and stay running forever 
    int64_t free_time = 0;
    int64_t tic0 = esp_timer_get_time();
    uint16_t loop_count =1;
    bounce_count = 1;

    while(1)  { 
        int64_t tic1 = esp_timer_get_time();
        ulTaskNotifyTake(pdFALSE, pdMS_TO_TICKS(100));

        free_time += (esp_timer_get_time() - tic1);
        if(loop_count++ >= 100) {
            reported_fps = 1000000.0 / ((esp_timer_get_time() - tic0) / loop_count);
            reported_gpu_usage = ((float)(bounce_time/bounce_count) / (1000000.0 / ((H_RES*V_RES / BOUNCE_BUFFER_SIZE_PX) * (reported_fps))))*100.0;
            if(gpu_log) {
                printf("past %d frames %2.2f FPS. free time %llduS. bounce time per is %llduS, %2.2f%% of max (%duS). bounce_count %ld\n", 
                    loop_count,
                    reported_fps, 
                    free_time / loop_count,
                    bounce_time / bounce_count,
                    reported_gpu_usage,
                    (int) (1000000.0 / ((H_RES*V_RES / BOUNCE_BUFFER_SIZE_PX) * (reported_fps))),
                    bounce_count
                );
                gpu_log = 0;
            }
            bounce_count = 1;
            bounce_time = 0;
            loop_count = 0;
            free_time = 0;
            tic0 = esp_timer_get_time();
        }        
    }


}
#endif

