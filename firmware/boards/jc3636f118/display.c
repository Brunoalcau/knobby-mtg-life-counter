#include "board_internal.h"
#include "metrics.h"
#include "panel_init.h"
#include "pins.h"

#include "ar_hal.h"

#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lvgl.h"

#include <string.h>

#define BAND_ROWS 40
#define BAND_BYTES (AR_DISPLAY_SIZE * BAND_ROWS * sizeof(uint16_t))
/* The manufacturer lists 80 MHz; an earlier port saw vertical traces there. */
#define PANEL_HZ (50 * 1000 * 1000)

static const char *TAG = "display";

static esp_lcd_panel_handle_t panel;
static lv_display_t *display;
static uint8_t *bands[2];
static SemaphoreHandle_t clear_done;
static volatile bool clearing;
static volatile bool last_band;

/* Interrupt: a band has reached the panel. */
static bool on_transfer_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event,
                             void *context)
{
    BaseType_t task_woken = pdFALSE;
    (void)io;
    (void)event;
    (void)context;

    if (clearing) {
        xSemaphoreGiveFromISR(clear_done, &task_woken);
        return task_woken == pdTRUE;
    }
    if (last_band) metrics_frame_done();
    lv_display_flush_ready(display);
    return false;
}

static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels)
{
    /* LVGL waits for the previous band before calling this again, so one flag
     * tells the interrupt which band it is finishing. */
    last_band = lv_display_flush_is_last(disp);
    if (esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, pixels) != ESP_OK) {
        /* Nothing was queued, so no interrupt will release LVGL. */
        if (last_band) metrics_frame_done();
        lv_display_flush_ready(disp);
    }
}

static void on_render_start(lv_event_t *event)
{
    (void)event;
    metrics_frame_start();
}

static void panel_start(void)
{
    const spi_bus_config_t bus_config = {
        .sclk_io_num = PIN_LCD_SCK,
        .data0_io_num = PIN_LCD_D0,
        .data1_io_num = PIN_LCD_D1,
        .data2_io_num = PIN_LCD_D2,
        .data3_io_num = PIN_LCD_D3,
        .max_transfer_sz = BAND_BYTES,
    };
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = PIN_LCD_CS,
        .dc_gpio_num = -1,
        .spi_mode = 0,
        .pclk_hz = PANEL_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_transfer_done,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags.quad_mode = 1,
    };
    const st77916_vendor_config_t vendor_config = {
        .init_cmds = guition_lcd_init_cmds,
        .init_cmds_size = sizeof(guition_lcd_init_cmds) / sizeof(guition_lcd_init_cmds[0]),
        .flags.use_qspi_interface = 1,
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = PIN_LCD_RESET,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .data_endian = LCD_RGB_DATA_ENDIAN_BIG,
        .bits_per_pixel = 16,
        .vendor_config = (void *)&vendor_config,
    };
    esp_lcd_panel_io_handle_t io;

    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_config, &io));
    ESP_ERROR_CHECK(esp_lcd_new_panel_st77916(io, &panel_config, &panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, true));
}

/* Panel memory survives a reset and would show the old image. */
static void panel_clear(void)
{
    memset(bands[0], 0, BAND_BYTES);
    clearing = true;
    for (int row = 0; row < AR_DISPLAY_SIZE; row += BAND_ROWS) {
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, row, AR_DISPLAY_SIZE, row + BAND_ROWS, bands[0]));
        if (xSemaphoreTake(clear_done, pdMS_TO_TICKS(100)) != pdTRUE) {
            ESP_LOGE(TAG, "transfer timed out at row %d", row);
            abort();
        }
    }
    clearing = false;
}

void display_start(void)
{
    for (int i = 0; i < 2; i++) bands[i] = heap_caps_malloc(BAND_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    clear_done = xSemaphoreCreateBinary();
    if (bands[0] == NULL || bands[1] == NULL || clear_done == NULL) {
        ESP_LOGE(TAG, "not enough internal memory");
        abort();
    }
    panel_start();
    panel_clear();

    lv_init();
    lv_tick_set_cb(ar_hal_millis);
    display = lv_display_create(AR_DISPLAY_SIZE, AR_DISPLAY_SIZE);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565_SWAPPED);
    lv_display_set_buffers(display, bands[0], bands[1], BAND_BYTES, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    lv_display_add_event_cb(display, on_render_start, LV_EVENT_RENDER_START, NULL);
}
