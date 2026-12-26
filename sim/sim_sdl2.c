#include <SDL2/SDL.h>
#include <lvgl.h>
#include "sim_stubs.h"
#include "board_detect.h"
#include "knob.h"
#include "hw.h"
#include "storage.h"
#include "game.h"
#include "ui_1p.h"

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define millis sim_millis
#define SCREEN_W 360
#define SCREEN_H 360

static SDL_Window *window = NULL;
static SDL_Renderer *renderer = NULL;
static SDL_Texture *texture = NULL;
static bool quit = false;

static uint16_t framebuffer[SCREEN_W * SCREEN_H];
static uint16_t draw_buf_data[SCREEN_W * 72];

static uint32_t last_tick = 0;

static void sim_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    uint16_t *color_p = (uint16_t *)px_map;
    int x, y;
    for (y = area->y1; y <= area->y2; y++) {
        for (x = area->x1; x <= area->x2; x++) {
            /* Remap to mimic the panel's MADCTL rotation (see
               display_apply_rotation in scr_st77916.h); sdl_mouse_read
               applies the inverse so clicks track the rotated image. */
            switch (sim_display_rotation) {
            case 1:  framebuffer[x * SCREEN_W + (SCREEN_W - 1 - y)] = *color_p++; break;
            case 2:  framebuffer[(SCREEN_H - 1 - y) * SCREEN_W + (SCREEN_W - 1 - x)] = *color_p++; break;
            case 3:  framebuffer[(SCREEN_H - 1 - x) * SCREEN_W + y] = *color_p++; break;
            default: framebuffer[y * SCREEN_W + x] = *color_p++; break;
            }
        }
    }
    lv_display_flush_ready(disp);
}

static void update_sdl_display(void)
{
    void *pixels;
    int pitch;
    const int cx = SCREEN_W / 2;
    const int cy = SCREEN_H / 2;
    const int rr = (SCREEN_W / 2) * (SCREEN_W / 2);
    const uint32_t bezel = 0xFF505050;
    SDL_LockTexture(texture, NULL, &pixels, &pitch);

    uint32_t *p = (uint32_t *)pixels;
    for (int y = 0; y < SCREEN_H; y++) {
        for (int x = 0; x < SCREEN_W; x++) {
            int i = y * SCREEN_W + x;
            int dx = x - cx;
            int dy = y - cy;
            if (dx * dx + dy * dy > rr) {
                p[i] = bezel;
            } else {
                uint16_t c = framebuffer[i];
                uint8_t r = (uint8_t)((((c >> 11) & 0x1F) * 255) / 31);
                uint8_t g = (uint8_t)((((c >> 5) & 0x3F) * 255) / 63);
                uint8_t b = (uint8_t)(((c & 0x1F) * 255) / 31);
                p[i] = (0xFF << 24) | (r << 16) | (g << 8) | b;
            }
        }
    }

    SDL_UnlockTexture(texture);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}

static void handle_sdl_events(void);
static void main_loop(void);
void sdl_mouse_read(lv_indev_t * indev, lv_indev_data_t * data);

static void main_loop(void)
{
    uint32_t current_tick = SDL_GetTicks();
    uint32_t diff = current_tick - last_tick;

    handle_sdl_events();

    if (diff > 0) {
        sim_tick_advance(diff); 
        last_tick = current_tick;
    }
    
    lv_timer_handler();
    knob_process_pending();
    update_sdl_display();

#ifndef __EMSCRIPTEN__
    SDL_Delay(5);
#endif
}

int main(int argc, char *argv[])
{
    extern float sim_battery_voltage;
    int i;
    int do_random_log = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--battery-voltage") == 0 && i + 1 < argc) {
            sim_battery_voltage = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "--random-log") == 0) {
            do_random_log = 1;
        } else {
            fprintf(stderr, "GUI sim: ignoring unsupported option %s\n", argv[i]);
        }
    }

    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL could not initialize! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    window = SDL_CreateWindow("ArrudeiaOS Simulator", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, SCREEN_W, SCREEN_H, SDL_WINDOW_SHOWN);
    if (!window) {
        fprintf(stderr, "Window could not be created! SDL_Error: %s\n", SDL_GetError());
        return 1;
    }

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);

    board_detect();
    lv_init();
    lv_tick_set_cb(sim_millis);
    {
        lv_display_t *disp = lv_display_create(SCREEN_W, SCREEN_H);
        lv_display_set_flush_cb(disp, sim_flush_cb);
        lv_display_set_buffers(disp, draw_buf_data, NULL, sizeof(draw_buf_data),
                               LV_DISPLAY_RENDER_MODE_PARTIAL);
        lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    }

    // Register mouse as touchpad
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, sdl_mouse_read);
    lv_indev_set_long_press_time(indev, 500);
    lv_indev_set_long_press_repeat_time(indev, 250);

    knob_gui();

    // Set some defaults if needed
    nvs_set_players_to_track(4);
    if (do_random_log) sim_populate_random_log();
    back_to_main();

    last_tick = SDL_GetTicks();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop(main_loop, 0, 1);
#else
    while (!quit) {
        main_loop();
    }

    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
#endif

    return 0;
}

static void handle_sdl_events(void)
{
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            quit = true;
        } else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP || event.type == SDL_MOUSEMOTION) {
            // Handled by sdl_mouse_read
        } else if (event.type == SDL_MOUSEWHEEL) {
            if (event.wheel.y > 0) {
                knob_change(KNOB_RIGHT);
            } else if (event.wheel.y < 0) {
                knob_change(KNOB_LEFT);
            }
        } else if (event.type == SDL_KEYDOWN) {
            if (event.key.keysym.sym == SDLK_RIGHT) {
                knob_change(KNOB_RIGHT);
            } else if (event.key.keysym.sym == SDLK_LEFT) {
                knob_change(KNOB_LEFT);
            } else if (event.key.keysym.sym == SDLK_UP) {
                knob_notify_swipe_up();
            } else if (event.key.keysym.sym == SDLK_DOWN) {
                knob_notify_swipe_down();
            } else if (event.key.keysym.sym == SDLK_l) {
                knob_notify_swipe_left();
            } else if (event.key.keysym.sym == SDLK_r) {
                knob_notify_swipe_right();
            } else if (event.key.keysym.sym == SDLK_ESCAPE) {
                quit = true;
            }
        }
    }
}

void sdl_mouse_read(lv_indev_t * indev, lv_indev_data_t * data)
{
    (void)indev;
    int x, y;
    int lx, ly;
    uint32_t buttons = SDL_GetMouseState(&x, &y);

    /* Window coords are "physical panel" coords; map back to LVGL's logical
       space (inverse of the sim_flush_cb remap), like the touch controller
       does on hardware. */
    switch (sim_display_rotation) {
    case 1:  lx = y;                ly = SCREEN_W - 1 - x; break;
    case 2:  lx = SCREEN_W - 1 - x; ly = SCREEN_H - 1 - y; break;
    case 3:  lx = SCREEN_H - 1 - y; ly = x;                break;
    default: lx = x;                ly = y;                break;
    }

    data->point.x = (lv_coord_t)lx;
    data->point.y = (lv_coord_t)ly;
    data->state = (buttons & SDL_BUTTON(SDL_BUTTON_LEFT)) ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

