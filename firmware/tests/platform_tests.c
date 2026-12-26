/* Drives the whole platform as a person would: touch, knob and time. */

#include "sim_board.h"

#include "app_demo.h"
#include "ar_app.h"
#include "ar_event.h"
#include "ar_health.h"
#include "ar_hal_wifi.h"
#include "ar_icons.h"
#include "ar_nav.h"
#include "ar_shell.h"
#include "ar_storage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void turn(int detents)
{
    ar_event_post(AR_EVENT_KNOB, detents);
    run_for(40);
}

static bool at(const char *name)
{
    return strcmp(ar_nav_current()->name, name) == 0;
}

static void tap_back(void) { tap(180, 308); }

/* Home order: Demo, probe, broken, then Ajustes. */
enum { ITEM_DEMO, ITEM_PROBE, ITEM_BROKEN, ITEM_SETTINGS, ITEM_COUNT };

static void tap_item(int index)
{
    lv_area_t area;
    CHECK(at("home"));
    lv_obj_get_coords(lv_obj_get_child(lv_screen_active(), index), &area);
    tap((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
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
    /* The only step needed for a new app. */
    CHECK(ar_app_register(&probe));
    CHECK(ar_app_register(&broken));
    CHECK(ar_app_count() == 3);
}

static void crash_and_start(bool crashed)
{
    sim_crashed = crashed;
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

int main(void)
{
    sim_board_start();
    test_events();
    test_registry();
    test_safe_mode();
    test_boot_reaches_home();
    test_home_knob_opens();
    test_icons_fit_the_round_display();
    test_app_lifecycle();
    test_failed_app_is_contained();
    test_brightness_is_saved_once();
    test_display_rests();
    test_failed_write_is_retried();
    test_wifi();
    test_demo_100_times();
    puts("all platform tests passed");
    return 0;
}
