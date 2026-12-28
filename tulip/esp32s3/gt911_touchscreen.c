
#include "display.h"
#ifndef MODULA_NATIVE_LVGL
#include "ui.h"
#endif
#include "gt911_touchscreen.h"
#include "pins.h"
#include "driver/i2c.h"

esp_lcd_touch_handle_t tp;

#ifdef MODULA_NATIVE_LVGL
#include "native_ui.h"
static esp_lcd_panel_io_handle_t native_touch_io;

// Only the GT911 task owns these resources. The native UI never accesses
// the touch controller or its I2C handles.
static void native_touch_close(void) {
    if (tp) {
        ESP_ERROR_CHECK(esp_lcd_touch_del(tp));
        tp = NULL;
    }
    if (native_touch_io) {
        ESP_ERROR_CHECK(esp_lcd_panel_io_del(native_touch_io));
        native_touch_io = NULL;
    }
    ESP_ERROR_CHECK(i2c_driver_delete(I2C_NUM));
}
#endif

#ifndef TDECK
// Default for my V4R11
int16_t touch_x_delta = -2;
int16_t touch_y_delta = -12;
float touch_y_scale = 0.8f;
#else
int16_t touch_x_delta = 0;
int16_t touch_y_delta = 0;
float touch_y_scale = 1.0f;
#endif

esp_err_t touch_init(uint8_t alternate) {
    tp = NULL;

    esp_lcd_panel_io_handle_t io_handle = NULL;
    
    i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA,
        .scl_io_num = I2C_SCL,
        .sda_pullup_en = GPIO_PULLUP_DISABLE,
        .scl_pullup_en = GPIO_PULLUP_DISABLE,
        .master.clk_speed = I2C_CLK_FREQ,
    };
    #ifdef MODULA_NATIVE_LVGL
    esp_err_t result = i2c_param_config(I2C_NUM, &i2c_conf);
    if (result != ESP_OK) return result;
    result = i2c_driver_install(I2C_NUM, i2c_conf.mode, 0, 0, 0);
    if (result != ESP_OK) return result;
    #else
    ESP_ERROR_CHECK(i2c_param_config(I2C_NUM, &i2c_conf));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_NUM, i2c_conf.mode, 0, 0, 0));
    #endif
    
    
    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();

    uint8_t dev_addr = 0x5D;
    if(alternate) {
        dev_addr = 0x14;
    } 

    esp_lcd_touch_io_gt911_config_t tp_gt911_config = {
        .dev_addr = dev_addr,
    };

    #ifdef MODULA_NATIVE_LVGL
    io_config.dev_addr = dev_addr;
    result = esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)I2C_NUM, &io_config, &io_handle);
    if (result != ESP_OK) {
        native_touch_close();
        return result;
    }
    native_touch_io = io_handle;
    #else
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)I2C_NUM, &io_config, &io_handle));
    #endif

    esp_lcd_touch_config_t tp_cfg = {
        .x_max = H_RES,
        .y_max = V_RES,
        .rst_gpio_num = TOUCH_RST,
        .int_gpio_num = TOUCH_INT,
        .levels = {
            #ifdef TDECK
            .reset = 1,
            #elif defined MATOUCH7
            .reset = 1,
            #elif defined TULIP4_R11
            .reset = 1,
            #else
            .reset = 0,
            #endif
            .interrupt = 0,
        },
        .flags = {
            #ifdef TDECK
            .swap_xy = 1,
            .mirror_x = 0,
            .mirror_y = 0,
            #else
            .swap_xy = 0,
            .mirror_x = 0,
            .mirror_y = 0,
            #endif            
        },
        .driver_data = &tp_gt911_config,
    };
    #ifdef MODULA_NATIVE_LVGL
    result = esp_lcd_touch_new_i2c_gt911(io_handle, &tp_cfg, &tp);
    if (result != ESP_OK) {
        // The driver destroys its own handle on its normal error path but
        // can still return its old value in the output parameter.
        tp = NULL;
        native_touch_close();
    }
    return result;
    #else
    return esp_lcd_touch_new_i2c_gt911(io_handle, &tp_cfg, &tp);
    #endif
    
}



