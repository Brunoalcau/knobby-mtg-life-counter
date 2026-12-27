#include "sim_board.h"
#include "lvgl.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define STORE_MAX (int)(sizeof(sim_store->records) / sizeof(sim_store->records[0]))

uint32_t sim_now_ms;
uint32_t (*sim_random)(void);
int64_t sim_time;
uint16_t sim_pixels[AR_DISPLAY_SIZE * AR_DISPLAY_SIZE];
sim_pointer_t sim_pointer;
ar_restart_t sim_restart;
ar_part_state_t sim_parts[AR_PART_COUNT] = {
    [AR_PART_TOUCH] = AR_PART_READY,
    [AR_PART_KNOB] = AR_PART_READY,
    [AR_PART_STORAGE] = AR_PART_READY,
    [AR_PART_WIFI] = AR_PART_READY,
    [AR_PART_BLUETOOTH] = AR_PART_READY,
    [AR_PART_BATTERY] = AR_PART_LIMITED,
    [AR_PART_MOTION] = AR_PART_READY,
    [AR_PART_SPEAKER] = AR_PART_READY,
    [AR_PART_MICROPHONE] = AR_PART_READY,
    [AR_PART_SD_CARD] = AR_PART_READY,
};
bool sim_version_on_trial;
uint8_t sim_brightness;
bool sim_store_broken;
int sim_store_writes;
int sim_store_cut_after = -1;

static sim_store_t own_store;
sim_store_t *sim_store = &own_store;

const ar_board_info_t *ar_hal_board(void)
{
    static const ar_board_info_t info = {.name = "Simulador", .version = "0.1.0"};
    return &info;
}

ar_part_state_t ar_hal_part(ar_part_t part) { return sim_parts[part]; }
ar_restart_t ar_hal_restart(void) { return sim_restart; }
bool ar_hal_version_on_trial(void) { return sim_version_on_trial; }
void ar_hal_version_accept(void) { sim_version_on_trial = false; }
ar_hal_memory_t ar_hal_internal_memory(void) { return (ar_hal_memory_t){0}; }
uint32_t ar_hal_millis(void) { return sim_now_ms; }
int64_t ar_hal_time(void) { return sim_time != 0 ? sim_time + sim_now_ms / 1000 : 0; }
void ar_hal_set_time(int64_t utc) { sim_time = utc - sim_now_ms / 1000; }
uint32_t ar_hal_random(void) { return sim_random != NULL ? sim_random() : arc4random(); }
void ar_hal_set_brightness(uint8_t percent) { sim_brightness = percent; }
size_t ar_hal_free_memory(void) { return 0; }

/* Everything runs in one thread. */
void ar_hal_lock(void) {}
void ar_hal_unlock(void) {}
void ar_hal_wake_ui(void) {}

/* Returns -1 when it was never written. */
static int find(const char *space, const char *key)
{
    for (int i = 0; i < sim_store->count; i++) {
        if (strcmp(sim_store->records[i].space, space) == 0 && strcmp(sim_store->records[i].key, key) == 0) return i;
    }
    return -1;
}

size_t ar_hal_store_read_data(const char *space, const char *key, void *data, size_t capacity)
{
    int i = find(space, key);
    if (i < 0 || sim_store->records[i].size > capacity) return 0;
    memcpy(data, sim_store->records[i].data, sim_store->records[i].size);
    return sim_store->records[i].size;
}

bool ar_hal_store_write_data(const char *space, const char *key, const void *data, size_t size)
{
    int i = find(space, key);

    if (sim_store_broken || size > sizeof(sim_store->records[0].data)) return false;
    if (sim_store_cut_after == 0) _exit(0);
    if (sim_store_cut_after > 0) sim_store_cut_after--;
    if (i < 0) {
        if (sim_store->count == STORE_MAX) return false;
        i = sim_store->count++;
        strncpy(sim_store->records[i].space, space, sizeof(sim_store->records[i].space) - 1);
        strncpy(sim_store->records[i].key, key, sizeof(sim_store->records[i].key) - 1);
    }
    memcpy(sim_store->records[i].data, data, size);
    sim_store->records[i].size = size;
    sim_store_writes++;
    return true;
}

bool ar_hal_store_read(const char *space, const char *key, int32_t *value)
{
    return ar_hal_store_read_data(space, key, value, sizeof(*value)) == sizeof(*value);
}

bool ar_hal_store_write(const char *space, const char *key, int32_t value)
{
    return ar_hal_store_write_data(space, key, &value, sizeof(value));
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
