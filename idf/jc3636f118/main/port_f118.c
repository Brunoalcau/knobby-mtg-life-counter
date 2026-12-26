#include "port_f118.h"
#include "port_metrics.h"
#include "st77916_f118_init.h"

#include "board_detect.h"
#include "bidi_switch_knob.h"
#include "knob.h"
#include "hw.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_cst816s.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

#include <stdlib.h>
#include <string.h>

#define F118_WIDTH 360
#define F118_HEIGHT 360
#define F118_DRAW_ROWS 40
#define F118_DRAW_BYTES (F118_WIDTH * F118_DRAW_ROWS * sizeof(uint16_t))
/* The vendor file lists 80 MHz; the earlier port saw vertical traces there. */
#define F118_LCD_HZ (50 * 1000 * 1000)
#define F118_TOUCH_HZ (400 * 1000)

static const char *TAG = "f118";

const board_pins_t *board = &board_f118;

static esp_lcd_panel_handle_t lcd_panel;
static esp_lcd_panel_io_handle_t lcd_io;
static esp_lcd_touch_handle_t touch;
static lv_display_t *display;
static uint8_t *draw_buffers[2];
static SemaphoreHandle_t clear_done;
static volatile bool clearing_panel;
static volatile bool flushing_last_band;
static TaskHandle_t ui_task;

static bool touch_tracking;
static lv_point_t touch_start;
static lv_point_t touch_last;
static uint32_t touch_start_tick;

/* ---------- hooks called by the shared code ---------- */

/* 0 means "no reading": the UI shows "--%" and the low-battery cutoff stays
 * off. The ADC sits on the 5 V rail here and has not been calibrated. */
float knob_read_battery_voltage(void)
{
    return 0.0f;
}

void scr_display_on(void)
{
    esp_lcd_panel_disp_on_off(lcd_panel, true);
}

void display_apply_rotation(int rotation)
{
    static const struct { bool swap; bool mirror_x; bool mirror_y; } flags[4] = {
        {false, false, false},
        {true,  true,  false},
        {false, true,  true},
        {true,  false, true},
    };
    bool swap = flags[rotation & 3].swap;
    bool mirror_x = flags[rotation & 3].mirror_x ^ board->mirror_x;
    bool mirror_y = flags[rotation & 3].mirror_y ^ board->mirror_y;

    esp_lcd_panel_swap_xy(lcd_panel, swap);
    esp_lcd_panel_mirror(lcd_panel, mirror_x, mirror_y);
    if (touch != NULL) {
        esp_lcd_touch_set_swap_xy(touch, swap);
        esp_lcd_touch_set_mirror_x(touch, mirror_x);
        esp_lcd_touch_set_mirror_y(touch, mirror_y);
    }
}

/* ---------- display ---------- */

static bool on_transfer_done(esp_lcd_panel_io_handle_t panel_io,
                             esp_lcd_panel_io_event_data_t *event, void *user_ctx)
{
    BaseType_t task_woken = pdFALSE;
    (void)panel_io;
    (void)event;
    (void)user_ctx;

    if (clearing_panel) {
        xSemaphoreGiveFromISR(clear_done, &task_woken);
        return task_woken == pdTRUE;
    }
    if (flushing_last_band) metrics_frame_done();
    lv_display_flush_ready(display);
    return false;
}

static void flush_band(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels)
{
    /* LVGL waits for the previous band before calling this again, so a single
     * flag is enough to tell the interrupt which band it is finishing. */
    flushing_last_band = lv_display_flush_is_last(disp);
    if (esp_lcd_panel_draw_bitmap(lcd_panel, area->x1, area->y1,
                                  area->x2 + 1, area->y2 + 1, pixels) != ESP_OK) {
        /* Nothing was queued, so the interrupt will not release LVGL. */
        if (flushing_last_band) metrics_frame_done();
        lv_display_flush_ready(disp);
    }
}

static void on_render_start(lv_event_t *event)
{
    (void)event;
    metrics_frame_start();
}

