/* Arrudeia Studio: runs the platform in a desktop window.
 *
 *   arrudeia_studio               mouse = touch, wheel or arrow keys = knob
 *   arrudeia_studio --shots DIR   saves one image per screen and exits
 *   arrudeia_studio --full        window with made-up apps that fill the Home
 *   arrudeia_studio --safe        window in safe mode
 *   --full and --safe also work with --shots DIR */

#include "sim_board.h"
#include "ar_hal_update.h"

#include "apps.h"
#include "ar_app.h"
#include "ar_event.h"
#include "ar_health.h"
#include "ar_icons.h"
#include "ar_shell.h"

#include <SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIZE AR_DISPLAY_SIZE
#define ZOOM 2
#define OUTSIDE 0x3186  /* grey around the round display */

static uint16_t visible[SIZE * SIZE];

/* The panel is round: hide what a person would not see. */
static void copy_visible(void)
{
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            int dx = 2 * x + 1 - SIZE;
            int dy = 2 * y + 1 - SIZE;
            bool inside = dx * dx + dy * dy <= SIZE * SIZE;
            visible[y * SIZE + x] = inside ? sim_pixels[y * SIZE + x] : OUTSIDE;
        }
    }
}

/* ---------- screenshots ---------- */

static void run_for(uint32_t duration_ms)
{
    for (uint32_t elapsed = 0; elapsed < duration_ms; elapsed += 5) {
        sim_now_ms += 5;
        ar_shell_step();
    }
}

static void tap(int x, int y)
{
    sim_pointer = (sim_pointer_t){x, y, true};
    run_for(80);
    sim_pointer.pressed = false;
    run_for(80);
}

static void swipe_home(int dx, int dy)
{
    int x = 40;
    int y = 180;

    for (int i = 0; i <= 8; i++) {
        sim_pointer = (sim_pointer_t){x + dx * i / 8, y + dy * i / 8, true};
        run_for(20);
    }
    sim_pointer.pressed = false;
    run_for(80);
}

static void turn(int detents)
{
    ar_event_post(AR_EVENT_KNOB, detents);
    run_for(80);
}

static lv_obj_t *find_label(lv_obj_t *parent, const char *text)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)i);
        if (lv_obj_is_hidden(child)) continue;
        if (lv_obj_check_type(child, &lv_label_class) && strcmp(lv_label_get_text(child), text) == 0) return child;
        lv_obj_t *found = find_label(child, text);
        if (found != NULL) return found;
    }
    return NULL;
}