uint8_t gt911_held = 0;
extern void set_pin(uint16_t pin, uint8_t value);
void run_gt911(void *param) {
    uint16_t touch_x[3];
    uint16_t touch_y[3];
    uint16_t touch_strength[3];
    uint8_t touch_cnt = 0;
    // We wait a bit before initializing the touchscreen on Tulipv4r11
    #ifndef TDECK
    delay_ms(2000);
    #endif
    uint8_t touchscreen_ok = 1;
    
    // We have to toggle the RST pin more than once (the driver only does it once)
    // So we do that here, wait a second, then init the driver.

    #if defined TULIP4_R11
    fprintf(stderr, "Resetting touch i2c RST pin twice\n");
    const gpio_config_t rst_gpio_config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = BIT64(TOUCH_RST)
    };
    gpio_config(&rst_gpio_config);
    gpio_set_level(TOUCH_RST, 1);
    delay_ms(11);
    gpio_set_level(TOUCH_RST, !1);
    delay_ms(60);
    gpio_set_level(TOUCH_RST, 1);
    delay_ms(11);
    gpio_set_level(TOUCH_RST, !1);
    delay_ms(1000);
    #endif
    
    #ifdef MODULA_NATIVE_LVGL
    esp_err_t touch_result = touch_init(0);
    if (touch_result != ESP_OK) {
        delay_ms(500);
        touch_result = touch_init(1);
    }
    native_ui_report_touch(touch_result);
    if (param) xTaskNotifyGive((TaskHandle_t)param);
    if (touch_result != ESP_OK) {
        native_ui_touch_released();
        vTaskDelete(NULL);
        return;
    }
    int16_t native_x = 0, native_y = 0;
    #else
    if(touch_init(0) != ESP_OK) {
        fprintf(stderr, "attempting to fall back on 0x14 for touch\n");
        delay_ms(500);
        if(touch_init(1) != ESP_OK) {
            fprintf(stderr, "Touchscreen could not be booted. Please try fixing the cable and restarting.\n");
        } else {
            fprintf(stderr, "touchscreen OK at 0x14\n");
            touchscreen_ok = 1;
        }
    } else {
        fprintf(stderr, "touchscreen OK at 0x5D\n");
        touchscreen_ok = 1;
    }
    #endif
  
    // While a finger is down the GT911 reports a fresh sample every scan (~10ms).
    // If none arrive for this long while we think it's held, treat it as lifted
    // so a lost release report can't leave the touch stuck down.
    const uint32_t held_timeout_ms = 150;
    uint32_t last_sample_ms = 0;

    while(1) {
        #ifdef MODULA_NATIVE_LVGL
        if (native_ui_get_status().state != NATIVE_UI_READY) break;
        #endif
        if (touchscreen_ok) {
            esp_err_t err = esp_lcd_touch_read_data(tp);
            if(err != ESP_OK) {
                // No new scan yet (or an I2C glitch): keep the current state
                if(gt911_held == 1 && (get_ticks_ms() - last_sample_ms) > held_timeout_ms) {
                    #ifdef MODULA_NATIVE_LVGL
                    native_ui_cancel_touch();
                    gt911_held = 2; // Await an actual release before admitting another press.
                    #else
                    send_touch_to_micropython(last_touch_x[0], last_touch_y[0], 1);
                    gt911_held = 0;
                    #endif
                }
                vTaskDelay(10/portTICK_PERIOD_MS);
                continue;
            }
            last_sample_ms = get_ticks_ms();
            if(esp_lcd_touch_get_coordinates(tp, touch_x, touch_y, touch_strength, &touch_cnt, 3)) {
                //fprintf(stderr, "TP pressed %d,%d str %d count %d\n", touch_x[0], touch_y[0], touch_strength[0], touch_cnt);
                for(uint8_t i=0;i<touch_cnt;i++) {
                    int16_t tx = touch_x[i] + touch_x_delta;
                    #ifdef TDECK
                        // tdeck has swapped y that mirror_y doesn't fix
                        int16_t ty = ((V_RES-touch_y[i]) + touch_y_delta)*touch_y_scale;
                    #else
                        int16_t ty = (touch_y[i] + touch_y_delta)*touch_y_scale;
                    #endif
                    // The calibration delta/scale can push edge touches just outside the
                    // screen; clamp so they land on the edge instead of getting dropped
                    if(tx < 0) tx = 0;
                    if(tx >= H_RES) tx = H_RES-1;
                    if(ty < 0) ty = 0;
                    if(ty >= V_RES) ty = V_RES-1;
                    #ifdef MODULA_NATIVE_LVGL
                    if (i == 0) {
                        native_x = tx;
                        native_y = ty;
                    }
                    #else
                    last_touch_x[i] = tx;
                    last_touch_y[i] = ty;
                    #endif
                }
                #ifdef MODULA_NATIVE_LVGL
                native_ui_publish_touch(native_x, native_y, true);
                #else
                for(uint8_t i=touch_cnt;i<3;i++) {
                    last_touch_x[i] = -1;
                    last_touch_y[i] = -1;
		}
                //fprintf(stderr, "touch DOWN %d %d\n", last_touch_x[0], last_touch_y[0]);
                send_touch_to_micropython(last_touch_x[0], last_touch_y[0], 0);
                #endif
                gt911_held = 1;
            } else {
                if(gt911_held) {
                    //fprintf(stderr, "touch UP   %d %d\n", last_touch_x[0], last_touch_y[0]);
                    #ifdef MODULA_NATIVE_LVGL
                    native_ui_publish_touch(native_x, native_y, false);
                    #else
                    send_touch_to_micropython(last_touch_x[0], last_touch_y[0], 1);
                    #endif
                    gt911_held = 0;
                }
            }
        }
        vTaskDelay(10/portTICK_PERIOD_MS);
    }
    #ifdef MODULA_NATIVE_LVGL
    gt911_held = 0;
    native_touch_close();
    native_ui_touch_released();
    vTaskDelete(NULL);
    #endif
}
