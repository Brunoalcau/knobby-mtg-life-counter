#include "ar_dice.h"
#include "ar_rings.h"
#include "ar_ui.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Each die is a real solid of dark glass: the space inside its faces, lit point
 * by point, with round edges that catch the light. The numbers are engraved in
 * the faces and turn with them. The result is drawn before anything moves, and
 * the roll is only the way to the position where its face looks at the reader,
 * so the animation cannot change it.
 *
 * What the reader sees: x to the right, y up, z to the reader, in radii. */

#define SIZE AR_RINGS_MIDDLE
#define MIDDLE (SIZE / 2 - 0.5f)
#define RADIUS 77.0f   /* of the solid, in pixels */
#define EYE 3.6f       /* how far the reader is, in radii */
#define FRAME_MS 25
#define ROLL_MS 1200
#define SETTLE_MS 600  /* the face turns to the reader and the light goes out */
#define TURN_MS 420
#define FACES_MAX 20
#define CORNERS_MAX 16
#define EDGES_MAX 5    /* of one face, once it is cut */
#define NOBODY 0xFF
#define CLOSE 0.0001f
#define PREVIOUS_MAX 3
#define COIN 0
#define COIN_HALF 0.10f  /* of its thickness */
#define GOLDEN 1.618034f
#define DEGREE 0.01745329f

#define FINE 256         /* parts of a pixel */
#define BEVEL 7.0f       /* the round part of an edge, in pixels */
#define BEVEL_STEPS 16
#define GLEAMS 512       /* what a face reflects, from one side of the room to the other */
#define GLEAM_SPAN 2.4f
#define FLOOR_STEPS 128

/* The digits of the largest font, with room around them for their glow. */
#define CELL_WIDE 88
#define CELL_HIGH 100
#define DIGIT_HIGH 78.0f
#define CELLS 12         /* 0 to 9, and 6 and 9 with a line below */
#define CELL_LEVELS 3    /* each one half as large */
#define LAND_EVERY 8     /* pixels */
#define FIRST_GLYPH 2    /* of "0" in ar_font_112 */

typedef struct { float x, y, z; } vec_t;
typedef struct { vec_t right, up, front; } view_t;  /* rows: from the solid to the reader */
typedef struct { float x, y; } point_t;

typedef struct {
    vec_t normal;
    float away;
    vec_t up;        /* of its number */
    float room;      /* from the middle of the face to its nearest edge */
    int count;
    vec_t corner[CORNERS_MAX];
    uint8_t beside[CORNERS_MAX];  /* the face across the edge that begins here */
} face_t;

typedef struct {
    const char *name;
    int sides;
    int tilt_down;   /* degrees, to show more than one face at rest */
    int tilt_side;
    bool has_tip;    /* the axis stays upright, or the solid looks crooked */
} die_t;

static const die_t kinds[AR_DICE_COUNT] = {
    {"Cara ou coroa", 2, 26, 22, false},
    {"D4", 4, 6, 34, false},
    {"D6", 6, 26, 32, false},
    {"D8", 8, 18, 0, true},
    {"D10", 10, 26, 0, true},
    {"D12", 12, 16, 20, false},
    {"D20", 20, 12, 14, false},
};

/* A point of the coin: its height, and how the height grows to the right and up. */
typedef struct { uint8_t height; int8_t right, up; } relief_t;

/* How far each ring turns during a roll. At the end all are in place. */
static const int ring_turns[AR_RING_GROUPS] = {2600, -2100, 1700, -2600, 1500, -700};

typedef struct {
    lv_obj_t *rings;   /* NULL without memory for the drawing */
    lv_obj_t *words;
    lv_obj_t *title;
    lv_obj_t *hint;
    lv_timer_t *timer;
    int (*random)(int count);
    void (*landed)(void);
    float facing;

    int die;
    int result;        /* 0 before the first roll */
    int previous[PREVIOUS_MAX];
    int previous_count;
    bool rolling;      /* until the result shows */
    uint32_t started_at;

    int face_count;
    face_t faces[FACES_MAX];

    /* This frame. */
    view_t view;
    vec_t spin_axis;
    float scale;
    point_t place;     /* of the middle of the solid, in pixels */
    float height;      /* over the table; 1 is high */
    float lift;        /* how much the face with the result stands out */
    bool fast;         /* it turns too fast to see details */
    uint8_t light[SIZE * SIZE];

    /* Made once. */
    uint8_t gleams[GLEAMS];
    uint8_t floor[FLOOR_STEPS];
    uint8_t digits[CELL_LEVELS][CELLS][CELL_WIDE * CELL_HIGH];  /* the smaller ones leave the rest unused */
    float digit_wide[CELLS];                                    /* in heights */
    relief_t relief[2][SIZE * SIZE];                            /* of the coin; made when it is chosen */
    bool has_relief;
} dice_t;

/* ---------- vectors ---------- */

