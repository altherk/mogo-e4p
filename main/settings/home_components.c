/*
 * 中文：首页双区域组件的NVS偏好，与设置恢复共用事务；不修改天气城市或缓存。
 * English: NVS preferences for two Home regions, sharing settings restore transactions without changing weather data.
 */
#include "home_components.h"
#include "epdiy.h"
#include "nvs.h"
static bool s_loaded;
static bool s_library_recent;
static bool s_streak_hidden;
static uint8_t s_stats_style;
static uint8_t s_reading_style;

// 隐藏题头的独立编码段：5×5个槽位组合，再加一组最近模式；显示时沿用原来的字节。/ Hidden headers use two banks of 5×5 slot pairs; visible headers retain their original bytes.
enum { HIDDEN_BASE = 0x40, WIDGET_TYPES = 5, MODE_BANK = WIDGET_TYPES * WIDGET_TYPES };
_Static_assert(WIDGET_TYPES == APP_HOME_WIDGET_MINI_LIBRARY + 1 && HIDDEN_BASE + 2 * MODE_BANK <= 0x80, "Home layout encoding");
static app_home_widget_t s_slots[APP_HOME_SLOT_COUNT] = {APP_HOME_WIDGET_READING, APP_HOME_WIDGET_EMPTY};

bool app_home_components_value_valid(uint8_t value) {
    unsigned top, bottom;
    if (value & 0x80u) {
        top = value & 7u; bottom = (value >> 3) & 7u;
        if (top > APP_HOME_WIDGET_MINI_LIBRARY || bottom > APP_HOME_WIDGET_MINI_LIBRARY ||
            (!(value & 0x40u) && top != APP_HOME_WIDGET_MINI_LIBRARY && bottom != APP_HOME_WIDGET_MINI_LIBRARY)) return false;
    } else if (value >= HIDDEN_BASE) {
        unsigned index = value - HIDDEN_BASE;
        if (index >= 2 * MODE_BANK) return false;
        top = index % WIDGET_TYPES; bottom = (index % MODE_BANK) / WIDGET_TYPES;
    } else {
        if ((value & 0xf0u) != 0x10u) return false;
        top = value & 3u; bottom = (value >> 2) & 3u;
    }
    return top != bottom || top == APP_HOME_WIDGET_EMPTY;
}

// 旧布局原样编码；v2以最高位置位区分，每槽三位，第六位保存选书模式。/ Preserve legacy bytes; v2 uses the high bit, three bits per slot and bit six for the mode.
static uint8_t encode(app_home_widget_t top, app_home_widget_t bottom, bool recent, bool hidden) {
    if (hidden) return (uint8_t)(HIDDEN_BASE + (recent ? MODE_BANK : 0) + bottom * WIDGET_TYPES + top);
    if (!recent && top <= APP_HOME_WIDGET_JOURNAL && bottom <= APP_HOME_WIDGET_JOURNAL)
        return (uint8_t)(0x10u | (unsigned)top | ((unsigned)bottom << 2));
    return (uint8_t)(0x80u | (recent ? 0x40u : 0u) | (unsigned)top | ((unsigned)bottom << 3));
}

uint8_t app_home_components_value(void) {
    return encode(s_slots[0], s_slots[1], s_library_recent, s_streak_hidden);
}

void app_home_components_apply(uint8_t value) {
    if (!app_home_components_value_valid(value)) return;
    s_streak_hidden = value >= HIDDEN_BASE && value < 0x80u;
    if (s_streak_hidden) {
        unsigned index = value - HIDDEN_BASE;
        s_slots[0] = (app_home_widget_t)(index % WIDGET_TYPES);
        s_slots[1] = (app_home_widget_t)((index % MODE_BANK) / WIDGET_TYPES);
        s_library_recent = index >= MODE_BANK;
    } else {
        s_slots[0] = (app_home_widget_t)(value & ((value & 0x80u) ? 7u : 3u));
        s_slots[1] = (app_home_widget_t)((value >> ((value & 0x80u) ? 3 : 2)) & ((value & 0x80u) ? 7u : 3u));
        s_library_recent = (value & 0xc0u) == 0xc0u;
    }
    s_loaded = true;
}

void app_home_components_init(bool legacy_weather_enabled) {
    if (s_loaded) return;
    s_loaded = true;
    s_library_recent = false;
    s_streak_hidden = false;
    s_stats_style = 0;
    s_reading_style = 0;
    (void)legacy_weather_enabled;
    s_slots[APP_HOME_SLOT_TOP] = APP_HOME_WIDGET_READING;
    s_slots[APP_HOME_SLOT_BOTTOM] = APP_HOME_WIDGET_EMPTY;
    nvs_handle_t handle;
    if (nvs_open("read_pico", NVS_READONLY, &handle) != ESP_OK) return;
    uint8_t value = 0;
    if (nvs_get_u8(handle, "home_regions", &value) == ESP_OK) app_home_components_apply(value);
    uint8_t style = 0;
    if (nvs_get_u8(handle, "stats_style", &style) == ESP_OK && style < 3u) s_stats_style = style;
    uint8_t rstyle = 0;
    if (nvs_get_u8(handle, "reading_style", &rstyle) == ESP_OK && rstyle < APP_HOME_READING_STYLE_COUNT)
        s_reading_style = rstyle;
    nvs_close(handle);
}

