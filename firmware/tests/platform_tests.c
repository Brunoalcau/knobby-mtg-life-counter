/* Drives the whole platform as a person would: touch, knob and time. */

#include "sim_board.h"

#include "app_air.h"
#include "app_clock.h"
#include "app_demo.h"
#include "app_dice.h"
#include "app_life.h"
#include "app_media.h"
#include "ar_app.h"
#include "ar_event.h"
#include "ar_health.h"
#include "ar_hal_update.h"
#include "ar_hal_wifi.h"
#include "ar_icons.h"
#include "ar_nav.h"
#include "ar_shell.h"
#include "ar_storage.h"
#include "ar_version.h"
#include "life_game.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define HAS_HEAP_COUNT 1
#endif
#elif defined(__SANITIZE_ADDRESS__)
#define HAS_HEAP_COUNT 1
#endif
#ifdef HAS_HEAP_COUNT
#include <sanitizer/allocator_interface.h>
#endif

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

/* ---------- a second app, known only to this file ---------- */

static char calls[64];
static int ticks;
static int knob_total;

static void record(char call)
{
    size_t length = strlen(calls);
    CHECK(length + 1 < sizeof(calls));
    calls[length] = call;
    calls[length + 1] = '\0';
}

static void probe_tick(ar_app_context_t *app) { (void)app; ticks++; }

static bool probe_create(ar_app_context_t *app)
{
    record('c');
    CHECK(*(int *)ar_app_data(app) == 0);
    *(int *)ar_app_data(app) = 7;
    ar_ui_back_button(ar_app_root(app));
    /* No storage permission in the manifest. */
    CHECK(!ar_app_save(app, "x", 1));
    CHECK(!ar_app_save_data(app, "x", "ab", 2));
    CHECK(ar_app_load_data(app, "x", (char[2]){0}, 2) == 0);
    CHECK(!ar_app_media(app, AR_APP_MEDIA_PLAY));
    CHECK(!ar_app_online(app));
    CHECK(!ar_app_http_start(app, AR_APP_HTTP_GET, "http://ha/api/", "x", NULL));
    CHECK(ar_app_load(app, "x", 42) == 42);
    for (int i = 0; i < AR_APP_TIMERS_MAX; i++) CHECK(ar_app_every(app, 100, probe_tick));
    CHECK(!ar_app_every(app, 100, probe_tick));
    return true;
}
static void probe_start(ar_app_context_t *app) { (void)app; record('s'); }
static void probe_pause(ar_app_context_t *app) { (void)app; record('p'); }
static void probe_resume(ar_app_context_t *app) { (void)app; record('r'); }
static void probe_stop(ar_app_context_t *app) { CHECK(*(int *)ar_app_data(app) == 7); record('x'); }
static void probe_destroy(ar_app_context_t *app) { (void)app; record('d'); }
static void probe_knob(ar_app_context_t *app, int detents) { (void)app; knob_total += detents; }

static const ar_app_t probe = {
    .manifest = {.id = "test.probe", .name = "Água", .color = AR_COLOR_BLUE, .sdk_version = AR_SDK_VERSION},
    .data_size = sizeof(int),
    .create = probe_create,
    .start = probe_start,
    .pause = probe_pause,
    .resume = probe_resume,
    .stop = probe_stop,
    .destroy = probe_destroy,
    .knob = probe_knob,
};

static bool broken_create(ar_app_context_t *app)
{
    ar_app_every(app, 10, probe_tick);
    return false;
}
static void must_not_run(ar_app_context_t *app) { (void)app; CHECK(!"callback after a failed create"); }

static const ar_app_t broken = {
    .manifest = {.id = "test.broken", .name = "Quebrado", .sdk_version = AR_SDK_VERSION},
    .create = broken_create,
    .start = must_not_run,
    .pause = must_not_run,
    .stop = must_not_run,
    .destroy = must_not_run,
};

/* ---------- a person ---------- */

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
    run_for(60);
    sim_pointer.pressed = false;
    run_for(60);
}

static void swipe(int from_x, int from_y, int to_x, int to_y)
{
    for (int i = 0; i <= 8; i++) {
        sim_pointer = (sim_pointer_t){from_x + (to_x - from_x) * i / 8, from_y + (to_y - from_y) * i / 8, true};
        run_for(20);
    }
    sim_pointer.pressed = false;
    run_for(60);
}

static void hold(int x, int y, uint32_t duration_ms)
{
    sim_pointer = (sim_pointer_t){x, y, true};
    run_for(duration_ms);
}

static void drag(int from_x, int from_y, int to_x, int to_y)
{
    hold(from_x, from_y, 500);
    for (int i = 1; i <= 8; i++) {
        sim_pointer = (sim_pointer_t){from_x + (to_x - from_x) * i / 8, from_y + (to_y - from_y) * i / 8, true};
        run_for(20);
    }
    sim_pointer.pressed = false;
    run_for(60);
}

static void turn(int detents)
{
    ar_event_post(AR_EVENT_KNOB, detents);
    run_for(40);
}

static bool at(const char *name)
{
    return strcmp(ar_nav_current()->name, name) == 0;
}

static void item_center(int index, int *x, int *y)
{
    lv_area_t area;
    CHECK(at("home"));
    lv_obj_update_layout(lv_screen_active());
    lv_obj_get_coords(lv_obj_get_child(lv_screen_active(), index), &area);
    *x = (area.x1 + area.x2) / 2;
    *y = (area.y1 + area.y2) / 2;
}

static void tap_back(void) { tap(180, 308); }

/* Home order: Demo, probe, broken, then Ajustes. */
enum { ITEM_DEMO, ITEM_PROBE, ITEM_BROKEN, ITEM_SETTINGS, ITEM_COUNT };