static void tap_text(const char *text)
{
    lv_area_t area;
    lv_obj_t *label = find_label(lv_screen_active(), text);
    if (label == NULL) {
        fprintf(stderr, "not on screen: %s\n", text);
        return;
    }
    lv_obj_get_coords(label, &area);
    tap((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
}

static bool save(const char *folder, const char *name)
{
    char path[512];
    copy_visible();
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(
        visible, SIZE, SIZE, 16, SIZE * 2, SDL_PIXELFORMAT_RGB565);
    snprintf(path, sizeof(path), "%s/%s.bmp", folder, name);
    bool saved = surface != NULL && SDL_SaveBMP(surface, path) == 0;
    SDL_FreeSurface(surface);
    if (!saved) fprintf(stderr, "cannot save %s: %s\n", path, SDL_GetError());
    return saved;
}

/* From the settings, with Wi-Fi on. */
static bool save_update_shots(const char *folder)
{
    bool ok = true;

    turn(-10);
    turn(5);
    run_for(500);
    tap_text("Atualização");
    ok &= save(folder, "9-atualizacao-1");
    tap_text("Procurar");
    run_for(1200);
    ok &= save(folder, "9-atualizacao-2-nova");
    tap_text("Baixar");
    run_for(1700);
    ok &= save(folder, "9-atualizacao-3-baixando");
    sim_update_failure = AR_UPDATE_FAILURE_REFUSED;
    run_for(3000);
    ok &= save(folder, "9-atualizacao-4-recusada");
    sim_update_failure = -1;
    tap_text("Tentar de novo");
    run_for(1200);
    tap_text("Baixar");
    run_for(4500);
    ok &= save(folder, "9-atualizacao-5-pronta");
    sim_update_supported = false;
    run_for(300);
    ok &= save(folder, "9-atualizacao-0-sem-suporte");
    tap(180, 308);
    return ok;
}

/* From the settings and back to them. */
static bool save_wifi_shots(const char *folder)
{
    bool ok = true;

    tap(180, 104);
    ok &= save(folder, "wifi-1-desligado");
    tap(180, 228);
    run_for(800);
    ok &= save(folder, "wifi-2-ligado");
    tap(127, 228);
    run_for(200);
    ok &= save(folder, "wifi-3-procurando");
    run_for(1800);
    turn(1);
    ok &= save(folder, "wifi-4-redes");
    tap(150, 104);
    for (const char *letter = SIM_WIFI_PASSWORD; *letter != '1'; letter++) {
        static char at = 'a';
        turn(*letter - at);
        at = *letter;
        tap(180, 207);
    }
    ok &= save(folder, "wifi-5-senha");
    tap_text(AR_ICON_EYE);
    ok &= save(folder, "wifi-5b-senha-visivel");
    tap_text(AR_ICON_EYE_SLASH);
    tap_text(AR_ICON_KEYBOARD);
    ok &= save(folder, "wifi-5c-teclado");
    tap_text("#$&");
    ok &= save(folder, "wifi-5d-simbolos");
    tap_text(AR_ICON_WHEEL);
    tap_text("123");
    turn(1);
    tap(180, 207);
    ok &= save(folder, "wifi-6-senha-pronta");
    tap_text(AR_ICON_CHECK);
    ok &= save(folder, "wifi-7-conectando");
    run_for(1500);
    ok &= save(folder, "wifi-8-conectado");
    tap(180, 308);
    return ok;
}

static int save_shots(const char *folder)
{
    bool ok = true;

    run_for(400);
    ok &= save(folder, "1-abertura");
    run_for(600);
    ok &= save(folder, "2-abertura-fim");
    run_for(1000);
    ok &= save(folder, "3-home");
    {
        lv_area_t demo;
        lv_obj_update_layout(lv_screen_active());
        lv_obj_get_coords(lv_obj_get_child(lv_screen_active(), 0), &demo);
        sim_pointer = (sim_pointer_t){(demo.x1 + demo.x2) / 2, (demo.y1 + demo.y2) / 2, true};
        run_for(500);
        sim_pointer.pressed = false;
        run_for(50);
        ok &= save(folder, "3b-home-mover");
        tap_text("Pronto");
    }
    swipe_home(40, -30);
    ok &= save(folder, "3c-home-lado");
    swipe_home(-40, 30);
    turn(1);
    ok &= save(folder, "4-home-giro");
    tap(180, 318);
    turn(2);
    ok &= save(folder, "5-demo");
    tap(180, 308);
    turn(2);
    tap(180, 318);
    ok &= save(folder, "5-dados");
    tap(180, 160);
    run_for(200);
    ok &= save(folder, "5-dados-rolando");
    run_for(500);
    turn(4);
    for (int i = 0; i < 4; i++) {
        tap(180, 160);
        run_for(700);
    }
    ok &= save(folder, "5-dados-d20");
    for (int i = 0; i < 6; i++) {
        turn(1);
        tap(180, 160);
        run_for(700);
        char name[24];
        snprintf(name, sizeof(name), "5-dados-%d", i);
        ok &= save(folder, name);
    }
    tap(180, 308);
    run_for(2000);  /* the Home forgets the last choice */
    turn(4);
    tap(180, 318);
    turn(1);
    ok &= save(folder, "6-ajustes");
    tap(180, 160);
    ok &= save(folder, "7-brilho");
    tap(180, 308);
    tap_text("Descanso");
    ok &= save(folder, "7-descanso");
    tap(180, 308);
    turn(10);
    run_for(500);
    tap_text("Sistema");
    ok &= save(folder, "7-sistema");
    tap(180, 308);
    turn(-10);
    run_for(500);
    ok &= save_wifi_shots(folder);
    ok &= save_update_shots(folder);
    turn(10);
    run_for(500);
    tap_text("Diagnóstico");
    ok &= save(folder, "7-diagnostico");
    tap(180, 308);
    turn(10);
    run_for(500);
    tap_text("Recursos");
    ok &= save(folder, "7-recursos");
    turn(10);
    run_for(500);
    ok &= save(folder, "7-recursos-fim");
    sim_parts[AR_PART_HAPTICS] = AR_PART_READY;
    tap(180, 308);
    turn(10);
    run_for(500);
    tap_text("Recursos");
    turn(AR_PART_HAPTICS + 1);
    run_for(500);
    tap_text("Vibração");
    ok &= save(folder, "8-vibracao");
    tap(180, 308);
    turn(3);
    run_for(500);
    tap_text("Movimento");
    sim_motion = (ar_motion_t){420, -300, 850};
    run_for(300);
    ok &= save(folder, "8-movimento");
    tap(180, 308);
    turn(10);
    run_for(500);
    tap_text("Som");
    ok &= save(folder, "8-som");
    tap(180, 308);
    turn(12);
    run_for(500);
    tap_text("Microfone");
    tap_text("Ligar");
    run_for(300);
    ok &= save(folder, "8-microfone");
    tap(180, 308);
    turn(12);
    run_for(500);
    tap_text("Cartão SD");
    tap_text("Verificar");
    run_for(1000);
    ok &= save(folder, "8-cartao");
    tap(180, 308);
    turn(-4);
    run_for(500);
    tap_text("Bateria");
    ok &= save(folder, "8-bateria-cabo");
    sim_cable = false;
    run_for(1100);
    ok &= save(folder, "8-bateria");
    sim_cable = true;
    tap(180, 308);
    turn(-2);
    run_for(500);
    tap_text("Bluetooth");
    tap_text("Ligar");
    run_for(1000);
    ok &= save(folder, "8-bluetooth");
    sim_pair_request(482915);
    run_for(300);
    ok &= save(folder, "8-bluetooth-codigo");
    tap_text("Sim");
    run_for(300);
    ok &= save(folder, "8-bluetooth-conectado");
    tap(180, 308);
    tap(180, 308);
    tap(180, 308);
    ok &= ar_app_open(ar_app_at(1));
    run_for(300);
    ok &= save(folder, "5-midia");
    sim_bluetooth_drop();
    run_for(400);
    ok &= save(folder, "5-midia-sem-conexao");
    tap(180, 308);
    sim_parts[AR_PART_BLUETOOTH] = AR_PART_FAILED;
    {
        static ar_app_t picky;
        picky.manifest.id = "sample.picky";
        picky.manifest.hardware = AR_HARDWARE_BLUETOOTH;
        ok &= ar_app_open(&picky);
        run_for(300);
        ok &= save(folder, "7-app-sem-recurso");
    }
    return ok ? 0 : 1;
}

static int save_full_shots(const char *folder)
{
    bool ok = true;

    run_for(2000);
    ok &= save(folder, "8-home-cheia");
    turn(5);
    ok &= save(folder, "9-home-cheia-giro");
    return ok ? 0 : 1;
}

static int save_safe_shots(const char *folder)
{
    run_for(2000);
    return save(folder, "10-modo-seguro") ? 0 : 1;
}

/* ---------- made-up apps, to see a full Home ---------- */

static bool create_nothing(ar_app_context_t *app)
{
    (void)app;
    return false;
}

static void register_samples(void)
{
    static ar_app_t samples[AR_APPS_MAX];
    static char ids[AR_APPS_MAX][16];
    static const struct { const char *name; const char *icon; uint32_t color; } looks[] = {
        {"Dados", AR_ICON_DICE, AR_COLOR_RED},          {"Timer", AR_ICON_STOPWATCH, AR_COLOR_GREEN},
        {"Placar", AR_ICON_TROPHY, AR_COLOR_YELLOW},    {"Jogos", AR_ICON_GAMEPAD, 0xEC4899},
        {"Mesa", AR_ICON_PEOPLE, AR_COLOR_BLUE},        {"Calcular", AR_ICON_CALCULATOR, 0x14B8A6},
        {"Lista", AR_ICON_LIST, 0x6366F1},              {"Avisos", AR_ICON_BELL, AR_COLOR_RED},
        {"Conversa", AR_ICON_CHAT, 0x22C55E},
        {"Luz", AR_ICON_LIGHT, AR_COLOR_YELLOW},        {"Noite", AR_ICON_MOON, 0x8B5CF6},
        {"Relógio", AR_ICON_CLOCK, 0x0EA5E9},           {"Favoritos", AR_ICON_STAR, AR_COLOR_ORANGE},
        {"Energia", AR_ICON_BOLT, AR_COLOR_GREEN},      {"Música", AR_ICON_MUSIC, 0xEC4899},
    };
    for (size_t i = 0; i < sizeof(looks) / sizeof(looks[0]); i++) {
        snprintf(ids[i], sizeof(ids[i]), "sample.%u", (unsigned)i);
        samples[i].manifest = (ar_app_manifest_t){
            .id = ids[i], .name = looks[i].name, .icon = looks[i].icon,
            .color = looks[i].color, .sdk_version = AR_SDK_VERSION,
        };
        samples[i].create = create_nothing;
        if (!ar_app_register(&samples[i])) abort();
    }
}

/* ---------- window ---------- */

static bool handle_input(void)
{
    SDL_Event event;

    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_QUIT:
            return false;
        case SDL_MOUSEMOTION:
            sim_pointer.x = event.motion.x / ZOOM;
            sim_pointer.y = event.motion.y / ZOOM;
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (event.button.button == SDL_BUTTON_LEFT) {
                sim_pointer.pressed = event.type == SDL_MOUSEBUTTONDOWN;
            }
            break;
        case SDL_MOUSEWHEEL:
            if (event.wheel.y != 0) ar_event_post(AR_EVENT_KNOB, event.wheel.y > 0 ? 1 : -1);
            break;
        case SDL_KEYDOWN:
            if (event.key.keysym.sym == SDLK_ESCAPE) return false;
            if (event.key.keysym.sym == SDLK_RIGHT) ar_event_post(AR_EVENT_KNOB, 1);
            if (event.key.keysym.sym == SDLK_LEFT) ar_event_post(AR_EVENT_KNOB, -1);
            break;
        default:
            break;
        }
    }
    return true;
}

