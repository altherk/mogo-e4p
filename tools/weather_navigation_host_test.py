#!/usr/bin/env python3
"""中文：首页组件改版、130% 封顶系统字号、横向分页、方案一双胶囊底栏、多主题背景、bulk_io 守卫及天气选城回归。
English: Regress redesigned Home components, 130%-capped system font scaling, horizontal paging, Option-1 footer, multi-pack themes, bulk_io guards and weather/city flows.
"""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
PAGE = ROOT / "main/apps/app_components.c"

source_text = PAGE.read_text(encoding="utf-8")
body_start = source_text.index("typedef enum {")
body_end = source_text.index("const app_desc_t app_components =")
page_body = source_text[body_start:body_end]

unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "weather_service.h"
#include "weather_bg_service.h"
#include "theme_bg_service.h"
#include "home_components.h"

#define EXT_RAM_BSS_ATTR
#define ui_tr(s) (s)
typedef struct {int x,y,width,height;} EpdRect;
typedef struct {bool touched;int count,x,y;} touch_t;
typedef struct {uint8_t *fb;int64_t now_ms;bool request_return,consumed,released;touch_t *touch;const int *request_app;void *hl;} app_ctx_t;
typedef enum {APP_REDRAW_NONE,APP_REDRAW_AREA,APP_REDRAW_PAGE} app_redraw_t;
typedef struct {app_redraw_t redraw; bool accepted;} app_back_result_t;
typedef enum {APP_HORIZONTAL_DEFAULT,APP_HORIZONTAL_TABS,APP_HORIZONTAL_LOCAL} app_horizontal_zone_t;
typedef int ui_text_edit_t;
typedef EpdRect display_rect_t;
enum EpdFontFlags {EPD_DRAW_ALIGN_LEFT,EPD_DRAW_ALIGN_CENTER,EPD_DRAW_ALIGN_RIGHT};
enum {UI_GESTURE_PRESS,UI_GESTURE_TAP,UI_GESTURE_SWIPE_L,UI_GESTURE_SWIPE_R,UI_GESTURE_SWIPE_U,UI_GESTURE_SWIPE_D,UI_GESTURE_CANCEL};
typedef struct {int type,x0,y0,x,y;} ui_gesture_event_t;
typedef enum {UI_KEYBOARD_NONE,UI_KEYBOARD_CHANGED,UI_KEYBOARD_DONE} ui_keyboard_result_t;
typedef struct {EpdRect area;bool layout,field,settle;} ui_keyboard_update_t;
enum {DISPLAY_REFRESH_FEEDBACK,DISPLAY_REFRESH_DETAIL,DISPLAY_REFRESH_SETTLE,DISPLAY_REFRESH_DEFAULT};
typedef int display_refresh_intent_t;
typedef enum {UI_WEATHER_NONE,UI_WEATHER_CITY,UI_WEATHER_TODAY,UI_WEATHER_TOMORROW,UI_WEATHER_REFRESH,UI_WEATHER_SETTINGS} ui_weather_action_t;
typedef int ui_icon_t;
enum {
    UI_ICON_HOUSE, UI_ICON_CHEVRON_LEFT, UI_ICON_CHEVRON_RIGHT, UI_ICON_RADIO_TOWER,
    UI_ICON_BOOK_OPEN, UI_ICON_LIBRARY_BIG, UI_ICON_SUN, UI_ICON_EYE_CLOSED,
    UI_ICON_BOOKMARK, UI_ICON_CHART_COLUMN, UI_ICON_CHECK, UI_ICON_REFRESH_CW,
    UI_ICON_DOWNLOAD, UI_ICON_ROTATE_CW,
};
enum {UI_KEY_1,UI_KEY_2,UI_KEY_3};
#define UI_NAV_TOP 1112
#define UI_GRAY_BLACK 0x00
#define UI_GRAY_WHITE 0xFF
#define WEATHER_REGION_WIDTH 684
#define WEATHER_REGION_HEIGHT 472

static const int app_components = 7;
static ui_keyboard_update_t next_update = {{24,612,636,114},false,false,false};
static int refresh_intent, refreshes;
static int nav=-1, footer_back_icons, footer_home_icons, cancels, ends, keys, begins, paints, pages, holds, idles, draws, requests, locates, searches, fields, location_controls;
static unsigned row_names, row_admins, selections;
static unsigned search_page;
static bool pending, request_ok=true, save_ok=true, poll_changed, preview_ready=true;
static bool idle_touch;
static ui_keyboard_result_t key_result;
static app_weather_view_t view;
static app_home_widget_t slots[2] = {APP_HOME_WIDGET_READING, APP_HOME_WIDGET_WEATHER};
static bool layout_save_ok = true;
static int layout_writes, layout_inits, weather_inits, prepares;
static bool show_streak = true;
static uint8_t mock_sys_font_size = 100;
static bool mock_bulk_io = false;
static int bulk_io_ons, bulk_io_offs;

static theme_bg_mode_t s_tb_mode = THEME_BG_MODE_AUTO;
static char s_tb_pack[THEME_BG_CODE_MAX] = "solar_terms";
static char s_tb_fixed_key[THEME_BG_CODE_MAX] = "lichun";
static theme_bg_status_t s_tb_status = {0};
static theme_bg_catalog_view_t s_tb_catalog = {0};
static theme_bg_pack_view_t s_tb_packs[4] = {0};
static unsigned s_tb_pack_count = 0;
static int tb_cancels, tb_sync_cat, tb_sync_packs, tb_clear_packs, tb_dl_items, tb_header_syncs, tb_preview_draws;
static char tb_last_sync_pack[THEME_BG_CODE_MAX], tb_last_dl_pack[THEME_BG_CODE_MAX], tb_last_dl_key[THEME_BG_CODE_MAX];
// 貉在 Where：本地图片列表桩状态。/ Where: local-image list mock state.
static theme_bg_custom_item_t s_mock_custom_items[16];
static uint8_t s_mock_custom_available = 0;
static uint8_t s_mock_custom_count = 0;
static char s_mock_custom_selected[THEME_BG_CUSTOM_NAME_MAX] = "";
static int tb_custom_scans, tb_custom_selects;
static bool tb_custom_save_ok = true;

static bool s_check_city_rows;
static bool s_check_keyboard_hidden;
static const char *s_expected_query_ptr;

uint8_t app_settings_system_font_size(void) { return mock_sys_font_size; }
static void display_set_bulk_io(bool active) {
    mock_bulk_io = active;
    if (active) ++bulk_io_ons;
    else ++bulk_io_offs;
}