static void tap_item(int index)
{
    int x;
    int y;
    item_center(index, &x, &y);
    tap(x, y);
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

static bool sees(const char *text) { return find_label(lv_screen_active(), text) != NULL; }

static void tap_text(const char *text)
{
    lv_area_t area;
    lv_obj_t *label = find_label(lv_screen_active(), text);
    if (label == NULL) fprintf(stderr, "not on screen: %s\n", text);
    CHECK(label != NULL);
    lv_obj_get_coords(label, &area);
    lv_point_t middle = {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    lv_obj_transform_point(label, &middle, LV_OBJ_POINT_TRANSFORM_FLAG_RECURSIVE);  /* the page may be turned */
    tap(middle.x, middle.y);
}

static void open_setting(const char *name)
{
    tap_item(ITEM_SETTINGS);
    CHECK(at("settings"));
    tap_text(name);
}

/* From a setting to the Home. */
static void leave_setting(void)
{
    tap_back();
    CHECK(at("settings"));
    tap_back();
    CHECK(at("home"));
}

/* The name of the chosen item, which the knob brings up. */
static void tap_name(void) { tap(180, 318); }

/* ---------- tests ---------- */

static void test_registry(void)
{
    ar_app_t bad = probe;

    CHECK(ar_app_register(&app_demo));
    CHECK(!ar_app_register(&app_demo));
    bad.manifest.sdk_version = AR_SDK_VERSION + 1;
    CHECK(!ar_app_register(&bad));
    bad = probe;
    bad.manifest.name = "";
    CHECK(!ar_app_register(&bad));
    bad = probe;
    bad.create = NULL;
    CHECK(!ar_app_register(&bad));
    bad = probe;
    bad.manifest.hardware = AR_HARDWARE_SD_CARD << 1;
    CHECK(!ar_app_register(&bad));
    /* The only step needed for a new app. */
    CHECK(ar_app_register(&probe));
    CHECK(ar_app_register(&broken));
    CHECK(ar_app_count() == 3);
}

static void crash_and_start(bool crashed)
{
    sim_restart = crashed ? AR_RESTART_FROZEN : AR_RESTART_NORMAL;
    ar_health_start();
}

static void test_safe_mode(void)
{
    int32_t saved = -1;

    crash_and_start(false);
    CHECK(!ar_health_safe_mode());
    for (int i = 1; i < AR_HEALTH_CRASHES_MAX; i++) {
        crash_and_start(true);
        CHECK(!ar_health_safe_mode());
    }
    crash_and_start(true);
    CHECK(ar_health_safe_mode());
    /* It stays there while the crashes go on. */
    crash_and_start(true);
    CHECK(ar_health_safe_mode());
    /* Turning it off and on leaves. */
    crash_and_start(false);
    CHECK(!ar_health_safe_mode());

    /* Crashes far apart do not add up. */
    for (int i = 0; i < AR_HEALTH_CRASHES_MAX * 2; i++) {
        crash_and_start(true);
        CHECK(!ar_health_safe_mode());
        sim_now_ms += AR_HEALTH_STABLE_MS;
        ar_health_process();
    }
    CHECK(ar_hal_store_read("system", "crashes", &saved) && saved == 0);
    crash_and_start(false);
}

static void test_new_version_must_prove_itself(void)
{
    sim_version_on_trial = true;
    crash_and_start(false);
    sim_now_ms += AR_HEALTH_STABLE_MS - 1;
    ar_health_process();
    CHECK(sim_version_on_trial);
    sim_now_ms += 1;
    ar_health_process();
    CHECK(!sim_version_on_trial);
}

static void test_only_later_versions_are_newer(void)
{
    static const char *const refused[] = {"", "1", "1.2", "1.2.3.4", "1.2.x", "v1.2.4", "1.2.4 ", "-1.2.4",
                                          "1.2.4-beta", "1..4", "1.2.99999999999"};

    CHECK(ar_version_newer("0.1.1", "0.1.0") && ar_version_newer("0.10.0", "0.9.9") && ar_version_newer("1.0.0", "0.99.99"));
    CHECK(!ar_version_newer("0.1.0", "0.1.0") && !ar_version_newer("0.9.9", "0.10.0") && !ar_version_newer("1.9.9", "2.0.0"));
    for (size_t i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) CHECK(!ar_version_newer(refused[i], "0.0.0"));
    CHECK(!ar_version_newer(NULL, "0.0.0") && !ar_version_newer("1.0.0", NULL) && !ar_version_newer("1.0.0", "dev"));
}

/* The first start here is also the first one of a new version. */
static void test_boot_reaches_home(void)
{
    sim_version_on_trial = true;
    crash_and_start(false);
    /* A turn made before the opening was on screen does not skip it. */
    ar_event_post(AR_EVENT_KNOB, 1);
    ar_shell_start();
    CHECK(at("boot"));
    run_for(1000);
    CHECK(at("boot"));
    /* Skips the opening, but must not open the quick setting under it. */
    swipe(180, 60, 180, 220);
    CHECK(!at("brightness"));
    run_for(500);
    /* The person is asked to wait, and cannot leave by accident. */
    CHECK(at("finishing") && sees("Terminando...\nNão desligue."));
    CHECK(ar_shell_ready());
    swipe(80, 180, 280, 180);
    swipe(180, 60, 180, 220);
    CHECK(at("finishing") && sim_version_on_trial);
    run_for(AR_HEALTH_STABLE_MS);
    CHECK(!sim_version_on_trial && (sees("Atualizado") || at("home")));
    run_for(3000);
    CHECK(at("home"));
    CHECK(ar_nav_depth() == 1);
    swipe(80, 180, 280, 180);
    CHECK(at("home"));
    swipe(280, 180, 80, 180);
    CHECK(at("home"));
}

static void test_home_knob_opens(void)
{
    /* Nothing is chosen yet, so there is no name to tap. */
    tap_name();
    CHECK(at("home"));
    turn(-1);
    tap_name();
    CHECK(at("settings"));
    turn(100);
    run_for(500);
    tap_text("Sistema");
    CHECK(at("system"));
    run_for(1500);
    leave_setting();
    /* One step on from the last item is the first; whole turns change nothing. */
    turn(1 + ITEM_COUNT * 20);
    tap_name();
    CHECK(at("app"));
    tap_back();
    /* The choice disappears by itself. */
    turn(1);
    run_for(3200);
    tap_name();
    CHECK(at("home"));
}

static void test_home_icons_can_move(void)
{
    int demo_x;
    int demo_y;
    int settings_x;
    int settings_y;
    int start_x;
    int start_y;
    int32_t saved[AR_HONEYCOMB_MAX];

    item_center(ITEM_DEMO, &demo_x, &demo_y);
    item_center(ITEM_SETTINGS, &settings_x, &settings_y);
    start_x = demo_x;
    start_y = demo_y;
    hold(demo_x, demo_y, 500);
    sim_pointer.pressed = false;
    run_for(40);
    CHECK(sees("Pronto"));
    {
        lv_obj_t *icon = lv_obj_get_child(lv_screen_active(), ITEM_SETTINGS);
        int32_t angle = lv_obj_get_style_transform_rotation(icon, 0);
        int32_t shift = lv_obj_get_style_translate_x(icon, 0);
        run_for(80);
        CHECK(lv_obj_get_style_transform_rotation(icon, 0) == angle);
        CHECK(lv_obj_get_style_translate_x(icon, 0) == shift);
    }
    tap_text("Pronto");
    CHECK(lv_obj_get_style_transform_rotation(lv_obj_get_child(lv_screen_active(), ITEM_SETTINGS), 0) == 0);

    /* Dragging one icon, without holding first, moves only that icon. */
    item_center(ITEM_DEMO, &demo_x, &demo_y);
    item_center(ITEM_SETTINGS, &settings_x, &settings_y);
    swipe(demo_x, demo_y, settings_x, settings_y);
    CHECK(at("home"));
    CHECK(sees("Pronto"));
    tap_text("Pronto");
    {
        int moved_x;
        int moved_y;
        item_center(ITEM_DEMO, &moved_x, &moved_y);
        CHECK(moved_x == settings_x && moved_y == settings_y);
        item_center(ITEM_SETTINGS, &moved_x, &moved_y);
        CHECK(moved_x == demo_x && moved_y == demo_y);
    }
    item_center(ITEM_DEMO, &demo_x, &demo_y);
    item_center(ITEM_SETTINGS, &settings_x, &settings_y);
    drag(demo_x, demo_y, settings_x, settings_y);
    tap_text("Pronto");

    /* Hold again and drag Demo onto the settings slot. */
    item_center(ITEM_DEMO, &demo_x, &demo_y);
    item_center(ITEM_SETTINGS, &settings_x, &settings_y);
    drag(demo_x, demo_y, settings_x, settings_y);
    CHECK(at("home"));
    CHECK(sees("Pronto"));
    tap_text("Pronto");
    CHECK(!sees("Pronto"));
    {
        int moved_x;
        int moved_y;
        item_center(ITEM_DEMO, &moved_x, &moved_y);
        CHECK(moved_x == settings_x && moved_y == settings_y);
    }
    tap_item(ITEM_DEMO);
    CHECK(at("app"));
    tap_back();
    CHECK(at("home"));

    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_hal_store_read_data("home", "order", saved, sizeof(saved)) == ITEM_COUNT * sizeof(saved[0]));

    /* Put Demo back so later tests still see the original Home. */
    item_center(ITEM_DEMO, &demo_x, &demo_y);
    item_center(ITEM_SETTINGS, &settings_x, &settings_y);
    drag(demo_x, demo_y, settings_x, settings_y);
    tap_text("Pronto");
    item_center(ITEM_DEMO, &demo_x, &demo_y);
    CHECK(demo_x == start_x && demo_y == start_y);
}

static void test_home_can_be_panned(void)
{
    int demo_x;
    int demo_y;
    int moved_x;
    int moved_y;
    int size_before;
    int size_after;

    item_center(ITEM_DEMO, &demo_x, &demo_y);
    size_before = lv_obj_get_width(lv_obj_get_child(lv_screen_active(), ITEM_DEMO));
    /* Empty space, so the whole honeycomb moves. */
    swipe(40, 180, 90, 140);
    CHECK(at("home"));
    CHECK(!sees("Pronto"));
    item_center(ITEM_DEMO, &moved_x, &moved_y);
    CHECK(moved_x > demo_x + 20);
    CHECK(moved_y < demo_y - 15);
    size_after = lv_obj_get_width(lv_obj_get_child(lv_screen_active(), ITEM_DEMO));
    CHECK(size_after != size_before);
    swipe(90, 140, 40, 180);
    item_center(ITEM_DEMO, &demo_x, &demo_y);
    CHECK(LV_ABS(demo_x - (moved_x - 50)) <= 4);
    CHECK(LV_ABS(demo_y - (moved_y + 40)) <= 4);

    swipe(180, 20, 180, 120);
    CHECK(at("brightness"));
    swipe(80, 180, 280, 180);
    CHECK(at("home"));
}

static void check_layout(int count)
{
    static ar_honeycomb_item_t items[AR_HONEYCOMB_MAX];
    ar_honeycomb_t menu;
    lv_obj_t *root = lv_obj_create(NULL);

    for (int i = 0; i < count; i++) items[i].name = "x";
    lv_obj_set_style_pad_all(root, 0, 0);
    ar_honeycomb_create(&menu, root, items, count, NULL);
    lv_obj_update_layout(root);
    for (int i = 0; i < count; i++) {
        int size = lv_obj_get_width(menu.icons[i]);
        int x = lv_obj_get_x(menu.icons[i]) + size / 2 - 180;
        int y = lv_obj_get_y(menu.icons[i]) + size / 2 - 180;
        int reach = 180 - size / 2;
        CHECK(size >= AR_TOUCH_MIN);
        CHECK(x * x + y * y <= reach * reach);
        for (int other = 0; other < i; other++) {
            int other_size = lv_obj_get_width(menu.icons[other]);
            int dx = x - (lv_obj_get_x(menu.icons[other]) + other_size / 2 - 180);
            int dy = y - (lv_obj_get_y(menu.icons[other]) + other_size / 2 - 180);
            int apart = (size + other_size) / 2;
            CHECK(dx * dx + dy * dy >= apart * apart);
        }
    }
    lv_obj_delete(root);
}

static void test_icons_fit_the_round_display(void)
{
    for (int count = 1; count <= AR_HONEYCOMB_MAX; count++) check_layout(count);
}

static void test_app_lifecycle(void)
{
    tap_item(ITEM_PROBE);
    CHECK(at("app"));
    CHECK(strcmp(calls, "cs") == 0);
    turn(3);
    turn(-1);
    CHECK(knob_total == 2);

    ticks = 0;
    run_for(1000);
    CHECK(ticks > 0);
    swipe(180, 60, 180, 220);
    CHECK(at("brightness"));
    CHECK(strcmp(calls, "csp") == 0);
    ticks = 0;
    run_for(1000);
    CHECK(ticks == 0);
    CHECK(!ar_app_open(&app_demo));

    swipe(80, 180, 280, 180);
    CHECK(at("app"));
    CHECK(strcmp(calls, "cspr") == 0);
    tap_back();
    CHECK(at("home"));
    CHECK(strcmp(calls, "csprpxd") == 0);
    ticks = 0;
    run_for(1000);
    CHECK(ticks == 0);
}

static void test_failed_app_is_contained(void)
{
    ticks = 0;
    tap_item(ITEM_BROKEN);
    CHECK(at("app"));
    turn(1);
    run_for(500);
    CHECK(ticks == 0);
    tap_back();
    CHECK(at("home"));
}

static void test_app_says_what_is_missing(void)
{
    static ar_app_t picky;

    picky = probe;
    picky.manifest.hardware = AR_HARDWARE_KNOB | AR_HARDWARE_BLUETOOTH;
    CHECK(ar_app_has(AR_HARDWARE_KNOB) && ar_app_has(0));
    CHECK(!ar_app_has(AR_HARDWARE_KNOB | AR_HARDWARE_HAPTICS));
    CHECK(!ar_app_has(AR_HARDWARE_SD_CARD << 1));

    /* Not good enough yet, or broken, is as good as absent. */
    for (int state = AR_PART_ABSENT; state <= AR_PART_FAILED; state++) {
        sim_parts[AR_PART_BLUETOOTH] = (ar_part_state_t)state;
        calls[0] = '\0';
        CHECK(ar_app_open(&picky));
        run_for(300);
        turn(1);
        CHECK(sees("Este app precisa de:\nBluetooth") == (state != AR_PART_READY));
        tap_back();
        CHECK(at("home"));
        CHECK(strcmp(calls, state == AR_PART_READY ? "cspxd" : "") == 0);
    }
    sim_parts[AR_PART_BLUETOOTH] = AR_PART_READY;

    int x;
    int y;
    int z;
    CHECK(ar_app_motion(&x, &y, &z) && z == 1000);
    sim_parts[AR_PART_MOTION] = AR_PART_FAILED;
    CHECK(!ar_app_motion(&x, &y, &z));
    sim_parts[AR_PART_MOTION] = AR_PART_READY;
    sim_sounds = 0;
    ar_app_sound(440, 100);
    CHECK(sim_sounds == 1);
}

static void test_parts_screen(void)
{
    tap_item(ITEM_SETTINGS);
    turn(100);
    run_for(500);
    tap_text("Recursos");
    CHECK(at("parts") && sees("Vibração") && sees("não tem") && sees("parcial") && !sees("falhou"));
    /* Also reachable without a knob. */
    lv_obj_t *last = find_label(lv_screen_active(), "Cartão SD");
    lv_area_t before;
    lv_area_t after;
    lv_obj_get_coords(last, &before);
    swipe(180, 240, 180, 120);
    run_for(500);
    lv_obj_get_coords(last, &after);
    CHECK(at("parts") && after.y1 < before.y1 - 60);
    /* A part that fails while the screen is open shows up. */
    sim_parts[AR_PART_WIFI] = AR_PART_FAILED;
    run_for(1100);
    CHECK(sees("falhou"));
    sim_parts[AR_PART_WIFI] = AR_PART_READY;
    turn(100);
    run_for(500);
    leave_setting();
}

static void open_part(const char *name, int rows_down)
{
    tap_item(ITEM_SETTINGS);
    turn(100);
    run_for(500);
    tap_text("Recursos");
    turn(rows_down + 1);
    run_for(500);
    tap_text(name);
}

static void leave_part(void)
{
    tap_back();
    CHECK(at("parts"));
    leave_setting();
}

static void test_each_part_can_be_tried(void)
{
    int32_t saved = 0;

    open_part("Som", AR_PART_SPEAKER);
    CHECK(at("sound") && sim_volume == 60);
    turn(-2);
    CHECK(sim_volume == 50);
    sim_sounds = 0;
    tap_text("Testar");
    CHECK(sim_sounds > 0);
    turn(-100);
    CHECK(sim_volume == 0 && sees("Mudo"));
    turn(8);
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_hal_store_read("system", "volume", &saved) && saved == 40);
    leave_part();

    sim_parts[AR_PART_HAPTICS] = AR_PART_READY;
    open_part("Vibração", AR_PART_HAPTICS);
    CHECK(at("vibration"));
    turn(1);
    tap_text("Testar");
    CHECK(sim_vibrations[AR_VIBRATION_TICK] == 1 && sim_vibrations[AR_VIBRATION_LONG] == 1);
    sim_parts[AR_PART_HAPTICS] = AR_PART_ABSENT;
    leave_part();

    open_part("Cartão SD", AR_PART_SD_CARD);
    CHECK(at("card") && sees("Não verificado"));
    tap_text("Verificar");
    CHECK(sees("Verificando..."));
    run_for(1000);
    CHECK(sees("Cartão pronto"));
    sim_card = AR_CARD_NONE;
    tap_text("Verificar");
    run_for(1000);
    CHECK(sees("Nenhum cartão"));
    leave_part();

    open_part("Bateria", AR_PART_BATTERY);
    CHECK(at("battery") && sees("No cabo") && !sees("5,45 V"));
    sim_cable = false;
    run_for(1100);
    CHECK(sees("3,92 V") && !sees("No cabo"));
    sim_cable = true;
    leave_part();

    open_part("Bluetooth", AR_PART_BLUETOOTH);
    CHECK(at("bluetooth") && sees("Desligado"));
    tap_text("Ligar");
    CHECK(sees("Ligando...") && !sees("Ligar"));
    run_for(1000);
    CHECK(sees("Pronto para parear") && !sees("Esquecer"));
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_hal_store_read("system", "bluetooth", &saved) && saved == 1);
    tap_text("Desligar");
    run_for(1000);
    CHECK(sees("Desligado"));
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_hal_store_read("system", "bluetooth", &saved) && saved == 0);
    leave_part();
}

/* Nobody gets in without the person looking at the code. */
static void test_pairing_needs_the_person(void)
{
    open_part("Bluetooth", AR_PART_BLUETOOTH);
    tap_text("Ligar");
    run_for(1000);

    sim_pair_request(7042);
    run_for(300);
    CHECK(sees("007 042") && sees("Sim") && !sees("Desligar"));
    tap_text("Não");
    run_for(300);
    CHECK(sees("Pronto para parear") && ar_hal_bluetooth_paired() == 0);

    /* Leaving refuses, and nothing can ask while the screen is closed. */
    sim_pair_request(123456);
    run_for(300);
    CHECK(sees("123 456"));
    tap_back();
    CHECK(at("parts") && ar_hal_bluetooth() == AR_BLUETOOTH_VISIBLE);
    sim_pair_request(123456);
    CHECK(ar_hal_bluetooth() == AR_BLUETOOTH_VISIBLE);

    tap_text("Bluetooth");
    sim_pair_request(123456);
    run_for(300);
    swipe(180, 20, 180, 120);
    CHECK(at("brightness") && ar_hal_bluetooth() == AR_BLUETOOTH_VISIBLE);
    tap_back();
    sim_pair_request(123456);
    run_for(300);
    tap_text("Sim");
    run_for(300);
    CHECK(sees("Conectado") && sees("Esquecer"));
    leave_part();
}

