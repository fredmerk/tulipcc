/* SPDX-License-Identifier: MIT */
#include "gt911_touchscreen.h"
#include "native_ui.h"
#include "driver/i2c.h"
#include "display.h"
#include <assert.h>
#include <string.h>

static uint16_t raw_x = 100, raw_y = 112;
static int16_t expected_x = 100, expected_y = 112;
static uint16_t width = 1024, height = 600;
static unsigned checks;
static bool range_error;

/* Execute the real run_gt911() with a controller returning one contact
 * followed by release. Shutdown is based on polling delays, independent of
 * the read count: a disabled polling guard must fail the test. */
struct mock_io { uint32_t address; };
struct mock_task { int unused; };
static struct mock_io panel_io;
static struct mock_task startup;
static esp_lcd_touch_t controller;
static bool bus_installed, io_open, controller_open;
static unsigned fail_attempts, attempts, reads, coordinate_reads, polls;
static bool timeout, cancelled;
static unsigned publications, reports, notifications, deletes, releases;
static unsigned controller_closes, io_closes, bus_closes;
static esp_err_t reported_result;

esp_err_t gpio_config(const gpio_config_t *config) {
    assert(config->mode == GPIO_MODE_OUTPUT);
    return ESP_OK;
}
esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level) {
    assert(pin == 48 && level <= 1);
    return ESP_OK;
}
esp_err_t i2c_param_config(int port, const i2c_config_t *config) {
    assert(port == I2C_NUM_0 && config->mode == I2C_MODE_MASTER);
    return ESP_OK;
}
esp_err_t i2c_driver_install(int port, int mode, size_t rx, size_t tx, int flags) {
    assert(port == I2C_NUM_0 && mode == I2C_MODE_MASTER && !rx && !tx && !flags);
    assert(!bus_installed);
    bus_installed = true;
    return ESP_OK;
}
esp_err_t i2c_driver_delete(int port) {
    assert(port == I2C_NUM_0 && bus_installed && !io_open);
    bus_installed = false;
    bus_closes++;
    return ESP_OK;
}
esp_err_t esp_lcd_new_panel_io_i2c(esp_lcd_i2c_bus_handle_t bus,
                                  const esp_lcd_panel_io_i2c_config_t *config,
                                  esp_lcd_panel_io_handle_t *io) {
    assert(!bus && bus_installed && !io_open);
    panel_io.address = config->dev_addr;
    io_open = true;
    *io = &panel_io;
    return ESP_OK;
}
esp_err_t esp_lcd_panel_io_rx_param(esp_lcd_panel_io_handle_t io, int cmd, void *data, size_t size) {
    assert(io == &panel_io && controller_open && !reports && !checks);
    assert(cmd == 0x8146 && size == 4);
    checks++;
    if (range_error) return ESP_FAIL;
    uint8_t range[] = {width & 255, width >> 8, height & 255, height >> 8};
    memcpy(data, range, sizeof(range));
    return ESP_OK;
}
esp_err_t esp_lcd_panel_io_del(esp_lcd_panel_io_handle_t io) {
    assert(io == &panel_io && io_open && !controller_open);
    io_open = false;
    io_closes++;
    return ESP_OK;
}
esp_err_t esp_lcd_touch_new_i2c_gt911(esp_lcd_panel_io_handle_t io,
                                   const esp_lcd_touch_config_t *config,
                                   esp_lcd_touch_handle_t *out_touch) {
    assert(io == &panel_io && io_open && !controller_open);
    const esp_lcd_touch_io_gt911_config_t *driver = config->driver_data;
    assert(config->x_max == 1024 && config->y_max == 600);
    attempts++;
    assert(panel_io.address == (attempts == 1 ? 0x5D : 0x14));
    assert(driver->dev_addr == panel_io.address);
    *out_touch = &controller;
    if (attempts <= fail_attempts) return ESP_FAIL;
    controller_open = true;
    return ESP_OK;
}
esp_err_t esp_lcd_touch_del(esp_lcd_touch_handle_t touch) {
    assert(touch == &controller && controller_open);
    controller_open = false;
    controller_closes++;
    return ESP_OK;
}
esp_err_t esp_lcd_touch_read_data(esp_lcd_touch_handle_t touch) {
    assert(touch == &controller && controller_open && reports == 1 && notifications == 1);
    assert(reported_result == ESP_OK);
    reads++;
    return timeout && reads > 1 && reads < 19 ? ESP_FAIL : ESP_OK;
}
bool esp_lcd_touch_get_coordinates(esp_lcd_touch_handle_t touch, uint16_t *x,
                                   uint16_t *y, uint16_t *strength,
                                   uint8_t *count, uint8_t max_points) {
    coordinate_reads++;
    assert(touch == &controller && max_points == 1 && !strength);
    if (reads == 1 || (timeout && reads == 19)) {
        if (reads == 19) assert(cancelled); // A resumed contact is not a new press.
        *x = raw_x;
        *y = raw_y;
        *count = 1;
        return true;
    }
    *count = 0;
    return false;
}
void delay_ms(uint32_t ms) { assert(ms > 0); }
uint32_t get_ticks_ms(void) { return polls * 10; }
void vTaskDelay(TickType_t ticks) { assert(ticks == 10); polls++; }
void vTaskDelete(TaskHandle_t task) { assert(!task && releases == 1); deletes++; }
void xTaskNotifyGive(TaskHandle_t task) { assert(task == &startup && reports == 1); notifications++; }
void native_ui_cancel_touch(void) { assert(timeout && !cancelled && polls == 16); cancelled = true; }
void native_ui_report_touch(esp_err_t result) { reports++; reported_result = result; }
void native_ui_touch_released(void) {
    assert(notifications == 1 && !bus_installed && !io_open && !controller_open);
    releases++;
}
native_ui_status native_ui_get_status(void) {
    assert(reports == 1 && reported_result == ESP_OK);
    return (native_ui_status) { .state = polls < (timeout ? 20u : 2u) ? NATIVE_UI_READY : NATIVE_UI_STOPPING };
}
esp_err_t native_ui_publish_touch(int16_t x, int16_t y, bool pressed) {
    assert(x == expected_x && y == expected_y);
    assert(publications < 2 && pressed == (publications == 0));
    publications++;
    return ESP_OK;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    if (!strcmp(argv[1], "timeout")) timeout = true;
    else if (!strcmp(argv[1], "fallback")) fail_attempts = 1;
    else if (!strcmp(argv[1], "failure")) fail_attempts = 2;
    else if (!strcmp(argv[1], "wrong-width")) width = 800;
    else if (!strcmp(argv[1], "wrong-height")) height = 768;
    else if (!strcmp(argv[1], "range-error")) range_error = true;
    else if (!strcmp(argv[1], "center")) {
        expected_x = raw_x = 512;
        expected_y = raw_y = 300;
    } else if (!strcmp(argv[1], "bottom")) {
        expected_x = raw_x = 975;
        expected_y = raw_y = 563;
    } else if (!strcmp(argv[1], "last-pixel")) {
        expected_x = raw_x = 1023;
        expected_y = raw_y = 599;
    } else if (!strcmp(argv[1], "top-left")) {
        raw_x = raw_y = 0;
        expected_x = expected_y = 0;
    } else if (!strcmp(argv[1], "bottom-right")) {
        raw_x = 1100;
        raw_y = 800;
        expected_x = 1023;
        expected_y = 599;
    }
    else assert(!strcmp(argv[1], "primary"));

    run_gt911(&startup);
    assert(reports == 1 && notifications == 1 && deletes == 1);
    assert(!bus_installed && !io_open && !controller_open);
    assert(io_closes == attempts && bus_closes == attempts);
    assert(checks == (fail_attempts != 2));
    if (width != 1024 || height != 600 || range_error) {
        assert(attempts == 1 && controller_closes == 1);
        assert(reported_result == (range_error ? ESP_FAIL : ESP_ERR_INVALID_STATE));
        assert(!reads && !coordinate_reads && !publications && !polls);
    } else if (fail_attempts == 2) {
        assert(attempts == 2 && reported_result == ESP_FAIL);
        assert(reads == 0 && coordinate_reads == 0 && publications == 0 && polls == 0);
        assert(controller_closes == 0);
    } else {
        assert(attempts == fail_attempts + 1 && reported_result == ESP_OK);
        assert(reads == (timeout ? 20u : 2u) && coordinate_reads == (timeout ? 3u : 2u));
        assert(publications == 2 && polls == reads && cancelled == timeout);
        assert(controller_closes == 1);
    }
    printf("GT911 %s: %u reads, %u published transitions, cleanup passed\n",
           argv[1], reads, publications);
    return 0;
}
