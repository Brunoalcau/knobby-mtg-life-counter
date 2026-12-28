#include "ar_rings.h"
#include "rings/ar_rings_data.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SIZE AR_RINGS_SIZE
#define HALF (SIZE / 2)
#define RADII AR_RINGS_RADII
#define ANGLES AR_RINGS_ANGLES
#define TOP (ANGLES * 3 / 4)  /* angles go clockwise from the right */
#define OUTSIDE UINT32_MAX

_Static_assert(ANGLES == AR_RINGS_FULL && RADII == SIZE, "the drawing is not the one described in ar_rings.h");

/* Where each group begins, in rows. The same limits as in rings/generate.py. */
static const int first_rows[AR_RING_GROUPS] = {176, 222, 242, 287, 303, 321};

/* How each row looks now. */
typedef struct {
    uint16_t turned;
    uint16_t open;
    uint16_t light;
    uint16_t added;
} row_t;

typedef struct {
    uint8_t *drawing;  /* unpacked; 0 to 248 */
    uint32_t *polar;   /* of the lower right quarter: row << 8 | angle */
    uint16_t *pixels;
    row_t rows[RADII];
    uint16_t colors[256];
    uint16_t shades[4][256];  /* the same, between two colours of the display */
    lv_image_dsc_t image;
} rings_t;

static void unpack(uint8_t *drawing)
{
    size_t used = 0;

    for (uint32_t i = 0; i < ar_rings_packed_size && used < RADII * ANGLES; i++) {
        uint8_t value = ar_rings_packed[i] & 0xF8;
        size_t run = ar_rings_packed[i] & 7;
        if (run == 0 && i + 1 < ar_rings_packed_size) run = (size_t)ar_rings_packed[++i] + 8;
        run = LV_MIN(run, RADII * ANGLES - used);
        memset(drawing + used, value, run);
        used += run;
    }
}

static void find_polar(uint32_t *polar)
{
    for (int y = 0; y < HALF; y++) {
        for (int x = 0; x < HALF; x++) {
            float across = (float)x + 0.5f;
            float down = (float)y + 0.5f;
            uint32_t row = (uint32_t)(sqrtf(across * across + down * down) * 2.0f);
            uint32_t angle = (uint32_t)(atan2f(down, across) * (float)(ANGLES / 2) / 3.14159265f);
            polar[y * HALF + x] = row < RADII ? row << 8 | LV_MIN(angle, ANGLES / 4 - 1) : OUTSIDE;
        }
    }
}

/* Dark blue, blue, cyan and almost white. more: 0 to 7, less than one step of
 * the display. */
static void mix_colors(uint16_t colors[256], int more)
{
    static const struct { int at; uint8_t red, green, blue; } stops[] = {
        {0, 0, 0, 0}, {50, 0, 30, 72}, {125, 0, 116, 180}, {200, 56, 208, 246}, {255, 210, 250, 255},
    };
    int next = 1;

    for (int i = 0; i < 256; i++) {
        if (i > stops[next].at) next++;
        int from = stops[next - 1].at;
        int length = stops[next].at - from;
        int red = stops[next - 1].red + (stops[next].red - stops[next - 1].red) * (i - from) / length;
        int green = stops[next - 1].green + (stops[next].green - stops[next - 1].green) * (i - from) / length;
        int blue = stops[next - 1].blue + (stops[next].blue - stops[next - 1].blue) * (i - from) / length;
        red = LV_MIN(red + more, 255);
        green = LV_MIN(green + more / 2, 255);
        blue = LV_MIN(blue + more, 255);
        if (i == 0) red = green = blue = 0;
        colors[i] = (uint16_t)((red >> 3) << 11 | (green >> 2) << 5 | blue >> 3);
    }
}

static void set_rows(row_t rows[RADII], const ar_ring_t groups[AR_RING_GROUPS], const ar_ring_wave_t *waves, int wave_count)
{
    int group = -1;

    for (int row = 0; row < RADII; row++) {
        if (group + 1 < AR_RING_GROUPS && row >= first_rows[group + 1]) group++;
        rows[row] = (row_t){0};
        if (group < 0) continue;
        rows[row].turned = (uint16_t)((groups[group].turn % ANGLES + ANGLES) % ANGLES);
        rows[row].open = (uint16_t)LV_CLAMP(0, groups[group].open, ANGLES);
        rows[row].light = (uint16_t)LV_CLAMP(0, groups[group].light, 4 * AR_RINGS_AS_DRAWN);
    }
    for (int i = 0; i < wave_count; i++) {
        int reach = 3 * waves[i].width;
        for (int row = LV_MAX(waves[i].radius - reach, 0); row < LV_MIN(waves[i].radius + reach, RADII); row++) {
            int away = LV_ABS(row - waves[i].radius);
            rows[row].added = (uint16_t)LV_MAX(rows[row].added, waves[i].light * (reach - away) / reach);
        }
    }
}