static int random_calls;
static uint32_t biased_then_4(void) { return random_calls++ == 0 ? UINT32_MAX : 4; }

static void test_random_is_fair(void)
{
    int seen[6] = {0};

    CHECK(ar_app_random(0) == 0 && ar_app_random(-3) == 0 && ar_app_random(1) == 0);
    for (int i = 0; i < 60000; i++) {
        int value = ar_app_random(6);
        CHECK(value >= 0 && value < 6);
        seen[value]++;
    }
    /* Seven standard deviations: fails by chance less than once in a billion. */
    for (int i = 0; i < 6; i++) CHECK(seen[i] > 9360 && seen[i] < 10640);

    random_calls = 0;
    sim_random = biased_then_4;
    CHECK(ar_app_random(6) == 4 && random_calls == 2);
    sim_random = NULL;
}

static uint32_t always_3(void) { return 3; }
static uint32_t always_0(void) { return 0; }

static void roll(void)
{
    tap(180, 160);
    run_for(1700);  /* the words come back after the light */
}

static void test_dice_app(void)
{
    CHECK(ar_app_open(&app_dice));
    run_for(300);
    CHECK(sees("D6") && sees("?") && sees("Toque para jogar"));

    int sounds = sim_sounds;
    sim_random = always_3;
    roll();
    CHECK(sees("4") && sees("Gire para trocar") && sim_sounds == sounds + 1);
    sim_random = always_0;
    roll();
    CHECK(sees("1") && sees("Antes: 4"));
    roll();
    roll();
    roll();
    CHECK(sees("Antes: 1, 1, 1"));

    /* A second tap while it spins does not roll again. */
    sounds = sim_sounds;
    tap(180, 160);
    tap(180, 160);
    run_for(1500);
    CHECK(sim_sounds == sounds + 1);

    /* Changing the die in the middle of a roll cancels it. */
    tap(180, 160);
    turn(-2);
    run_for(1000);
    CHECK(sees("Cara ou coroa") && sees("?") && sim_sounds == sounds + 1);
    roll();
    CHECK(sees("Cara"));
    sim_random = always_3;
    roll();
    CHECK(sees("Coroa") && sees("Antes: Cara"));
    turn(-1);
    CHECK(sees("D20") && sees("?"));
    sim_random = NULL;
    tap_back();

    CHECK(ar_app_open(&app_dice));
    run_for(300);
    CHECK(sees("D20"));
    tap_back();
}

static void test_life_rules(void)
{
    static life_game_t game;
    const life_state_t *now = &game.now;
    static const char *const names[] = {"J1", "ANA", "J3", "J4"};
    char text[64];

    CHECK(!life_undo(&game) && !life_can_undo(&game));
    life_new_game(&game, 4, 40, 0);
    CHECK(life_state_valid(now) && !life_can_undo(&game));

    /* Commander damage takes life too, and one undo takes back both. */
    life_begin_move(&game);
    life_add(&game, 0, LIFE_COMMANDER + 2, 20);
    CHECK(now->life[0] == 20 && life_outcome(now, 0) == LIFE_ALIVE);
    /* 21 has to come from one commander. */
    life_begin_move(&game);
    life_add(&game, 0, LIFE_COMMANDER + 1, 5);
    CHECK(life_worst_commander(now, 0) == 20 && life_outcome(now, 0) == LIFE_ALIVE);
    life_begin_move(&game);
    life_add(&game, 0, LIFE_COMMANDER + 2, 1);
    CHECK(life_outcome(now, 0) == LIFE_OUT_COMMANDER);
    CHECK(life_undo(&game) && life_undo(&game) && life_undo(&game));
    CHECK(now->life[0] == 40 && life_worst_commander(now, 0) == 0 && !life_can_undo(&game));

    /* It never goes below zero, so it cannot give life that was not taken. */
    life_add(&game, 0, LIFE_COMMANDER + 1, -5);
    CHECK(now->life[0] == 40);

    life_add(&game, 1, LIFE_POISON, 9);
    CHECK(life_outcome(now, 1) == LIFE_ALIVE);
    life_add(&game, 1, LIFE_POISON, 1);
    CHECK(life_outcome(now, 1) == LIFE_OUT_POISON && now->life[1] == 40);
    life_add(&game, 2, LIFE_TOTAL, -40);
    CHECK(life_outcome(now, 2) == LIFE_OUT_LIFE);
    life_add(&game, 2, LIFE_TOTAL, 1);
    CHECK(life_outcome(now, 2) == LIFE_ALIVE);
    life_add(&game, 3, LIFE_TOTAL, 5000);
    CHECK(now->life[3] == LIFE_MAX);
    life_add(&game, 3, LIFE_TOTAL, -5000);
    CHECK(now->life[3] == LIFE_MIN);

    /* Every counter is its own, and stays within its limits. */
    life_new_game(&game, 4, 40, 0);
    for (int what = LIFE_POISON; what < LIFE_MONARCH; what++) {
        int step = what == LIFE_TAX || what == LIFE_PARTNER_TAX ? 2 : 1;
        life_add(&game, 3, (life_what_t)what, 1);
        CHECK(life_get(now, 3, (life_what_t)what) == step && life_get(now, 2, (life_what_t)what) == 0);
        life_add(&game, 3, (life_what_t)what, 500);
        CHECK(life_state_valid(now) && life_get(now, 3, (life_what_t)what) % step == 0);
        life_add(&game, 3, (life_what_t)what, -500);
        CHECK(life_get(now, 3, (life_what_t)what) == 0);
    }
    for (int what = LIFE_MANA; what < LIFE_WHAT_COUNT; what++) {
        life_add(&game, 0, (life_what_t)what, 2);
        CHECK(life_get(now, 1, (life_what_t)what) == 2);
    }

    /* One monarch at a time; the blessing is for anyone. */
    life_add(&game, 0, LIFE_MONARCH, 1);
    life_add(&game, 2, LIFE_MONARCH, 1);
    CHECK(!life_get(now, 0, LIFE_MONARCH) && life_get(now, 2, LIFE_MONARCH));
    life_add(&game, 0, LIFE_MONARCH, -1);
    CHECK(life_get(now, 2, LIFE_MONARCH));
    life_add(&game, 2, LIFE_MONARCH, -1);
    CHECK(now->monarch == 0);
    life_add(&game, 0, LIFE_BLESSING, 1);
    life_add(&game, 1, LIFE_BLESSING, 1);
    CHECK(life_get(now, 0, LIFE_BLESSING) && life_get(now, 1, LIFE_BLESSING));

    /* One attack on two players, all taken back by one undo. */
    life_new_game(&game, 4, 40, 0);
    life_begin_move(&game);
    life_attack(&game, 0, 1u << 0 | 1u << 1 | 1u << 3, 6, LIFE_ATTACK_COMMANDER | LIFE_ATTACK_LIFELINK);
    CHECK(now->life[0] == 52 && now->life[1] == 34 && now->life[2] == 40 && now->life[3] == 34);
    CHECK(life_get(now, 1, LIFE_COMMANDER) == 6 && life_get(now, 3, LIFE_COMMANDER) == 6 && life_get(now, 0, LIFE_COMMANDER) == 0);
    life_describe(&game.past[game.past_count - 1], now, names, text, sizeof(text));
    CHECK(strcmp(text, "J1 +12, ANA -6, ANA Cmd +6, J4 -6, J4 Cmd +6") == 0);
    CHECK(life_undo(&game));
    CHECK(now->life[0] == 40 && now->life[1] == 40 && now->life[3] == 40 && life_worst_commander(now, 1) == 0);
    /* Poison takes no life, but still counts for the commander. */
    life_attack(&game, 0, 1u << 1, 4, LIFE_ATTACK_POISON | LIFE_ATTACK_COMMANDER);
    CHECK(now->life[1] == 40 && life_get(now, 1, LIFE_POISON) == 4 && life_worst_commander(now, 1) == 4);

    /* The turn skips who is out, and the round still ends where it began. */
    life_new_game(&game, 4, 40, 1);
    CHECK(now->turn_player == 1 && now->turn == 1);
    life_add(&game, 2, LIFE_GAVE_UP, 1);
    life_pass_turn(&game);
    CHECK(now->turn_player == 3 && now->turn == 1 && life_outcome(now, 2) == LIFE_OUT_GAVE_UP);
    life_add(&game, 1, LIFE_TOTAL, -40);
    life_pass_turn(&game);
    CHECK(now->turn_player == 0 && now->turn == 1);
    life_pass_turn(&game);
    CHECK(now->turn_player == 3 && now->turn == 2);
    game.now.reversed = 1;
    life_pass_turn(&game);
    CHECK(now->turn_player == 0 && now->turn == 3);
    life_new_game(&game, 1, 40, 0);
    CHECK(now->reversed == 1);
    life_pass_turn(&game);
    CHECK(now->turn_player == 0 && now->turn == 2);
    /* Everybody out: it must still end. */
    life_add(&game, 0, LIFE_TOTAL, -40);
    life_pass_turn(&game);
    CHECK(now->turn_player == 0);

    /* A move that changed nothing is skipped. */
    life_new_game(&game, 4, 40, 0);
    life_add(&game, 1, LIFE_POISON, 10);
    life_new_game(&game, 2, 20, 0);
    life_begin_move(&game);
    life_add(&game, 0, LIFE_TOTAL, -3);
    life_begin_move(&game);
    life_begin_move(&game);
    CHECK(life_undo(&game) && now->life[0] == 20);
    /* Undoing a new game brings the old one back. */
    CHECK(life_undo(&game) && now->players == 4 && life_get(now, 1, LIFE_POISON) == 10);

    for (int i = 0; i < LIFE_UNDO_MAX + 10; i++) {
        life_begin_move(&game);
        life_add(&game, 0, LIFE_TOTAL, -1);
    }
    int undone = 0;
    while (life_undo(&game)) undone++;
    CHECK(undone == LIFE_UNDO_MAX);

    /* The longest texts are cut, never written outside. */
    life_state_t full = *now;
    memset(full.counters, 99, sizeof(full.counters));
    memset(full.commander, 99, sizeof(full.commander));
    full.commander[0][2] = 100;
    life_what_t marks[2];
    CHECK(life_marks(&full, 0, marks, 2) == 13 && marks[0] == LIFE_COMMANDER + 2 && marks[1] == LIFE_POISON);
    life_describe(now, &full, names, text, 24);
    CHECK(strlen(text) == 23);

    life_state_t bad = *now;
    bad.players = 5;
    CHECK(!life_state_valid(&bad));
    bad = *now;
    bad.version++;
    CHECK(!life_state_valid(&bad));
    bad = *now;
    bad.life[3] = LIFE_MAX + 1;
    CHECK(!life_state_valid(&bad));
    bad = *now;
    bad.turn_player = bad.players;
    CHECK(!life_state_valid(&bad));
    bad = *now;
    bad.counters[3][LIFE_COUNTERS - 1] = 100;
    CHECK(!life_state_valid(&bad));
}

static uint32_t first_player(void) { return 0; }

static void open_life(void)
{
    CHECK(ar_app_open(&app_life));
    run_for(300);
}

/* Slow, as a finger that carries something. */
static void slide(int from_x, int from_y, int to_x, int to_y)
{
    for (int i = 0; i <= 10; i++) {
        sim_pointer = (sim_pointer_t){from_x + (to_x - from_x) * i / 10, from_y + (to_y - from_y) * i / 10, true};
        run_for(20);
    }
    sim_pointer.pressed = false;
    run_for(100);
}

static void press_long(int x, int y)
{
    hold(x, y, 700);
    sim_pointer.pressed = false;
    run_for(100);
}

/* For a list that is longer than the display. */
static void find_and_tap(const char *text)
{
    CHECK(sees(text));
    lv_obj_scroll_to_view(lv_obj_get_parent(find_label(lv_screen_active(), text)), false);
    run_for(100);
    tap_text(text);
}

static void open_menu(void)
{
    tap(180, 180);
    CHECK(sees("Passar"));
}

static void begin_life(const char *players, const char *start)
{
    sim_random = first_player;
    tap_text(players);
    tap_text(start);
    tap_text("Começar");
    if (strcmp(players, "4") == 0) tap_text("Um em\ncada ponta");
    run_for(5000);
    sim_random = NULL;
}