app_home_widget_t app_home_component_at(unsigned slot) {
    if (slot >= APP_HOME_SLOT_COUNT) return APP_HOME_WIDGET_EMPTY;
    // 天气组件退役后旧编码按留白显示，保留原字节以兼容备份与旧布局。
    // The retired weather widget displays as Empty while its legacy byte stays intact for backups.
    return s_slots[slot] == APP_HOME_WIDGET_WEATHER ? APP_HOME_WIDGET_EMPTY : s_slots[slot];
}

static bool save(uint8_t value) {
    if (!epd_flash_begin()) return false;
    nvs_handle_t handle;
    esp_err_t err = nvs_open("read_pico", NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_u8(handle, "home_regions", value);
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
    }
    epd_flash_end();
    if (err != ESP_OK) return false;
    app_home_components_apply(value);
    return true;
}

static bool widget_selectable(app_home_widget_t widget) {
    return (unsigned)widget <= APP_HOME_WIDGET_MINI_LIBRARY && widget != APP_HOME_WIDGET_WEATHER;
}

bool app_home_components_save_pair(app_home_widget_t top, app_home_widget_t bottom) {
    if (!widget_selectable(top) || !widget_selectable(bottom) ||
        (top == bottom && top != APP_HOME_WIDGET_EMPTY)) return false;
    return save(encode(top, bottom, s_library_recent, s_streak_hidden));
}

bool app_home_component_set(unsigned slot, app_home_widget_t widget) {
    if (slot >= APP_HOME_SLOT_COUNT || !widget_selectable(widget)) return false;
    app_home_components_init(false);
    app_home_widget_t shown = app_home_component_at(slot);
    if (shown == widget) return true;
    app_home_widget_t next[APP_HOME_SLOT_COUNT] = {app_home_component_at(0), app_home_component_at(1)};
    unsigned other = slot == APP_HOME_SLOT_TOP ? APP_HOME_SLOT_BOTTOM : APP_HOME_SLOT_TOP;
    if (widget != APP_HOME_WIDGET_EMPTY && next[other] == widget) next[other] = shown;
    next[slot] = widget;
    return save(encode(next[0], next[1], s_library_recent, s_streak_hidden));
}

bool app_home_streak_visible(void) { return !s_streak_hidden; }
bool app_home_set_streak_visible(bool visible) {
    app_home_components_init(false);
    return visible == app_home_streak_visible() || save(encode(s_slots[0], s_slots[1], s_library_recent, !visible));
}

bool app_home_library_recent(void) { return s_library_recent; }
bool app_home_library_set_recent(bool recent) {
    app_home_components_init(false);
    return s_library_recent == recent || save(encode(s_slots[0], s_slots[1], recent, s_streak_hidden));
}

bool app_home_has_widget(app_home_widget_t widget) {
    if (widget == APP_HOME_WIDGET_WEATHER) return false;
    for (unsigned i = 0; i < APP_HOME_SLOT_COUNT; ++i) if (app_home_component_at(i) == widget) return true;
    return false;
}

uint8_t app_home_stats_style(void) {
    app_home_components_init(false);
    return s_stats_style < 3u ? s_stats_style : 0;
}

void app_home_stats_style_apply(uint8_t style) {
    if (style < 3u) s_stats_style = style;
}

bool app_home_set_stats_style(uint8_t style) {
    if (style >= 3u) return false;
    app_home_components_init(false);
    if (s_stats_style == style) return true;
    if (!epd_flash_begin()) return false;
    nvs_handle_t handle;
    esp_err_t err = nvs_open("read_pico", NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_u8(handle, "stats_style", style);
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
    }
    epd_flash_end();
    if (err != ESP_OK) return false;
    s_stats_style = style;
    return true;
}

uint8_t app_home_reading_style(void) {
    app_home_components_init(false);
    return s_reading_style < APP_HOME_READING_STYLE_COUNT ? s_reading_style : 0;
}

void app_home_reading_style_apply(uint8_t style) {
    if (style < APP_HOME_READING_STYLE_COUNT) s_reading_style = style;
}

bool app_home_set_reading_style(uint8_t style) {
    if (style >= APP_HOME_READING_STYLE_COUNT) return false;
    app_home_components_init(false);
    if (s_reading_style == style) return true;
    if (!epd_flash_begin()) return false;
    nvs_handle_t handle;
    esp_err_t err = nvs_open("read_pico", NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_u8(handle, "reading_style", style);
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
    }
    epd_flash_end();
    if (err != ESP_OK) return false;
    s_reading_style = style;
    return true;
}
