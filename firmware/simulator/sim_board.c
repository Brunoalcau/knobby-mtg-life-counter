#include "sim_board.h"
#include "lvgl.h"

#include <string.h>

#define STORE_MAX 64

uint32_t sim_now_ms;
uint16_t sim_pixels[AR_DISPLAY_SIZE * AR_DISPLAY_SIZE];
sim_pointer_t sim_pointer;
bool sim_crashed;
uint8_t sim_brightness;
bool sim_store_broken;
int sim_store_writes;

typedef struct {
    char space[16];
    char key[16];
    int32_t value;
} record_t;

static record_t store[STORE_MAX];
static int store_count;

const ar_board_info_t *ar_hal_board(void)
{
    static const ar_board_info_t info = {.name = "Simulador"};
    return &info;
}

bool ar_hal_crashed(void) { return sim_crashed; }
uint32_t ar_hal_millis(void) { return sim_now_ms; }
void ar_hal_set_brightness(uint8_t percent) { sim_brightness = percent; }
size_t ar_hal_free_memory(void) { return 0; }

/* Everything runs in one thread. */
void ar_hal_lock(void) {}
void ar_hal_unlock(void) {}
void ar_hal_wake_ui(void) {}

static record_t *find(const char *space, const char *key)
{
    for (int i = 0; i < store_count; i++) {
        if (strcmp(store[i].space, space) == 0 && strcmp(store[i].key, key) == 0) return &store[i];
    }
    return NULL;
}

bool ar_hal_store_read(const char *space, const char *key, int32_t *value)
{
    const record_t *record = find(space, key);
    if (record == NULL) return false;
    *value = record->value;
    return true;
}

bool ar_hal_store_write(const char *space, const char *key, int32_t value)
{
    record_t *record = find(space, key);

    if (sim_store_broken) return false;
    if (record == NULL) {
        if (store_count == STORE_MAX) return false;
        record = &store[store_count++];
        strncpy(record->space, space, sizeof(record->space) - 1);
        strncpy(record->key, key, sizeof(record->key) - 1);
    }
    record->value = value;
    sim_store_writes++;
    return true;
}

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    size_t row_bytes = (size_t)lv_area_get_width(area) * sizeof(uint16_t);

    for (int y = area->y1; y <= area->y2; y++) {
        memcpy(&sim_pixels[y * AR_DISPLAY_SIZE + area->x1], pixels, row_bytes);
        pixels += row_bytes;
    }
    lv_display_flush_ready(display);
}

static void read_pointer(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    data->point.x = sim_pointer.x;
    data->point.y = sim_pointer.y;
    data->state = sim_pointer.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void sim_board_start(void)
{
    /* Same band height as the board. */
    static uint8_t LV_ATTRIBUTE_MEM_ALIGN band[AR_DISPLAY_SIZE * 40 * sizeof(uint16_t)];

    lv_init();
    lv_tick_set_cb(ar_hal_millis);
    lv_display_t *display = lv_display_create(AR_DISPLAY_SIZE, AR_DISPLAY_SIZE);
    lv_display_set_buffers(display, band, NULL, sizeof(band), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_pointer);
}