static void test_life_app(void)
{
    open_life();
    CHECK(sees("Nova partida") && sees("Voltar") && sees("Vida inicial: 40"));
    turn(-5);
    CHECK(sees("Vida inicial: 35"));
    tap_text("2");
    tap_text("20");
    sim_random = first_player;
    tap_text("Começar");
    CHECK(sees("20") && !sees("Nova partida") && !sees("Começa"));
    turn(3);  /* nobody was chosen */
    CHECK(!sees("23"));
    run_for(2000);
    CHECK(sees("Começa"));
    run_for(3000);
    CHECK(!sees("Começa"));
    sim_random = NULL;

    /* The first tap lights a player; close turns of the knob are one move. */
    tap(180, 278);
    CHECK(sees("20") && !sees("Jogador 1"));
    turn(-2);
    turn(-3);
    CHECK(sees("15") && sees("-5"));
    run_for(3000);
    CHECK(!sees("-5"));

    /* - and + are where each person reads them: the other side is turned. */
    tap(250, 278);
    CHECK(sees("16"));
    tap(110, 278);
    tap(110, 278);
    CHECK(sees("14"));
    tap(110, 82);
    CHECK(sees("21"));
    tap(250, 82);
    tap(250, 82);
    CHECK(sees("19") && sees("14"));
    run_for(3000);

    /* The second tap opens the player. */
    tap(180, 82);
    CHECK(sees("Jogador 2") && sees("19"));
    tap_text("Desfazer");
    CHECK(sees("20"));
    tap_text("Mesa");
    press_long(180, 278);
    CHECK(sees("Jogador 1") && sees("14"));

    tap_text("Contad.");
    CHECK(sees("Jogador 1: 14") && sees("Cmd J2") && !sees("Cmd J3"));
    turn(4);
    CHECK(sees("Jogador 1: 10") && sees("4"));
    tap_text("Veneno");
    turn(9);
    tap_text("Veneno");  /* chosen already: one more */
    CHECK(sees("Jogador 1: 10") && sees("10"));
    find_and_tap("Monarca");
    CHECK(sees("Sim"));
    find_and_tap("Monarca");
    CHECK(!sees("Sim"));
    tap_text("Pronto");
    CHECK(sees("Derrotado: veneno"));
    tap_text("Desfazer");
    CHECK(sees("10") && sees("#B088F4 J2 " AR_ICON_FIST "# 4"));

    /* The swipe goes back to the table, where it means an attack. */
    swipe(80, 30, 280, 30);
    CHECK(at("app") && sees("20") && !sees("Jogador 1"));
    /* The system's own gesture still works from a page. */
    press_long(180, 278);
    swipe(180, 20, 180, 120);
    CHECK(at("brightness"));
    tap_back();
    CHECK(at("app") && sees("Jogador 1"));
    tap_text("Mesa");

    /* A new game by mistake can be undone. */
    open_menu();
    find_and_tap("Nova");
    begin_life("4", "40");
    CHECK(sees("40") && !sees("10"));
    open_menu();
    tap_text("Desfazer");
    CHECK(sees("10") && sees("20"));

    /* An attack, by dragging. It changes nothing until it is applied. */
    open_menu();
    find_and_tap("Nova");
    begin_life("4", "40");
    slide(180, 270, 80, 180);
    CHECK(at("app") && sees("Jogador 1 ataca") && sees("J2") && !sees("J1"));
    tap_text("Cancelar");
    CHECK(sees("40") && !sees("39"));
    /* Out and back is not an attack, nor a tap. */
    sim_pointer = (sim_pointer_t){180, 300, true};
    run_for(40);
    sim_pointer.x = 80;
    sim_pointer.y = 180;
    run_for(40);
    slide(100, 200, 180, 300);
    CHECK(sees("40") && !sees("Jogador 1"));
    /* To the centre: everyone. */
    slide(180, 270, 180, 182);
    CHECK(sees("Jogador 1 ataca"));
    turn(5);
    tap_text("J3");
    tap_text("Cmd");
    tap_text("Vínculo");
    tap_text("Aplicar");
    CHECK(sees("52") && sees("34") && sees("40") && sees("+12") && sees("-6"));
    turn(1);  /* a move of its own */
    CHECK(sees("53"));
    run_for(3000);
    CHECK(sees("#F7A56C J1 " AR_ICON_FIST "# 6"));
    open_menu();
    tap_text("Histórico");
    CHECK(sees("J1 +1") && sees("J1 +12, J2 -6, J2 Cmd +6, J4 -6, J4 Cmd +6"));
    tap_text("Pronto");
    tap_text("Desfazer");
    CHECK(sees("52"));
    open_menu();
    tap_text("Desfazer");
    CHECK(sees("40") && !sees("34") && !sees("52") && !sees("#F7A56C J1 " AR_ICON_FIST "# 6"));

    /* Turns: hold the centre, or the menu. */
    for (int i = 0; i < 4; i++) press_long(180, 180);
    CHECK(sees("2"));
    open_menu();
    CHECK(sees("Vez 2 • 0:00"));
    tap_text("Passar");
    open_menu();
    find_and_tap("Sem dia");
    CHECK(sees("Dia"));
    find_and_tap("Mana");
    turn(3);
    CHECK(sees("3"));
    tap_text("Zerar");
    CHECK(!sees("3"));
    tap_text("Pronto");

    /* Two per side: the corners belong to someone else. */
    open_menu();
    find_and_tap("Lugares");
    CHECK(sees("Lugares na mesa"));
    tap_text("Voltar");
    CHECK(sees("Passar"));
    find_and_tap("Lugares");
    tap_text("Dois de\ncada lado");
    tap(262, 242);
    turn(-7);
    press_long(262, 242);
    CHECK(sees("Jogador 4") && sees("33"));
    tap_text("Mesa");
    open_menu();
    find_and_tap("Sair");
    CHECK(at("app") && sees("Encerrar partida"));
    tap_text("Voltar");
    find_and_tap("Sair");
    tap_text("Continuar depois");
    CHECK(at("home"));

    open_life();
    CHECK(sees("33") && sees("40"));

    /* What does not fit on the table becomes "...", and a tap shows all of it. */
    press_long(93, 242);
    tap_text("Contad.");
    turn(2);
    tap_text("Veneno");
    turn(3);
    find_and_tap("Monarca");
    find_and_tap("Energia");
    turn(4);
    tap_text("Pronto");
    tap_text("Mesa");
    run_for(3000);
    CHECK(sees("#B088F4 J2 " AR_ICON_FIST "# 2  #3DDC84 " AR_ICON_SKULL "# 3  ..."));
    tap(180, 324);
    CHECK(sees("Jogador 1: 38") && sees("Monarca") && sees("Energia") && !sees("Comida"));
    tap_text("Veneno");
    turn(-3);
    CHECK(sees("0"));
    tap_text("Todos");
    CHECK(sees("Comida"));
    tap_text("Pronto");

    /* Name and colour. A colour in use is swapped, never shared. */
    tap_text("Editar");
    turn(1);
    tap_text("Nome");
    CHECK(sees("Nome"));
    tap_text("esp");  /* not at the beginning */
    tap_text("A");
    tap_text("N");
    tap_text("A");
    tap_text("X");
    tap_text(AR_ICON_BACKSPACE);
    CHECK(sees("ANA"));
    for (int i = 0; i < 12; i++) tap_text("B");
    CHECK(sees("ANABBBBB"));
    for (int i = 0; i < 5; i++) tap_text(AR_ICON_BACKSPACE);
    tap_text("Pronto");
    CHECK(sees("ANA") && sees("Nome"));
    tap_text("Pronto");
    CHECK(sees("ANA") && !sees("Jogador 1"));
    tap_text("Mesa");
    CHECK(sees("ANA") && sees("J2") && !sees("J1"));
    CHECK(sees("#F7A56C J2 " AR_ICON_FIST "# 2  #F6C945 " AR_ICON_CROWN "#  ..."));
    CHECK(ar_nav_pop());
    run_for(100);
    open_life();
    CHECK(sees("ANA") && !sees("J1"));
    /* Erasing the name brings the number back. */
    press_long(93, 242);
    tap_text("Editar");
    turn(-1);
    tap_text("Nome");
    for (int i = 0; i < 3; i++) tap_text(AR_ICON_BACKSPACE);
    tap_text("Pronto");
    CHECK(sees("Jogador 1"));
    tap_text("Pronto");
    tap_text("Mesa");
    CHECK(sees("J1"));

    /* Three, each turned a third of the way. */
    open_menu();
    find_and_tap("Nova");
    begin_life("3", "30");
    press_long(95, 131);
    CHECK(sees("Jogador 2"));
    tap_text("Mesa");
    press_long(265, 131);
    CHECK(sees("Jogador 3"));
    tap_text("Mesa");

    /* Alone: no table, but the opponents still deal damage. */
    open_menu();
    find_and_tap("Nova");
    begin_life("1", "40");
    CHECK(sees("Jogador 1") && sees("Menu") && !sees("Atacar"));
    tap_text("Contad.");
    CHECK(sees("Cmd J2") && sees("Cmd J4"));
    tap_text("Cmd J4");
    turn(3);
    tap_text("Pronto");
    CHECK(sees("37") && sees("-3"));
    swipe(80, 30, 280, 30);
    CHECK(at("home"));

#ifdef HAS_HEAP_COUNT
    run_for(AR_STORAGE_DELAY_MS + 100);
    open_life();
    tap_text("Menu");
    find_and_tap("Nova");
    begin_life("4", "40");
    CHECK(ar_nav_pop());
    run_for(AR_STORAGE_DELAY_MS + 100);
    size_t before = __sanitizer_get_current_allocated_bytes();
    for (int i = 0; i < 30; i++) {
        open_life();
        press_long(180, 278);
        tap_text("Contad.");
        tap_text("Pronto");
        tap_text("Atacar");
        /* Leaves while the last page is still being deleted. */
        tap_text("Cancelar");
        CHECK(ar_nav_pop());
        run_for(100);
    }
    run_for(AR_STORAGE_DELAY_MS);
    CHECK(__sanitizer_get_current_allocated_bytes() <= before);
#endif
}

static void new_table(const char *players)
{
    open_life();
    if (sees("Menu")) tap_text("Menu");
    else if (!sees("Nova partida")) open_menu();
    if (!sees("Nova partida")) find_and_tap("Nova");
    begin_life(players, "40");
}

