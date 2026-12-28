/* Arrudeia Studio: runs the platform in a desktop window.
 *
 *   arrudeia_studio               mouse = touch, wheel or arrow keys = knob
 *   arrudeia_studio --shots DIR   saves one image per screen and exits
 *   arrudeia_studio --full        window with made-up apps that fill the Home
 *   arrudeia_studio --safe        window in safe mode
 *   --full and --safe also work with --shots DIR */

#include "sim_board.h"
#include "ar_hal_update.h"

#include "app_air.h"
#include "app_clock.h"
#include "app_demo.h"
#include "app_dice.h"
#include "app_life.h"
#include "app_media.h"
#include "apps.h"
#include "ar_app.h"
#include "ar_hal_wifi.h"
#include "ar_event.h"
#include "ar_health.h"
#include "ar_icons.h"
#include "ar_nav.h"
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
    lv_point_t middle = {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    lv_obj_transform_point(label, &middle, LV_OBJ_POINT_TRANSFORM_FLAG_RECURSIVE);  /* the page may be turned */
    tap(middle.x, middle.y);
}

/* For a list that is longer than the display. */
static void find_and_tap(const char *text)
{
    lv_obj_t *label = find_label(lv_screen_active(), text);
    if (label != NULL) lv_obj_scroll_to_view(lv_obj_get_parent(label), false);
    run_for(100);
    tap_text(text);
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
    run_for(1800);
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

static uint32_t third_player(void) { return 2; }

static void hold_at(int x, int y)
{
    sim_pointer = (sim_pointer_t){x, y, true};
    run_for(700);
    sim_pointer.pressed = false;
    run_for(80);
}

static void drag(int from_x, int from_y, int to_x, int to_y)
{
    for (int i = 0; i <= 8; i++) {
        sim_pointer = (sim_pointer_t){from_x + (to_x - from_x) * i / 8, from_y + (to_y - from_y) * i / 8, true};
        run_for(20);
    }
}

static void let_go(void)
{
    sim_pointer.pressed = false;
    run_for(80);
}

/* From the Home and back to it. */
static bool save_life_shots(const char *folder)
{
    bool ok = true;

    run_for(2000);
    ok &= ar_app_open(&app_life);
    run_for(300);
    ok &= save(folder, "5-vida-00-como-vao-jogar");
    tap_text("Só eu");
    ok &= save(folder, "5-vida-00-so-eu");
    tap_text("Continuar");
    ok &= save(folder, "5-vida-01-nova-so-eu");
    tap_text("Voltar");
    tap_text("Todos\nneste");
    tap_text("Continuar");
    ok &= save(folder, "5-vida-01-nova");
    sim_random = third_player;
    tap_text("Continuar");
    ok &= save(folder, "5-vida-01-lugares");
    turn(1);
    ok &= save(folder, "5-vida-33-lugares-girando");
    run_for(400);
    ok &= save(folder, "5-vida-34-lugares-girados");
    turn(-1);
    run_for(400);
    tap_text("Um por vez");
    ok &= save(folder, "5-vida-01-lugares-um-por-vez");
    tap_text("Todos na mesa");
    tap_text("Começar");
    run_for(2200);
    sim_random = NULL;
    ok &= save(folder, "5-vida-02-quem-comeca");
    run_for(3000);
    tap(180, 278);
    turn(-8);
    ok &= save(folder, "5-vida-03-mesa-giro");
    run_for(3000);
    hold_at(180, 278);
    ok &= save(folder, "5-vida-04-jogador");
    tap_text("Contad.");
    turn(7);
    ok &= save(folder, "5-vida-05-contadores");
    tap_text("Veneno");
    turn(3);
    tap_text("Pronto");
    tap_text("Mesa");
    drag(80, 180, 280, 180);
    ok &= save(folder, "5-vida-06-arrastando");
    let_go();
    turn(4);
    ok &= save(folder, "5-vida-07-ataque");
    tap_text("Vínculo");
    tap_text("Aplicar");
    ok &= save(folder, "5-vida-08-mesa-ataque");
    run_for(3000);
    tap(180, 80);
    turn(-52);
    run_for(3000);
    tap(80, 180);
    turn(80);
    run_for(3000);
    hold_at(180, 180);
    ok &= save(folder, "5-vida-09-menu");
    tap_text("Histórico");
    ok &= save(folder, "5-vida-10-historico");
    tap_text("Pronto");
    tap_text("Mana");
    turn(2);
    ok &= save(folder, "5-vida-11-mana");
    tap_text("Pronto");
    ok &= save(folder, "5-vida-12-mesa-em-jogo");
    hold_at(180, 180);
    find_and_tap("Lugares");
    tap_text("Um por lado");
    ok &= save(folder, "5-vida-39-lugares-dois-por-lado");
    tap_text("Pronto");
    ok &= save(folder, "5-vida-13-dois-por-lado");
    hold_at(180, 180);
    find_and_tap("Lugares");
    tap_text("Dois por lado");
    tap_text("Pronto");
    hold_at(180, 278);
    tap_text("Contad.");
    tap_text("Taxa");
    turn(2);
    drag(180, 250, 180, 110);
    let_go();
    run_for(800);
    tap_text("Monarca");
    ok &= save(folder, "5-vida-15-contadores-2");
    tap_text("Pronto");
    ok &= save(folder, "5-vida-15-jogador");
    tap_text("Editar");
    turn(5);
    ok &= save(folder, "5-vida-16-cor");
    tap_text("Jogador");
    tap_text("Novo jogador");
    tap_text("B");
    tap_text("R");
    tap_text("U");
    tap_text("N");
    tap_text("O");
    ok &= save(folder, "5-vida-17-nome");
    tap_text("Pronto");
    tap_text("Deck");
    tap_text("Novo deck");
    tap_text("Comandante");
    for (const char *letter = "CAPITA DA MARE"; *letter != '\0'; letter++) {
        char key[2] = {*letter, '\0'};
        tap_text(*letter == ' ' ? "esp" : key);
    }
    ok &= save(folder, "5-vida-20-comandante");
    tap_text("Pronto");
    tap_text("Nome");
    tap_text("M");
    tap_text("A");
    tap_text("R");
    tap_text("Pronto");
    ok &= save(folder, "5-vida-21-deck");
    tap_text("Pronto");
    ok &= save(folder, "5-vida-22-decks");
    tap_text("Pronto");
    tap_text("Pronto");
    tap_text("Mesa");
    run_for(3000);
    ok &= save(folder, "5-vida-18-mesa-reticencias");
    tap(180, 324);
    ok &= save(folder, "5-vida-19-o-que-tem");
    tap_text("Mesa");
    hold_at(180, 278);
    ok &= save(folder, "5-vida-23-jogador-com-deck");
    tap_text("Mesa");
    hold_at(80, 180);
    ok &= save(folder, "5-vida-24-virada-jogador-2");
    tap_text("Contad.");
    ok &= save(folder, "5-vida-25-virada-contadores");
    tap_text("Pronto");
    tap_text("Mesa");
    hold_at(280, 180);
    tap_text("Atacar");
    ok &= save(folder, "5-vida-26-virada-ataque");
    tap_text("Cancelar");
    drag(180, 180, 180, 90);
    ok &= save(folder, "5-vida-28-puxando");
    let_go();
    ok &= save(folder, "5-vida-29-menu-de-cima");
    tap_text("Dados");
    tap(180, 160);
    run_for(1800);
    ok &= save(folder, "5-vida-33-dados-de-cima");
    tap_text("Mesa");
    drag(180, 180, 180, 90);
    let_go();
    tap_text("Mesa");
    drag(180, 180, 90, 180);
    let_go();
    ok &= save(folder, "5-vida-30-menu-da-esquerda");
    find_and_tap("Lugares");
    ok &= save(folder, "5-vida-31-lugares-da-esquerda");
    tap_text("Pronto");
    drag(180, 180, 270, 180);
    let_go();
    ok &= save(folder, "5-vida-32-menu-da-direita");
    find_and_tap("Lugares");
    ok &= save(folder, "5-vida-40-lugares-em-jogo");
    tap_text("Um por vez");
    tap_text("Pronto");
    ok &= save(folder, "5-vida-35-uma-vida");
    tap_text("Passar");
    ok &= save(folder, "5-vida-36-uma-vida-virada");
    tap_text("BRU");
    ok &= save(folder, "5-vida-37-outra-vida");
    tap_text("Pronto");
    tap_text(AR_ICON_LIST);
    tap_text("Desfazer");
    tap_text(AR_ICON_LIST);
    find_and_tap("Lugares");
    tap_text("Todos na mesa");
    tap_text("Pronto");
    tap(180, 180);
    ok &= save(folder, "5-vida-41-passou-a-vez");
    run_for(95000);
    tap(180, 180);  /* wakes the display */
    run_for(300);
    hold_at(180, 180);
    tap_text("Resumo");
    ok &= save(folder, "5-vida-27-resumo");
    tap_text("Pronto");
    tap_text("Mesa");
    for (int players = 3; players >= 1; players--) {
        static const char *const counts[] = {"1", "2", "3"};
        char name[24];
        if (players == 3) hold_at(180, 180);
        find_and_tap("Nova");
        tap_text(players > 1 ? "Todos\nneste" : "Só eu");
        tap_text("Continuar");
        if (players > 1) tap_text(counts[players - 1]);
        tap_text("20");
        if (players > 1) tap_text("Continuar");
        tap_text("Começar");
        run_for(5000);
        snprintf(name, sizeof(name), "5-vida-14-com-%d", players);
        ok &= save(folder, name);
        if (players > 1) {
            hold_at(180, 278);
            tap_text("Contad.");
            find_and_tap("Veneno");
            find_and_tap("Energia");
            find_and_tap("Tesouro");
            tap_text("Pronto");
            tap_text("Mesa");
            snprintf(name, sizeof(name), "5-vida-77-borda-%d", players);
            ok &= save(folder, name);
        }
        if (players > 1) hold_at(180, 180);
        if (players == 3) {
            find_and_tap("Lugares");
            ok &= save(folder, "5-vida-38-lugares-com-3");
            tap_text("Pronto");
            hold_at(180, 180);
        }
    }
    tap_text(AR_ICON_LIST);
    find_and_tap("Sair");
    ok &= save(folder, "5-vida-28-sair");
    tap_text("Voltar");
    find_and_tap("Nova");
    tap_text("Todos\nneste");
    tap_text("Continuar");
    tap_text("4");
    tap_text("40");
    tap_text("Continuar");
    tap_text("Todos na mesa");
    tap_text("Começar");
    run_for(5000);
    ok &= save(folder, "5-vida-63-quem-comeca");
    drag(180, 290, 180, 182);
    ok &= save(folder, "5-vida-64-atacando-todos");
    let_go();
    tap_text("Vínculo");
    tap_text("Vínculo");
    turn(2);
    ok &= save(folder, "5-vida-42-dreno");
    turn(37);
    ok &= save(folder, "5-vida-43-letal");
    turn(-45);
    ok &= save(folder, "5-vida-44-cura");
    turn(45);
    tap_text("Aplicar");
    ok &= save(folder, "5-vida-45-desfazer-na-mesa");
    run_for(3000);
    ok &= save(folder, "5-vida-46-venceu");
    run_for(4000);
    ok &= save(folder, "5-vida-47-fim");
    tap_text("De novo");
    run_for(9000);
    static const struct { const char *name; int x, y; } others[] = {{"ANA", 80, 180}, {"LEO", 180, 74}, {"DUDA", 280, 180}};
    for (int i = 0; i < 3; i++) {
        hold_at(others[i].x, others[i].y);
        tap_text("Editar");
        tap_text("Jogador");
        find_and_tap("Novo jogador");
        for (const char *letter = others[i].name; *letter != '\0'; letter++) tap_text((char[2]){*letter, '\0'});
        tap_text("Pronto");
        tap_text("Pronto");
        tap_text("Mesa");
    }
    /* Some games, so that there is something to show. */
    static const int winners[] = {1, 2, 1, 4, 1, 2, 3, 1};
    for (int game = 0; game < 8; game++) {
        if (game == 7) {
            static const int changes[][3] = {{80, 180, -6}, {180, 74, -3}, {280, 180, -9}, {180, 286, 4}, {80, 180, -8}, {180, 74, -12}, {280, 180, 5},
                                             {180, 286, -11}, {80, 180, -14}, {180, 74, -7}, {280, 180, -20}, {180, 286, -5}, {80, 180, -12}, {180, 74, -9}};
            for (int i = 0; i < 14; i++) {
                run_for(41000);
                tap(changes[i][0], changes[i][1]);
                turn(changes[i][2]);
            }
            run_for(3000);
            hold_at(180, 180);
            ok &= save(folder, "5-vida-70-menu");
            find_and_tap("Gráfico");
            ok &= save(folder, "5-vida-71-grafico");
            tap_text("Pronto");
            tap_text("Mesa");
        }
        hold_at(180, 180);
        find_and_tap("Fim");
        const char *name = winners[game] == 1 ? "BRUNO" : others[winners[game] - 2].name;
        for (int i = 0; i < 4 && find_label(lv_screen_active(), name) == NULL; i++) turn(1);
        if (game == 7) ok &= save(folder, "5-vida-72-fim");
        tap_text("De novo");
        run_for(9000);
    }
    hold_at(180, 180);
    find_and_tap("Placar");
    ok &= save(folder, "5-vida-73-placar");
    tap_text("BRUNO");
    ok &= save(folder, "5-vida-74-jogador");
    tap_text("Pronto");
    tap_text("Pronto");
    tap_text("Mesa");
    hold_at(180, 286);
    tap_text("Editar");
    ok &= save(folder, "5-vida-75-editar");
    tap_text("Jogador");
    ok &= save(folder, "5-vida-76-escolher-jogador");
    tap_text("Pronto");
    tap_text("Pronto");
    tap_text("Mesa");
    hold_at(180, 180);
    tap_text("Resumo");
    ok &= save(folder, "5-vida-48-resumo");
    tap_text("Partidas");
    ok &= save(folder, "5-vida-49-partidas");
    tap_text("Pronto");
    tap_text("Pronto");
    tap_text("Mesa");
    hold_at(180, 286);
    tap_text("40");
    tap_text("1");
    tap_text("5");
    ok &= save(folder, "5-vida-50-vida-exata");
    tap_text("Pronto");
    tap_text("Mesa");
    hold_at(180, 278);
    tap_text("Contad.");
    find_and_tap("Monarca");
    find_and_tap("Iniciat.");
    tap_text("Pronto");
    tap_text("Mesa");
    run_for(3000);
    ok &= save(folder, "5-vida-60-monarca");
    drag(120, 252, 75, 190);
    ok &= save(folder, "5-vida-61-levando-a-coroa");
    let_go();
    ok &= save(folder, "5-vida-62-coroa-entregue");
    drag(180, 290, 70, 180);
    let_go();
    turn(6);
    tap_text("Aplicar");
    run_for(3000);
    ok &= save(folder, "5-vida-65-marcador");
    hold_at(35, 180);
    ok &= save(folder, "5-vida-66-corrigir-marcador");
    tap_text("Mesa");
    hold_at(180, 180);
    find_and_tap("Regras");
    turn(1);
    find_and_tap("Melhor de");
    turn(1);
    find_and_tap("Relógio");
    ok &= save(folder, "5-vida-51-regras");
    find_and_tap("Cmd. tira vida");
    find_and_tap("Ataca com Cmd.");
    ok &= save(folder, "5-vida-52-regras-da-casa");
    tap_text("Pronto");
    ok &= save(folder, "5-vida-53-menu");
    find_and_tap("Nova");
    ok &= save(folder, "5-vida-54-como-vao-jogar");
    tap_text("Todos\nneste");
    tap_text("Continuar");
    tap_text("Continuar");
    tap_text("Começar");
    run_for(6000);
    ok &= save(folder, "5-vida-55-relogio-espera");
    tap(180, 180);
    run_for(60000);
    tap(180, 74);  /* keeps the display on */
    run_for(54000);
    ok &= save(folder, "5-vida-56-relogio-acabando");
    tap(180, 74);
    run_for(9000);
    ok &= save(folder, "5-vida-57-relogio-zero");
    drag(180, 290, 180, 182);
    let_go();
    turn(39);
    tap_text("Aplicar");
    run_for(7000);
    ok &= save(folder, "5-vida-58-serie");
    tap_text("Próxima");
    tap(180, 180);
    drag(180, 290, 180, 182);
    let_go();
    turn(39);
    tap_text("Aplicar");
    run_for(7000);
    ok &= save(folder, "5-vida-59-venceu-a-serie");
    tap_text("De novo");
    run_for(5000);
    hold_at(180, 180);
    find_and_tap("Regras");
    tap_text("Padrão");
    tap_text("Pronto");
    find_and_tap("Sair");
    tap_text("Continuar depois");
    return ok;
}

static int save_shots(const char *folder)
{
    bool ok = true;

    for (int i = 0; i < 9; i++) {
        char name[24];
        run_for(280);
        snprintf(name, sizeof(name), "1-abertura-%d", i);
        ok &= save(folder, name);
    }
    run_for(700);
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
    /* By name: main/app_flags.h may leave them out of the Home. */
    ok &= ar_app_open(&app_demo);
    run_for(300);
    turn(2);
    ok &= save(folder, "5-demo");
    tap(180, 308);
    ok &= ar_app_open(&app_dice);
    run_for(300);
    ok &= save(folder, "5-dados");
    tap(180, 160);
    for (int i = 0; i < 8; i++) {
        char name[24];
        run_for(160);
        snprintf(name, sizeof(name), "5-dados-rolando-%d", i);
        ok &= save(folder, name);
    }
    run_for(600);
    turn(4);
    for (int i = 0; i < 4; i++) {
        tap(180, 160);
        run_for(1800);
    }
    ok &= save(folder, "5-dados-d20");
    for (int i = 0; i < 6; i++) {
        turn(1);
        tap(180, 160);
        run_for(1800);
        char name[24];
        snprintf(name, sizeof(name), "5-dados-%d", i);
        ok &= save(folder, name);
    }
    tap(180, 320);
    ok &= save_life_shots(folder);
    ok &= ar_app_open(&app_clock);
    run_for(300);
    ok &= save(folder, "5-relogio-1-sem-hora");
    tap(180, 160);
    ok &= save(folder, "5-relogio-2-acertar");
    turn(5);
    tap_text("Minuto");
    turn(37);
    tap_text("Pronto");
    run_for(12000);
    ok &= save(folder, "5-relogio-3");
    ar_nav_pop();
    run_for(2000);  /* the Home forgets the last choice */
    ok &= ar_app_open(&app_air);
    run_for(300);
    ok &= save(folder, "5-ar-1-casa");
    ar_nav_pop();
    run_for(400);
    {
        uint32_t hash = 2166136261u;
        char space[16];
        for (const char *id = "com.arrudeia.air"; *id != '\0'; id++) hash = (hash ^ (uint8_t)*id) * 16777619u;
        snprintf(space, sizeof(space), "app_%08x", (unsigned)hash);
        ar_hal_store_write_data(space, "url", "http://ha", 9);
        ar_hal_store_write_data(space, "token", "teste", 5);
        ar_hal_wifi_enable(true);
        run_for(500);
        ar_hal_wifi_connect("Praça Livre", "");
        run_for(1500);
        sim_http_reset();
        ok &= ar_app_open(&app_air);
        run_for(1200);
        ok &= save(folder, "5-ar-2-lista");
        tap_text("Philco");
        run_for(400);
        ok &= save(folder, "5-ar-3-philco");
        ar_nav_pop();
        ar_hal_wifi_forget();
        ar_hal_wifi_enable(false);
    }
    run_for(2000);
    turn(ar_app_count() + 1);  /* the settings come after the apps */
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
    ok &= ar_app_open(&app_media);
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

    run_for(3000);
    ok &= save(folder, "8-home-cheia");
    turn(5);
    ok &= save(folder, "9-home-cheia-giro");
    return ok ? 0 : 1;
}

/* The first start after an update. */
static int save_updated_shots(const char *folder)
{
    run_for(12000);
    bool ok = save(folder, "9-atualizacao-6-terminando");
    run_for(AR_HEALTH_STABLE_MS - 11000);
    ok &= save(folder, "9-atualizacao-7-concluida");
    return ok ? 0 : 1;
}

static int save_safe_shots(const char *folder)
{
    run_for(3000);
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
        {"Timer", AR_ICON_STOPWATCH, AR_COLOR_GREEN},
        {"Placar", AR_ICON_TROPHY, AR_COLOR_YELLOW},    {"Jogos", AR_ICON_GAMEPAD, 0xEC4899},
        {"Mesa", AR_ICON_PEOPLE, AR_COLOR_BLUE},        {"Calcular", AR_ICON_CALCULATOR, 0x14B8A6},
        {"Lista", AR_ICON_LIST, 0x6366F1},              {"Avisos", AR_ICON_BELL, AR_COLOR_RED},
        {"Conversa", AR_ICON_CHAT, 0x22C55E},
        {"Luz", AR_ICON_LIGHT, AR_COLOR_YELLOW},        {"Noite", AR_ICON_MOON, 0x8B5CF6},
        {"Favoritos", AR_ICON_STAR, AR_COLOR_ORANGE},
        {"Energia", AR_ICON_BOLT, AR_COLOR_GREEN},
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
    bool updated = false;
    const char *shots = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--full") == 0) {
            full = true;
        } else if (strcmp(argv[i], "--safe") == 0) {
            safe = true;
        } else if (strcmp(argv[i], "--updated") == 0) {
            updated = true;
        } else if (strcmp(argv[i], "--shots") == 0 && i + 1 < argc) {
            shots = argv[++i];
        } else {
            fprintf(stderr, "usage: %s [--full | --safe | --updated] [--shots DIR]\n", argv[0]);
            return 2;
        }
    }
    sim_board_start();
    sim_version_on_trial = updated;
    sim_restart = safe ? AR_RESTART_CRASH : AR_RESTART_NORMAL;
    for (int i = 0; i < (safe ? AR_HEALTH_CRASHES_MAX : 1); i++) ar_health_start();
    if (!safe) apps_register();
    if (full) register_samples();
    ar_shell_start();
    if (shots == NULL) {
        sim_room_finds_boards = true;
        return run_window();
    }
    if (safe) return save_safe_shots(shots);
    if (updated) return save_updated_shots(shots);
    return full ? save_full_shots(shots) : save_shots(shots);
}
