/* Drives the whole platform as a person would: touch, knob and time. */

#include "sim_board.h"

#include "app_demo.h"
#include "app_dice.h"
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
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
    CHECK(!ar_app_media(app, AR_APP_MEDIA_PLAY));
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
    tap((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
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

static void test_boot_reaches_home(void)
{
    ar_shell_start();
    CHECK(at("boot"));
    run_for(1000);
    CHECK(at("boot"));
    /* Skips the opening, but must not open the quick setting under it. */
    swipe(180, 60, 180, 220);
    CHECK(!at("brightness"));
    run_for(500);
    CHECK(at("home"));
    CHECK(ar_shell_ready());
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
    run_for(700);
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

int main(void)
{
    /* First, because its processes start from a platform that never ran. */
    test_power_cut_while_saving();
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
    test_media_app();
    test_microphone_never_stays_on();
    test_picking_up_wakes();
    test_brightness_is_saved_once();
    test_display_rests();
    test_failed_write_is_retried();
    test_wifi();
    test_update();
    test_refused_update();
    test_diagnostics();
    test_demo_100_times();
    puts("all platform tests passed");
    return 0;
}