/* Where a text of the page is on the display. */
static lv_point_t place_of(const char *text)
{
    lv_area_t area;
    lv_obj_t *label = find_label(lv_screen_active(), text);

    if (label == NULL) fprintf(stderr, "not on screen: %s\n", text);
    CHECK(label != NULL);
    lv_obj_get_coords(label, &area);
    lv_point_t middle = {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    lv_obj_transform_point(label, &middle, LV_OBJ_POINT_TRANSFORM_FLAG_RECURSIVE);
    return middle;
}

/* The pages of a player are turned to that player. */
static void test_life_turned_pages(void)
{
    new_table("4");
    press_long(180, 278);
    CHECK(place_of("Jogador 1").y < 80);
    tap_text("Mesa");

    /* On the left: the title is on the right side, the buttons on the left. */
    press_long(80, 180);
    CHECK(place_of("Jogador 2").x > 280 && place_of("Mesa").x < 100);
    tap_text("Contad.");
    tap_text("Veneno");
    turn(2);
    find_and_tap("Desistiu");
    CHECK(sees("Sim"));
    find_and_tap("Desistiu");
    /* A finger pulls the turned list along the way it is read. */
    lv_point_t before = place_of("Desistiu");
    slide(230, 180, 130, 180);  /* down, for who reads it */
    run_for(600);
    CHECK(at("app") && place_of("Desistiu").x != before.x);
    tap_text("Pronto");
    /* The system's "back" is sideways for this person: it must not leave. */
    swipe(120, 330, 280, 330);
    CHECK(at("app") && sees("Jogador 2"));
    /* This person's own "back" is down on the display. */
    swipe(330, 80, 330, 280);
    CHECK(at("app") && !sees("Jogador 2") && sees("J2"));

    press_long(180, 82);
    CHECK(place_of("Jogador 3").y > 280);
    swipe(280, 330, 80, 330);
    CHECK(at("app") && !sees("Jogador 3"));
    press_long(280, 180);
    CHECK(place_of("Jogador 4").x < 80);
    tap_text("Atacar");
    CHECK(place_of("Jogador 4 ataca").x < 80);
    tap_text("Cancelar");

    /* It can be turned off, and that is remembered. */
    open_menu();
    find_and_tap("Vira: sim");
    CHECK(sees("Vira: não"));
    tap_text("Mesa");
    press_long(180, 82);
    CHECK(place_of("Jogador 3").y < 80);
    CHECK(ar_nav_pop());
    run_for(100);
    open_life();
    press_long(180, 82);
    CHECK(place_of("Jogador 3").y < 80);
    tap_text("Mesa");
    open_menu();
    find_and_tap("Vira: não");
    tap_text("Mesa");

    /* Three: turned a third of the way. */
    CHECK(ar_nav_pop());
    run_for(100);
    new_table("3");
    press_long(95, 131);
    CHECK(place_of("Jogador 2").x > 250 && place_of("Jogador 2").y > 220);
    tap_text("Contad.");
    tap_text("Veneno");
    turn(1);
    CHECK(sees("1"));
    tap_text("Pronto");
    swipe(330, 80, 330, 280);
    CHECK(at("app") && !sees("Jogador 2"));
    CHECK(ar_nav_pop());
    run_for(100);
}

static void type(const char *text)
{
    for (; *text != '\0'; text++) {
        char letter[2] = {*text, '\0'};
        tap_text(*text == ' ' ? "esp" : letter);
    }
}

static void test_life_decks(void)
{
    new_table("4");
    press_long(180, 278);
    tap_text("Editar");
    tap_text("Deck");
    CHECK(sees("Nenhum") && sees("Novo deck"));
    /* Nothing written: nothing kept. */
    tap_text("Novo deck");
    tap_text("Voltar");
    CHECK(!sees("Sem nome"));
    tap_text("Novo deck");
    tap_text("Nome");
    CHECK(sees("Nome do deck"));
    type("GOBLINS");
    tap_text("Pronto");
    CHECK(sees("Editar deck") && sees("GOBLINS"));
    tap_text("Comandante");
    type("ANA DO MATO VERDE QUE NAO CABE");
    CHECK(sees("ANA DO MATO VERDE QU"));  /* no more than fits */
    for (int i = 0; i < 9; i++) tap_text(AR_ICON_BACKSPACE);
    tap_text("Pronto");
    tap_text("Pronto");
    CHECK(sees("GOBLINS") && sees(AR_ICON_CHECK));
    tap_text("Pronto");
    tap_text("Pronto");
    CHECK(sees("Jogador 1") && sees("ANA DO MATO"));
    tap_text("Mesa");

    /* Another player sees who hit them. */
    press_long(180, 82);
    tap_text("Contad.");
    tap_text("Cmd J1");
    turn(3);
    tap_text("Veneno");
    turn(1);
    find_and_tap("Monarca");
    find_and_tap("Energia");
    turn(1);
    tap_text("Pronto");
    tap_text("Mesa");
    run_for(3000);
    tap(180, 36);
    CHECK(sees("ANA DO MATO") && sees("Monarca"));
    tap_text("Mesa");

    /* It is there after a restart of the app, and in a new game. */
    CHECK(ar_nav_pop());
    run_for(100);
    new_table("2");
    press_long(180, 278);
    CHECK(sees("ANA DO MATO"));
    tap_text("Editar");
    tap_text("Deck");
    tap_text("Nenhum");
    tap_text("Pronto");
    CHECK(!sees("ANA DO MATO"));
    tap_text("Editar");
    tap_text("Deck");
    tap_text("GOBLINS");
    tap_text("Deck");
    /* Two taps to erase it, and whoever used it has none. */
    tap_text(AR_ICON_SETTINGS);
    tap_text("Apagar");
    CHECK(sees("Apagar?") && sees("GOBLINS"));
    tap_text("Apagar?");
    CHECK(!sees("GOBLINS") && sees("Novo deck"));
    tap_text("Pronto");
    tap_text("Pronto");
    CHECK(sees("Jogador 1") && !sees("ANA DO MATO"));

    /* No more than fit. */
    tap_text("Editar");
    tap_text("Deck");
    for (int i = 0; i < 8; i++) {
        find_and_tap("Novo deck");
        tap_text("Nome");
        type("X");
        tap_text("Pronto");
        tap_text("Pronto");
    }
    CHECK(!sees("Novo deck"));
    for (int i = 0; i < 8; i++) {
        tap_text(AR_ICON_SETTINGS);
        tap_text("Apagar");
        tap_text("Apagar?");
    }
    CHECK(!sees("X") && sees("Novo deck"));
    CHECK(ar_nav_pop());
    run_for(100);
}

static void test_life_hold_for_ten(void)
{
    new_table("4");
    run_for(3000);
    /* A tap is still one; holding is ten, and ten more while it lasts. */
    tap(250, 278);
    CHECK(sees("41"));
    hold(250, 278, 700);
    CHECK(sees("51"));
    run_for(600);
    CHECK(sees("61"));
    /* A finger that slips does not attack, and letting go adds nothing. */
    sim_pointer.x = 250;
    sim_pointer.y = 230;
    run_for(40);
    sim_pointer.pressed = false;
    run_for(200);
    CHECK(sees("61") && sees("+21") && !sees("Jogador 1 ataca") && !sees("Jogador 1"));
    press_long(110, 278);
    CHECK(sees("51"));
    /* The other side is turned: its - is on the right. */
    press_long(250, 82);
    CHECK(sees("30") && sees("51"));
    run_for(3000);
    /* The whole hold is one move. */
    open_menu();
    tap_text("Desfazer");
    CHECK(!sees("30") && sees("51"));
    /* The middle still opens the player. */
    press_long(180, 278);
    CHECK(sees("Jogador 1"));
    tap_text("Mesa");
    CHECK(ar_nav_pop());
    run_for(100);
}

/* The menu is read from the side to which the centre was pulled. */
static void test_life_menu_turns(void)
{
    new_table("4");
    tap(180, 180);
    CHECK(place_of("Mesa").y > 280);  /* player 1, whose turn it is */
    tap_text("Mesa");
    slide(180, 180, 180, 80);
    CHECK(at("app") && sees("Passar") && place_of("Mesa").y < 80);
    /* Its pages too, and back again. */
    tap_text("Histórico");
    CHECK(place_of("Histórico").y > 280);
    tap_text("Pronto");
    CHECK(place_of("Mesa").y < 80);
    find_and_tap("Lugares");
    /* The picture still matches the table: player 1 is at the bottom. */
    CHECK(place_of("Lugares na mesa").y > 280 && place_of("1").y > place_of("3").y);
    tap_text("Voltar");
    swipe(280, 330, 80, 330);
    CHECK(at("app") && !sees("Passar"));
    slide(180, 180, 80, 180);
    CHECK(place_of("Mesa").x < 80);
    tap_text("Mesa");
    slide(180, 180, 280, 180);
    CHECK(place_of("Mesa").x > 280);
    /* The next one: a simple tap follows the turn. */
    tap_text("Passar");
    tap(180, 180);
    CHECK(place_of("Mesa").x < 80);
    tap_text("Mesa");
    /* Holding still passes the turn, and opens nothing. */
    press_long(180, 180);
    CHECK(!sees("Passar"));
    tap(180, 180);
    CHECK(place_of("Mesa").y < 80);
    CHECK(ar_nav_pop());
    run_for(100);
}

/* An ended game is gone, but not the names. */
static void test_life_end_game(void)
{
    new_table("2");
    tap(180, 270);
    turn(-7);
    CHECK(sees("33"));
    open_menu();
    find_and_tap("Sair");
    tap_text("Encerrar partida");
    CHECK(at("home"));
    open_life();
    CHECK(sees("Nova partida") && sees("Voltar") && !sees("33"));
    tap_text("Voltar");
    CHECK(at("home"));
    open_life();
    CHECK(sees("Nova partida"));
    begin_life("2", "40");
    CHECK(sees("40") && !sees("33"));
    CHECK(ar_nav_pop());
    run_for(100);
}

/* Four people choose how they sit before the game begins. */
static void test_life_seating(void)
{
    new_table("2");
    open_menu();
    find_and_tap("Nova");
    tap_text("4");
    tap_text("Começar");
    CHECK(sees("Lugares na mesa") && !sees("Vida inicial: 40"));
    /* Nothing began yet. */
    tap_text("Voltar");
    CHECK(sees("Vida inicial: 40"));
    tap_text("Começar");
    tap_text("Dois de\ncada lado");
    run_for(5000);
    /* The two at the bottom read it upright, and the two at the top do not. */
    press_long(90, 242);
    CHECK(place_of("Jogador 1").y < 80);
    tap_text("Mesa");
    press_long(270, 242);
    CHECK(place_of("Jogador 4").y < 80);
    tap_text("Mesa");
    press_long(90, 118);
    CHECK(place_of("Jogador 2").y > 280);
    tap_text("Mesa");
    press_long(270, 118);
    CHECK(place_of("Jogador 3").y > 280);
    tap_text("Mesa");
    /* Each - and + belongs to its own player, also beside the middle. */
    tap(156, 242);
    tap(204, 242);
    CHECK(sees("41") && sees("39"));
    /* Undoing it brings back the two players. */
    open_menu();
    tap_text("Desfazer");
    open_menu();
    tap_text("Desfazer");
    open_menu();
    tap_text("Desfazer");
    CHECK(sees("J2") && !sees("J3"));
    CHECK(ar_nav_pop());
    run_for(100);
}

static void test_life_times(void)
{
    new_table("2");  /* 5 seconds pass here */
    run_for(15000);  /* longer, and the display rests */
    press_long(180, 180);
    run_for(10000);
    tap(180, 278);
    turn(-10);
    slide(180, 180, 180, 280);  /* read from the bottom */
    tap_text("Resumo");
    CHECK(sees("30") && sees("40") && sees("0:31") && sees("0:20") && sees("0:11"));
    /* Whoever has more life comes first. */
    CHECK(place_of("J2").x < place_of("J1").x);
    run_for(1000);
    CHECK(sees("0:32") && sees("0:12"));
    CHECK(ar_nav_pop());
    run_for(100);
    open_life();
    open_menu();
    tap_text("Resumo");
    CHECK(sees("0:20"));
    CHECK(ar_nav_pop());
    run_for(100);
}

static void test_clock_app(void)
{
    sim_time = 0;
    CHECK(ar_app_open(&app_clock));
    run_for(300);
    /* It does not make up a time. */
    CHECK(sees("--:--") && sees("Toque para acertar"));
    tap(180, 160);
    CHECK(sees("Acertar") && sees("09") && sees("00") && sees("26 dez 2026") && sees("UTC-3"));
    turn(-10);
    CHECK(sees("23") && sees("25 dez 2026"));
    tap_text("Minuto");
    turn(5);
    CHECK(sees("05"));
    tap_text("Dia");
    turn(7);
    CHECK(sees("1 jan 2027"));
    find_and_tap("Fuso");
    turn(-1);
    CHECK(sees("UTC-3:30") && sees("22") && sees("35"));
    turn(1);
    tap_text("Pronto");
    CHECK(sees("23:05") && sees("sex, 1 jan"));
    sim_time += 60;
    run_for(300);
    CHECK(sees("23:06"));
    tap(180, 160);
    CHECK(at("app") && sees("Acertar"));
    turn(1);
    tap_text("Fuso");
    turn(1);
    CHECK(ar_nav_pop());
    run_for(100);

    /* The network tells the time; the zone was kept. */
    sim_time = 1798286400 - sim_now_ms / 1000;
    CHECK(ar_app_open(&app_clock));
    run_for(300);
    CHECK(sees("09:30") && sees("sáb, 26 dez"));
    CHECK(ar_nav_pop());
    run_for(100);
    sim_time = 0;
}

static void test_media_app(void)
{
    CHECK(ar_app_open(&app_media));
    run_for(300);
    CHECK(sees("Gire para o volume"));
    turn(3);
    CHECK(sim_media_presses[AR_MEDIA_VOLUME_UP] == 3 && sees("Volume +"));
    turn(-2);
    CHECK(sim_media_presses[AR_MEDIA_VOLUME_DOWN] == 2 && sees("Volume -"));
    tap(180, 162);
    CHECK(sim_media_presses[AR_MEDIA_PLAY] == 1);
    tap(292, 162);
    CHECK(sim_media_presses[AR_MEDIA_NEXT] == 1);
    tap(68, 162);
    CHECK(sim_media_presses[AR_MEDIA_PREVIOUS] == 1);
    run_for(1500);
    CHECK(sees("Gire para o volume"));

    sim_bluetooth_drop();
    run_for(400);
    CHECK(sees("Nada conectado"));
    turn(1);
    CHECK(sim_media_presses[AR_MEDIA_VOLUME_UP] == 3);
    tap_back();

    open_part("Bluetooth", AR_PART_BLUETOOTH);
    tap_text("Esquecer");
    run_for(1000);
    CHECK(ar_hal_bluetooth_paired() == 0 && !sees("Esquecer"));
    tap_text("Desligar");
    run_for(1000);
    leave_part();
}

/* It listens only while the display says so. */
static void test_microphone_never_stays_on(void)
{
    CHECK(!sim_microphone);
    open_part("Microfone", AR_PART_MICROPHONE);
    CHECK(at("microphone") && !sim_microphone);
    tap_text("Ligar");
    CHECK(sim_microphone && sees("Microfone ligado"));
    run_for(55000);
    CHECK(sim_microphone && sim_brightness > 20);
    run_for(6000);
    CHECK(!sim_microphone && sees("Microfone desligado"));

    tap_text("Ligar");
    swipe(180, 20, 180, 120);
    CHECK(at("brightness") && !sim_microphone);
    tap_back();
    CHECK(at("microphone") && !sim_microphone && sees("Microfone desligado"));

    tap_text("Ligar");
    CHECK(sim_microphone);
    tap_back();
    CHECK(at("parts") && !sim_microphone);
    leave_setting();
}

static void test_picking_up_wakes(void)
{
    int32_t saved = 0;
    int bright = sim_brightness;

    /* Off by default. */
    run_for(61000);
    CHECK(sim_brightness == 0);
    sim_motion = (ar_motion_t){700, 0, 700};
    run_for(1000);
    CHECK(sim_brightness == 0);
    turn(1);
    sim_motion = (ar_motion_t){0, 0, 1000};

    open_part("Movimento", AR_PART_MOTION);
    CHECK(at("motion"));
    tap_text("Acender ao pegar: não");
    CHECK(sees("Acender ao pegar: sim"));
    leave_part();
    CHECK(ar_storage_get("system", "wake_move", 0) == 1);

    run_for(61000);
    CHECK(sim_brightness == 0);
    /* A knock, then a small tilt: neither is a hand. */
    sim_motion = (ar_motion_t){900, 0, 900};
    run_for(100);
    sim_motion = (ar_motion_t){200, 0, 980};
    run_for(2000);
    CHECK(sim_brightness == 0);
    sim_motion = (ar_motion_t){0, 600, 800};
    run_for(300);
    CHECK(sim_brightness == bright);
    /* Held the same way, it still goes off. */
    run_for(61000);
    CHECK(sim_brightness == 0);
    /* Upside down. */
    sim_motion = (ar_motion_t){0, -600, -800};
    run_for(300);
    CHECK(sim_brightness == bright);

    open_part("Movimento", AR_PART_MOTION);
    tap_text("Acender ao pegar: sim");
    leave_part();
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_hal_store_read("system", "wake_move", &saved) && saved == 0);
    sim_motion = (ar_motion_t){0, 0, 1000};
}