void app_home_components_init(bool legacy) { assert(legacy == view.enabled); ++layout_inits; }
static uint8_t reading_style, stats_style;
uint8_t app_home_reading_style(void) { return reading_style; }
bool app_home_set_reading_style(uint8_t style) {
    assert(style < APP_HOME_READING_STYLE_COUNT);
    if (layout_save_ok) reading_style = style;
    return layout_save_ok;
}
uint8_t app_home_stats_style(void) { return stats_style; }
bool app_home_set_stats_style(uint8_t style) { if (layout_save_ok) stats_style = style; return layout_save_ok; }
bool app_home_streak_visible(void) { return show_streak; }
bool app_home_set_streak_visible(bool on) { if (layout_save_ok) show_streak = on; return layout_save_ok; }
app_home_widget_t app_home_component_at(unsigned slot) { assert(slot < 2); return slots[slot]; }
bool app_home_component_set(unsigned slot, app_home_widget_t widget) {
    assert(slot < 2 && (unsigned)widget < 5);
    ++layout_writes;
    if (layout_save_ok) {
        unsigned other = slot ? 0 : 1;
        if (widget != APP_HOME_WIDGET_EMPTY && slots[other] == widget) slots[other] = slots[slot];
        slots[slot] = widget;
    }
    return layout_save_ok;
}
bool app_home_components_save_pair(app_home_widget_t top, app_home_widget_t bottom) {
    ++layout_writes;
    if (layout_save_ok) { slots[0] = top; slots[1] = bottom; }
    return layout_save_ok;
}
bool app_home_has_widget(app_home_widget_t widget) { return slots[0] == widget || slots[1] == widget; }

static weather_bg_status_t s_wb_status = {0};
static int wb_syncs, wb_cancels, wb_clears, wb_ui_syncs;

void app_weather_init(void) { ++weather_inits; }
bool ui_weather_prepare(void) { ++prepares; return true; }
void ui_weather_release(void) {}
void ui_weather_release_backgrounds(void) {}
void ui_weather_sync(const app_weather_view_t *v, int64_t now) { (void)v; (void)now; ++wb_ui_syncs; }
void ui_weather_ensure_day(const app_weather_view_t *v, int64_t now, bool tomorrow) { (void)v; (void)now; (void)tomorrow; }
void ui_weather_prefetch(const app_weather_view_t *v, int64_t now) { (void)v; (void)now; }
bool ui_weather_poll(const app_weather_view_t *v, int64_t now) { (void)v; (void)now; return false; }
void weather_bg_refresh_local(void) {}
void weather_bg_get_status(weather_bg_status_t *out) { if (out) *out = s_wb_status; }
bool weather_bg_start_sync_all(void) {
    ++wb_syncs;
    s_wb_status.busy = true;
    s_wb_status.state = WEATHER_BG_STATE_SYNCING;
    ++s_wb_status.revision;
    return true;
}
void weather_bg_cancel(void) { ++wb_cancels; }
bool weather_bg_clear_cache(void) {
    ++wb_clears;
    s_wb_status.installed_mask = 0;
    s_wb_status.installed_count = 0;
    ++s_wb_status.revision;
    return true;
}
const app_weather_view_t *app_weather_view(void) { return &view; }
int64_t app_weather_now(void) { return 1793579400; }
bool app_weather_request(app_weather_request_t type, const char *query) {
    ++requests;
    if (type == APP_WEATHER_LOCATE) { assert(!query); ++locates; }
    if (type == APP_WEATHER_SEARCH) { assert(query == s_expected_query_ptr); ++searches; }
    return request_ok;
}
bool app_weather_search(const char *query, unsigned page) {
    assert(query == s_expected_query_ptr);
    ++searches;
    search_page = page;
    return request_ok;
}
bool app_weather_set_enabled(bool enabled) { view.enabled = enabled; return true; }
bool app_weather_set_auto_refresh(bool enabled) { if (save_ok) view.auto_refresh = enabled; return save_ok; }
bool app_weather_select(const weather_location_t *city) { ++selections; if (save_ok) { view.city = *city; view.has_city = true; } return save_ok; }
void app_weather_cancel(void) { ++cancels; }
void app_weather_clear_search(void) { view.result_count = view.result_total = view.result_page = 0; view.notice[0] = 0; }
bool app_weather_poll(bool automatic) { (void)automatic; return poll_changed; }
bool weather_query_valid(const char *query) { return strlen(query) >= 2; }

