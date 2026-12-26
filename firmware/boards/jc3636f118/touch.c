#include "board_internal.h"
#include "pins.h"

#include "ar_hal.h"

#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_cst816s.h"
#include "esp_log.h"
#include "lvgl.h"

static const char *TAG = "touch";

static esp_lcd_touch_handle_t controller;
static i2c_master_bus_handle_t bus;

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data)
{
    esp_lcd_touch_point_data_t point = {0};
    uint8_t count = 0;
    (void)indev;

    data->state = LV_INDEV_STATE_RELEASED;
    if (esp_lcd_touch_read_data(controller) != ESP_OK) return;
    if (esp_lcd_touch_get_data(controller, &point, &count, 1) != ESP_OK || count == 0) return;
    if (point.x >= AR_DISPLAY_SIZE || point.y >= AR_DISPLAY_SIZE) return;
    data->point.x = point.x;
    data->point.y = point.y;
    data->state = LV_INDEV_STATE_PRESSED;
}

static esp_err_t start(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_TOUCH_SDA,
        .scl_io_num = PIN_TOUCH_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = 1,
    };
    const esp_lcd_touch_config_t touch_config = {
        .x_max = AR_DISPLAY_SIZE,
        .y_max = AR_DISPLAY_SIZE,
        .rst_gpio_num = PIN_TOUCH_RESET,
        .int_gpio_num = PIN_TOUCH_INTERRUPT,
    };
    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_CST816S_CONFIG();
    esp_lcd_panel_io_handle_t io;

    io_config.scl_speed_hz = 400 * 1000;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &bus), TAG, "bus");
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_config, &io), TAG, "io");
    return esp_lcd_touch_new_i2c_cst816s(io, &touch_config, &controller);
}

i2c_master_bus_handle_t touch_bus(void)
{
    return bus;
}

bool touch_start(void)
{
    esp_err_t err = start();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "touch unavailable: %s", esp_err_to_name(err));
        return false;
    }
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_touch);
    return true;
}