static void test_brightness_is_saved_once(void)
{
    int32_t saved = 0;

    CHECK(sim_brightness == 60);
    open_setting("Brilho");
    run_for(AR_STORAGE_DELAY_MS);
    sim_store_writes = 0;
    turn(2);
    turn(1);
    CHECK(sim_brightness == 75);
    CHECK(sim_store_writes == 0);
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(sim_store_writes == 1);
    CHECK(ar_hal_store_read("system", "brightness", &saved) && saved == 75);
    turn(-100);
    CHECK(sim_brightness == 5);
    tap(278, 180);
    CHECK(sim_brightness == 10);
    leave_setting();
}

static void test_display_rests(void)
{
    int32_t saved = sim_brightness;

    /* Dims, then goes off. The first turn or touch only wakes it. */
    turn(1);
    run_for(48000);
    CHECK(sim_brightness == saved);
    run_for(4000);
    CHECK(sim_brightness > 0 && sim_brightness < saved);
    run_for(10000);
    CHECK(sim_brightness == 0);
    tap_item(ITEM_SETTINGS);
    CHECK(at("home") && sim_brightness == saved);
    tap_item(ITEM_PROBE);
    CHECK(at("app"));
    knob_total = 0;
    run_for(61000);
    CHECK(sim_brightness == 0);
    turn(1);
    CHECK(knob_total == 0 && sim_brightness == saved);
    turn(1);
    CHECK(knob_total == 1);
    run_for(61000);
    swipe(80, 180, 280, 180);
    CHECK(at("app") && sim_brightness == saved);
    /* While dimmed, everything still answers. */
    run_for(52000);
    tap_back();
    CHECK(at("home") && sim_brightness == saved);

    open_setting("Descanso");
    CHECK(at("rest"));
    turn(100);
    run_for(500);
    tap_text("Nunca");
    run_for(400000);
    CHECK(sim_brightness == saved);
    CHECK(ar_hal_store_read("system", "rest_s", &saved) && saved == 0);
    leave_setting();
}

static void test_failed_write_is_retried(void)
{
    int32_t saved = 0;

    sim_store_broken = true;
    CHECK(ar_storage_set("test", "value", 9));
    CHECK(!ar_storage_commit());
    CHECK(ar_storage_get("test", "value", 0) == 9);
    sim_store_broken = false;
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_hal_store_read("test", "value", &saved) && saved == 9);
    CHECK(!ar_storage_set("a name that is too long", "value", 1));

    /* Data waits its turn like a number, and is written only when it changed. */
    uint8_t data[AR_STORAGE_DATA_MAX + 1] = {1, 2, 3};
    uint8_t read[AR_STORAGE_DATA_MAX] = {0};
    CHECK(!ar_storage_set_data("test", "data", data, sizeof(data)));
    CHECK(!ar_storage_set_data("test", "data", data, 0));
    CHECK(ar_storage_get_data("test", "data", read, sizeof(read)) == 0);
    sim_store_writes = 0;
    CHECK(ar_storage_set_data("test", "data", data, 3));
    CHECK(ar_storage_get_data("test", "data", read, sizeof(read)) == 3 && read[2] == 3);
    CHECK(ar_storage_get_data("test", "data", read, 2) == 0);
    CHECK(sim_store_writes == 0 && ar_storage_commit() && sim_store_writes == 1);
    CHECK(ar_storage_get_data("test", "data", read, sizeof(read)) == 3 && memcmp(read, data, 3) == 0);
    CHECK(ar_storage_set_data("test", "data", data, 3) && ar_storage_commit() && sim_store_writes == 1);
}

static void test_events(void)
{
    ar_event_t event;

    for (int i = 0; i < 1000; i++) CHECK(ar_event_post(AR_EVENT_KNOB, 1));
    CHECK(ar_event_take(&event) && event.value == 1000);
    CHECK(!ar_event_take(&event));

    int accepted = 0;
    while (ar_event_post(AR_EVENT_COMMIT, 0)) accepted++;
    CHECK(accepted > 0 && ar_event_dropped() == 1);
    while (ar_event_take(&event)) accepted--;
    CHECK(accepted == 0);
}

/* ---------- Wi-Fi ---------- */

static ar_wifi_state_t wifi_state(void)
{
    ar_wifi_status_t status;
    ar_hal_wifi_status(&status);
    return status.state;
}

static void choose_network(const char *ssid)
{
    CHECK(at("wifi"));
    tap_text("Redes");
    CHECK(at("networks"));
    CHECK(sees("Procurando redes..."));
    run_for(2000);
    tap_text(ssid);
}

static void type_letters(const char *text)
{
    static char wheel;
    tap_text(AR_ICON_WHEEL);
    tap_text("abc");
    wheel = 'a';
    for (; *text != '\0'; text++) {
        turn(*text - wheel);
        wheel = *text;
        tap(180, 207);
    }
}

static void type_on_keyboard(const char *text)
{
    tap_text(AR_ICON_KEYBOARD);
    for (; *text != '\0'; text++) {
        char key[2] = {*text, '\0'};
        if (*text >= '0' && *text <= '9') tap_text("123");
        else tap_text("abc");
        tap_text(key);
    }
}

static void open_update(void)
{
    tap_item(ITEM_SETTINGS);
    turn(6);  /* further down the list */
    run_for(500);
    tap_text("Atualização");
    CHECK(at("update"));
}

static ar_update_state_t update_state(void)
{
    ar_update_status_t status;
    ar_hal_update_status(&status);
    return status.state;
}

static void test_update(void)
{
    int32_t saved = 0;

    /* A version that cannot check signatures offers nothing to tap. */
    sim_update_supported = false;
    open_update();
    CHECK(at("update") && sees("Não disponível") && !sees("Procurar"));
    leave_setting();
    sim_update_supported = true;

    /* Nothing is looked for by itself. */
    open_update();
    CHECK(sees("Sem Wi-Fi") && !sees("Procurar"));
    ar_hal_wifi_enable(true);
    ar_hal_wifi_connect("Praça Livre", "");
    run_for(1500);
    CHECK(sees("Versão 0.1.0") && sees("Procurar") && update_state() == AR_UPDATE_IDLE);

    sim_update_offer = NULL;
    tap_text("Procurar");
    CHECK(sees("Procurando...") && !sees("Procurar"));
    run_for(1200);
    CHECK(sees("Tudo em dia"));

    sim_update_offer = "0.2.0";
    sim_update_failure = AR_UPDATE_FAILURE_CONNECTION;
    tap_text("Procurar");
    run_for(1200);
    CHECK(sees("Falha na conexão"));
    sim_update_failure = -1;
    tap_text("Tentar de novo");
    run_for(1200);
    CHECK(sees("Nova versão") && sees("Versão 0.2.0\nA sua é a 0.1.0"));

    /* It can be cancelled, and goes on while the person does something else. */
    tap_text("Baixar");
    run_for(2000);
    CHECK(sees("Baixando a versão 0.2.0"));
    tap_text("Cancelar");
    CHECK(sees("Nova versão") && update_state() == AR_UPDATE_AVAILABLE);
    tap_text("Baixar");
    leave_setting();
    run_for(5000);
    CHECK(update_state() == AR_UPDATE_READY && sim_restarts == 0);
    open_update();
    CHECK(sees("Tudo pronto"));

    /* What was just changed is saved before the restart. */
    ar_storage_set("system", "probe", 7);
    tap_text("Reiniciar");
    CHECK(sim_restarts == 1 && ar_hal_store_read("system", "probe", &saved) && saved == 7);
    leave_setting();
    ar_hal_wifi_forget();
    ar_hal_wifi_enable(false);
    run_for(300);
}

static void test_refused_update(void)
{
    ar_hal_wifi_enable(true);
    ar_hal_wifi_connect("Praça Livre", "");
    run_for(1500);
    open_update();
    tap_text("Procurar");
    run_for(1200);
    sim_update_failure = AR_UPDATE_FAILURE_REFUSED;
    tap_text("Baixar");
    run_for(5000);
    CHECK(sees("Versão recusada") && !sees("Reiniciar"));
    sim_update_failure = -1;
    leave_setting();
    ar_hal_wifi_forget();
    ar_hal_wifi_enable(false);
    run_for(300);
}

static void test_wifi(void)
{
    int32_t saved = 0;
    ar_wifi_status_t status;

    CHECK(wifi_state() == AR_WIFI_OFF);
    open_setting("Wi-Fi");
    CHECK(at("wifi") && sees("Desligado") && !sees("Redes"));
    tap_text("Ligar");
    run_for(1000);
    CHECK(sees("Nenhuma rede escolhida") && !sees("Esquecer"));

    /* A short password cannot be sent. */
    choose_network("Casa da Roda");
    CHECK(at("password"));
    type_letters("arrudei");
    tap_text(AR_ICON_CHECK);
    CHECK(at("password"));
    /* Hidden by default: only the last character is readable. */
    CHECK(sees("••••••i"));
    CHECK(!sees("arrudei"));
    tap_text(AR_ICON_EYE);
    CHECK(sees("arrudei"));
    tap_text(AR_ICON_EYE_SLASH);
    CHECK(sees("••••••i") && !sees("arrudei"));

    type_letters("ab");
    tap_text(AR_ICON_CHECK);
    CHECK(at("wifi") && sees("Conectando..."));
    run_for(1500);
    CHECK(sees("Senha incorreta") && sees("Esquecer"));

    choose_network("Casa da Roda");
    CHECK(sees("Senha"));  /* nothing left from the last attempt */
    type_letters("arrudeiax");
    tap_text(AR_ICON_BACKSPACE);
    tap_text("123");
    turn(1);
    tap(180, 207);
    tap_text(AR_ICON_CHECK);
    run_for(1500);
    CHECK(sees("Casa da Roda") && wifi_state() == AR_WIFI_CONNECTED);

    /* The choice is kept, and the network comes back by itself. */
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_hal_store_read("system", "wifi", &saved) && saved == 1);
    tap_text("Desligar");
    CHECK(wifi_state() == AR_WIFI_OFF);
    tap_text("Ligar");
    run_for(2000);
    CHECK(wifi_state() == AR_WIFI_CONNECTED);

    tap_text("Esquecer");
    CHECK(wifi_state() == AR_WIFI_CONNECTED);
    tap_text("Confirmar");
    run_for(300);
    ar_hal_wifi_status(&status);
    CHECK(status.state == AR_WIFI_IDLE && !status.saved);

    choose_network("Praça Livre");
    CHECK(at("wifi"));
    run_for(1500);
    CHECK(wifi_state() == AR_WIFI_CONNECTED);

    /* The knob reaches every row, and going back is safe during a scan. */
    tap_text("Redes");
    turn(3);
    run_for(2000);
    turn(100);
    run_for(500);
    tap_text("Procurar de novo");
    CHECK(sees("Procurando redes..."));
    tap_back();
    CHECK(at("wifi"));
    tap_text("Desligar");
    run_for(300);
    CHECK(wifi_state() == AR_WIFI_OFF);

    /* The grid keyboard types by tapping the letter, and the choice is kept. */
    tap_text("Ligar");
    run_for(1000);
    tap_text("Esquecer");
    tap_text("Confirmar");
    run_for(300);
    choose_network("Casa da Roda");
    type_on_keyboard(SIM_WIFI_PASSWORD);
    tap_text(AR_ICON_EYE);
    CHECK(sees(SIM_WIFI_PASSWORD));
    tap_text(AR_ICON_CHECK);
    run_for(1500);
    CHECK(wifi_state() == AR_WIFI_CONNECTED);
    tap_text("Desligar");
    run_for(300);
    leave_setting();
}