void theme_bg_refresh_local(void) {}
// 貉在 Where：主题背景页改用本地图片，组件代码引用自定义背景接口；本回归不涉及主题选择，提供最小桩。
// Where: the theme page now lists local images; mock the custom-background API to exercise the picker.
uint8_t theme_bg_custom_scan(void) { ++tb_custom_scans; s_mock_custom_count = s_mock_custom_available; return s_mock_custom_count; }
uint8_t theme_bg_custom_list(theme_bg_custom_item_t *out, uint8_t cap) {
    uint8_t n = s_mock_custom_count < cap ? s_mock_custom_count : cap;
    for (uint8_t i = 0; i < n && i < 16; ++i) out[i] = s_mock_custom_items[i];
    return n;
}
bool theme_bg_custom_select(const char *name) {
    if (!tb_custom_save_ok) return false;
    ++tb_custom_selects;
    if (name && name[0]) snprintf(s_mock_custom_selected, sizeof(s_mock_custom_selected), "%s", name);
    else s_mock_custom_selected[0] = 0;
    return true;
}
const char *theme_bg_custom_selected(void) { return s_mock_custom_selected; }
void theme_bg_custom_path(char *out, size_t cap) {
    if (!out || !cap) return;
    if (s_mock_custom_selected[0]) snprintf(out, cap, "%s/%s", THEME_BG_CUSTOM_DIR, s_mock_custom_selected);
    else out[0] = 0;
}
theme_bg_mode_t theme_bg_mode(void) { return s_tb_mode; }
const char *theme_bg_active_pack_code(void) { return s_tb_pack; }
const char *theme_bg_active_fixed_key(void) { return s_tb_fixed_key; }
static void sync_mock_active_flags(void) {
    for (unsigned i = 0; i < s_tb_catalog.count; ++i) {
        s_tb_catalog.packs[i].active = (strcmp(s_tb_catalog.packs[i].code, s_tb_pack) == 0);
    }
    for (unsigned i = 0; i < s_tb_pack_count; ++i) {
        s_tb_packs[i].active_pack = (strcmp(s_tb_packs[i].code, s_tb_pack) == 0);
        s_tb_packs[i].active_index = (int8_t)theme_bg_resolve_pack_item(
            s_tb_mode, s_tb_packs[i].rotation, s_tb_fixed_key, 1, 20000,
            s_tb_packs[i].items, s_tb_packs[i].item_count);
    }
}
bool theme_bg_select(const char *code, theme_bg_mode_t mode, const char *fixed_key) {
    if (!save_ok) return false;
    // 调用方可能直接传入 s_tb_pack / s_tb_fixed_key 本身，先复制到临时缓冲避免自重叠 snprintf。
    if (code && code[0]) { char next[THEME_BG_CODE_MAX]; snprintf(next, sizeof(next), "%s", code); snprintf(s_tb_pack, sizeof(s_tb_pack), "%s", next); }
    s_tb_mode = mode;
    if (fixed_key) { char next[THEME_BG_CODE_MAX]; snprintf(next, sizeof(next), "%s", fixed_key); snprintf(s_tb_fixed_key, sizeof(s_tb_fixed_key), "%s", next); }
    sync_mock_active_flags();
    return true;
}
void theme_bg_get_status(theme_bg_status_t *out) { *out = s_tb_status; }
void theme_bg_get_catalog(theme_bg_catalog_view_t *out) { sync_mock_active_flags(); *out = s_tb_catalog; }
bool theme_bg_get_pack_view(const char *pack_code, theme_bg_pack_view_t *out) {
    sync_mock_active_flags();
    for (unsigned i = 0; i < s_tb_pack_count; ++i) {
        if (strcmp(s_tb_packs[i].code, pack_code) == 0) { *out = s_tb_packs[i]; return true; }
    }
    return false;
}
bool theme_bg_resolve_active_detail(theme_bg_active_detail_t *out) {
    memset(out, 0, sizeof(*out));
    if (s_tb_mode == THEME_BG_MODE_OFF) return false;
    if (s_mock_custom_selected[0]) {
        out->active = true;
        snprintf(out->pack_code, sizeof(out->pack_code), "%s", "custom");
        snprintf(out->pack_name, sizeof(out->pack_name), "%s", "自定义图片");
        snprintf(out->item_key, sizeof(out->item_key), "%s", s_mock_custom_selected);
        snprintf(out->item_name, sizeof(out->item_name), "%s", s_mock_custom_selected);
        out->rotation = THEME_BG_ROTATION_DAILY;
        out->installed_count = 1;
        out->total_count = 1;
        return true;
    }
    sync_mock_active_flags();
    for (unsigned i = 0; i < s_tb_pack_count; ++i) {
        if (strcmp(s_tb_packs[i].code, s_tb_pack) != 0) continue;
        if (s_tb_packs[i].active_index < 0) return false;
        out->active = true;
        snprintf(out->pack_code, sizeof(out->pack_code), "%s", s_tb_packs[i].code);
        snprintf(out->pack_name, sizeof(out->pack_name), "%s", s_tb_packs[i].name);
        snprintf(out->item_key, sizeof(out->item_key), "%s", s_tb_packs[i].items[s_tb_packs[i].active_index].key);
        snprintf(out->item_name, sizeof(out->item_name), "%s", s_tb_packs[i].items[s_tb_packs[i].active_index].name);
        out->rotation = s_tb_packs[i].rotation;
        out->installed_count = s_tb_packs[i].installed_count;
        out->total_count = s_tb_packs[i].total_count;
        return true;
    }
    return false;
}
bool theme_bg_start_sync_catalog(void) {
    ++tb_sync_cat;
    s_tb_status.busy = true;
    ++s_tb_status.revision;
    return true;
}
bool theme_bg_start_sync_pack(const char *pack_code) {
    ++tb_sync_packs;
    snprintf(tb_last_sync_pack, sizeof(tb_last_sync_pack), "%s", pack_code);
    s_tb_status.busy = true;
    ++s_tb_status.revision;
    return true;
}
bool theme_bg_start_download_pack_item(const char *pack_code, const char *item_key) {
    ++tb_dl_items;
    snprintf(tb_last_dl_pack, sizeof(tb_last_dl_pack), "%s", pack_code);
    snprintf(tb_last_dl_key, sizeof(tb_last_dl_key), "%s", item_key);
    s_tb_status.busy = true;
    ++s_tb_status.revision;
    return true;
}
void theme_bg_cancel(void) { ++tb_cancels; s_tb_status.busy = false; }
bool theme_bg_clear_pack_cache(const char *pack_code) {
    ++tb_clear_packs;
    for (unsigned i = 0; i < s_tb_pack_count; ++i) {
        if (strcmp(s_tb_packs[i].code, pack_code) == 0) {
            s_tb_packs[i].installed_count = 0;
            for (unsigned j = 0; j < s_tb_packs[i].item_count; ++j) s_tb_packs[i].items[j].installed = false;
        }
    }
    for (unsigned i = 0; i < s_tb_catalog.count; ++i) {
        if (strcmp(s_tb_catalog.packs[i].code, pack_code) == 0) s_tb_catalog.packs[i].installed_count = 0;
    }
    return true;
}
void ui_header_bg_sync(void) { ++tb_header_syncs; }
bool ui_header_bg_draw_preview(uint8_t *fb, EpdRect dest, int radius, int fade_px) {
    (void)fb; (void)dest; (void)radius; (void)fade_px;
    if (!preview_ready) return false;
    ++tb_preview_draws;
    return true;
}