static void backlight_off(void)
{
    gpio_config_t config = {
        .pin_bit_mask = 1ULL << board->tft_blk,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&config));
    gpio_set_level(board->tft_blk, 0);
}

static void panel_start(void)
{
    const spi_bus_config_t bus_config = {
        .sclk_io_num = board->tft_sck,
        .data0_io_num = board->tft_sda0,
        .data1_io_num = board->tft_sda1,
        .data2_io_num = board->tft_sda2,
        .data3_io_num = board->tft_sda3,
        .max_transfer_sz = F118_DRAW_BYTES,
    };
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = board->tft_cs,
        .dc_gpio_num = -1,
        .spi_mode = 0,
        .pclk_hz = F118_LCD_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_transfer_done,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags.quad_mode = 1,
    };
    const st77916_vendor_config_t vendor_config = {
        .init_cmds = f118_lcd_init_cmds,
        .init_cmds_size = F118_LCD_INIT_CMDS_SIZE,
        .flags.use_qspi_interface = 1,
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = board->tft_rst,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .data_endian = LCD_RGB_DATA_ENDIAN_BIG,
        .bits_per_pixel = 16,
        .vendor_config = (void *)&vendor_config,
    };

    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST,
                                             &io_config, &lcd_io));
    ESP_ERROR_CHECK(esp_lcd_new_panel_st77916(lcd_io, &panel_config, &lcd_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(lcd_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(lcd_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(lcd_panel, true));
}

/* Panel memory survives a reset and would flash the old image. */
static void panel_clear(void)
{
    memset(draw_buffers[0], 0, F118_DRAW_BYTES);
    clearing_panel = true;
    for (int row = 0; row < F118_HEIGHT; row += F118_DRAW_ROWS) {
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(lcd_panel, 0, row, F118_WIDTH,
                                                  row + F118_DRAW_ROWS, draw_buffers[0]));
        if (xSemaphoreTake(clear_done, pdMS_TO_TICKS(100)) != pdTRUE) {
            ESP_LOGE(TAG, "panel transfer timed out at row %d", row);
            abort();
        }
    }
    clearing_panel = false;
}

static uint32_t tick_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void display_start(void)
{
    backlight_off();
    for (int i = 0; i < 2; i++) {
        draw_buffers[i] = heap_caps_malloc(F118_DRAW_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    }
    clear_done = xSemaphoreCreateBinary();
    if (draw_buffers[0] == NULL || draw_buffers[1] == NULL || clear_done == NULL) {
        ESP_LOGE(TAG, "not enough internal RAM for the display");
        abort();
    }

    panel_start();
    panel_clear();

    lv_init();
    lv_tick_set_cb(tick_ms);
    display = lv_display_create(F118_WIDTH, F118_HEIGHT);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565_SWAPPED);
    lv_display_set_buffers(display, draw_buffers[0], draw_buffers[1], F118_DRAW_BYTES,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush_band);
    lv_display_add_event_cb(display, on_render_start, LV_EVENT_RENDER_START, NULL);
}

/* ---------- touch: same gesture rules as arrudeia/scr_st77916.h ---------- */

static bool point_on_screen(int x, int y)
{
    return x >= 0 && x < F118_WIDTH && y >= 0 && y < F118_HEIGHT;
}

static void touch_release(lv_indev_data_t *data)
{
    touch_tracking = false;
    knob_swipe_hint_clear();
    data->state = LV_INDEV_STATE_RELEASED;
}

static void notify_swipe_if_any(lv_indev_t *indev)
{
    int dx = touch_last.x - touch_start.x;
    int dy = touch_last.y - touch_start.y;
    knob_swipe_direction_t direction;

    if (in_undim_grace()) return;
    if (abs(dx) < KNOB_TOUCH_JITTER_PX && abs(dy) < KNOB_TOUCH_JITTER_PX) return;
    if (lv_tick_elaps(touch_start_tick) < KNOB_SWIPE_MIN_DURATION_MS) return;

    direction = knob_classify_swipe_direction(lv_screen_active(), touch_start.x, touch_start.y,
                                              dx, dy, KNOB_SWIPE_THRESHOLD);
    if (direction == KNOB_SWIPE_NONE) return;
    if (!knob_swipe_hint_fully_revealed(lv_screen_active(), touch_start.x, touch_start.y,
                                        touch_last.x, touch_last.y)) return;

    if (direction == KNOB_SWIPE_UP) knob_notify_swipe_up();
    else if (direction == KNOB_SWIPE_DOWN) knob_notify_swipe_down();
    else if (direction == KNOB_SWIPE_LEFT) knob_notify_swipe_left();
    else if (direction == KNOB_SWIPE_RIGHT) knob_notify_swipe_right();
    /* The finger lifted from a swipe, not from a click. */
    lv_indev_reset(indev, NULL);
}

static void touch_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    esp_lcd_touch_point_data_t point = {0};
    uint8_t point_count = 0;
    bool pressed = esp_lcd_touch_read_data(touch) == ESP_OK &&
                   esp_lcd_touch_get_data(touch, &point, &point_count, 1) == ESP_OK &&
                   point_count > 0;

    if (!pressed) {
        if (touch_tracking) notify_swipe_if_any(indev);
        touch_release(data);
        return;
    }
    /* A touch that wakes a dimmed screen must not also click something. */
    if (!point_on_screen(point.x, point.y) || activity_kick() || in_undim_grace()) {
        touch_release(data);
        return;
    }

    touch_last.x = point.x;
    touch_last.y = point.y;
    if (!touch_tracking) {
        touch_tracking = true;
        touch_start = touch_last;
        touch_start_tick = lv_tick_get();
    } else {
        knob_swipe_hint_update(touch_start.x, touch_start.y, point.x, point.y);
    }
    data->point = touch_last;
    data->state = LV_INDEV_STATE_PRESSED;
}

