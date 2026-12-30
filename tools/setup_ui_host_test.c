/* 离线三步引导及配网返回；只替换平台 I/O。/ Exercise the actual offline 3-step wizard and provisioning return using platform fakes. */
#include <assert.h>
#include "app_setup.h"
#include "home_components.h"
#include "transfer_ui_test_env.h"
void (*test_observe_pixel)(int x, int y, uint8_t gray);
static ui_language_t saved;
static setup_step_t saved_step;
static app_home_widget_t actual[2];
static int writes;
static bool wifi_success, save_failed;
static const app_desc_t home, transfer, settings_page;
static const app_desc_t* setup_settings_page(int index) { assert(index == 3); return &settings_page; }
#define app_at setup_settings_page
extern const app_desc_t app_setup;
const app_desc_t* app_setup_page(void) {
    return &app_setup;
}
static const app_desc_t* app_home_page(void) {
    return &home;
}
ui_language_t ui_language(void) {
    return saved;
}
setup_step_t app_setup_step(void) {
    return saved_step;
}
bool app_setup_save(ui_language_t l, setup_step_t s) {
    if (save_failed) return false;
    saved = l;
    saved_step = s;
    return true;
}
const char* ui_language_name(ui_language_t l) {
    return ((const char*[]){ "简体中文", "繁體中文", "English" })[l];
}
#include "catalog.inc"
void app_home_components_init(bool b) {
    (void)b;
}
app_home_widget_t app_home_component_at(unsigned i) {
    return actual[i];
}
bool app_home_components_save_pair(app_home_widget_t a, app_home_widget_t b) {
    actual[0] = a;
    actual[1] = b;
    ++writes;
    return true;
}
static void app_weather_init(void) {}
static const struct {
    bool enabled;
} weather = { false };
#define app_weather_view() (&weather)
void app_transfer_open_setup_wifi(app_ctx_t* c) {
    wifi_success = false;
    c->request_app = &transfer;
}
bool app_transfer_take_setup_wifi_success(void) {
    bool result = wifi_success;
    wifi_success = false;
    return result;
}
static char heading[128], counter[24];
typedef EpdRect display_rect_t;
#define display_rect_from_epd(r) (r)
enum EpdFontFlags { test_align_left = EPD_DRAW_ALIGN_LEFT };
static void ui_setup_text_box(
    uint8_t* fb, EpdRect r, int px, const char* text, enum EpdFontFlags align, bool inverted) {
    (void)align;
    (void)inverted;
    (void)fb;
    (void)px;
    if (r.x == 456 && r.y == 40) snprintf(counter, sizeof(counter), "%s", text);
    if (r.y == 182) snprintf(heading, sizeof(heading), "%s", text);
}
#define ui_draw_control_frame(...) ((void)0)
#define epd_fill_circle(...) ((void)0)
#include "setup_page.inc"
static app_redraw_t hit(app_ctx_t* c, int x, int y) {
    return app_setup.on_gesture(
        c, &(ui_gesture_event_t){ .type = UI_GESTURE_TAP, .x0 = x, .y0 = y });
}
static void boot(app_ctx_t* c) {
    assert(app_setup_start(APP_SETUP_RESUME) == &app_setup);
    app_setup.on_enter(c);
}
uintptr_t _rodata_start = UINTPTR_MAX, _rodata_end;
int main(void) {
    for (size_t i = 0; i < sizeof(catalog) / sizeof(catalog[0]); ++i) {
        const char* items[] = { catalog[i].key, catalog[i].tw, catalog[i].en };
        for (unsigned j = 0; j < 3; ++j) {
            uintptr_t a = (uintptr_t)items[j], b = a + strlen(items[j]) + 1;
            if (a < _rodata_start) _rodata_start = a;
            if (b > _rodata_end) _rodata_end = b;
        }
    }
    char signature[] = "系统语言";
    assert(ui_tr_for(UI_LANG_EN, signature) == signature);
    for (int l = 0; l < UI_LANG_COUNT; l++) {
        app_ctx_t c = { 0 };
        saved = UI_LANG_CN;
        saved_step = SETUP_LANGUAGE;
        actual[0] = APP_HOME_WIDGET_READING;
        actual[1] = APP_HOME_WIDGET_WEATHER;
        test_status = (wifi_transfer_status_t){0};
        boot(&c);
        hit(&c, 55, language_row(l).y + 25);
        assert(saved == UI_LANG_CN);
        app_setup.render(&c, NULL);
        assert(!strcmp(heading, ((const char*[]){ "系统语言", "系統語言", "System language" })[l]));
        hit(&c, 55, 1040);
        assert((int)saved == l && saved_step == SETUP_WIFI);
        boot(&c);
        app_setup.render(&c, NULL);
        assert(!strcmp(heading, "Wi-Fi") && !strcmp(counter, "02 / 03"));
        save_failed = true;
        app_back_result_t back = app_setup.edge_back(&c);
        assert(!back.accepted && back.redraw == APP_REDRAW_PAGE && step == SETUP_WIFI && notice && !c.request_app);
        save_failed = false; back = app_setup.edge_back(&c);
        assert(back.accepted && back.redraw == APP_REDRAW_PAGE && !notice);
        assert(saved_step == SETUP_LANGUAGE);
        hit(&c, 55, 1040);
        assert(saved_step == SETUP_WIFI);
        hit(&c, action_rect(true).x + 32, 1064);
        assert(c.request_app == &transfer && saved_step == SETUP_WIFI);
        test_status.network_ready = true;
        test_status.mode = WIFI_TRANSFER_MODE_AP;
        app_setup.on_exit(&c);
        c.request_app = NULL;
        app_setup.on_enter(&c);
        assert(!wifi_ready && step == SETUP_WIFI);
        if (l == UI_LANG_EN) {
            hit(&c, action_rect(true).x + 32, 1064);
            assert(c.request_app == &transfer);
            app_setup.on_exit(&c);
            c.request_app = NULL;
            wifi_success = true;
            test_status.mode = WIFI_TRANSFER_MODE_STA;
            app_setup.on_enter(&c);
            assert(!wifi_success && saved_step == SETUP_HOME);
        } else {
            if (l == UI_LANG_TW) {
                test_status.mode = WIFI_TRANSFER_MODE_STA;
                c.now_ms += 1000;
                assert(app_setup.on_tick(&c) == APP_REDRAW_PAGE && wifi_ready);
                c.now_ms += 1000;
                assert(app_setup.on_tick(&c) == APP_REDRAW_NONE);
            }
            hit(&c, action_rect(wifi_ready).x + 32, 1064);
        }
        assert(saved_step == SETUP_HOME);
        hit(&c, 64, 64);
        assert(saved_step == SETUP_WIFI);
        hit(&c, action_rect(wifi_ready).x + 32, 1064);
        boot(&c);
        app_setup.render(&c, NULL);
        assert(step == SETUP_HOME && !strcmp(counter, "03 / 03"));
        int old = writes;
        assert(hit(&c, widget_cell(2, 0).x + 40, widget_cell(2, 0).y + 40) == APP_REDRAW_AREA);
        assert(
            slots[0] == APP_HOME_WIDGET_WEATHER && slots[1] == APP_HOME_WIDGET_READING &&
            writes == old);
        hit(&c, widget_cell(4, 0).x + 40, widget_cell(4, 0).y + 40);
        hit(&c, widget_cell(4, 1).x + 40, widget_cell(4, 1).y + 40);
        hit(&c, 64, 64);
        assert(step == SETUP_WIFI && saved_step == SETUP_WIFI);
        hit(&c, action_rect(wifi_ready).x + 32, 1064);
        assert(step == SETUP_HOME);
        hit(&c, 55, 1040);
        assert(
            actual[0] == APP_HOME_WIDGET_EMPTY && actual[1] == APP_HOME_WIDGET_EMPTY &&
            writes == old + 1 && c.request_app == &home && saved_step == SETUP_DONE);
        app_setup_start(APP_SETUP_LANGUAGE_ONLY);
        app_setup.on_enter(&c);
        c.request_app = NULL;
        hit(&c, 55, 1040);
        assert(saved_step == SETUP_DONE && c.request_app == &settings_page && !returning_from_wifi);
        app_setup_start(APP_SETUP_REPLAY);
        assert((int)preview == l);
        app_setup.on_enter(&c);
        assert(slots[0] == actual[0] && slots[1] == actual[1]);
        c.request_app = NULL; saved_step = SETUP_WIFI; save_failed = true;
        back = app_setup.edge_back(&c);
        assert(!back.accepted && back.redraw == APP_REDRAW_PAGE && notice && !c.request_app);
        save_failed = false; back = app_setup.edge_back(&c);
        assert(back.accepted && back.redraw == APP_REDRAW_NONE && c.request_app == &settings_page);
        // 旧版 NVS 停在已移除的字体下载步时，应直接迁移到首页组件。
        saved_step = SETUP_FONT;
        boot(&c);
        assert(step == SETUP_HOME && saved_step == SETUP_HOME);
    }
    puts(
        "PASS: three offline locales, preview/confirm, reboot after each step, no font download, "
        "Wi-Fi skip/cancel/success, widget swap, dual blanks, replay and legacy font-step migration");
}