static int epd_rotated_display_width(void) { return 684; }
static int epd_rotated_display_height(void) { return 1216; }
static EpdRect ui_inset_rect(EpdRect r, int inset) { return (EpdRect){r.x+inset,r.y+inset,r.width-2*inset,r.height-2*inset}; }
static display_rect_t display_rect_from_epd(EpdRect r) { return r; }
static void ui_draw_separator(uint8_t *fb,int y,int x,int width,int gray){(void)fb;(void)y;(void)x;(void)width;(void)gray;}
static void ui_draw_icon(uint8_t *fb,int x,int y,int px,int icon,int gray){
    (void)fb;(void)px;(void)gray;
    if (y == 1161) {
        if (icon == UI_ICON_CHEVRON_LEFT && x < 330) ++footer_back_icons;
        if (icon == UI_ICON_HOUSE && x > 354) ++footer_home_icons;
    }
}
static void ui_nav_request(app_ctx_t *ctx,int tab){(void)ctx;nav=tab;}
static void ui_text_edit_init(int *edit,char *query,size_t size){(void)edit;(void)query;(void)size;}
static void ui_keyboard_end(void){++ends;pending=false;}
static void ui_keyboard_begin(int *edit,bool ascii){(void)edit;assert(!ascii);++begins;pending=false;}
static bool ui_keyboard_pending(void){return pending;}
static void ui_keyboard_hold_start(int x,int y,int top,int64_t now){(void)x;(void)y;(void)top;(void)now;}
static bool ui_keyboard_press(int x,int y,int top,int64_t now){(void)x;(void)y;(void)top;(void)now;return false;}
static bool ui_keyboard_release(void){return false;}
static void ui_keyboard_hold_cancel(void){}
static bool ui_keyboard_page(int dir){assert(dir==1||dir==-1);++pages;return true;}
static ui_keyboard_result_t ui_keyboard_tap(int x,int y,int top,int64_t now){(void)x;(void)y;(void)top;(void)now;++keys;return key_result;}
static ui_keyboard_result_t ui_keyboard_hold_tick(bool held,int x,int y,int64_t now){(void)held;(void)x;(void)y;(void)now;++holds;return UI_KEYBOARD_NONE;}
static ui_keyboard_result_t ui_keyboard_idle_tick(bool held,int64_t now){(void)now;idle_touch=held;++idles;return UI_KEYBOARD_NONE;}
static bool ui_text_input_tap(int *edit,EpdRect rect,int px,bool white,void *data,int x,int y){(void)edit;(void)rect;(void)px;(void)white;(void)data;(void)x;(void)y;return true;}
static ui_keyboard_update_t ui_keyboard_update(uint8_t *fb,int top,EpdRect field,int px,bool masked,void *suffix,bool force){
    (void)fb;(void)force;assert(top==560&&field.x==36&&field.y==270&&field.width==480&&field.height==68&&px==28&&!masked&&!suffix);
    ++paints;return next_update;
}
static int display_refresh_area(void *hl,int intent,EpdRect area,unsigned flags){
    (void)hl;(void)area;assert(flags==DISPLAY_REFRESH_DEFAULT);
    refresh_intent=intent;++refreshes;return 0;
}
static void guard_draw_result(void *hl,int result){(void)hl;assert(!result);}
static void ui_clear_page(uint8_t *fb){(void)fb;row_names=row_admins=0;}
static void ui_nav_status(uint8_t *fb){(void)fb;}
static void ui_text(uint8_t *fb,int x,int y,int px,const char *value,enum EpdFontFlags align,bool white){(void)fb;(void)x;(void)y;(void)px;(void)value;(void)align;(void)white;}
static void ui_text_fixed_vc(uint8_t *fb,int x,int y,int px,const char *value,enum EpdFontFlags align,bool white){
    (void)fb;(void)align;(void)white;
    assert(!strstr(value,"重新识别"));
    if(!strcmp(value,"自动定位")) ++location_controls;
    if(s_check_city_rows && x==48 && y>=350 && y<1022){
        assert(s_check_keyboard_hidden);
        if(px==36){assert(y==376+(int)row_names*84);++row_names;}
        else {assert(px==24&&y==412+(int)row_admins*84);++row_admins;}
    }
}
static void ui_text_fixed_ink_vc(uint8_t *fb,int x,int y,int px,const char *value,enum EpdFontFlags align,uint8_t gray){(void)fb;(void)x;(void)y;(void)px;(void)value;(void)align;(void)gray;}
static void ui_draw_control_frame(uint8_t *fb,EpdRect rect,int radius,int gray){(void)fb;(void)rect;(void)radius;(void)gray;}
static void ui_draw_round_rect_raw(uint8_t *fb,EpdRect rect,int radius,uint8_t gray){(void)fb;(void)rect;(void)radius;(void)gray;}
static void ui_fill_round_rect_raw(uint8_t *fb,EpdRect rect,int radius,uint8_t gray){(void)fb;(void)rect;(void)radius;(void)gray;}
static void ui_fill_rect_fast(EpdRect rect,uint8_t gray,uint8_t *fb){(void)rect;(void)gray;(void)fb;}
static void epd_fill_circle(int x,int y,int radius,int gray,uint8_t *fb){(void)x;(void)y;(void)radius;(void)gray;(void)fb;}
static void epd_draw_circle(int x,int y,int radius,int gray,uint8_t *fb){(void)x;(void)y;(void)radius;(void)gray;(void)fb;}
static int ui_text_fixed_width_px(int px,const char *value){return px*(int)strlen(value)/2;}
static int ui_text_fit_px(int px,int width,int height,const char *value){
    while(px>0 && (px>height || ui_text_fixed_width_px(px,value)>width)) --px;
    return px;
}
static void ui_text_title_bold_vc(uint8_t *fb,int x,int y,int px,const char *value,const char *sample,enum EpdFontFlags align){
    (void)sample;ui_text_fixed_vc(fb,x,y,px,value,align,false);
}
static void ui_text_title_ink_vc(uint8_t *fb,int x,int y,int px,const char *value,const char *sample,enum EpdFontFlags align,uint8_t ink,uint8_t paper){
    (void)sample;(void)paper;ui_text_fixed_ink_vc(fb,x,y,px,value,align,ink);
}
static bool ui_rect_hit(EpdRect r,uint16_t x,uint16_t y){return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static void ui_text_input_draw(uint8_t *fb,int *edit,EpdRect rect,int px,bool masked,void *suffix){(void)fb;(void)edit;(void)rect;(void)px;(void)masked;(void)suffix;++fields;}
static void ui_keyboard_draw(uint8_t *fb,int top){(void)fb;assert(top==560);++draws;}
void ui_weather_draw(uint8_t *fb,EpdRect region,bool tomorrow,const app_weather_view_t *v,int64_t now){(void)fb;assert(region.x==0&&region.y==168&&region.width==684&&region.height==472);(void)tomorrow;(void)v;assert(now==1793579400);}
'''

for name, path in (("valid_region", ROOT / "main/ui/ui_weather.c"),
                   ("refresh_button", ROOT / "main/ui/ui_weather.c"),
                   ("ui_weather_hit", ROOT / "main/ui/ui_weather.c")):
    unit += "\n" + function(name, path)

unit += "\n" + page_body

unit += r'''
static void setup_mock_multipack(void) {
    memset(&s_tb_catalog, 0, sizeof(s_tb_catalog));
    memset(s_tb_packs, 0, sizeof(s_tb_packs));
    s_tb_catalog.count = 3;
    s_tb_pack_count = 3;

    // Pack 0: built-in 24 solar terms
    strcpy(s_tb_catalog.packs[0].code, "solar_terms");
    strcpy(s_tb_catalog.packs[0].name, "二十四节气");
    strcpy(s_tb_catalog.packs[0].description, "传统水墨风，随节气日历自动切换");
    s_tb_catalog.packs[0].rotation = THEME_BG_ROTATION_SOLAR_TERM;
    s_tb_catalog.packs[0].enabled = true;
    s_tb_catalog.packs[0].total_count = 24;
    s_tb_catalog.packs[0].installed_count = 1;

    strcpy(s_tb_packs[0].code, "solar_terms");
    strcpy(s_tb_packs[0].name, "二十四节气");
    s_tb_packs[0].rotation = THEME_BG_ROTATION_SOLAR_TERM;
    s_tb_packs[0].enabled = true;
    s_tb_packs[0].total_count = 24;
    s_tb_packs[0].installed_count = 1;
    s_tb_packs[0].item_count = 24;
    for (unsigned i = 0; i < 24; ++i) {
        const theme_bg_term_info_t *t = theme_bg_term_at((uint8_t)i);
        strcpy(s_tb_packs[0].items[i].key, t->key);
        strcpy(s_tb_packs[0].items[i].name, t->name);
        s_tb_packs[0].items[i].installed = (i == 15); // 秋分 installed
    }

    // 第 2 个系列的十项分两页显示。/ Custom city pack: ten items across two pages.
    strcpy(s_tb_catalog.packs[1].code, "city_arch");
    strcpy(s_tb_catalog.packs[1].name, "城市建筑");
    strcpy(s_tb_catalog.packs[1].description, "天际线与现代地标剪影");
    s_tb_catalog.packs[1].rotation = THEME_BG_ROTATION_DAILY;
    s_tb_catalog.packs[1].enabled = true;
    s_tb_catalog.packs[1].total_count = 10;
    s_tb_catalog.packs[1].installed_count = 2;

    strcpy(s_tb_packs[1].code, "city_arch");
    strcpy(s_tb_packs[1].name, "城市建筑");
    s_tb_packs[1].rotation = THEME_BG_ROTATION_DAILY;
    s_tb_packs[1].enabled = true;
    s_tb_packs[1].total_count = 10;
    s_tb_packs[1].installed_count = 2;
    s_tb_packs[1].item_count = 10;
    for (unsigned i = 0; i < 10; ++i) {
        snprintf(s_tb_packs[1].items[i].key, sizeof(s_tb_packs[1].items[i].key), "city_%u", i + 1);
        snprintf(s_tb_packs[1].items[i].name, sizeof(s_tb_packs[1].items[i].name), "地标 %u", i + 1);
        snprintf(s_tb_packs[1].items[i].subtitle, sizeof(s_tb_packs[1].items[i].subtitle), "现代剪影 %u", i + 1);
        s_tb_packs[1].items[i].installed = (i < 2);
    }

    // Pack 2: custom multi-pack "名胜古迹" (0 items synced yet)
    strcpy(s_tb_catalog.packs[2].code, "landmarks");
    strcpy(s_tb_catalog.packs[2].name, "名胜古迹");
    s_tb_catalog.packs[2].rotation = THEME_BG_ROTATION_DAILY;
    s_tb_catalog.packs[2].enabled = true;
    s_tb_catalog.packs[2].total_count = 8;
    strcpy(s_tb_packs[2].code, "landmarks");
    strcpy(s_tb_packs[2].name, "名胜古迹");
    s_tb_packs[2].rotation = THEME_BG_ROTATION_DAILY;
    s_tb_packs[2].enabled = true;
    s_tb_packs[2].total_count = 8;

    sync_mock_active_flags();
}

static void tap_doc_rect(app_ctx_t *ctx, EpdRect doc_rect, app_redraw_t expect) {
    int sy = doc_rect.y + doc_rect.height / 2;
    assert(sy >= COMP_VIEW_TOP && sy < UI_NAV_TOP);
    ui_gesture_event_t ev = {UI_GESTURE_TAP, doc_rect.x + 16, sy, doc_rect.x + 16, sy};
    assert(gesture(ctx, &ev) == expect);
}

int main(void) {
    setup_mock_multipack();
    s_expected_query_ptr = s_query;
    app_ctx_t ctx = {0};

    // 0. Verify system font scaling clamps cleanly at 100%..130% (150%/200% capped at 130%)
    mock_sys_font_size = 80;  assert(comp_scale_pct() == 100);
    mock_sys_font_size = 100; assert(comp_scale_pct() == 100 && comp_px(20) == 22);
    mock_sys_font_size = 125; assert(comp_scale_pct() == 125 && comp_px(20) == 28);
    mock_sys_font_size = 150; assert(comp_scale_pct() == 130 && comp_px(20) == 29);
    mock_sys_font_size = 200; assert(comp_scale_pct() == 130 && comp_px(20) == 29);
    mock_sys_font_size = 125;

    // 1. Edge back with keyboard hides keyboard first without discarding query/results
    s_page = COMP_PAGE_CITY; s_keyboard_visible = true; strcpy(s_query, "杭州"); view.result_count = 1;
    app_back_result_t eb = edge_back(&ctx);
    assert(eb.accepted && eb.redraw == APP_REDRAW_PAGE && s_page == COMP_PAGE_CITY && !s_keyboard_visible);
    assert(!strcmp(s_query, "杭州") && view.result_count == 1 && !ctx.request_return && !ends);
    eb = edge_back(&ctx);
    assert(eb.accepted && s_page == COMP_PAGE_WEATHER && !view.result_count);
    s_page = COMP_PAGE_HOME; ends = cancels = 0;

    // 2. Partial refresh intent routing for keyboard updates
    next_update.settle = true;
    assert(keyboard_paint(&ctx, false) == APP_REDRAW_AREA && present(&ctx, APP_REDRAW_AREA));
    assert(refresh_intent == DISPLAY_REFRESH_SETTLE && refreshes == 1 && !s_settle);
    next_update.settle = false; next_update.layout = true;
    assert(keyboard_paint(&ctx, false) == APP_REDRAW_AREA && present(&ctx, APP_REDRAW_AREA));
    assert(refresh_intent == DISPLAY_REFRESH_DETAIL && refreshes == 2);
    next_update.layout = false;
    assert(keyboard_paint(&ctx, false) == APP_REDRAW_AREA && present(&ctx, APP_REDRAW_AREA));
    assert(refresh_intent == DISPLAY_REFRESH_FEEDBACK && refreshes == 3 && !present(&ctx, APP_REDRAW_PAGE));

    // 3. Opening from Home slot honors requested slot
    app_components_open_home(&ctx, APP_HOME_SLOT_COUNT); assert(!ctx.request_app);
    view.enabled = true;
    app_components_open_home(&ctx, APP_HOME_SLOT_BOTTOM);
    assert(ctx.request_app == &app_components);
    enter(&ctx);
    assert(s_page == COMP_PAGE_HOME && s_editing_slot == APP_HOME_SLOT_BOTTOM && !s_tomorrow && s_home_tab == COMP_HOME_TAB_LAYOUT);
    assert(layout_inits == 1 && weather_inits == 1 && prepares == 1);

    // Opening directly to city picker
    app_components_open(&ctx, true); enter(&ctx);
    assert(s_page == COMP_PAGE_CITY && !s_keyboard_visible && !s_keyboard_bound);
    assert(key(&ctx, UI_KEY_1) == APP_REDRAW_PAGE && s_page == COMP_PAGE_WEATHER);
    assert(key(&ctx, UI_KEY_1) == APP_REDRAW_PAGE && s_page == COMP_PAGE_HOME);

    // 4. Option-1 Dual-Capsule Footer across all 5 subpages (Left = Back, Right = Home, margins/gap = dead zone)
    const comp_page_t all_pages[5] = {
        COMP_PAGE_HOME, COMP_PAGE_WEATHER, COMP_PAGE_CITY, COMP_PAGE_THEME_LIST, COMP_PAGE_THEME_PACK
    };
    for (unsigned pi = 0; pi < 5; ++pi) {
        s_page = all_pages[pi]; s_keyboard_visible = false;
        footer_back_icons = footer_home_icons = 0;
        system_nav(NULL);
        assert(footer_back_icons == 1 && footer_home_icons == 1);
        for (int x = 0; x < 684; ++x) {
            s_page = all_pages[pi]; nav = -1; ctx.request_return = false;
            ui_gesture_event_t ev = {UI_GESTURE_TAP, x, 1161, x, 1161};
            app_redraw_t rd = gesture(&ctx, &ev);
            if (x >= 36 && x < 330) {
                if (all_pages[pi] == COMP_PAGE_HOME) assert(ctx.request_return && rd == APP_REDRAW_NONE);
                else assert(!ctx.request_return && s_page != all_pages[pi] && rd == APP_REDRAW_PAGE);
                assert(nav == -1);
            } else if (x >= 354 && x < 648) {
                assert(nav == 0 && rd == APP_REDRAW_NONE && !ctx.request_return);
            } else {
                assert(nav == -1 && !ctx.request_return && s_page == all_pages[pi] && rd == APP_REDRAW_NONE);
            }
        }
    }

    // 横滑切换布局与外观，纵滑不翻页。/ Horizontal swipes switch tabs; vertical gestures stay put.
    s_page = COMP_PAGE_HOME; s_editing_slot = APP_HOME_SLOT_TOP; s_home_tab = COMP_HOME_TAB_LAYOUT;
    slots[0] = APP_HOME_WIDGET_READING; slots[1] = APP_HOME_WIDGET_WEATHER;
    render(&ctx, NULL);
    assert(comp_horizontal_zone(&ctx, 340, 500) == APP_HORIZONTAL_TABS);
    assert(comp_horizontal_zone(&ctx, 340, UI_NAV_TOP) == APP_HORIZONTAL_DEFAULT);
    ui_gesture_event_t ev = {UI_GESTURE_SWIPE_U, 340, 800, 340, 500};
    assert(gesture(&ctx, &ev) == APP_REDRAW_NONE && s_home_tab == COMP_HOME_TAB_LAYOUT);
    ev = (ui_gesture_event_t){UI_GESTURE_SWIPE_L, 540, 500, 140, 500};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_home_tab == COMP_HOME_TAB_APPEARANCE);
    render(&ctx, NULL);
    assert(comp_step_tab(&ctx, -1) == APP_REDRAW_PAGE && s_home_tab == COMP_HOME_TAB_LAYOUT);

    // Tap bottom mini wireframe slot -> switches editing slot to BOTTOM
    tap_doc_rect(&ctx, mini_slot_rect(APP_HOME_SLOT_BOTTOM), APP_REDRAW_PAGE);
    assert(s_editing_slot == APP_HOME_SLOT_BOTTOM);

    // Tap top slot selector card -> switches editing slot back to TOP
    tap_doc_rect(&ctx, slot_card_rect(APP_HOME_SLOT_TOP), APP_REDRAW_PAGE);
    assert(s_editing_slot == APP_HOME_SLOT_TOP);

    // Tap swap button -> swaps top and bottom slots atomically
    tap_doc_rect(&ctx, swap_slots_button(), APP_REDRAW_PAGE);
    assert(slots[0] == APP_HOME_WIDGET_WEATHER && slots[1] == APP_HOME_WIDGET_READING);

    // Tap each widget card for active slot (including EMPTY)
    for (unsigned i = 0; i < 5; ++i) {
        tap_doc_rect(&ctx, widget_card_rect(i), APP_REDRAW_PAGE);
        assert(slots[s_editing_slot] == s_choices[i]);
    }
    assert(slots[0] == APP_HOME_WIDGET_EMPTY);

    // Layout save failure displays notice and preserves slot
    layout_save_ok = false;
    tap_doc_rect(&ctx, widget_card_rect(2), APP_REDRAW_PAGE);
    assert(slots[0] == APP_HOME_WIDGET_EMPTY && s_notice[0]);
    layout_save_ok = true;
    tap_doc_rect(&ctx, widget_card_rect(2), APP_REDRAW_PAGE);
    assert(slots[0] == APP_HOME_WIDGET_WEATHER && !s_notice[0]);

    // 三种续读样式循环后回到书刊。/ Cycle through all reading styles back to Editorial.
    tap_doc_rect(&ctx, home_seg_tab_rect(COMP_HOME_TAB_APPEARANCE), APP_REDRAW_PAGE);
    assert(s_home_tab == COMP_HOME_TAB_APPEARANCE);
    for (unsigned i = 1; i <= APP_HOME_READING_STYLE_COUNT; ++i) {
        tap_doc_rect(&ctx, reading_style_row(), APP_REDRAW_PAGE);
        assert(reading_style == i % APP_HOME_READING_STYLE_COUNT);
    }
    tap_doc_rect(&ctx, streak_toggle_row(), APP_REDRAW_PAGE);
    assert(!show_streak && !s_notice[0]);
    layout_save_ok = false;
    tap_doc_rect(&ctx, streak_toggle_row(), APP_REDRAW_PAGE);
    assert(!show_streak && s_notice[0]);
    layout_save_ok = true;
    tap_doc_rect(&ctx, streak_toggle_row(), APP_REDRAW_PAGE);
    assert(show_streak && !s_notice[0]);

    // 貉在 Where：主题背景页改为本地图片选择，原在线主题系列与同步目录已移除。/ Theme page now picks local images; online packs and catalog sync are gone.
    tap_doc_rect(&ctx, theme_bg_row(), APP_REDRAW_PAGE);
    assert(s_page == COMP_PAGE_THEME_LIST && s_custom_page == 0);
    tb_preview_draws = 0;
    render(&ctx, NULL);
    assert(tb_preview_draws >= 1);

    // Master toggle OFF -> remembers mode; toggle ON -> restores AUTO (pinned in fixed header)
    EpdRect mtog = theme_master_toggle_rect();
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, mtog.x + 20, mtog.y + 20, mtog.x + 20, mtog.y + 20};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_tb_mode == THEME_BG_MODE_OFF);
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_tb_mode == THEME_BG_MODE_AUTO);

    // 准备 8 张本地图片：每页 6 张，分两页；刷新按钮触发扫描并刷新列表。
    for (unsigned i = 0; i < 8; ++i)
        snprintf(s_mock_custom_items[i].name, sizeof(s_mock_custom_items[i].name), "bg-%02u.png", i + 1);
    s_mock_custom_available = 8; s_custom_count = 0; s_mock_custom_selected[0] = 0;
    tb_custom_scans = tb_custom_selects = 0; tb_custom_save_ok = true;
    render(&ctx, NULL); // 空列表提示可正常绘制。/ Empty-state renders cleanly.
    tap_doc_rect(&ctx, theme_custom_refresh_button(), APP_REDRAW_PAGE);
    assert(tb_custom_scans == 1 && s_custom_page == 0 && theme_custom_page_count() == 2);
    render(&ctx, NULL);

    // 第一页点选第 1 张：记录选中项并保持当前模式；再次渲染显示使用中状态。
    tap_doc_rect(&ctx, theme_custom_row(0), APP_REDRAW_PAGE);
    assert(tb_custom_selects == 1 && !strcmp(s_mock_custom_selected, "bg-01.png"));
    assert(s_tb_mode == THEME_BG_MODE_AUTO);
    render(&ctx, NULL);
    assert(!strcmp(s_active_detail.pack_code, "custom") && !strcmp(s_active_detail.item_key, "bg-01.png"));

    // 左滑到第二页，点选第 8 张；末页继续左滑不越界；「选择」按钮回到第一页。
    ev = (ui_gesture_event_t){UI_GESTURE_SWIPE_L, 560, 600, 120, 600};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_custom_page == 1);
    assert(gesture(&ctx, &ev) == APP_REDRAW_NONE && s_custom_page == 1);
    tap_doc_rect(&ctx, theme_custom_row(1), APP_REDRAW_PAGE);
    assert(tb_custom_selects == 2 && !strcmp(s_mock_custom_selected, "bg-08.png"));
    render(&ctx, NULL);
    tap_doc_rect(&ctx, theme_hero_manage_button(), APP_REDRAW_PAGE);
    assert(s_custom_page == 0);
    ev = (ui_gesture_event_t){UI_GESTURE_SWIPE_R, 120, 600, 560, 600};
    assert(gesture(&ctx, &ev) == APP_REDRAW_NONE && s_custom_page == 0);

    // 恢复默认：清除自定义选择，回到原内置背景。
    tap_doc_rect(&ctx, theme_custom_clear_button(), APP_REDRAW_PAGE);
    printf("FAILDBG clear selects=%d sel='%s' mode=%d pack='%s' detail='%s'\n",
           tb_custom_selects, s_mock_custom_selected, (int)s_tb_mode, s_tb_pack, s_active_detail.pack_code);
    assert(tb_custom_selects == 3);
    assert(!s_mock_custom_selected[0]);
    assert(s_active_detail.pack_code[0]);
    render(&ctx, NULL);
    // 未选中时再点恢复默认只提示，不再调用保存。
    tap_doc_rect(&ctx, theme_custom_clear_button(), APP_REDRAW_PAGE);
    assert(tb_custom_selects == 3 && s_notice[0]);

    // 保存失败：保持原选择不变并提示失败。
    tb_custom_save_ok = false;
    tap_doc_rect(&ctx, theme_custom_row(0), APP_REDRAW_PAGE);
    assert(!s_mock_custom_selected[0] && s_notice[0]);
    tb_custom_save_ok = true;

    // 关闭状态下点选图片会自动重新启用（按上次开启模式，默认 AUTO）。
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, mtog.x + 20, mtog.y + 20, mtog.x + 20, mtog.y + 20};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_tb_mode == THEME_BG_MODE_OFF);
    tap_doc_rect(&ctx, theme_custom_row(0), APP_REDRAW_PAGE);
    assert(tb_custom_selects == 4 && !strcmp(s_mock_custom_selected, "bg-01.png") && s_tb_mode == THEME_BG_MODE_AUTO);
    render(&ctx, NULL);
    assert(!mock_bulk_io);

    // 返回首页。/ Back to Home.
    assert(key(&ctx, UI_KEY_1) == APP_REDRAW_PAGE && s_page == COMP_PAGE_HOME);

    // Render all 4 redesigned pages at 200% system font size (capped at 130%) cleanly
    mock_sys_font_size = 200;
    s_page = COMP_PAGE_HOME; render(&ctx, NULL);
    s_page = COMP_PAGE_THEME_LIST; render(&ctx, NULL);
    s_page = COMP_PAGE_WEATHER; render(&ctx, NULL);
    mock_sys_font_size = 100; s_page = COMP_PAGE_HOME;

    // 7. Weather Settings & City Picker full regression
    tap_doc_rect(&ctx, weather_settings_row(), APP_REDRAW_PAGE);
    assert(s_page == COMP_PAGE_WEATHER);
    render(&ctx, NULL);
    EpdRect wp = weather_preview_rect();
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 596, wp.y + 42, 596, wp.y + 42};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_tomorrow);
    ev.x0 = ev.x = 498;
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !s_tomorrow);
    EpdRect wa = weather_auto_row();
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, wa.x + wa.width - 40, wa.y + wa.height / 2, wa.x + wa.width - 40, wa.y + wa.height / 2};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && view.auto_refresh && s_page == COMP_PAGE_WEATHER);
    save_ok = false;
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && view.auto_refresh && s_notice[0]);
    save_ok = true;
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !view.auto_refresh && !s_notice[0]);
    // Weather background sync -> bulk_io -> completion -> two-tap clear
    EpdRect ws = weather_bg_sync_button(false);
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, ws.x + ws.width / 2, ws.y + ws.height / 2, ws.x + ws.width / 2, ws.y + ws.height / 2};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_weather_bg_pending_sync && wb_syncs == 0);
    assert(tick(&ctx) == APP_REDRAW_NONE && wb_syncs == 1 && mock_bulk_io);
    render(&ctx, NULL);
    s_wb_status.busy = false;
    s_wb_status.installed_count = 9;
    s_wb_status.installed_mask = 0x1ff;
    ++s_wb_status.revision;
    assert(tick(&ctx) == APP_REDRAW_PAGE && !mock_bulk_io);
    render(&ctx, NULL);
    EpdRect wc_btn = weather_bg_clear_button();
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, wc_btn.x + wc_btn.width / 2, wc_btn.y + wc_btn.height / 2, wc_btn.x + wc_btn.width / 2, wc_btn.y + wc_btn.height / 2};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_weather_bg_clear_confirm && wb_clears == 0);
    render(&ctx, NULL);
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !s_weather_bg_clear_confirm && wb_clears == 1 && s_wb_status.installed_count == 0);
    EpdRect wcity = weather_city_row();
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, wcity.x + wcity.width / 2, wcity.y + wcity.height / 2, wcity.x + wcity.width / 2, wcity.y + wcity.height / 2};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_page == COMP_PAGE_CITY);
    assert(!keys && !s_keyboard_visible && !s_keyboard_bound && !begins);
    s_check_city_rows = true; s_check_keyboard_hidden = true;
    render(&ctx, NULL);
    assert(draws == 0 && fields == 1 && location_controls == 1);
    assert(tick(&ctx) == APP_REDRAW_NONE && !holds && !idles);

    // Keyboard open, edit, hide, submit & auto-locate
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 100, 304, 100, 304};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_keyboard_visible && begins == 1);
    s_check_keyboard_hidden = false;
    render(&ctx, NULL); assert(draws == 1);
    assert(tick(&ctx) == APP_REDRAW_NONE && holds == 1 && idles == 1);
    strcpy(s_query, "shanghai"); pending = true; int old_ends = ends;
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 20, 700, 20, 700};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !s_keyboard_visible);
    assert(!strcmp(s_query, "shanghai") && pending && ends == old_ends);
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 100, 304, 100, 304};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && begins == 1 && pending);
    assert(gesture(&ctx, &ev) == APP_REDRAW_AREA);
    ev = (ui_gesture_event_t){UI_GESTURE_SWIPE_L, 100, 800, 20, 800};
    assert(gesture(&ctx, &ev) == APP_REDRAW_AREA && pages == 1);
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 594, 304, 594, 304};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && s_keyboard_visible && !requests && s_notice[0]);
    pending = false;
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !s_keyboard_visible && searches == 1);
    key_result = UI_KEYBOARD_DONE;
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 100, 304, 100, 304}; gesture(&ctx, &ev);
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 600, 980, 600, 980};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !s_keyboard_visible && searches == 2);
    key_result = UI_KEYBOARD_NONE;
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 468, 193, 468, 193};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && locates == 1);

    // Eight large city result rows + paging + keyboard-open footer taps
    city_begin(); strcpy(s_query, "杭州"); view.result_count = 8; view.result_total = 14; view.result_page = 0;
    for (unsigned i = 0; i < 8; ++i) {
        snprintf(view.results[i].id, sizeof(view.results[i].id), "10121010%u", i);
        snprintf(view.results[i].name, sizeof(view.results[i].name), "杭州%u", i);
        strcpy(view.results[i].admin2, "杭州市"); strcpy(view.results[i].admin1, "浙江省");
    }
    s_check_keyboard_hidden = true;
    render(&ctx, NULL); assert(row_names == 8 && row_admins == 8);
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 614, 1068, 614, 1068};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && search_page == 1 && s_page == COMP_PAGE_CITY);

    // While keyboard open on City page: left footer hides keyboard (stays on City), right footer requests Home
    city_begin(); s_keyboard_visible = true; nav = -1;
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 180, 1161, 180, 1161};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !s_keyboard_visible && s_page == COMP_PAGE_CITY && nav == -1);
    s_keyboard_visible = true; nav = -1;
    ev = (ui_gesture_event_t){UI_GESTURE_TAP, 500, 1161, 500, 1161};
    assert(gesture(&ctx, &ev) == APP_REDRAW_PAGE && !s_keyboard_visible && nav == 0);

    // Hardware keys: KEY_1 backs out, KEY_2 goes Home
    city_begin();
    assert(key(&ctx, UI_KEY_1) == APP_REDRAW_PAGE && s_page == COMP_PAGE_WEATHER);
    assert(key(&ctx, UI_KEY_1) == APP_REDRAW_PAGE && s_page == COMP_PAGE_HOME);
    ctx.request_return = false;
    assert(key(&ctx, UI_KEY_1) == APP_REDRAW_PAGE && ctx.request_return);
    city_begin(); nav = -1;
    assert(key(&ctx, UI_KEY_2) == APP_REDRAW_PAGE && nav == 0);

    // Lifecycle leave, area hint, menu disable & bulk_io balance
    assert(!no_menu(&ctx));
    display_rect_t ah = area(&ctx);
    assert(ah.width == s_area.width && ah.height == s_area.height);
    int syncs_before_leave = tb_header_syncs;
    leave(&ctx);
    assert(tb_header_syncs == syncs_before_leave + 1 && !mock_bulk_io && bulk_io_ons == bulk_io_offs);

    puts("PASS: 130%-capped scaling, horizontal paging, bulk_io guard, Option-1 dual-capsule footer, local-image theme picker & weather/city flows");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="weather-nav-") as directory:
    work = Path(directory)
    source, binary = work / "test.c", work / "test"
    source.write_text(unit, encoding="utf-8")
    cjson_obj = work / "cJSON.o"
    subprocess.run(["cc", "-std=c11", "-Wno-deprecated-declarations", "-fsanitize=address,undefined",
                    "-c", str(ROOT / "managed_components/espressif__cjson/cJSON/cJSON.c"), "-o", str(cjson_obj)],
                   cwd=ROOT, check=True)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-Imain/services", "-Imain/settings", "-Imain/ui", "-Imanaged_components/espressif__cjson/cJSON",
                    str(source), str(ROOT / "main/services/theme_bg_model.c"),
                    str(cjson_obj), "-o", str(binary)], cwd=ROOT, check=True)
    subprocess.run([str(binary)], check=True)