static void type_air(const char *text)
{
    for (; *text != '\0'; text++) {
        char glyph[2] = {*text, '\0'};
        if (*text >= 'a' && *text <= 'z') tap_text("abc");
        else if (*text >= 'A' && *text <= 'Z') tap_text("ABC");
        else if (*text >= '0' && *text <= '9') tap_text("123");
        else tap_text("+");
        tap_text(glyph);
    }
}

static void connect_sim_wifi(void)
{
    ar_hal_wifi_enable(true);
    run_for(500);
    ar_hal_wifi_connect("Praça Livre", "");
    run_for(1500);
    CHECK(wifi_state() == AR_WIFI_CONNECTED);
}

static void test_air_app(void)
{
    sim_http_reset();
    CHECK(ar_app_open(&app_air));
    run_for(300);
    CHECK(sees("Casa") && sees("Endereço") && sees("Token"));
    tap_text("Ligar");
    CHECK(sees("Falta o endereço ou o token"));

    tap_text("Endereço");
    type_air("http://ha");
    tap_text("Pronto");
    tap_text("Token");
    type_air("teste");
    CHECK(!sees("teste"));  /* the token stays hidden */
    tap_text("Pronto");
    tap_text("Ligar");
    CHECK(sees("Sem Wi-Fi"));
    tap_back();

    connect_sim_wifi();
    CHECK(ar_app_open(&app_air));
    run_for(1200);
    CHECK(sees("Philco") && sees("Quarto"));
    CHECK(sees("Desligado  24°") && sees("Gelo  22°"));

    tap_text("Philco");
    CHECK(sees("Desligado") && sees("24") && sees("Ligar") && sees("Gelo"));
    tap_text("Ligar");
    run_for(800);
    CHECK(sees("Gelo") && sees("Desligar"));
    turn(1);
    run_for(800);
    CHECK(sees("25"));
    tap_text("Desligar");
    run_for(800);
    CHECK(sees("Desligado"));
    tap_text("Os dois");
    CHECK(sees("Philco") && sees("Quarto"));
    tap_back();

    ar_hal_wifi_enable(false);
    run_for(300);
    CHECK(wifi_state() == AR_WIFI_OFF);
    sim_http_reset();
}

static void test_diagnostics(void)
{
    ar_wifi_report_t wifi;

    ar_hal_wifi_report(&wifi);
    CHECK(wifi.attempts > wifi.connections && wifi.connections > 0);
    tap_item(ITEM_SETTINGS);
    turn(100);
    run_for(500);
    tap_text("Diagnóstico");
    CHECK(at("diagnostics"));
    run_for(1500);
    leave_setting();
}

static void open_and_close_demo(void)
{
    tap_item(ITEM_DEMO);
    CHECK(at("app"));
    turn(1);
    tap(180, 150);
    tap_back();
    CHECK(at("home"));
}

static void test_demo_100_times(void)
{
    int32_t position = -1;

    for (int i = 0; i < 5; i++) open_and_close_demo();
#ifdef HAS_HEAP_COUNT
    run_for(AR_STORAGE_DELAY_MS);
    size_t before = __sanitizer_get_current_allocated_bytes();
#endif
    for (int i = 0; i < 100; i++) open_and_close_demo();
#ifdef HAS_HEAP_COUNT
    run_for(AR_STORAGE_DELAY_MS);
    size_t after = __sanitizer_get_current_allocated_bytes();
    printf("heap: %zu bytes before, %zu after 100 openings\n", before, after);
    CHECK(after <= before);
#endif
    /* 105 detents from zero, on a wheel of 12. */
    run_for(AR_STORAGE_DELAY_MS + 100);
    CHECK(ar_app_open(&app_demo));
    run_for(50);
    turn(1);
    run_for(AR_STORAGE_DELAY_MS + 100);
    char space[16];
    uint32_t hash = 2166136261u;
    for (const char *id = "com.arrudeia.demo"; *id != '\0'; id++) hash = (hash ^ (uint8_t)*id) * 16777619u;
    snprintf(space, sizeof(space), "app_%08x", (unsigned)hash);
    CHECK(ar_hal_store_read(space, "position", &position));
    CHECK(position == 106 % 12);
}

/* ---------- power cuts ---------- */

typedef struct {
    int brightness;
    int x[ITEM_COUNT];
    int y[ITEM_COUNT];
} settings_seen_t;

static struct shared {
    sim_store_t store;
    settings_seen_t seen;
    bool finished;
} *shared;

/* Runs in a new process, which is what turning the device on means here. */
static void turn_on_and(void (*act)(void), int cut_after)
{
    int status = 0;
    fflush(stdout);
    pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        sim_store_cut_after = cut_after;
        sim_board_start();
        CHECK(ar_app_register(&app_demo) && ar_app_register(&probe) && ar_app_register(&broken));
        crash_and_start(false);
        ar_shell_start();
        run_for(3000);
        act();
        _exit(0);
    }
    CHECK(waitpid(child, &status, 0) == child);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void look_at_settings(void)
{
    shared->seen.brightness = sim_brightness;
    for (int i = 0; i < ITEM_COUNT; i++) item_center(i, &shared->seen.x[i], &shared->seen.y[i]);
}

static void change_settings(void)
{
    int from_x;
    int from_y;
    int to_x;
    int to_y;

    swipe(180, 20, 180, 120);
    CHECK(at("brightness"));
    turn(3);
    swipe(80, 180, 280, 180);
    item_center(ITEM_DEMO, &from_x, &from_y);
    /* Not the last icon: a half-saved swap with it happens to look right. */
    item_center(ITEM_PROBE, &to_x, &to_y);
    drag(from_x, from_y, to_x, to_y);
    tap_text("Pronto");
    run_for(AR_STORAGE_DELAY_MS + 100);
    shared->finished = true;
}

static bool same_order(const settings_seen_t *a, const settings_seen_t *b)
{
    return memcmp(a->x, b->x, sizeof(a->x)) == 0 && memcmp(a->y, b->y, sizeof(a->y)) == 0;
}

/* ---------- a game and a power cut ---------- */

static void play_a_little(void)
{
    open_life();
    tap_text("Começar");
    tap_text("Um em\ncada ponta");
    run_for(5000);
    press_long(180, 278);
    tap_text("Contad.");
    turn(6);
    run_for(AR_STORAGE_DELAY_MS + 100);
    shared->finished = true;
}

static void find_the_game(void)
{
    open_life();
    CHECK(sees("34") && sees("#B088F4 J2 " AR_ICON_FIST "# 6") && sees("40"));
}

static void find_no_game(void)
{
    open_life();
    CHECK(sees("Nova partida") && sees("Voltar"));
}

/* Life and commander damage are one value: never one without the other. */
static void test_life_survives_power_off(void)
{
    sim_store_t *own_store = sim_store;

    shared = mmap(NULL, sizeof(*shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    CHECK(shared != MAP_FAILED);
    sim_store = &shared->store;
    turn_on_and(play_a_little, -1);
    CHECK(shared->finished);
    turn_on_and(find_the_game, -1);

    /* Damaged data starts a new game instead of showing nonsense. */
    for (int i = 0; i < shared->store.count; i++) {
        if (strcmp(shared->store.records[i].key, "game") == 0) shared->store.records[i].data[1] = 200;
    }
    turn_on_and(find_no_game, -1);
    sim_store = own_store;
    munmap(shared, sizeof(*shared));
}

/* Cuts the power before each write in turn. Every setting must come back as it
 * was before or after the change, never as something in between. */
static void test_power_cut_while_saving(void)
{
    sim_store_t *own_store = sim_store;
    sim_store_t before;
    settings_seen_t old;
    settings_seen_t new;
    int cuts = 0;

    shared = mmap(NULL, sizeof(*shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    CHECK(shared != MAP_FAILED);
    sim_store = &shared->store;

    /* The first change gives every setting a saved value. */
    turn_on_and(change_settings, -1);
    before = shared->store;
    turn_on_and(look_at_settings, -1);
    old = shared->seen;
    turn_on_and(change_settings, -1);
    turn_on_and(look_at_settings, -1);
    new = shared->seen;
    CHECK(old.brightness != new.brightness && !same_order(&old, &new));

    for (;; cuts++) {
        shared->store = before;
        shared->finished = false;
        turn_on_and(change_settings, cuts);
        if (shared->finished) break;
        turn_on_and(look_at_settings, -1);
        CHECK(shared->seen.brightness == old.brightness || shared->seen.brightness == new.brightness);
        CHECK(same_order(&shared->seen, &old) || same_order(&shared->seen, &new));
    }
    printf("power cut: %d points tried\n", cuts);
    CHECK(cuts >= 2);
    sim_store = own_store;
    munmap(shared, sizeof(*shared));
}

/* ---------- a room: one process for each device ---------- */

#define ROOM_DEVICES 4
#define STEP_MS 50

typedef struct {
    void (*act)(void);  /* the same address in every process: they are forks */
    uint32_t run_ms;
} room_order_t;

static struct { pid_t process; int link; } device[ROOM_DEVICES];
static struct room_shared {
    char code[9];
    char text[80];
    int number;
    bool answer;
    sim_store_t store[ROOM_DEVICES];
} *room;

static void be_room_device(int link, int index)
{
    room_order_t order;

    sim_store = &room->store[index];
    sim_board_start();
    crash_and_start(false);
    ar_shell_start();
    run_for(3000);
    while (read(link, &order, sizeof(order)) == sizeof(order)) {
        if (order.act != NULL) order.act();
        run_for(order.run_ms);
        if (write(link, "", 1) != 1) break;
    }
    _exit(0);
}

static void room_turn_on(int index)
{
    int ends[2];

    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, ends) == 0);
    fflush(NULL);
    device[index].process = fork();
    CHECK(device[index].process >= 0);
    if (device[index].process == 0) {
        close(ends[0]);
        for (int i = 0; i < ROOM_DEVICES; i++) {
            if (i != index && device[i].process > 0) close(device[i].link);
        }
        be_room_device(ends[1], index);
    }
    close(ends[1]);
    device[index].link = ends[0];
}

static void room_turn_off(int index)
{
    kill(device[index].process, SIGKILL);
    CHECK(waitpid(device[index].process, NULL, 0) == device[index].process);
    close(device[index].link);
    device[index].process = 0;
}

static void tell(int index, void (*act)(void), uint32_t run_ms)
{
    room_order_t order = {act, run_ms};
    char done;

    CHECK(write(device[index].link, &order, sizeof(order)) == sizeof(order));
    CHECK(read(device[index].link, &done, 1) == 1);
}

/* Time passes in all of them, a little at a time. */
static void together(uint32_t duration_ms)
{
    for (uint32_t elapsed = 0; elapsed < duration_ms; elapsed += STEP_MS) {
        for (int i = 0; i < ROOM_DEVICES; i++) {
            if (device[i].process > 0) tell(i, NULL, STEP_MS);
        }
        usleep(200);
    }
}

/* With ROOM_SHOTS=folder, also saves what each display shows. */
static void do_shot(void)
{
    FILE *file = fopen(room->text, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(sim_pixels, sizeof(sim_pixels[0]), 360 * 360, file) == 360 * 360);
    fclose(file);
}

static void shot(int index, const char *name)
{
    const char *folder = getenv("ROOM_SHOTS");

    if (folder == NULL) return;
    snprintf(room->text, sizeof(room->text), "%s/%s.rgb565", folder, name);
    tell(index, do_shot, 0);
}

static void do_tap_text(void) { find_and_tap(room->text); }
static void do_see(void) { room->answer = sees(room->text); }
static void do_turn(void) { turn(room->number); }
static void do_open(void) { open_life(); }
static void do_back(void) { swipe(80, 180, 280, 180); }

static void tap_on(int index, const char *text)
{
    snprintf(room->text, sizeof(room->text), "%s", text);
    tell(index, do_tap_text, 0);
    together(300);
}

/* For whoever looks into a failure. */
static void print_labels(lv_obj_t *object)
{
    if (lv_obj_check_type(object, &lv_label_class) && !lv_obj_is_hidden(object)) fprintf(stderr, " [%s]", lv_label_get_text(object));
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); i++) print_labels(lv_obj_get_child(object, (int32_t)i));
}