static int run_window(void)
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "cannot start SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *window = SDL_CreateWindow("Arrudeia Studio", SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, SIZE * ZOOM, SIZE * ZOOM, 0);
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                                             SDL_TEXTUREACCESS_STREAMING, SIZE, SIZE);
    if (texture == NULL) {
        fprintf(stderr, "cannot open the window: %s\n", SDL_GetError());
        return 1;
    }
    while (handle_input()) {
        sim_now_ms = SDL_GetTicks();
        ar_shell_step();
        copy_visible();
        /* The backlight is shown as darkness, but never fully black. */
        Uint8 light = (Uint8)(80 + sim_brightness * 175 / 100);
        SDL_SetTextureColorMod(texture, light, light, light);
        SDL_UpdateTexture(texture, NULL, visible, SIZE * 2);
        SDL_RenderCopy(renderer, texture, NULL, NULL);
        SDL_RenderPresent(renderer);
        SDL_Delay(1);
    }
    SDL_Quit();
    return 0;
}

int main(int argc, char **argv)
{
    bool full = false;
    bool safe = false;
    const char *shots = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--full") == 0) {
            full = true;
        } else if (strcmp(argv[i], "--safe") == 0) {
            safe = true;
        } else if (strcmp(argv[i], "--shots") == 0 && i + 1 < argc) {
            shots = argv[++i];
        } else {
            fprintf(stderr, "usage: %s [--full | --safe] [--shots DIR]\n", argv[0]);
            return 2;
        }
    }
    sim_board_start();
    sim_restart = safe ? AR_RESTART_CRASH : AR_RESTART_NORMAL;
    for (int i = 0; i < (safe ? AR_HEALTH_CRASHES_MAX : 1); i++) ar_health_start();
    if (!safe) apps_register();
    if (full) register_samples();
    ar_shell_start();
    if (shots == NULL) return run_window();
    if (safe) return save_safe_shots(shots);
    return full ? save_full_shots(shots) : save_shots(shots);
}