static inline uint16_t color_at(const rings_t *rings, uint32_t row, uint32_t angle)
{
    const row_t *look = &rings->rows[row];
    uint32_t light = look->added;

    if (((angle - TOP) & (ANGLES - 1)) < look->open) {
        light += rings->drawing[row * ANGLES + ((angle - look->turned) & (ANGLES - 1))] * look->light >> 8;
    }
    return rings->colors[LV_MIN(light, 255u)];
}

void ar_rings_draw(lv_obj_t *object, const ar_ring_t groups[AR_RING_GROUPS], const ar_ring_wave_t *waves, int wave_count)
{
    rings_t *rings = lv_obj_get_user_data(object);

    set_rows(rings->rows, groups, waves, wave_count);
    for (int y = 0; y < HALF; y++) {
        const uint32_t *from = rings->polar + y * HALF;
        uint16_t *low = rings->pixels + (HALF + y) * SIZE + HALF;
        uint16_t *high = rings->pixels + (HALF - 1 - y) * SIZE + HALF;
        for (int x = 0; x < HALF && from[x] != OUTSIDE; x++) {
            uint32_t row = from[x] >> 8;
            uint32_t angle = from[x] & 0xFF;
            low[x] = color_at(rings, row, angle);
            low[-1 - x] = color_at(rings, row, ANGLES / 2 - 1 - angle);
            high[-1 - x] = color_at(rings, row, ANGLES / 2 + angle);
            high[x] = color_at(rings, row, ANGLES - 1 - angle);
        }
    }
    lv_obj_invalidate(object);
}

void ar_rings_draw_middle(lv_obj_t *object, const uint8_t *light)
{
    rings_t *rings = lv_obj_get_user_data(object);
    const int first = (SIZE - AR_RINGS_MIDDLE) / 2;

    for (int y = 0; y < AR_RINGS_MIDDLE; y++) {
        float down = (float)y + 0.5f - AR_RINGS_MIDDLE / 2;
        int half = (int)sqrtf(AR_RINGS_MIDDLE * AR_RINGS_MIDDLE / 4 - down * down);
        uint16_t *pixels = rings->pixels + (first + y) * SIZE + first;
        const uint8_t *line = light + y * AR_RINGS_MIDDLE;
        /* Neighbours are rounded differently, so slow changes have no steps. */
        static const uint8_t order[2][2] = {{0, 2}, {3, 1}};
        const uint16_t *shades[2] = {rings->shades[order[y & 1][0]], rings->shades[order[y & 1][1]]};
        for (int x = AR_RINGS_MIDDLE / 2 - half; x < AR_RINGS_MIDDLE / 2 + half; x++) pixels[x] = shades[x & 1][line[x]];
    }
    lv_obj_invalidate(object);
}

static void free_rings(rings_t *rings)
{
    if (rings == NULL) return;
    free(rings->drawing);
    free(rings->polar);
    free(rings->pixels);
    free(rings);
}

static void on_delete(lv_event_t *event)
{
    lv_obj_t *object = lv_event_get_target(event);

    free_rings(lv_obj_get_user_data(object));
    lv_obj_set_user_data(object, NULL);
}

lv_obj_t *ar_rings_create(lv_obj_t *parent)
{
    rings_t *rings = calloc(1, sizeof(*rings));

    if (rings == NULL) return NULL;
    rings->drawing = malloc(RADII * ANGLES);
    rings->polar = malloc(HALF * HALF * sizeof(*rings->polar));
    rings->pixels = calloc(SIZE * SIZE, sizeof(*rings->pixels));
    if (rings->drawing == NULL || rings->polar == NULL || rings->pixels == NULL) {
        free_rings(rings);
        return NULL;
    }
    unpack(rings->drawing);
    find_polar(rings->polar);
    mix_colors(rings->colors, 0);
    for (int i = 0; i < 4; i++) mix_colors(rings->shades[i], i * 2);
    rings->image = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = SIZE, .h = SIZE, .stride = SIZE * 2},
        .data_size = SIZE * SIZE * 2,
        .data = (const uint8_t *)rings->pixels,
    };
    lv_obj_t *object = lv_image_create(parent);
    lv_obj_set_user_data(object, rings);
    lv_image_set_src(object, &rings->image);
    lv_obj_center(object);
    lv_obj_add_event_cb(object, on_delete, LV_EVENT_DELETE, NULL);
    return object;
}