static esp_err_t touch_start_controller(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = board->touch_sda,
        .scl_io_num = board->touch_scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = 1,
    };
    const esp_lcd_touch_config_t touch_config = {
        .x_max = F118_WIDTH,
        .y_max = F118_HEIGHT,
        .rst_gpio_num = board->touch_rst,
        .int_gpio_num = board->touch_int,
    };
    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_CST816S_CONFIG();
    i2c_master_bus_handle_t bus;
    esp_lcd_panel_io_handle_t touch_io;

    io_config.scl_speed_hz = F118_TOUCH_HZ;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &bus), TAG, "touch bus");
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_config, &touch_io), TAG, "touch io");
    return esp_lcd_touch_new_i2c_cst816s(touch_io, &touch_config, &touch);
}

static void touch_start_input(void)
{
    esp_err_t err = touch_start_controller();
    lv_indev_t *indev;

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "touch unavailable: %s", esp_err_to_name(err));
        touch = NULL;
        return;
    }
    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read);
    lv_indev_set_long_press_time(indev, 500);
    lv_indev_set_long_press_repeat_time(indev, 250);
}

/* ---------- encoder ---------- */

/* Runs in the esp_timer task: queue the detent and wake the UI task. */
static void on_detent(void *knob, void *event)
{
    (void)knob;
    metrics_detent();
    knob_change((knob_event_t)(intptr_t)event);
    xTaskNotifyGive(ui_task);
}

static void encoder_start(void)
{
    const knob_config_t config = {
        .gpio_encoder_a = board->enc_a,
        .gpio_encoder_b = board->enc_b,
    };
    knob_handle_t knob = iot_knob_create(&config);

    if (knob == NULL) {
        ESP_LOGE(TAG, "encoder unavailable");
        return;
    }
    iot_knob_register_cb(knob, KNOB_LEFT, on_detent, (void *)(intptr_t)KNOB_LEFT);
    iot_knob_register_cb(knob, KNOB_RIGHT, on_detent, (void *)(intptr_t)KNOB_RIGHT);
}

void f118_hardware_init(void)
{
    ui_task = xTaskGetCurrentTaskHandle();
    display_start();
    touch_start_input();
    encoder_start();
}
