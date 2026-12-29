#include "display.h"
#include "gt911_touchscreen.h"
#include "pins.h"
#include "driver/i2c.h"
#include "native_ui.h"

static esp_lcd_touch_handle_t tp;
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

static esp_err_t touch_init(uint8_t dev_addr) {
    i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA,
        .scl_io_num = I2C_SCL,
        .sda_pullup_en = GPIO_PULLUP_DISABLE,
        .scl_pullup_en = GPIO_PULLUP_DISABLE,
        .master.clk_speed = I2C_CLK_FREQ,
    };
    esp_err_t result = i2c_param_config(I2C_NUM, &i2c_conf);
    if (result != ESP_OK) return result;
    result = i2c_driver_install(I2C_NUM, i2c_conf.mode, 0, 0, 0);
    if (result != ESP_OK) return result;

    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    io_config.dev_addr = dev_addr;
    result = esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)I2C_NUM, &io_config, &native_touch_io);
    if (result != ESP_OK) {
        native_touch_close();
        return result;
    }

    esp_lcd_touch_io_gt911_config_t tp_gt911_config = {.dev_addr = dev_addr};
    esp_lcd_touch_config_t tp_cfg = {
        .x_max = H_RES,
        .y_max = V_RES,
        .rst_gpio_num = TOUCH_RST,
        .int_gpio_num = TOUCH_INT,
        .levels = {.reset = 1, .interrupt = 0},
        .driver_data = &tp_gt911_config,
    };
    result = esp_lcd_touch_new_i2c_gt911(native_touch_io, &tp_cfg, &tp);
    if (result != ESP_OK) {
        // The driver destroys its own handle on its normal error path but
        // can still return its old value in the output parameter.
        tp = NULL;
        native_touch_close();
    }
    return result;
}

// The R11 controller must already report screen pixels. Read the active
// resolution, never rewrite the controller configuration at startup.
static esp_err_t check_resolution(void) {
    uint8_t range[4];
    esp_err_t result = esp_lcd_panel_io_rx_param(native_touch_io, 0x8146, range, sizeof(range));
    if (result != ESP_OK) return result;
    int width = range[0] | (range[1] << 8);
    int height = range[2] | (range[3] << 8);
    if (width == H_RES && height == V_RES) return ESP_OK;
    fprintf(stderr, "GT911 active %dx%d, expected %dx%d\n", width, height, H_RES, V_RES);
    return ESP_ERR_INVALID_STATE;
}

void run_gt911(void *param) {
    delay_ms(2000);
    // The R11 requires two reset pulses before driver initialization.
    fprintf(stderr, "Resetting touch i2c RST pin twice\n");
    const gpio_config_t rst_gpio_config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = BIT64(TOUCH_RST)
    };
    gpio_config(&rst_gpio_config);
    gpio_set_level(TOUCH_RST, 1);
    delay_ms(11);
    gpio_set_level(TOUCH_RST, 0);
    delay_ms(60);
    gpio_set_level(TOUCH_RST, 1);
    delay_ms(11);
    gpio_set_level(TOUCH_RST, 0);
    delay_ms(1000);

    esp_err_t touch_result = touch_init(0x5D);
    if (touch_result != ESP_OK) {
        delay_ms(500);
        touch_result = touch_init(0x14);
    }
    if (touch_result == ESP_OK) {
        touch_result = check_resolution();
        if (touch_result != ESP_OK) native_touch_close();
    }
    native_ui_report_touch(touch_result);
    if (param) xTaskNotifyGive((TaskHandle_t)param);
    if (touch_result != ESP_OK) {
        native_ui_touch_released();
        vTaskDelete(NULL);
        return;
    }

    enum { IDLE, HELD, CANCELLED } contact = IDLE;
    int16_t x = 0, y = 0;
    uint32_t last_sample_ms = 0;
    while (native_ui_get_status().state == NATIVE_UI_READY) {
        if (esp_lcd_touch_read_data(tp) != ESP_OK) {
            if (contact == HELD && get_ticks_ms() - last_sample_ms > NATIVE_TOUCH_TIMEOUT_MS) {
                native_ui_cancel_touch();
                contact = CANCELLED; // The UI waits for a physical release.
            }
        } else {
            uint16_t raw_x, raw_y;
            uint8_t count;
            last_sample_ms = get_ticks_ms();
            if (esp_lcd_touch_get_coordinates(tp, &raw_x, &raw_y, NULL, &count, 1)) {
                if (contact != CANCELLED) {
                    x = raw_x < H_RES ? raw_x : H_RES - 1;
                    y = raw_y < V_RES ? raw_y : V_RES - 1;
                    native_ui_publish_touch(x, y, true);
                    contact = HELD;
                }
            } else if (contact != IDLE) {
                native_ui_publish_touch(x, y, false);
                contact = IDLE;
            }
        }
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
    native_touch_close();
    native_ui_touch_released();
    vTaskDelete(NULL);
}