static void do_print(void)
{
    print_labels(lv_screen_active());
    fputc('\n', stderr);
}

static bool seen_on(int index, const char *text)
{
    snprintf(room->text, sizeof(room->text), "%s", text);
    tell(index, do_see, 0);
    return room->answer;
}

static void turn_on(int index, int detents)
{
    room->number = detents;
    tell(index, do_turn, 0);
    together(300);
}

/* The code is on the display, in two halves. */
static lv_obj_t *find_code(lv_obj_t *object)
{
    if (lv_obj_check_type(object, &lv_label_class)) {
        const char *text = lv_label_get_text(object);
        if (strlen(text) == 9 && text[4] == ' ' && strspn(text, "0123456789 ") == 9) return object;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); i++) {
        lv_obj_t *found = find_code(lv_obj_get_child(object, (int32_t)i));
        if (found != NULL) return found;
    }
    return NULL;
}

static void do_read_code(void)
{
    lv_obj_t *label = find_code(lv_screen_active());
    CHECK(label != NULL);
    memcpy(room->code, lv_label_get_text(label), 4);
    memcpy(room->code + 4, lv_label_get_text(label) + 5, 5);
}

static void do_type_code(void)
{
    for (const char *digit = room->code; *digit != '\0'; digit++) tap_text((char[2]){*digit, '\0'});
}

static void enter_room(int index)
{
    tell(index, do_open, 0);
    if (!seen_on(index, "Sala")) CHECK(!"no way into the room");
    tap_on(index, "Sala");
    CHECK(seen_on(index, "Criar sala") && seen_on(index, "Um aparelho por pessoa.\nTodos veem seu nome e vida."));
    tap_on(index, "Entrar com código");
    tell(index, do_type_code, 0);
    together(500);
}

/* A game that was already on the table of the second device. */
static void do_play_at_table(void)
{
    open_life();
    begin_life("1", "20");
    turn(-3);
    CHECK(sees("17"));
    CHECK(ar_nav_pop());
    run_for(AR_STORAGE_DELAY_MS + 100);
}

static void do_name(void)
{
    tap_text("Meu nome");
    tap_text("Nome");
    for (const char *letter = room->text; *letter != '\0'; letter++) tap_text((char[2]){*letter, '\0'});
    tap_text("Pronto");
    tap_text("Pronto");
}

static void do_attack_all_with_4(void)
{
    tap_text("Atacar");
    turn(3);
    tap_text("Aplicar");
}

static void do_check_store_has_no_names(void)
{
    run_for(AR_STORAGE_DELAY_MS + 100);
    for (int i = 0; i < sim_store->count; i++) {
        for (size_t at_byte = 0; at_byte + 3 <= sizeof(sim_store->records[i].data); at_byte++) {
            CHECK(memcmp(sim_store->records[i].data + at_byte, "ANA", 3) != 0);
        }
    }
}

static void do_find_old_game(void)
{
    open_life();
    CHECK(sees("17"));
    CHECK(ar_nav_pop());
    run_for(100);
}

#define CHECK_ROOM(condition) \
    do { \
        if (!(condition)) { \
            for (int i_ = 0; i_ < ROOM_DEVICES; i_++) if (device[i_].process > 0) tell(i_, do_print, 0); \
            CHECK(condition); \
        } \
    } while (0)

static void test_life_room(void)
{
    sim_store_t *own_store = sim_store;

    room = mmap(NULL, sizeof(*room), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    CHECK_ROOM(room != MAP_FAILED);
    sim_room_port = (uint16_t)(20000 + getpid() % 20000);
    for (int i = 0; i < 3; i++) room_turn_on(i);
    tell(1, do_play_at_table, 0);

    /* Nobody has opened a room yet. */
    tell(0, do_open, 0);
    shot(0, "1-nova");
    tap_on(0, "Sala");
    shot(0, "2-sala");
    snprintf(room->text, sizeof(room->text), "ANA");
    tell(0, do_name, 0);
    strcpy(room->code, "12345678");
    tell(2, do_open, 0);
    tap_on(2, "Sala");
    tap_on(2, "Entrar com código");
    tell(2, do_type_code, 0);
    together(300);
    CHECK_ROOM(seen_on(2, "Sala não encontrada"));
    shot(2, "3-codigo");

    tap_on(0, "Criar sala");
    CHECK_ROOM(seen_on(0, "Esperando alguém entrar") && seen_on(0, "ANA"));
    tap_on(0, "Começar");
    CHECK_ROOM(seen_on(0, "Esperando alguém entrar"));  /* not alone */
    tell(0, do_read_code, 0);
    tell(1, do_open, 0);
    tap_on(1, "Menu");
    tap_on(1, "Sala");
    tap_on(1, "Entrar com código");
    tell(1, do_type_code, 0);
    together(500);
    CHECK_ROOM(seen_on(1, "ANA") && seen_on(1, "Jogador 2") && seen_on(1, "Esperando começar"));
    CHECK_ROOM(seen_on(0, "Jogador 2") && seen_on(0, "Vida inicial"));
    tell(2, do_type_code, 0);
    together(500);
    for (int i = 0; i < 3; i++) CHECK_ROOM(seen_on(i, "ANA") && seen_on(i, "Jogador 2") && seen_on(i, "Jogador 3"));

    shot(0, "4-dono");
    shot(1, "5-convidado");

    /* Each one sees its own life and the life of the others. */
    tap_on(0, "30");
    tap_on(0, "Começar");
    for (int i = 0; i < 3; i++) CHECK_ROOM(seen_on(i, "30") && seen_on(i, "Passar") && seen_on(i, "Contad."));
    CHECK_ROOM(!seen_on(0, "ANA") && seen_on(1, "ANA") && seen_on(2, "ANA") && seen_on(0, "J2") && seen_on(0, "J3"));
    together(3000);
    turn_on(1, -7);
    CHECK_ROOM(seen_on(1, "23") && seen_on(1, "-7") && seen_on(0, "23 -7") && seen_on(2, "23 -7"));
    shot(1, "6-perdeu-7");
    shot(0, "7-dono-ve");
    together(3000);
    CHECK_ROOM(seen_on(0, "23") && !seen_on(0, "23 -7"));
    turn_on(0, 2);
    CHECK_ROOM(seen_on(0, "32") && seen_on(1, "32 +2"));
    together(3000);

    /* An attack from a guest. It aims at the next one, who is device 0. */
    tell(2, do_attack_all_with_4, 0);
    together(3000);
    for (int i = 0; i < 3; i++) CHECK_ROOM(seen_on(i, "28") && seen_on(i, "23") && seen_on(i, "30"));

    /* Counters of a guest, and undo by the host. */
    tap_on(2, "Contad.");
    tap_on(2, "Veneno");
    turn_on(2, 3);
    CHECK_ROOM(seen_on(2, "3"));
    tap_on(2, "Pronto");
    together(3000);
    shot(2, "8-marcadores");
    tap_on(0, "Menu");
    CHECK_ROOM(seen_on(0, "Desfazer") && !seen_on(0, "Mana") && !seen_on(0, "Sair"));
    tap_on(0, "Desfazer");
    tap_on(2, "Contad.");
    CHECK_ROOM(!seen_on(2, "3"));
    tap_on(2, "Pronto");

    /* A guest cannot undo, and passes only its own turn. */
    for (int i = 0; i < 3; i++) {
        tap_on(i, "Menu");
        CHECK_ROOM(seen_on(i, "Desfazer") == (i == 0));
        tap_on(i, "Pronto");
    }
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 3; i++) tap_on(i, "Passar");
    }
    /* From 7 to 9 of those taps count, depending on who began. */
    tap_on(2, "Menu");
    CHECK_ROOM(seen_on(2, "Vez 3 • 0:00") || seen_on(2, "Vez 4 • 0:00"));
    shot(2, "9-menu");
    tap_on(2, "Pronto");

    /* The one who goes away finds its seat again, even after a power off. */
    room_turn_off(2);
    together(500);
    tap_on(0, "Menu");
    tap_on(0, "Sala");
    CHECK_ROOM(seen_on(0, "Partida em andamento") && seen_on(0, "Jogador 3"));
    tap_on(0, "Partida");
    room_turn_on(2);
    enter_room(2);
    CHECK_ROOM(seen_on(2, "Passar") && seen_on(2, "28") && seen_on(2, "23"));

    /* Who comes late waits for the next game. */
    room_turn_on(3);
    enter_room(3);
    CHECK_ROOM(seen_on(3, "Esperando começar") && seen_on(3, "Jogador 4") && !seen_on(3, "Passar"));
    CHECK_ROOM(!seen_on(0, "J4") && seen_on(0, "Passar"));

    /* A new game with whoever is there. */
    tap_on(0, "Menu");
    tap_on(0, "Nova");
    tap_on(0, "20");
    tap_on(0, "Começar");
    for (int i = 0; i < 4; i++) CHECK_ROOM(seen_on(i, "20") && !seen_on(i, "23") && seen_on(i, "Passar"));
    turn_on(3, 5);
    CHECK_ROOM(seen_on(0, "25 +5"));
    shot(0, "11-quatro");
    room_turn_off(3);

    /* Nothing of a room is saved, and the old game comes back. */
    tell(1, do_check_store_has_no_names, 0);
    tell(1, do_back, 0);
    together(200);
    CHECK_ROOM(seen_on(1, "Resumo"));
    tap_on(1, "Sala");
    tap_on(1, "Sair");
    CHECK_ROOM(seen_on(1, "Confirmar") && seen_on(1, "Você sai da partida."));
    shot(1, "10-sair");
    tap_on(1, "Confirmar");
    CHECK_ROOM(seen_on(1, "17") && !seen_on(1, "ANA"));

    /* The end for everyone. */
    tap_on(0, "Menu");
    tap_on(0, "Sala");
    tap_on(0, "Encerrar");
    tap_on(0, "Confirmar");
    CHECK_ROOM(seen_on(0, "Nova partida") && seen_on(2, "A sala terminou"));
    tell(1, do_check_store_has_no_names, 0);
    tell(2, do_check_store_has_no_names, 0);
    room_turn_off(1);
    room_turn_on(1);
    tell(1, do_find_old_game, 0);

    for (int i = 0; i < 3; i++) room_turn_off(i);
    sim_store = own_store;
    munmap(room, sizeof(*room));
}

int main(void)
{
    /* First, because their processes start from a platform that never ran. */
    test_power_cut_while_saving();
    test_life_survives_power_off();
    test_life_room();
    sim_board_start();
    test_events();
    test_registry();
    test_safe_mode();
    test_new_version_must_prove_itself();
    test_only_later_versions_are_newer();
    test_boot_reaches_home();
    test_home_knob_opens();
    test_home_icons_can_move();
    test_home_can_be_panned();
    test_icons_fit_the_round_display();
    test_app_lifecycle();
    test_failed_app_is_contained();
    test_app_says_what_is_missing();
    test_parts_screen();
    test_each_part_can_be_tried();
    test_pairing_needs_the_person();
    test_random_is_fair();
    test_dice_app();
    test_life_rules();
    test_life_app();
    test_life_turned_pages();
    test_life_decks();
    test_life_hold_for_ten();
    test_life_menu_turns();
    test_life_end_game();
    test_life_seating();
    test_life_times();
    test_clock_app();
    test_media_app();
    test_microphone_never_stays_on();
    test_picking_up_wakes();
    test_brightness_is_saved_once();
    test_display_rests();
    test_failed_write_is_retried();
    test_wifi();
    test_air_app();
    test_update();
    test_refused_update();
    test_diagnostics();
    test_demo_100_times();
    puts("all platform tests passed");
    return 0;
}