static vec_t scaled(vec_t a, float by) { return (vec_t){a.x * by, a.y * by, a.z * by}; }
static vec_t plus(vec_t a, vec_t b) { return (vec_t){a.x + b.x, a.y + b.y, a.z + b.z}; }
static float dot(vec_t a, vec_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float length(vec_t a) { return sqrtf(dot(a, a)); }
static vec_t unit(vec_t a) { return scaled(a, 1.0f / length(a)); }
static vec_t cross(vec_t a, vec_t b)
{
    return (vec_t){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static vec_t seen(const view_t *view, vec_t a)
{
    return (vec_t){dot(view->right, a), dot(view->up, a), dot(view->front, a)};
}

/* Turns what is seen around an axis of the reader. */
static view_t turned(const view_t *view, vec_t axis, float angle)
{
    float s = sinf(angle), c = cosf(angle), rest = 1.0f - c;
    const vec_t rows[3] = {
        {c + axis.x * axis.x * rest, axis.x * axis.y * rest - axis.z * s, axis.x * axis.z * rest + axis.y * s},
        {axis.y * axis.x * rest + axis.z * s, c + axis.y * axis.y * rest, axis.y * axis.z * rest - axis.x * s},
        {axis.z * axis.x * rest - axis.y * s, axis.z * axis.y * rest + axis.x * s, c + axis.z * axis.z * rest},
    };
    vec_t result[3];

    for (int i = 0; i < 3; i++) {
        result[i] = plus(plus(scaled(view->right, rows[i].x), scaled(view->up, rows[i].y)), scaled(view->front, rows[i].z));
    }
    return (view_t){result[0], result[1], result[2]};
}

/* ---------- the solid ---------- */

/* Half of the faces, for the dice where each face has another one across it.
 * Those two add up to one more than the sides, as in real dice. */
static int half_of_faces(int sides, vec_t half[10])
{
    static const vec_t of_6[] = {{0, 0, 1}, {0, 1, 0}, {1, 0, 0}};
    static const vec_t of_8[] = {{1, 1, 1}, {-1, 1, -1}, {-1, 1, 1}, {1, 1, -1}};
    static const vec_t of_12[] = {
        {0, 1, GOLDEN}, {1, -GOLDEN, 0}, {GOLDEN, 0, 1}, {-GOLDEN, 0, 1}, {1, GOLDEN, 0}, {0, 1, -GOLDEN},
    };
    static const vec_t of_20[] = {
        {1, 1, 1}, {-GOLDEN, 0, -1 / GOLDEN}, {1, -1, 1}, {0, 1 / GOLDEN, -GOLDEN}, {-1 / GOLDEN, GOLDEN, 0},
        {1, -1, -1}, {0, 1 / GOLDEN, GOLDEN}, {-1 / GOLDEN, -GOLDEN, 0}, {GOLDEN, 0, -1 / GOLDEN}, {-1, -1, 1},
    };
    const vec_t *from = sides == 6 ? of_6 : sides == 8 ? of_8 : sides == 12 ? of_12 : of_20;

    if (sides != 10) {
        memcpy(half, from, (size_t)(sides / 2) * sizeof(*half));
        return sides / 2;
    }
    for (int i = 0; i < 5; i++) {
        float angle = (float)(i * 2 % 5) * 72.0f * DEGREE;
        half[i] = (vec_t){cosf(angle), sinf(angle), 0.84f};
        if (i % 2 == 1) half[i] = scaled(half[i], -1.0f);
    }
    return 5;
}

static void set_faces(dice_t *dice)
{
    static const vec_t of_4[] = {{1, 1, 1}, {1, -1, -1}, {-1, 1, -1}, {-1, -1, 1}};
    int sides = kinds[dice->die].sides;
    vec_t half[10];

    memset(dice->faces, 0, sizeof(dice->faces));
    dice->face_count = sides;
    for (int i = 0; i < FACES_MAX; i++) dice->faces[i].away = 1.0f;
    if (dice->die == COIN) {
        for (int i = 0; i < 2; i++) dice->faces[i].normal = (vec_t){0, 0, i == 0 ? 1.0f : -1.0f};
    } else if (sides == 4) {
        for (int i = 0; i < 4; i++) dice->faces[i].normal = unit(of_4[i]);
    } else {
        int count = half_of_faces(sides, half);
        for (int i = 0; i < count; i++) {
            dice->faces[i].normal = unit(half[i]);
            dice->faces[sides - 1 - i].normal = scaled(dice->faces[i].normal, -1.0f);
        }
    }
}

/* Keeps the part of a face that is inside another one. */
static void cut(face_t *face, const face_t *by, uint8_t by_index)
{
    face_t old = *face;

    face->count = 0;
    for (int i = 0; i < old.count; i++) {
        int next = (i + 1) % old.count;
        float here = dot(by->normal, old.corner[i]) - by->away;
        float there = dot(by->normal, old.corner[next]) - by->away;
        bool leaves = here <= CLOSE && there > CLOSE;
        if (here <= CLOSE && face->count < CORNERS_MAX) {
            face->corner[face->count] = old.corner[i];
            face->beside[face->count++] = leaves && here >= -CLOSE ? by_index : old.beside[i];
        }
        if ((leaves && here < -CLOSE) || (here > CLOSE && there < -CLOSE)) {
            if (face->count == CORNERS_MAX) continue;
            float part = here / (here - there);
            face->corner[face->count] = plus(scaled(old.corner[i], 1.0f - part), scaled(old.corner[next], part));
            face->beside[face->count++] = leaves ? by_index : old.beside[i];
        }
    }
}

/* Which way the number stands: along the solid, or to a corner. */
static vec_t number_up(const dice_t *dice, const face_t *face)
{
    vec_t middle = scaled(face->normal, face->away);
    int best = 0;

    if (dice->face_count == 6) return fabsf(face->normal.y) > 0.9f ? (vec_t){0, 0, -face->normal.y} : (vec_t){0, 1, 0};
    for (int i = 1; i < face->count; i++) {
        if (fabsf(face->corner[i].z) > fabsf(face->corner[best].z) + CLOSE) best = i;
    }
    return unit(plus(face->corner[best], scaled(middle, -1.0f)));
}

static void build_solid(dice_t *dice)
{
    float farthest = 0;

    set_faces(dice);
    if (dice->die == COIN) {  /* round: drawn on its own */
        for (int i = 0; i < 2; i++) dice->faces[i].up = (vec_t){0, 1, 0};
        return;
    }
    for (int i = 0; i < dice->face_count; i++) {
        face_t *face = &dice->faces[i];
        vec_t across = unit(cross(fabsf(face->normal.z) < 0.9f ? (vec_t){0, 0, 1} : (vec_t){1, 0, 0}, face->normal));
        vec_t along = cross(face->normal, across);
        /* Much larger than any face; the others cut it. */
        static const int8_t signs[4][2] = {{-9, -9}, {9, -9}, {9, 9}, {-9, 9}};
        face->count = 4;
        for (int k = 0; k < 4; k++) {
            face->corner[k] = plus(scaled(face->normal, face->away), plus(scaled(across, signs[k][0]), scaled(along, signs[k][1])));
            face->beside[k] = NOBODY;
        }
        for (int k = 0; k < dice->face_count; k++) if (k != i) cut(face, &dice->faces[k], (uint8_t)k);
        for (int k = 0; k < face->count; k++) farthest = LV_MAX(farthest, length(face->corner[k]));
    }
    for (int i = 0; i < dice->face_count; i++) {
        face_t *face = &dice->faces[i];
        face->away /= farthest;
        for (int k = 0; k < face->count; k++) face->corner[k] = scaled(face->corner[k], 1.0f / farthest);
        face->up = number_up(dice, face);
        face->room = 1.0f;
        vec_t middle = scaled(face->normal, face->away);
        for (int k = 0; k < face->count; k++) {
            vec_t half_way = scaled(plus(face->corner[k], face->corner[(k + 1) % face->count]), 0.5f);
            vec_t side = unit(plus(face->corner[(k + 1) % face->count], scaled(face->corner[k], -1.0f)));
            vec_t to_edge = plus(half_way, scaled(middle, -1.0f));
            face->room = LV_MIN(face->room, length(plus(to_edge, scaled(side, -dot(to_edge, side)))));
        }
    }
}

/* ---------- light ---------- */

static float smooth(float x)
{
    x = LV_CLAMP(0.0f, x, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

static float power_32(float x)
{
    for (int i = 0; i < 5; i++) x *= x;
    return x;
}

/* 0 to 255, for glass that looks this way: one large lamp above on the left,
 * a small one below on the right, and the bright border that all glass has. */
static float light_of(vec_t normal)
{
    static const vec_t lamp = {-0.434f, 0.620f, 0.653f};
    static const vec_t half_way = {-0.239f, 0.341f, 0.909f};
    static const vec_t other = {0.480f, -0.430f, 0.765f};
    float lit = LV_MAX(dot(normal, lamp), 0.0f);
    float shine = power_32(LV_MAX(dot(normal, half_way), 0.0f));
    float second = power_32(LV_MAX(dot(normal, other), 0.0f));
    float border = 1.0f - LV_CLAMP(0.0f, normal.z, 1.0f);

    return 12.0f + 78.0f * lit * lit + 90.0f * shine + 46.0f * second + 58.0f * border * border;
}

/* Two bright windows in a dark room, seen in the faces. */
static void make_gleams(uint8_t gleams[GLEAMS])
{
    for (int i = 0; i < GLEAMS; i++) {
        float at = ((float)i / GLEAMS - 0.5f) * 2.0f * GLEAM_SPAN;
        float wide = smooth((at + 0.98f) / 0.10f) * smooth((-0.42f - at) / 0.10f);
        float narrow = smooth((at + 0.34f) / 0.06f) * smooth((-0.20f - at) / 0.06f);
        float far = smooth((at - 0.70f) / 0.25f) * smooth((1.40f - at) / 0.25f);
        gleams[i] = (uint8_t)(42.0f * wide + 32.0f * narrow + 20.0f * far);
    }
}

static void make_floor(uint8_t floor[FLOOR_STEPS])
{
    for (int i = 0; i < FLOOR_STEPS; i++) {
        float left = 1.0f - (float)i / FLOOR_STEPS;
        floor[i] = (uint8_t)(left * 255.0f);
    }
}

/* From the middle of the display to where the reader looks at that point, in
 * radii for each radius of distance. The y goes up. */
typedef struct { float x, y, step; } look_t;

static look_t look_at(const dice_t *dice, float x, float y)
{
    float step = 1.0f / (RADIUS * EYE * dice->scale);
    return (look_t){(x - MIDDLE - dice->place.x) * step, -(y - MIDDLE - dice->place.y) * step, step};
}

static point_t flat(const dice_t *dice, vec_t a)
{
    vec_t at = seen(&dice->view, a);
    float near = RADIUS * EYE / (EYE - at.z) * dice->scale;
    return (point_t){MIDDLE + dice->place.x + at.x * near, MIDDLE + dice->place.y - at.y * near};
}

/* What a flat face reflects changes evenly along it. */
typedef struct { float start, right, down; } slope_t;

static slope_t gleam_slope(const dice_t *dice, vec_t normal)
{
    static const vec_t across = {0.82f, 0.57f, 0};
    const float to_step = GLEAMS / (2.0f * GLEAM_SPAN);
    look_t corner = look_at(dice, 0, 0);
    float turned_to = 2.0f * dot(normal, across);
    float by_x = across.x - turned_to * normal.x;
    float by_y = across.y - turned_to * normal.y;
    /* The faces near the reader look farther apart than they are. */
    const float wide = 2.2f;

    return (slope_t){
        ((turned_to * normal.z) + wide * (by_x * corner.x + by_y * corner.y)) * to_step + GLEAMS / 2,
        wide * by_x * corner.step * to_step, -wide * by_y * corner.step * to_step,
    };
}

/* ---------- faces ---------- */

typedef struct {
    float start, right, down;  /* pixels inside this edge */
    bool outline;              /* nothing on the other side */
    uint8_t light[BEVEL_STEPS + 1];  /* from the edge to the flat part */
} edge_t;

static int prepare_edges(const dice_t *dice, const face_t *face, vec_t normal, const float *front, float strength, edge_t edges[EDGES_MAX],
                         float *top, float *bottom)
{
    point_t corners[EDGES_MAX], middle = {0, 0};
    int count = LV_MIN(face->count, EDGES_MAX);

    *top = SIZE;
    *bottom = 0;
    for (int k = 0; k < count; k++) {
        corners[k] = flat(dice, face->corner[k]);
        middle.x += corners[k].x / (float)count;
        middle.y += corners[k].y / (float)count;
        *top = LV_MIN(*top, corners[k].y);
        *bottom = LV_MAX(*bottom, corners[k].y);
    }
    for (int k = 0; k < count; k++) {
        point_t a = corners[k], b = corners[(k + 1) % count];
        float dx = b.x - a.x, dy = b.y - a.y;
        float len = LV_MAX(sqrtf(dx * dx + dy * dy), 0.01f);
        edge_t *edge = &edges[k];
        edge->right = dy / len;
        edge->down = -dx / len;
        edge->start = -(a.x * edge->right + a.y * edge->down);
        if (edge->start + middle.x * edge->right + middle.y * edge->down < 0) {
            edge->right = -edge->right;
            edge->down = -edge->down;
            edge->start = -edge->start;
        }
        int beside = face->beside[k];
        vec_t other = beside == NOBODY ? normal : seen(&dice->view, dice->faces[beside].normal);
        edge->outline = beside == NOBODY || front[beside] <= 0;
        for (int i = 0; i <= BEVEL_STEPS; i++) {
            float near = 1.0f - (float)i / BEVEL_STEPS;
            /* The other face does the second half of the turn. */
            vec_t here = unit(plus(scaled(normal, 1.0f - 0.5f * near), scaled(other, 0.5f * near)));
            float line = near * near * near;
            float light = light_of(here) + (edge->outline ? 104.0f : 76.0f) * line;
            edge->light[i] = (uint8_t)LV_MIN(light * strength, 255.0f);
        }
    }
    return count;
}

/* The part of a row that is inside, this far from the edges. False if there is none. */
static bool find_span(const edge_t *edges, int count, int y, float margin, int *first, int *last)
{
    float low = 0, high = SIZE - 1;

    for (int k = 0; k < count; k++) {
        float here = edges[k].start + edges[k].down * (float)y - margin + (edges[k].outline ? 0.5f : 0.0f);
        if (edges[k].right > 0.0001f) low = LV_MAX(low, -here / edges[k].right);
        else if (edges[k].right < -0.0001f) high = LV_MIN(high, -here / edges[k].right);
        else if (here < 0) return false;
    }
    *first = (int)ceilf(low);
    *last = (int)floorf(high);
    return *first <= *last;
}

/* This runs for most of the time of a frame. */
static void draw_face(dice_t *dice, const face_t *face, const float *front, float strength)
{
    vec_t normal = seen(&dice->view, face->normal);
    slope_t gleam = gleam_slope(dice, normal);
    edge_t edges[EDGES_MAX];
    float top, bottom;
    int count = prepare_edges(dice, face, normal, front, strength, edges, &top, &bottom);
    int bevel = (int)(BEVEL * dice->scale * FINE);
    int to_step = BEVEL_STEPS * 65536 / bevel;
    int gleam_strength = (int)(strength * 256.0f);
    int gleam_right = (int)(gleam.right * 1024.0f);
    int flat_light = edges[0].light[BEVEL_STEPS];  /* the same for all edges */
    int right[EDGES_MAX];

    for (int k = 0; k < count; k++) right[k] = (int)(edges[k].right * FINE);
    for (int y = LV_MAX((int)top - 1, 0); y <= LV_MIN((int)bottom + 1, SIZE - 1); y++) {
        int away[EDGES_MAX];
        int first, last, flat_first, flat_last;
        if (!find_span(edges, count, y, 0, &first, &last)) continue;
        if (!find_span(edges, count, y, BEVEL * dice->scale + 0.6f, &flat_first, &flat_last)) flat_first = flat_last = SIZE;
        for (int k = 0; k < count; k++) away[k] = (int)((edges[k].start + edges[k].down * (float)y + edges[k].right * (float)first) * FINE);
        int at = (int)((gleam.start + gleam.down * (float)y + gleam.right * (float)first) * 1024.0f);
        uint8_t *pixel = &dice->light[y * SIZE + first];
        for (int x = first; x <= last; x++, pixel++, at += gleam_right) {
            if (x == flat_first) {  /* most of the face: no edge changes it */
                for (; x <= flat_last; x++, pixel++, at += gleam_right) {
                    int light = flat_light + (dice->gleams[LV_CLAMP(0, at >> 10, GLEAMS - 1)] * gleam_strength >> 8) + (*pixel >> 1);
                    *pixel = (uint8_t)LV_MIN(light, 255);
                }
                for (int k = 0; k < count; k++) away[k] += right[k] * (flat_last - flat_first + 1);
                if (x > last) break;
            }
            int nearest = away[0], which = 0;
            for (int k = 1; k < count; k++) {
                if (away[k] < nearest) {
                    nearest = away[k];
                    which = k;
                }
            }
            for (int k = 0; k < count; k++) away[k] += right[k];
            int step = nearest <= 0 ? 0 : nearest >= bevel ? BEVEL_STEPS : nearest * to_step >> 16;
            int light = edges[which].light[step];
            light += (dice->gleams[LV_CLAMP(0, at >> 10, GLEAMS - 1)] * step / BEVEL_STEPS) * gleam_strength >> 8;
            light += *pixel >> 1;  /* the far side, through the glass */
            if (nearest < FINE / 2 && edges[which].outline) light = light * LV_MAX(nearest + FINE / 2, 0) / FINE;
            *pixel = (uint8_t)LV_MIN(light, 255);
        }
    }
}

/* The far side: its light, and thin lines where its faces meet. */
static void draw_far_face(dice_t *dice, const face_t *face, const float *front, float strength)
{
    /* Seen from inside. */
    vec_t normal = scaled(seen(&dice->view, face->normal), -1.0f);
    edge_t edges[EDGES_MAX];
    float top, bottom;
    int count = prepare_edges(dice, face, normal, front, strength, edges, &top, &bottom);
    int light = (int)((light_of(normal) * 0.35f) * strength);
    float line = (dice->face_count > 12 ? 24.0f : 62.0f) * strength;  /* many lines hide the numbers */

    for (int y = LV_MAX((int)top, 0); y <= LV_MIN((int)bottom + 1, SIZE - 1); y++) {
        int first, last, flat_first, flat_last;
        for (int k = 0; k < count; k++) edges[k].outline = false;
        if (!find_span(edges, count, y, 0, &first, &last)) continue;
        if (!find_span(edges, count, y, 1.3f, &flat_first, &flat_last)) flat_first = flat_last = SIZE;
        for (int x = first; x <= last; x++) {
            if (x == flat_first) {
                memset(&dice->light[y * SIZE + x], light, (size_t)(flat_last - x + 1));
                x = flat_last;
                continue;
            }
            float nearest = SIZE;
            for (int k = 0; k < count; k++) nearest = LV_MIN(nearest, edges[k].start + edges[k].down * (float)y + edges[k].right * (float)x);
            dice->light[y * SIZE + x] = (uint8_t)(light + (nearest < 1.3f ? (int)((1.3f - nearest) * line) : 0));
        }
    }
}

/* ---------- numbers ---------- */

static void make_digit(uint8_t *cell, int digit, bool line, float *wide)
{
    const lv_font_fmt_txt_dsc_t *font = ar_font_112.dsc;
    const lv_font_fmt_txt_glyph_dsc_t *glyph = &font->glyph_dsc[FIRST_GLYPH + digit];
    const uint8_t *bits = &font->glyph_bitmap[glyph->bitmap_index];
    int left = (CELL_WIDE - glyph->box_w) / 2, top = (CELL_HIGH - glyph->box_h) / 2;

    for (int i = 0; i < glyph->box_w * glyph->box_h; i++) {  /* 4 bits for each point */
        int value = i % 2 == 0 ? bits[i / 2] >> 4 : bits[i / 2] & 15;
        cell[(top + i / glyph->box_w) * CELL_WIDE + left + i % glyph->box_w] = (uint8_t)(value * 17);
    }
    for (int y = CELL_HIGH - 8; line && y < CELL_HIGH - 1; y++) memset(&cell[y * CELL_WIDE + left + 6], 255, (size_t)glyph->box_w - 12);
    *wide = (float)glyph->box_w / DIGIT_HIGH;
}

static void make_digits(dice_t *dice)
{
    for (int i = 0; i < CELLS; i++) {
        make_digit(dice->digits[0][i], i < 10 ? i : i == 10 ? 6 : 9, i >= 10, &dice->digit_wide[i]);
        for (int level = 1; level < CELL_LEVELS; level++) {
            const uint8_t *from = dice->digits[level - 1][i];
            int wide = CELL_WIDE >> level, high = CELL_HIGH >> level;
            for (int y = 0; y < high; y++) {
                for (int x = 0; x < wide; x++) {
                    const uint8_t *four = &from[2 * y * 2 * wide + 2 * x];
                    dice->digits[level][i][y * wide + x] = (uint8_t)((four[0] + four[1] + four[2 * wide] + four[2 * wide + 1]) / 4);
                }
            }
        }
    }
}

/* Between the four points around. at_x and at_y in parts of FINE. */
static inline int sample(const uint8_t *cell, int wide, int high, int at_x, int at_y)
{
    int x = at_x >> 8, y = at_y >> 8;

    if (x < 0 || y < 0 || x >= wide - 1 || y >= high - 1) return 0;
    const uint8_t *at = &cell[y * wide + x];
    int part = at_x & 255, below = at_y & 255;
    int upper = at[0] * (FINE - part) + at[1] * part;
    int lower = at[wide] * (FINE - part) + at[wide + 1] * part;
    return (upper * (FINE - below) + lower * below) >> 16;
}

/* Follows the look of the reader to the plane of a face: how far along right
 * and up of the face it lands. Both change evenly but for one division. */
typedef struct { vec_t right, up, normal; float reach; } plane_t;

static plane_t plane_of(const dice_t *dice, const face_t *face)
{
    plane_t plane = {.up = seen(&dice->view, face->up), .normal = seen(&dice->view, face->normal)};
    plane.right = cross(plane.up, plane.normal);
    plane.reach = plane.normal.z * EYE - face->away;
    return plane;
}

static inline point_t land(const plane_t *plane, float x, float y)
{
    float far = plane->reach / (plane->normal.z - plane->normal.x * x - plane->normal.y * y);
    return (point_t){far * (plane->right.x * x + plane->right.y * y - plane->right.z) + plane->right.z * EYE,
                     far * (plane->up.x * x + plane->up.y * y - plane->up.z) + plane->up.z * EYE};
}

/* One digit, engraved and full of light. x: of its middle, in radii. */
static void draw_digit(dice_t *dice, const face_t *face, int cell, float x, float height, int strength, int glow)
{
    static const vec_t lamp = {-0.434f, 0.620f, 0.653f};
    plane_t plane = plane_of(dice, face);
    vec_t right = cross(face->up, face->normal);
    vec_t middle = plus(scaled(face->normal, face->away), scaled(right, x));
    float texel = height / DIGIT_HIGH;  /* in radii */
    float half_wide = CELL_WIDE / 2 * texel, half_high = CELL_HIGH / 2 * texel;
    float left = SIZE, top = SIZE, last = 0, bottom = 0;

    for (int i = 0; i < 4; i++) {
        point_t at = flat(dice, plus(middle, plus(scaled(right, i % 2 == 0 ? -half_wide : half_wide), scaled(face->up, i < 2 ? -half_high : half_high))));
        left = LV_MIN(left, at.x);
        last = LV_MAX(last, at.x);
        top = LV_MIN(top, at.y);
        bottom = LV_MAX(bottom, at.y);
    }
    /* The smaller drawings, for a digit that covers few pixels. */
    float shrunk = 1.0f / (texel * RADIUS * dice->scale);
    int level = shrunk < 1.6f ? 0 : shrunk < 3.2f ? 1 : 2;
    int wide = CELL_WIDE >> level, high = CELL_HIGH >> level;
    const uint8_t *drawing = dice->digits[level][cell];
    const uint8_t *blurred = dice->digits[CELL_LEVELS - 1][cell];
    float to_cell = (float)FINE / (texel * (float)(1 << level));
    /* One pixel to the lamp, along the face. */
    float side = LV_MAX(shrunk, 1.0f) * 1.1f * FINE / (float)(1 << level);
    int lamp_x = (int)(dot(plane.right, lamp) * side), lamp_y = (int)(-dot(plane.up, lamp) * side);

    for (int y = LV_MAX((int)top, 0); y <= LV_MIN((int)bottom + 1, SIZE - 1); y++) {
        look_t look = look_at(dice, (float)LV_MAX((int)left, 0), (float)y);
        uint8_t *pixel = &dice->light[y * SIZE + LV_MAX((int)left, 0)];
        point_t next = land(&plane, look.x, look.y);
        int u = 0, v = 0, u_step = 0, v_step = 0, exact = 0;
        for (int column = LV_MAX((int)left, 0); column <= LV_MIN((int)last + 1, SIZE - 1); column++, pixel++, u += u_step, v += v_step) {
            if (exact-- == 0) {  /* a straight line is close enough between these */
                point_t at = next;
                look.x += look.step * LAND_EVERY;
                next = land(&plane, look.x, look.y);
                u = (int)((at.x - x + half_wide) * to_cell - FINE / 2);
                v = (int)((half_high - at.y) * to_cell - FINE / 2);
                u_step = (int)((next.x - at.x) * to_cell / LAND_EVERY);
                v_step = (int)((at.y - next.y) * to_cell / LAND_EVERY);
                exact = LAND_EVERY - 1;
            }
            int light = *pixel;
            int ink = sample(drawing, wide, high, u, v);
            int beside = sample(drawing, wide, high, u - lamp_x, v - lamp_y);
            if (ink == 0 && beside == 0 && glow == 0) continue;
            if (ink > 0 || glow > 0) {
                light += (255 - light) * (ink * strength >> 8) >> 8;
                light -= (beside - ink) * strength >> 10;
            } else {
                /* The cut casts a shadow on the side of the lamp. */
                light -= light * (beside * strength >> 8) >> 9;
            }
            if (glow > 0) {
                int shift = CELL_LEVELS - 1 - level;
                light += sample(blurred, CELL_WIDE >> (CELL_LEVELS - 1), CELL_HIGH >> (CELL_LEVELS - 1), u >> shift, v >> shift) * glow >> 8;
            }
            *pixel = (uint8_t)LV_CLAMP(0, light, 255);
        }
    }
}

static void draw_number(dice_t *dice, int index, float lift, float strength)
{
    const face_t *face = &dice->faces[index];
    int number = index + 1;
    int cells[2] = {number / 10, number % 10};
    int first = number < 10 ? 1 : 0;
    float gap = 0.07f, wide = first == 0 ? gap : 0;

    /* A six is not a nine. */
    if (first == 1 && dice->face_count > 8 && (number == 6 || number == 9)) cells[1] = number == 6 ? 10 : 11;
    for (int i = first; i < 2; i++) wide += dice->digit_wide[cells[i]];
    float height = (1.58f + 0.14f * lift) * face->room / sqrtf(1.0f + wide * wide);
    float x = -wide / 2;
    for (int i = first; i < 2; i++) {
        float half = dice->digit_wide[cells[i]] / 2;
        draw_digit(dice, face, cells[i], (x + half) * height, height, (int)(strength * 256.0f), (int)(lift * 120.0f));
        x += 2 * half + gap;
    }
}

/* ---------- coin ---------- */

/* The two sides of the coin: a head and a crown. In hundredths of the radius,
 * x to the right and y down. */
#define POINTS_MAX 27
typedef struct {
    int count;
    bool filled;  /* closed, and higher than what is around */
    bool soft;    /* a curve through the points */
    int8_t at[POINTS_MAX][2];
} line_t;

static const line_t head[] = {
    {27, true, true, {{-34, 62}, {-26, 36}, {-42, 18}, {-50, -6}, {-48, -30}, {-36, -50}, {-16, -62}, {6, -64}, {24, -56}, {35, -42},
              {38, -26}, {36, -14}, {40, -6}, {53, 10}, {51, 15}, {42, 17}, {45, 24}, {39, 28}, {43, 34}, {37, 39}, {38, 48},
              {31, 56}, {18, 56}, {8, 50}, {10, 62}, {-10, 67}, {-22, 66}}},
    {3, false, true, {{20, -10}, {27, -14}, {33, -11}}},
    {5, false, true, {{35, -42}, {14, -36}, {6, -20}, {4, -2}, {-6, 8}}},
    {4, false, true, {{-6, 8}, {-14, 0}, {-12, -10}, {-2, -12}}},
    {4, false, true, {{-49, -10}, {-34, -14}, {-20, -26}, {-6, -48}}},
    {4, false, true, {{-42, 14}, {-30, 10}, {-22, 0}, {-18, -12}}},
};
static const line_t crown[] = {
    {7, true, false, {{-46, 26}, {-58, -26}, {-27, -2}, {0, -44}, {27, -2}, {58, -26}, {46, 26}}},
    {4, true, false, {{-46, 36}, {46, 36}, {46, 52}, {-46, 52}}},
    {1, false, false, {{-58, -34}}}, {1, false, false, {{0, -53}}}, {1, false, false, {{58, -34}}},
    {1, false, false, {{-24, 14}}}, {1, false, false, {{0, 10}}}, {1, false, false, {{24, 14}}},
};

#define CURVE 5  /* pieces between two points */

static int trace(const line_t *line, point_t points[POINTS_MAX * CURVE + 1])
{
    int used = 0;

    for (int i = 0; i < line->count; i++) {
        const int8_t *near[4];
        for (int k = 0; k < 4; k++) {
            int at = i + k - 1;
            near[k] = line->at[line->filled ? (at + line->count) % line->count : LV_CLAMP(0, at, line->count - 1)];
        }
        bool last = !line->filled && i == line->count - 1;
        for (int k = 0; k < (line->soft && !last ? CURVE : 1); k++) {
            float s = (float)k / CURVE, both[2];
            for (int c = 0; c < 2; c++) {
                float a = near[0][c], b = near[1][c], d = near[2][c], e = near[3][c];
                both[c] = b + 0.5f * s * (d - a + s * (2 * a - 5 * b + 4 * d - e + s * (3 * (b - d) + e - a)));
            }
            points[used++] = (point_t){SIZE / 2 * (1.0f + both[0] / 100.0f), SIZE / 2 * (1.0f + both[1] / 100.0f)};
        }
    }
    return used;
}

static float away_from(point_t at, point_t a, point_t b)
{
    float dx = b.x - a.x, dy = b.y - a.y;
    float along = ((at.x - a.x) * dx + (at.y - a.y) * dy) / LV_MAX(dx * dx + dy * dy, 0.0001f);
    along = LV_CLAMP(0.0f, along, 1.0f);
    dx = a.x + dx * along - at.x;
    dy = a.y + dy * along - at.y;
    return sqrtf(dx * dx + dy * dy);
}

/* Adds one line to the heights. */
static void raise(uint8_t *heights, const line_t *line, point_t *points)
{
    int count = trace(line, points);
    float left = SIZE, right = 0, top = SIZE, bottom = 0;

    for (int i = 0; i < count; i++) {
        left = LV_MIN(left, points[i].x);
        right = LV_MAX(right, points[i].x);
        top = LV_MIN(top, points[i].y);
        bottom = LV_MAX(bottom, points[i].y);
    }
    for (int y = LV_MAX((int)top - 6, 0); y < LV_MIN((int)bottom + 6, SIZE); y++) {
        for (int x = LV_MAX((int)left - 6, 0); x < LV_MIN((int)right + 6, SIZE); x++) {
            point_t at = {(float)x + 0.5f, (float)y + 0.5f};
            float away = SIZE;
            bool inside = false;
            for (int i = 0; i < count; i++) {
                point_t a = points[i], b = points[line->filled ? (i + 1) % count : LV_MIN(i + 1, count - 1)];
                away = LV_MIN(away, away_from(at, a, b));
                if ((a.y > at.y) != (b.y > at.y) && at.x < a.x + (at.y - a.y) * (b.x - a.x) / (b.y - a.y)) inside = !inside;
            }
            uint8_t *height = &heights[y * SIZE + x];
            if (line->filled) {
                /* Round at the border, like something pressed in metal. */
                if (inside) *height = (uint8_t)(70.0f + 150.0f * smooth((away + 1.0f) / 7.0f));
            } else if (line->count == 1) {
                *height = (uint8_t)LV_MAX(*height, 230.0f * smooth((5.0f - away) / 4.0f));
            } else {
                *height = (uint8_t)((float)*height * (1.0f - 0.5f * smooth((2.2f - away) / 1.8f)));
            }
        }
    }
}

static void make_side(relief_t *relief, uint8_t *heights, const line_t *lines, int count)
{
    static const uint8_t base = 40;
    point_t *points = malloc((POINTS_MAX * CURVE + 1) * sizeof(*points));

    if (points == NULL) return;  /* smooth, then: the title still tells the side */
    memset(heights, base, SIZE * SIZE);
    for (int i = 0; i < count; i++) raise(heights, &lines[i], points);
    free(points);
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            float right = ((float)x + 0.5f) / (SIZE / 2) - 1.0f, down = ((float)y + 0.5f) / (SIZE / 2) - 1.0f;
            float away = sqrtf(right * right + down * down);
            float height = heights[y * SIZE + x];
            /* The raised rim, and the beads inside it. */
            height = LV_MAX(height, 235.0f * smooth((away - 0.875f) / 0.045f) * smooth((1.03f - away) / 0.06f));
            float turn = atan2f(down, right) * 48.0f / (2.0f * 3.14159265f);
            float beside = (turn - floorf(turn) - 0.5f) * 0.108f, inward = away - 0.815f;
            height = LV_MAX(height, 200.0f * smooth((0.036f - sqrtf(beside * beside + inward * inward)) / 0.028f));
            heights[y * SIZE + x] = (uint8_t)height;
        }
    }
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const uint8_t *at = &heights[y * SIZE + x];
            int right = at[x < SIZE - 1 ? 1 : 0] - at[x > 0 ? -1 : 0];
            int up = at[y > 0 ? -SIZE : 0] - at[y < SIZE - 1 ? SIZE : 0];
            relief[y * SIZE + x] = (relief_t){*at, (int8_t)LV_CLAMP(-127, right, 127), (int8_t)LV_CLAMP(-127, up, 127)};
        }
    }
}

typedef struct {
    int side;        /* the one that the reader sees */
    vec_t eye;       /* seen from the coin */
    vec_t start, right, down;  /* how a look goes, seen from the coin */
    float base;
    int lamp_right, lamp_up;
    slope_t gleam;
    float strength;
} coin_t;

/* The light of the coin at this point, or 0 beside it. row: the look where the
 * row begins. */
static inline int coin_light(const dice_t *dice, const coin_t *coin, vec_t row, float x, float y)
{
    vec_t way = {row.x + coin->right.x * x, row.y + coin->right.y * x, row.z + coin->right.z * x};
    float plane = coin->side == 0 ? COIN_HALF : -COIN_HALF;
    float far = (plane - coin->eye.z) / way.z;
    float right = coin->eye.x + far * way.x, up = coin->eye.y + far * way.y;

    if (far > 0 && right * right + up * up <= 1.0f) {
        if (coin->side == 1) right = -right;  /* as someone sees it who turned the coin */
        int at_x = LV_CLAMP(0, (int)(((right + 1.0f) * (SIZE / 2) - 0.5f) * FINE), (SIZE - 1) * FINE - 1);
        int at_y = LV_CLAMP(0, (int)(((1.0f - up) * (SIZE / 2) - 0.5f) * FINE), (SIZE - 1) * FINE - 1);
        const relief_t *at = &dice->relief[coin->side][(at_y >> 8) * SIZE + (at_x >> 8)];
        int height, grows_right, grows_up;  /* in parts of FINE */
        if (dice->fast) {
            height = at->height * FINE;
            grows_right = at->right * FINE;
            grows_up = at->up * FINE;
        } else {
            int part = at_x & 255, below = at_y & 255;
            int d = part * below >> 8, c = below - d, b = part - d, a = FINE - part - c;
            const relief_t *under = at + SIZE;
            height = a * at[0].height + b * at[1].height + c * under[0].height + d * under[1].height;
            grows_right = a * at[0].right + b * at[1].right + c * under[0].right + d * under[1].right;
            grows_up = a * at[0].up + b * at[1].up + c * under[0].up + d * under[1].up;
        }
        int slant = -(grows_right * coin->lamp_right + grows_up * coin->lamp_up) >> 8;
        int gleam = (int)(coin->gleam.start + coin->gleam.right * x + coin->gleam.down * y) - ((grows_right + grows_up) * 90 >> 16);
        float light = coin->base * (0.45f + (float)height * (1.0f / (235.0f * FINE))) + (float)slant * (1.5f / FINE) +
                      0.9f * dice->gleams[LV_CLAMP(0, gleam, GLEAMS - 1)];
        return LV_CLAMP(1, (int)(light * coin->strength), 255);
    }
    /* Its border: a cylinder. */
    float a = way.x * way.x + way.y * way.y, b = coin->eye.x * way.x + coin->eye.y * way.y;
    float inside = b * b - a * (coin->eye.x * coin->eye.x + coin->eye.y * coin->eye.y - 1.0f);
    if (inside < 0 || a < 0.000001f) return 0;
    far = (-b - sqrtf(inside)) / a;
    float deep = coin->eye.z + far * way.z;
    if (far <= 0 || fabsf(deep) > COIN_HALF) return 0;
    right = coin->eye.x + far * way.x;
    up = coin->eye.y + far * way.y;
    float light = light_of(seen(&dice->view, (vec_t){right, up, 0}));
    float turn = atan2f(up, right) * 60.0f / 3.14159265f;
    turn = fabsf(turn - floorf(turn) - 0.5f) * 2.0f;
    float lip = smooth((fabsf(deep) - 0.6f * COIN_HALF) / (0.4f * COIN_HALF));
    light = light * (0.35f + 0.75f * LV_MAX(turn, lip)) + 60.0f * lip;
    return LV_CLAMP(1, (int)(light * coin->strength), 255);
}

static void draw_coin(dice_t *dice, float strength)
{
    static const vec_t lamp = {-0.434f, 0.620f, 0.653f};
    const view_t *view = &dice->view;
    coin_t coin = {.strength = strength};
    vec_t right = {1, 0, 0}, up = {0, 1, 0};

    /* The other way around: from the reader to the coin. */
    look_t corner = look_at(dice, 0, 0);
    coin.right = scaled(view->right, corner.step);
    coin.down = scaled(view->up, -corner.step);
    coin.start = plus(plus(scaled(view->right, corner.x), scaled(view->up, corner.y)), scaled(view->front, -1.0f));
    coin.eye = scaled(view->front, EYE);
    coin.side = coin.eye.z >= 0 ? 0 : 1;
    vec_t normal = seen(view, (vec_t){0, 0, coin.side == 0 ? 1.0f : -1.0f});
    if (coin.side == 1) right.x = -1.0f;
    coin.base = light_of(normal) + 14.0f;
    coin.lamp_right = (int)(dot(seen(view, right), lamp) * FINE);
    coin.lamp_up = (int)(dot(seen(view, up), lamp) * FINE);
    coin.gleam = gleam_slope(dice, normal);

    /* It is never larger than this, however it is turned. */
    float reach = RADIUS * dice->scale * 1.16f + 1.0f;
    memset(dice->light, 0, sizeof(dice->light));
    for (int y = 0; y < SIZE; y++) {
        float down = (float)y - MIDDLE - dice->place.y;
        if (fabsf(down) >= reach) continue;
        float half = sqrtf(reach * reach - down * down);
        int first = LV_MAX((int)(MIDDLE + dice->place.x - half), 0), last = LV_MIN((int)(MIDDLE + dice->place.x + half) + 1, SIZE - 1);
        vec_t row = plus(coin.start, scaled(coin.down, (float)y));
        if (dice->fast) {
            for (int x = first & ~1; x <= last; x += 2) {
                memset(&dice->light[y * SIZE + x], coin_light(dice, &coin, row, (float)x + 0.5f, (float)y), 2);
            }
            continue;
        }
        for (int x = first; x <= last; x++) dice->light[y * SIZE + x] = (uint8_t)coin_light(dice, &coin, row, (float)x, (float)y);
    }
    if (dice->fast) return;
    /* Four looks where it begins and ends, for a smooth border. */
    for (int y = 1; y < SIZE - 1; y++) {
        for (int x = 1; x < SIZE - 1; x++) {
            uint8_t *pixel = &dice->light[y * SIZE + x];
            bool in = *pixel != 0;
            if (in == (pixel[-1] != 0) && in == (pixel[1] != 0) && in == (pixel[-SIZE] != 0) && in == (pixel[SIZE] != 0)) continue;
            int sum = 0;
            for (int i = 0; i < 4; i++) {
                float at_y = (float)y + (i < 2 ? -0.25f : 0.25f);
                sum += coin_light(dice, &coin, plus(coin.start, scaled(coin.down, at_y)), (float)x + (i % 2 == 0 ? -0.25f : 0.25f), at_y);
            }
            *pixel = (uint8_t)(sum / 4);
        }
    }
}

/* ---------- the whole picture ---------- */

_Static_assert(SIZE % 2 == 0, "the table is drawn two by two");

/* The table: a little light, and the shadow of the solid on it. */
static void draw_floor(dice_t *dice, float flash)
{
    int light = (int)(42.0f + 70.0f * flash);
    float wide = RADIUS * dice->scale * (1.02f + 0.25f * dice->height);
    int middle_x = (int)(MIDDLE + dice->place.x + 7.0f + 22.0f * dice->height);
    int middle_y = (int)(MIDDLE + dice->place.y + 10.0f + 30.0f * dice->height);
    int dark = (int)(255.0f * (1.0f - 0.45f * dice->height));
    int to_step = (int)(FLOOR_STEPS * 1024.0f / (wide * wide * 1.35f));

    /* It changes slowly: once for each four pixels is enough. */
    for (int y = 0; y < SIZE; y += 2) {
        uint8_t *pixel = &dice->light[y * SIZE];
        for (int x = 0; x < SIZE; x += 2, pixel += 2) {
            if (pixel[0] >= light && pixel[1] >= light && pixel[SIZE] >= light && pixel[SIZE + 1] >= light) continue;
            int away = ((x - SIZE / 2) * (x - SIZE / 2) + (y - SIZE / 2) * (y - SIZE / 2)) * FLOOR_STEPS / (SIZE * SIZE / 4 + 1);
            if (away >= FLOOR_STEPS) continue;
            int step = ((x - middle_x) * (x - middle_x) + (y - middle_y) * (y - middle_y)) * to_step >> 10;
            int here = light * (dice->floor[away] + 60) >> 8;
            if (step < FLOOR_STEPS) here -= here * LV_MIN(dice->floor[step] * 3 * dark >> 8, 255) >> 8;
            for (int i = 0; i < 4; i++) {
                uint8_t *one = &pixel[(i >> 1) * SIZE + (i & 1)];
                if (here > *one) *one = (uint8_t)here;
            }
        }
    }
}

/* chosen: the face with the result, or -1 for none. */
static void draw_solid(dice_t *dice, int chosen, float flash)
{
    float front[FACES_MAX];  /* more than 0: this face is seen */
    float others = 1.0f - 0.35f * dice->lift;

    if (dice->die == COIN) {
        draw_coin(dice, 1.0f + 0.12f * dice->lift);
        draw_floor(dice, flash);
        return;
    }
    memset(dice->light, 0, sizeof(dice->light));
    for (int i = 0; i < dice->face_count; i++) front[i] = seen(&dice->view, dice->faces[i].normal).z - dice->faces[i].away / EYE;
    for (int i = 0; i < dice->face_count; i++) if (front[i] <= 0) draw_far_face(dice, &dice->faces[i], front, others);
    for (int i = 0; i < dice->face_count; i++) if (front[i] > 0) draw_face(dice, &dice->faces[i], front, i == chosen ? 1.0f + 0.10f * dice->lift : others);
    for (int i = 0; i < dice->face_count; i++) {
        if (front[i] < 0.18f) continue;
        draw_number(dice, i, i == chosen ? dice->lift : 0, i == chosen ? 1.0f : smooth((front[i] - 0.12f) * 2.4f) * 0.86f * (1.0f - 0.55f * dice->lift));
    }
    draw_floor(dice, flash);
}

/* ---------- movement ---------- */

/* 0 to 1, slower at the end. */
static float ease(int elapsed, int duration)
{
    float left = 1.0f - LV_CLAMP(0.0f, (float)elapsed / (float)duration, 1.0f);
    return 1.0f - left * left * left;
}

/* The face looks at the reader, a little turned to show the solid. After the
 * roll it turns the rest of the way, but never so much that it looks flat. */
static view_t resting(const dice_t *dice, int index)
{
    const face_t *face = &dice->faces[index];
    const die_t *kind = &kinds[dice->die];
    view_t view = {cross(face->up, face->normal), face->up, face->normal};
    float down = (float)kind->tilt_down * (1.0f - 0.25f * dice->lift);
    float side = (float)kind->tilt_side * (1.0f - 0.25f * dice->lift);

    if (kind->has_tip) {
        view.up = (vec_t){0, 0, face->normal.z > 0 ? 1.0f : -1.0f};
        view.front = unit((vec_t){face->normal.x, face->normal.y, 0});
        view.right = cross(view.up, view.front);
        down = (float)kind->tilt_down + 8.0f * dice->lift;
    }
    view = turned(&view, (vec_t){0, 1, 0}, -side * DEGREE);
    return turned(&view, (vec_t){1, 0, 0}, down * DEGREE);
}

/* It falls, and jumps twice, each time less. Returns how high it is, and in
 * hit how much it has just touched the table. */
static float jump(float time, float *hit)
{
    static const struct { float begin, end, high; } jumps[] = {{-0.34f, 0.34f, 1.0f}, {0.34f, 0.66f, 0.42f}, {0.66f, 0.86f, 0.13f}};

    *hit = 0;
    for (int i = 0; i < 3; i++) {
        float since = time - jumps[i].end;
        if (since >= 0 && since < 0.14f) *hit = LV_MAX(*hit, jumps[i].high * (1.0f - since / 0.14f));
        if (time < jumps[i].begin || time >= jumps[i].end) continue;
        float at = (time - jumps[i].begin) / (jumps[i].end - jumps[i].begin) * 2.0f - 1.0f;
        return jumps[i].high * (1.0f - at * at);
    }
    return 0;
}

/* time: of the roll, 0 to 1. lit: of the outer rings. */
static void draw(dice_t *dice, float time, float lit, float flash, float lift)
{
    ar_ring_t looks[AR_RING_GROUPS];
    int index = dice->result > 0 ? dice->result - 1 : kinds[dice->die].sides - 1;
    float done = ease((int)(time * 1000.0f), 1000);
    float left = 1.0f - done;
    float hit = 0;

    if (dice->rings == NULL) return;
    dice->lift = lift;
    dice->height = time < 1.0f ? jump(time, &hit) : 0;
    const ar_ring_wave_t waves[] = {
        {176 + (int)((1.0f - flash) * 184.0f), 4, (int)(flash * 220.0f)},
        {176 + (int)((1.0f - hit) * 60.0f), 5, (int)(hit * 130.0f)},
    };
    for (int i = 0; i < AR_RING_GROUPS; i++) {
        bool outer = i >= AR_RING_HEAVY;
        looks[i].turn = (int)((float)-ring_turns[i] * left);
        looks[i].open = AR_RINGS_FULL;
        /* The inner ones never go out. */
        looks[i].light = (int)(outer ? lit * 230.0f : 120.0f + lit * 130.0f);
    }
    dice->view = resting(dice, index);
    dice->fast = left > 0.02f;
    if (left > 0 && dice->die == COIN) {
        dice->view = turned(&dice->view, dice->spin_axis, left * 1440.0f * DEGREE);
    } else if (left > 0) {
        /* It rolls one way while it turns on itself, and stops both together. */
        dice->view = turned(&dice->view, (vec_t){0, 0, 1}, left * left * 200.0f * DEGREE);
        dice->view = turned(&dice->view, dice->spin_axis, left * 800.0f * DEGREE);
    }
    if (dice->facing != 0) dice->view = turned(&dice->view, (vec_t){0, 0, 1}, -dice->facing * DEGREE);
    /* It comes from far, and from the side it rolls from. Higher is nearer. */
    float far = left * left;
    dice->scale = 1.0f - 0.42f * far - 0.10f * left + 0.09f * dice->height;
    dice->scale = LV_MIN(dice->scale, 1.0f);
    dice->place = (point_t){-dice->spin_axis.y * left * 30.0f, dice->spin_axis.x * left * 30.0f - 9.0f * dice->height};
    draw_solid(dice, dice->result > 0 && !dice->rolling ? index : -1, LV_MAX(flash, hit));
    ar_rings_draw(dice->rings, looks, waves, 2);
    ar_rings_draw_middle(dice->rings, dice->light);
}

static void show_words(dice_t *dice)
{
    static const char *const coin[] = {"Cara", "Coroa"};
    const die_t *kind = &kinds[dice->die];
    char text[48] = "Antes: ";

    if (dice->result == 0) lv_label_set_text(dice->title, kind->name);
    else if (dice->die == COIN) lv_label_set_text(dice->title, coin[dice->result - 1]);
    else lv_label_set_text_fmt(dice->title, "%s: %d", kind->name, dice->result);
    for (int i = 0; i < dice->previous_count; i++) {
        size_t used = lv_strlen(text);
        if (i > 0) used += (size_t)lv_snprintf(text + used, sizeof(text) - used, ", ");
        if (dice->die == COIN) lv_snprintf(text + used, sizeof(text) - used, "%s", coin[dice->previous[i] - 1]);
        else lv_snprintf(text + used, sizeof(text) - used, "%d", dice->previous[i]);
    }
    lv_label_set_text(dice->hint, dice->previous_count > 0 ? text : dice->result == 0 ? "Toque para jogar" : "Gire para trocar");
    lv_obj_set_hidden(dice->words, false);
}

static void rest(dice_t *dice)
{
    dice->rolling = false;
    lv_timer_pause(dice->timer);
    draw(dice, 1.0f, 0, 0, dice->result > 0 ? 1.0f : 0);
    show_words(dice);
}

static void on_frame(lv_timer_t *timer)
{
    dice_t *dice = lv_timer_get_user_data(timer);
    int elapsed = (int)lv_tick_elaps(dice->started_at);

    if (elapsed < ROLL_MS) {
        draw(dice, (float)elapsed / ROLL_MS, LV_MIN((float)elapsed / 150.0f, 1.0f), 0, 0);
        return;
    }
    if (dice->rolling) {
        dice->rolling = false;
        if (dice->landed != NULL) dice->landed();
    }
    elapsed -= ROLL_MS;
    if (elapsed >= SETTLE_MS) {
        rest(dice);
        return;
    }
    float settled = ease(elapsed, SETTLE_MS);
    draw(dice, 1.0f, 1.0f - settled, 1.0f - settled, ease(elapsed, TURN_MS));
}

static void on_roll(lv_event_t *event)
{
    dice_t *dice = lv_event_get_user_data(event);

    if (dice->rolling) return;
    if (dice->result > 0) {
        for (int i = PREVIOUS_MAX - 1; i > 0; i--) dice->previous[i] = dice->previous[i - 1];
        dice->previous[0] = dice->result;
        dice->previous_count = LV_MIN(dice->previous_count + 1, PREVIOUS_MAX);
    }
    dice->result = dice->random(kinds[dice->die].sides) + 1;
    /* The coin flips; the others come rolling from any side. */
    float from = dice->die == COIN ? 0 : (float)dice->random(12) * 30.0f * DEGREE;
    dice->spin_axis = dice->die == COIN ? (vec_t){1, 0, 0} : unit((vec_t){cosf(from), sinf(from), 0.35f});
    dice->rolling = true;
    dice->started_at = lv_tick_get();
    lv_obj_set_hidden(dice->words, true);
    lv_timer_resume(dice->timer);
}

/* ---------- the part ---------- */

static void choose(dice_t *dice, int die)
{
    dice->die = die;
    dice->result = 0;
    dice->previous_count = 0;
    build_solid(dice);
    if (die == COIN && !dice->has_relief) {
        /* The drawing of the display is free until the next frame. */
        make_side(dice->relief[0], dice->light, head, (int)(sizeof(head) / sizeof(head[0])));
        make_side(dice->relief[1], dice->light, crown, (int)(sizeof(crown) / sizeof(crown[0])));
        dice->has_relief = true;
    }
    rest(dice);
}

int ar_dice_turn(lv_obj_t *object, int detents)
{
    dice_t *dice = lv_obj_get_user_data(object);

    choose(dice, ((dice->die + detents) % AR_DICE_COUNT + AR_DICE_COUNT) % AR_DICE_COUNT);
    return dice->die;
}

lv_obj_t *ar_dice_words(lv_obj_t *object)
{
    return ((dice_t *)lv_obj_get_user_data(object))->words;
}

static void on_delete(lv_event_t *event)
{
    dice_t *dice = lv_event_get_user_data(event);

    lv_timer_delete(dice->timer);
    free(dice);
}

lv_obj_t *ar_dice_create(lv_obj_t *parent, const ar_dice_setup_t *setup)
{
    dice_t *dice = calloc(1, sizeof(*dice));

    if (dice == NULL) return NULL;
    lv_obj_t *object = ar_ui_box(parent, AR_RINGS_SIZE, AR_RINGS_SIZE);
    lv_obj_set_user_data(object, dice);
    dice->random = setup->random;
    dice->landed = setup->landed;
    dice->facing = (float)setup->facing;
    make_gleams(dice->gleams);
    make_floor(dice->floor);
    make_digits(dice);
    dice->timer = lv_timer_create(on_frame, FRAME_MS, dice);
    lv_obj_add_event_cb(object, on_delete, LV_EVENT_DELETE, dice);

    dice->rings = ar_rings_create(object);
    lv_obj_t *touch = ar_ui_box(object, SIZE, SIZE);
    lv_obj_center(touch);
    lv_obj_set_clickable(touch, true);
    lv_obj_add_event_cb(touch, on_roll, LV_EVENT_CLICKED, dice);
    dice->words = ar_ui_box(object, AR_RINGS_SIZE, AR_RINGS_SIZE);
    if (setup->facing != 0) {
        lv_obj_set_style_transform_pivot_x(dice->words, lv_pct(50), 0);
        lv_obj_set_style_transform_pivot_y(dice->words, lv_pct(50), 0);
        lv_obj_set_style_transform_rotation(dice->words, setup->facing * 10, 0);
    }
    dice->title = ar_ui_label(dice->words, "", &ar_font_16, AR_COLOR_TEXT);
    lv_obj_align(dice->title, LV_ALIGN_CENTER, 0, -156);
    dice->hint = ar_ui_label(dice->words, "", &ar_font_16, AR_COLOR_MUTED);
    lv_obj_align(dice->hint, LV_ALIGN_CENTER, 0, -134);
    choose(dice, LV_CLAMP(0, setup->die, AR_DICE_COUNT - 1));
    return object;
}
