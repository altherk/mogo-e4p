/* SPDX-License-Identifier: Apache-2.0 */
/* Exercise the firmware backup format and validation against a temporary card. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef __APPLE__
/* Some host libc versions predate strlcpy, which ESP-IDF provides. */
size_t strlcpy(char *dst, const char *src, size_t cap) {
    size_t length = strlen(src);
    if (cap) {
        size_t copied = length < cap - 1 ? length : cap - 1;
        memcpy(dst, src, copied);
        dst[copied] = 0;
    }
    return length;
}
#endif

#define APP_SETTINGS_BACKUP_ROOT "build/book-tests/settings-card"
/* v15..v43 追加的尾部块；旧版本夹具要一并去掉。
   Tail blocks appended by v15..v43; legacy fixtures drop them all. */
#define LEGACY_TAIL_BLOCKS (sizeof(settings_backup_background_t) + sizeof(settings_backup_background_t) + \
                            sizeof(settings_backup_home_t) + sizeof(settings_backup_open_full_t) + \
                            sizeof(settings_backup_title_style_t) + sizeof(settings_backup_title_size_t) + \
                            sizeof(settings_backup_double_t) + sizeof(settings_backup_volume_t) + \
                            sizeof(settings_backup_up_t) + sizeof(settings_backup_book_fonts_t) + \
                            sizeof(settings_backup_book_vertical_t) + sizeof(settings_backup_shutdown_style_t) + \
                            sizeof(settings_backup_haptic_t) + sizeof(settings_backup_margins_t) + \
                            sizeof(settings_backup_shake_t) + sizeof(settings_backup_chrome_t) + sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_tap_t) + sizeof(settings_backup_network_t))
static unsigned flash_depth;
static bool flash_failure;
bool epd_flash_begin(void) { if (flash_failure) return false; ++flash_depth; return true; }
void epd_flash_end(void) { assert(flash_depth); --flash_depth; }
#define nvs_open backup_nvs_open
#define nvs_close backup_nvs_close
#define nvs_get_u8 backup_nvs_get_u8
#define nvs_set_u8 backup_nvs_set_u8
#define nvs_get_str backup_nvs_get_str
#define nvs_set_str backup_nvs_set_str
#define nvs_commit backup_nvs_commit
#include "../main/settings/settings.c"
#include "../main/settings/home_components.c"
#undef nvs_open
#undef nvs_close
#undef nvs_get_u8
#undef nvs_set_u8
#undef nvs_get_str
#undef nvs_set_str
#undef nvs_commit

static app_weather_view_t weather_view;
static bool weather_no_space;
void app_weather_init(void) {}
const app_weather_view_t *app_weather_view(void) { return &weather_view; }

bool weather_location_valid(const weather_location_t *city) { return city && city->id[0]; }
esp_err_t app_weather_restore_preferences(bool auto_refresh, bool has_city, const weather_location_t *city, struct restore_nvs *image) {
    if (image) return weather_no_space ? ESP_ERR_NVS_NOT_ENOUGH_SPACE : ESP_OK;
    weather_view.has_city = has_city;
    weather_view.city = has_city ? *city : (weather_location_t){0};
    weather_view.auto_refresh = auto_refresh;
    return ESP_OK;
}

static wifi_transfer_wifi_backup_t saved_wifi = {
    .configured = 1, .ssid = "Home_2.4G", .password = "password123"
};
static unsigned wifi_imports;
esp_err_t wifi_transfer_export_wifi_backup(wifi_transfer_wifi_backup_t *out) {
    *out = saved_wifi;
    return ESP_OK;
}
bool wifi_transfer_wifi_backup_valid(const wifi_transfer_wifi_backup_t *backup) {
    if (!backup || backup->configured > 1) return false;
    if (!backup->configured) return !backup->ssid[0] && !backup->password[0];
    return backup->ssid[0] &&
           strnlen(backup->ssid, sizeof(backup->ssid)) < sizeof(backup->ssid) &&
           strnlen(backup->password, sizeof(backup->password)) < sizeof(backup->password);
}
esp_err_t wifi_transfer_import_wifi_backup(const wifi_transfer_wifi_backup_t *backup) {
    if (!wifi_transfer_wifi_backup_valid(backup)) return ESP_ERR_INVALID_ARG;
    saved_wifi = *backup;
    ++wifi_imports;
    return ESP_OK;
}

static wifi_transfer_profiles_backup_t saved_profiles;
static bool wifi_capacity_full;
esp_err_t wifi_transfer_export_profiles_backup(wifi_transfer_profiles_backup_t *out) {
    *out = saved_profiles;
    return ESP_OK;
}
bool wifi_transfer_profiles_backup_valid(const wifi_transfer_profiles_backup_t *backup) {
    if (backup->count > WIFI_TRANSFER_SAVED_MAX) return false;
    for (size_t i = 0; i < WIFI_TRANSFER_SAVED_MAX; ++i) {
        if (backup->items[i].configured != (i < backup->count) ||
            !wifi_transfer_wifi_backup_valid(&backup->items[i])) return false;
        for (size_t j = 0; j < i && i < backup->count; ++j)
            if (!strcmp(backup->items[i].ssid, backup->items[j].ssid)) return false;
    }
    return true;
}
esp_err_t wifi_transfer_merge_profiles_backup(const wifi_transfer_profiles_backup_t *backup, struct restore_nvs *image) {
    if (!wifi_transfer_profiles_backup_valid(backup)) return ESP_ERR_INVALID_ARG;
    if (!backup->count) return ESP_OK;
    if (wifi_capacity_full) return ESP_ERR_INVALID_SIZE;
    if (!image) {
        saved_profiles = *backup;
        return wifi_transfer_import_wifi_backup(&backup->items[0]);
    }
    return ESP_OK;
}

// 旧版布局的回归使用固定 v47 夹具；v48 单独走公开保存入口。
// Fixed v47 fixtures retain legacy layout regressions; v48 exercises the public save entry separately.
#define app_settings_backup_save() settings_backup_save_file(false)

// 设置层只把开关/强度同步给驱动；宿主不链接马达实现。
// / The settings layer only syncs switch/intensity to the driver; the host does not link the motor.
void haptics_set_enabled(bool on) { (void)on; }
void haptics_set_intensity(uint8_t intensity) { (void)intensity; }

static bool mount_failure, erased_volume, empty_volume_payload;
esp_err_t book_store_prepare_data(void) { return mount_failure || erased_volume ? ESP_FAIL : ESP_OK; }
esp_err_t book_store_prepare_or_init_blank(void) {
    if (mount_failure) return ESP_FAIL;
    erased_volume = false;
    return ESP_OK;
}
static long journal_offset;
static bool journal_unavailable;
esp_err_t app_reading_journal_backup_write(FILE *file) {
    if (journal_unavailable) return ESP_ERR_INVALID_STATE;
    journal_offset = ftell(file);
    return fputc('J', file) == 'J' ? ESP_OK : ESP_FAIL;
}
esp_err_t app_reading_journal_backup_read(FILE *file, bool apply, bool *needs_volume) {
    (void)apply;
    if (needs_volume && !empty_volume_payload) *needs_volume = true;
    return fgetc(file) == 'J' ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}
esp_err_t book_collection_backup_write(FILE *file, const char *card_id) {
    (void)card_id;
    return fputc('C', file) == 'C' ? ESP_OK : ESP_FAIL;
}
esp_err_t book_collection_backup_read(FILE *file, const char *card_id, bool apply, bool *needs_volume) {
    (void)card_id; (void)apply; (void)needs_volume;
    return fgetc(file) == 'C' ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

esp_err_t book_folder_backup_write(FILE *file,const char *id){return book_collection_backup_write(file,id);}
esp_err_t book_folder_backup_read(FILE *file,const char *id,bool apply, bool *needs_volume){return book_collection_backup_read(file,id,apply,needs_volume);}
// 在容量边界注入失败，真实 IDF 分配器另由设备构建使用。/ Inject capacity boundaries; the device build uses the actual IDF allocator.
struct restore_nvs { bool reclaimed; };
static bool pressure, history_too_large;
static const char *shadow_erased, *live_erased;
static esp_err_t erase_text_error;
static const char *existing_compact_key;
esp_err_t restore_nvs_clone(restore_nvs_t **out) { *out = calloc(1, sizeof(**out)); return *out ? ESP_OK : ESP_ERR_NO_MEM; }
void restore_nvs_free(restore_nvs_t *image) { free(image); }
esp_err_t restore_nvs_write(restore_nvs_t *image, const char *ns, const char *key, nvs_type_t type, const void *data, size_t len) {
    (void)key; (void)ns; (void)data; (void)len; (void)type;
    return (pressure && !image->reclaimed) ? ESP_ERR_NVS_NOT_ENOUGH_SPACE : ESP_OK;
}
esp_err_t restore_nvs_erase(restore_nvs_t *image, const char *ns, const char *key) {
    assert(image && !strcmp(ns, NVS_NS) && omit_empty_text(key, ""));
    shadow_erased = key; return erase_text_error;
}
static unsigned history_saves, history_restores;
esp_err_t book_history_backup_write(FILE *file, char *bad_slot, size_t cap) {
    (void)bad_slot; (void)cap;
    ++history_saves;
    return fwrite("RPHIST1", 1, 8, file) == 8 ? ESP_OK : ESP_FAIL;
}
bool book_history_backup_validate(FILE *file) {
    char marker[8];
    return fread(marker, 1, 8, file) == 8 && !memcmp(marker, "RPHIST1", 8) && fgetc(file) == EOF;
}
static bool staging_full;
esp_err_t book_history_backup_stage(FILE *file) { return staging_full || !book_history_backup_validate(file) ? ESP_FAIL : ESP_OK; }
esp_err_t book_history_backup_restore(FILE *file, struct restore_nvs *image) {
    if (!image) ++history_restores;
    if (image && history_too_large) return ESP_ERR_NVS_NOT_ENOUGH_SPACE;
    if (image) image->reclaimed = true;
    return book_history_backup_validate(file) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

static bool card_mounted = true;
static bool commit_fails;
static int commit_count;
static const char *loaded_device_name;
static char written_device_name[64];
static uint8_t test_loaded_system_size;
static uint8_t test_loaded_fast;
static uint8_t loaded_main_mode;
static bool has_main_mode;
static uint8_t loaded_hold=APP_READER_KEY_REFRESH;
static bool has_hold;
static uint8_t loaded_double=APP_READER_KEY_NONE;
static bool has_double;
static bool keys_v2;
static uint8_t loaded_weight=2;
static bool has_weight;
static uint8_t loaded_open_full=1;
static bool has_open_full;
static uint8_t loaded_fine=32;static bool has_fine;
static uint8_t loaded_aa=1;
static bool has_aa;
static uint8_t loaded_adjust=20;
static bool has_adjust;
static uint8_t loaded_keys[3];
static bool has_keys[3];
static int loaded_shelf=-1, loaded_lock=-1,loaded_home=-1;
static int loaded_shelf_titles=-1;
static bool shelf_title_write_fails;
static int loaded_wallpaper_mode=-1;
static int loaded_bookmark_mode=-1;
static const char *const portable_test_keys[] = {
    NVS_KEY_AUTO_TIME, NVS_KEY_AUTO_OTA, NVS_KEY_FRONTLIGHT_ON,
    NVS_KEY_FRONTLIGHT_BRI, NVS_KEY_FRONTLIGHT_CCT, NVS_KEY_ZONE,
};
static int loaded_portable[6] = {-1, -1, -1, -1, -1, -1};
static bool loaded_shelf_v22;
static int loaded_vertical=-1;
static uint8_t loaded_idle;static bool has_idle;
static uint8_t loaded_shutdown;static bool has_shutdown;
static int loaded_chrome_heights[2]={-1,-1};
static int loaded_chrome_visible[2]={-1,-1};
static int loaded_margin=-1,loaded_margin_l=-1,loaded_margin_r=-1,loaded_margin_t=-1,loaded_margin_b=-1;
esp_err_t board_sd_get_info(board_sd_info_t *info) { info->mounted = card_mounted; return ESP_OK; }
esp_err_t nvs_flash_init(void) { return ESP_OK; }
esp_err_t nvs_flash_erase(void) { return ESP_OK; }
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h) { (void)ns; if (mode == NVS_READWRITE) assert(flash_depth); *h = 1; return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }
static int loaded_line=-1;
static bool has_tracking,has_para;static uint8_t loaded_tracking,loaded_para;
static int loaded_extra[6]={-1,-1,-1,-1,-1,-1};
esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *value) {
    if(!strcmp(key,NVS_KEY_BOOK_LINE) && loaded_line>=0){*value=(uint8_t)loaded_line;return ESP_OK;}
    for(unsigned i=0;i<6;++i) if(!strcmp(key,s_extra_names[i]) && loaded_extra[i]>=0){*value=loaded_extra[i];return ESP_OK;}
    for (size_t i = 0; i < sizeof(loaded_portable) / sizeof(loaded_portable[0]); ++i) {
        if (!strcmp(key, portable_test_keys[i]) && loaded_portable[i] >= 0) {
            *value = (uint8_t)loaded_portable[i];
            return ESP_OK;
        }
    }
    if (!strcmp(key, NVS_KEY_SHELF_TITLES) && loaded_shelf_titles >= 0) {
        *value = (uint8_t)loaded_shelf_titles;
        return ESP_OK;
    }
    if(!strcmp(key,NVS_KEY_VERTICAL_TURN)&&loaded_vertical>=0){*value=(uint8_t)loaded_vertical;return ESP_OK;} for(unsigned i=0;i<2;++i)if(!strcmp(key,i?NVS_KEY_CHROME_FOOTER_H:NVS_KEY_CHROME_HEADER_H)&&loaded_chrome_heights[i]>=0){*value=loaded_chrome_heights[i];return ESP_OK;} for(unsigned i=0;i<2;++i)if(!strcmp(key,i?NVS_KEY_CHROME_FOOTER_VISIBLE:NVS_KEY_CHROME_HEADER_VISIBLE)&&loaded_chrome_visible[i]>=0){*value=(uint8_t)loaded_chrome_visible[i];return ESP_OK;} (void)h; if(!strcmp(key,NVS_KEY_SHUTDOWN_MODE)&&has_shutdown){*value=loaded_shutdown;return ESP_OK;} if(!strcmp(key,NVS_KEY_AUTO_LOCK)&&has_idle){*value=loaded_idle;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_PARA)&&has_para){*value=loaded_para;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_TRACK)&&has_tracking){*value=loaded_tracking;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_WEIGHT_FINE)&&has_fine){*value=loaded_fine;return ESP_OK;} if(!strcmp(key,NVS_KEY_OPEN_FULL)&&has_open_full){*value=loaded_open_full;return ESP_OK;} if(!strcmp(key,NVS_KEY_HOME_COMPONENT)&&loaded_home>=0){*value=(uint8_t)loaded_home;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_AA)&&has_aa){*value=loaded_aa;return ESP_OK;} if(!strcmp(key,NVS_KEY_READER_KEYS_V2)&&keys_v2){*value=1;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_WEIGHT)&&has_weight){*value=loaded_weight;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_INDENT_ADJUST)&&has_adjust){*value=loaded_adjust;return ESP_OK;} if(!strcmp(key,NVS_KEY_SHELF_STYLE)&&loaded_shelf>=0){*value=(uint8_t)loaded_shelf;return ESP_OK;} if(!strcmp(key,NVS_KEY_SHELF_V22)&&loaded_shelf_v22){*value=1;return ESP_OK;} if(!strcmp(key,NVS_KEY_LOCK_STYLE)&&loaded_lock>=0){*value=(uint8_t)loaded_lock;return ESP_OK;} if(!strcmp(key,NVS_KEY_HOLD_ACTION)&&has_hold){*value=loaded_hold;return ESP_OK;} if(!strcmp(key,NVS_KEY_DOUBLE_ACTION)&&has_double){*value=loaded_double;return ESP_OK;} for(unsigned i=0;i<3;++i) if(!strcmp(key,s_reader_key_names[i])&&has_keys[i]){*value=loaded_keys[i];return ESP_OK;} if (!strcmp(key, NVS_KEY_MAIN_REFRESH) && has_main_mode) { *value=loaded_main_mode;return ESP_OK; } if (!strcmp(key, NVS_KEY_WALLPAPER_MODE) && loaded_wallpaper_mode >= 0) { *value=(uint8_t)loaded_wallpaper_mode; return ESP_OK; } if (!strcmp(key, NVS_KEY_BOOKMARK_MODE) && loaded_bookmark_mode >= 0) { *value=(uint8_t)loaded_bookmark_mode; return ESP_OK; } if (!strcmp(key, "ui_fast")) { *value = test_loaded_fast; return ESP_OK; } if (!strcmp(key, NVS_KEY_SYS_SIZE) && test_loaded_system_size) { *value = test_loaded_system_size; return ESP_OK; } if(!strcmp(key,NVS_KEY_BOOK_MARGIN)&&loaded_margin>=0){*value=(uint8_t)loaded_margin;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_MARGIN_L)&&loaded_margin_l>=0){*value=(uint8_t)loaded_margin_l;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_MARGIN_R)&&loaded_margin_r>=0){*value=(uint8_t)loaded_margin_r;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_MARGIN_T)&&loaded_margin_t>=0){*value=(uint8_t)loaded_margin_t;return ESP_OK;} if(!strcmp(key,NVS_KEY_BOOK_MARGIN_B)&&loaded_margin_b>=0){*value=(uint8_t)loaded_margin_b;return ESP_OK;} return ESP_FAIL; }
esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t value) {
    if(!strcmp(key,NVS_KEY_BOOK_LINE))loaded_line=value;
    for(unsigned i=0;i<6;++i) if(!strcmp(key,s_extra_names[i])) loaded_extra[i]=value;
    for (size_t i = 0; i < sizeof(loaded_portable) / sizeof(loaded_portable[0]); ++i) {
        if (!strcmp(key, portable_test_keys[i])) {
            loaded_portable[i] = value;
            return ESP_OK;
        }
    }
    if (!strcmp(key, NVS_KEY_SHELF_TITLES)) {
        if (shelf_title_write_fails) return ESP_FAIL;
        loaded_shelf_titles = value;
        return ESP_OK;
    }
    if(!strcmp(key,NVS_KEY_VERTICAL_TURN))loaded_vertical=value; for(unsigned i=0;i<2;++i)if(!strcmp(key,i?NVS_KEY_CHROME_FOOTER_H:NVS_KEY_CHROME_HEADER_H))loaded_chrome_heights[i]=value; for(unsigned i=0;i<2;++i)if(!strcmp(key,i?NVS_KEY_CHROME_FOOTER_VISIBLE:NVS_KEY_CHROME_HEADER_VISIBLE))loaded_chrome_visible[i]=value; (void)h; if(!strcmp(key,NVS_KEY_SHUTDOWN_MODE)){loaded_shutdown=value;has_shutdown=true;} if(!strcmp(key,NVS_KEY_AUTO_LOCK)){loaded_idle=value;has_idle=true;} if(!strcmp(key,NVS_KEY_BOOK_PARA)){loaded_para=value;has_para=true;} if(!strcmp(key,NVS_KEY_BOOK_TRACK)){loaded_tracking=value;has_tracking=true;} if(!strcmp(key,NVS_KEY_BOOK_WEIGHT_FINE)){loaded_fine=value;has_fine=true;} if(!strcmp(key,NVS_KEY_OPEN_FULL)){loaded_open_full=value;has_open_full=true;} if(!strcmp(key,NVS_KEY_BOOK_AA)){loaded_aa=value;has_aa=true;} if(!strcmp(key,NVS_KEY_READER_KEYS_V2))keys_v2=value==1; if(!strcmp(key,NVS_KEY_BOOK_WEIGHT)){loaded_weight=value;has_weight=true;} if(!strcmp(key,NVS_KEY_BOOK_INDENT_ADJUST)){loaded_adjust=value;has_adjust=true;} if(!strcmp(key,NVS_KEY_SHELF_STYLE))loaded_shelf=value; if(!strcmp(key,NVS_KEY_SHELF_V22))loaded_shelf_v22=value==1; if(!strcmp(key,NVS_KEY_LOCK_STYLE))loaded_lock=value; if(!strcmp(key,NVS_KEY_HOLD_ACTION)){loaded_hold=value;has_hold=true;} if(!strcmp(key,NVS_KEY_DOUBLE_ACTION)){loaded_double=value;has_double=true;} for(unsigned i=0;i<3;++i) if(!strcmp(key,s_reader_key_names[i])){loaded_keys[i]=value;has_keys[i]=true;} if (!strcmp(key, NVS_KEY_MAIN_REFRESH)) {has_main_mode=true;loaded_main_mode=value;} if (!strcmp(key, NVS_KEY_WALLPAPER_MODE)) loaded_wallpaper_mode=value; if (!strcmp(key, NVS_KEY_BOOKMARK_MODE)) loaded_bookmark_mode=value; if (!strcmp(key, "ui_fast")) test_loaded_fast=value; return ESP_OK; }
static char loaded_book_background[288];
static bool has_book_background;
esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *value, size_t *size) {
 (void)h;
 if(!strcmp(key,NVS_KEY_BOOK_BACKGROUND)&&has_book_background) {
  size_t bytes=strlen(loaded_book_background)+1;
  if(*size<bytes)return ESP_FAIL;
  memcpy(value,loaded_book_background,bytes);*size=bytes;return ESP_OK;
 }
 if(!strcmp(key,NVS_KEY_DEVICE_NAME)&&loaded_device_name) {
  size_t bytes=strlen(loaded_device_name)+1;
  if(*size<bytes)return ESP_FAIL;
  memcpy(value,loaded_device_name,bytes);*size=bytes;return ESP_OK;
 }
 if(!strcmp(key,NVS_KEY_BOOKS_DIR)||!strcmp(key,NVS_KEY_FONTS_DIR)) {
  const char *legacy="/sdcard/legacy/custom";size_t bytes=strlen(legacy)+1;
  if(*size<bytes)return ESP_FAIL;
  memcpy(value,legacy,bytes);*size=bytes;return ESP_OK;
 }
 return ESP_FAIL;
}esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *value) {
 (void)h;
 if(!strcmp(key,NVS_KEY_BOOK_BACKGROUND)){strlcpy(loaded_book_background,value,sizeof(loaded_book_background));has_book_background=true;}
 if(!strcmp(key,NVS_KEY_DEVICE_NAME))strlcpy(written_device_name,value,sizeof(written_device_name));
 return ESP_OK;
}
/* rc92 引入的时间同步键走 u32；桩按缺省处理即可（恢复时回退 0）。/ rc92's time-sync keys use u32;
   defaulting stubs are enough (restore falls back to zero). */
static uint32_t durable_screen;
static bool has_screen, screen_pending, screen_erase_fails;
static unsigned screen_erases;
esp_err_t nvs_get_u32(nvs_handle_t h, const char *key, uint32_t *value) {
    (void)h;
    if (!strcmp(key, NVS_KEY_SCREEN_OFFSET) && has_screen) { *value = durable_screen; return ESP_OK; }
    return ESP_FAIL;
}
esp_err_t nvs_set_u32(nvs_handle_t h, const char *key, uint32_t value) {
    (void)h; (void)value;
    assert(strcmp(key, NVS_KEY_SCREEN_OFFSET));
    return ESP_OK;
}
static char durable_rotation[24];
esp_err_t nvs_erase_key(nvs_handle_t h, const char *key) {
    if (!strcmp(key, NVS_KEY_ROTATION) && !erase_text_error) durable_rotation[0] = 0;
    (void)h;
    if (omit_empty_text(key, "")) {
        assert(flash_depth); live_erased = key; return erase_text_error;
    }
    if (!strcmp(key, NVS_KEY_SCREEN_OFFSET)) {
        assert(flash_depth && has_screen);
        ++screen_erases;
        if (screen_erase_fails) return ESP_FAIL;
        screen_pending = true;
    }
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) { assert(flash_depth); (void)h; ++commit_count; return commit_fails ? ESP_FAIL : ESP_OK; }

// 新布局桩模拟提交边界，旧设置桩的行为不变。
// Model the new layout's commit boundary without changing existing settings stubs.
static char durable_tap[11], pending_tap[11];
static char durable_off[OFF_CONFIG_BYTES], pending_off[OFF_CONFIG_BYTES];
static bool off_write_fails;
static char durable_quick[APP_QUICK_ITEM_COUNT + 2], pending_quick[APP_QUICK_ITEM_COUNT + 2];
static bool quick_write_fails;
static bool tap_write_fails;
static int durable_regions = -1, pending_regions = -1;
static int durable_progress = -1, pending_progress = -1;
static int pending_chrome_visible[2] = {-1, -1};
static int chrome_write_fail_bar = -1;
static int durable_chrome = -1, pending_chrome = -1;
static int durable_styles = -1, pending_styles = -1;
static bool styles_write_fails;
static int durable_touch = -1, pending_touch = -1;
static int durable_ticket = -1, pending_ticket = -1;
static bool ticket_write_fails;
static int durable_face = -1, pending_face = -1;
static int durable_rule = -1, pending_rule = -1, durable_rule_follow = -1, pending_rule_follow = -1;
static bool face_write_fails, face_open_fails;
static int durable_up = -1, pending_up = -1;
static int loaded_network_route = -1, loaded_network_priority = -1;
static bool regions_write_fails, progress_write_fails, touch_write_fails;
static struct { char key[12]; uint8_t data[44]; size_t size; } shelf_preferences[4];
static uint8_t pending_shelf_data[44];
static int pending_shelf_slot=-1;
static bool shelf_write_fails;
static bool missing_profile, empty_profile, legacy_boot;
esp_err_t nvs_get_used_entry_count(nvs_handle_t h,size_t *n) { assert(h==1); *n=empty_profile?0:1;return ESP_OK; }
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *out,size_t *size) {
    if(h==2){assert(!strcmp(key,"state") && !out);*size=8;return legacy_boot?ESP_OK:ESP_ERR_NVS_NOT_FOUND;}
    for (int i=0;i<4;++i) if (!strcmp(shelf_preferences[i].key,key)) {
        if (!out) { *size = shelf_preferences[i].size; return ESP_OK; }
        if (*size<shelf_preferences[i].size) return ESP_FAIL;
        memcpy(out,shelf_preferences[i].data,shelf_preferences[i].size);*size=shelf_preferences[i].size;return ESP_OK;
    }
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *data,size_t size) {
    (void)h;assert(flash_depth && size==44 && strlen(key)==11 && !strncmp(key,"fd_",3));
    if (shelf_write_fails) return ESP_FAIL;
    int slot=-1;
    for (int i=0;i<4;++i) if (!strcmp(shelf_preferences[i].key,key)) slot=i;
    if (slot<0) for (int i=0;i<4;++i) if (!shelf_preferences[i].key[0]) {slot=i;break;}
    assert(slot>=0);strlcpy(shelf_preferences[slot].key,key,sizeof(shelf_preferences[slot].key));
    memcpy(pending_shelf_data,data,size);pending_shelf_slot=slot;return ESP_OK;
}

static int durable_gestures=-1, pending_gestures=-1;
static int durable_theme_bg=-1, pending_theme_bg=-1;
static int durable_setup=-1, pending_setup=-1;
static int durable_power_double_lock=-1, pending_power_double_lock=-1;
static bool power_double_lock_write_fails;
static int durable_shelf_progress=-1, pending_shelf_progress=-1;
static int durable_ink=-1, pending_ink=-1;
static int durable_guide[BOOK_GUIDE_FIELDS]={-1,-1,-1,-1,-1}, pending_guide[BOOK_GUIDE_FIELDS];
#define GUIDE_AND_ZONE_BYTES (2 * BOOK_GUIDE_FIELDS + 2)
static int durable_auto_turn=-1, pending_auto_turn=-1;
static int durable_art_fast[2]={-1,-1}, pending_art_fast[2];
static int durable_vol_rev=-1, pending_vol_rev=-1;
static int durable_land_tip=-1, pending_land_tip=-1;
esp_err_t backup_nvs_open(const char *ns, int mode, nvs_handle_t *h) {
    if (!strcmp(ns,"pico_startup")) { assert(mode==NVS_READONLY); *h=2;return ESP_OK; }
    if (missing_profile && mode==NVS_READONLY) return ESP_ERR_NVS_NOT_FOUND;
    pending_setup=pending_gestures=pending_theme_bg=pending_vol_rev=pending_land_tip=pending_power_double_lock=pending_shelf_progress=-1;
    pending_ink=-1;
    for(int i=0;i<BOOK_GUIDE_FIELDS;++i) pending_guide[i]=-1;
    pending_auto_turn=-1;
    pending_art_fast[0]=pending_art_fast[1]=-1;
    assert(!strcmp(ns, "read_pico"));
    screen_pending = false;
    pending_tap[0] = 0;
    pending_shelf_slot=-1;
    pending_off[0] = 0;
    pending_quick[0] = 0;
    pending_regions = -1;
    pending_chrome = -1;
    pending_progress = -1;
    pending_chrome_visible[0] = pending_chrome_visible[1] = -1;
    pending_styles = -1;
    pending_touch = -1;
    pending_ticket = -1;
    pending_face = -1;
    pending_rule = pending_rule_follow = -1;
    if (mode == NVS_READWRITE && face_open_fails) return ESP_FAIL;
    pending_up = -1;
    return nvs_open(ns, mode, h);
}
void backup_nvs_close(nvs_handle_t h) { pending_shelf_slot=-1; pending_off[0]=0; pending_quick[0]=0; pending_chrome=-1; pending_tap[0]=0; pending_regions = pending_progress = pending_styles = pending_touch = pending_up = pending_ticket = pending_face = pending_vol_rev = pending_land_tip = -1; pending_chrome_visible[0] = pending_chrome_visible[1] = -1; nvs_close(h); }
esp_err_t backup_nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *value) {
    for (int off=0;off<2;++off) if (!strcmp(key,off?NVS_KEY_OFF_ART_FAST:NVS_KEY_LOCK_ART_FAST)) {
        if (durable_art_fast[off]<0) return ESP_ERR_NVS_NOT_FOUND;
        *value=(uint8_t)durable_art_fast[off]; return ESP_OK;
    }
    for(int i=0;i<BOOK_GUIDE_FIELDS;++i) if(!strcmp(key,s_guide_keys[i])) {
        if(durable_guide[i]<0)return ESP_ERR_NVS_NOT_FOUND;
        *value=durable_guide[i];return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_BOOK_TEXT_INK)) { if (durable_ink<0)return ESP_ERR_NVS_NOT_FOUND; *value=durable_ink;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_AUTO_TURN)) { if (durable_auto_turn<0)return ESP_ERR_NVS_NOT_FOUND; *value=(uint8_t)durable_auto_turn;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_GESTURES)) { if (durable_gestures<0)return ESP_ERR_NVS_NOT_FOUND; *value=durable_gestures;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_THEME_BG)) { if (durable_theme_bg<0)return ESP_ERR_NVS_NOT_FOUND; *value=(uint8_t)durable_theme_bg;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_SHELF_PROGRESS)) {
        if (durable_shelf_progress<0) return ESP_ERR_NVS_NOT_FOUND;
        *value=(uint8_t)durable_shelf_progress;
        return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_POWER_DBL_LOCK)) {
        if (durable_power_double_lock<0) return ESP_ERR_NVS_NOT_FOUND;
        *value=(uint8_t)durable_power_double_lock;
        return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_VOLUME_REVERSE)) { if (durable_vol_rev<0)return ESP_ERR_NVS_NOT_FOUND; *value=(uint8_t)durable_vol_rev;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_LANDSCAPE_NOTICE)) { if (durable_land_tip<0)return ESP_ERR_NVS_NOT_FOUND; *value=(uint8_t)durable_land_tip;return ESP_OK; }
    if (!strcmp(key,"setup_state")) { if (durable_setup<0)return ESP_ERR_NVS_NOT_FOUND; *value=durable_setup;return ESP_OK; }
    if (!strcmp(key, NVS_KEY_CHROME_VISIBLE)) {
        if (durable_chrome < 0) return ESP_ERR_NVS_NOT_FOUND;
        *value = (uint8_t)durable_chrome; return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_NETWORK_ROUTE) || !strcmp(key, NVS_KEY_NETWORK_PRIORITY)) {
        const int loaded = !strcmp(key, NVS_KEY_NETWORK_ROUTE)
            ? loaded_network_route : loaded_network_priority;
        if (loaded < 0) return ESP_ERR_NVS_NOT_FOUND;
        *value = (uint8_t)loaded;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_BOOK_RULE)) { if (durable_rule < 0) return ESP_ERR_NVS_NOT_FOUND; *value = (uint8_t)durable_rule; return ESP_OK; }
    if (!strcmp(key, NVS_KEY_BOOK_RULE_TEXT)) { if (durable_rule_follow < 0) return ESP_ERR_NVS_NOT_FOUND; *value = (uint8_t)durable_rule_follow; return ESP_OK; }
    if (!strcmp(key, NVS_KEY_LOCK_FACE)) { if (durable_face < 0) return ESP_ERR_NVS_NOT_FOUND; *value = (uint8_t)durable_face; return ESP_OK; }
    if (!strcmp(key, NVS_KEY_TICKET_BACKGROUND)) {
        if (durable_ticket < 0) return ESP_ERR_NVS_NOT_FOUND;
        *value = (uint8_t)durable_ticket;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_BOOK_STYLES)) {
        if (durable_styles < 0) return ESP_ERR_NVS_NOT_FOUND;
        *value = (uint8_t)durable_styles;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_UP_ACTION)) {
        if (durable_up < 0) return ESP_ERR_NVS_NOT_FOUND;
        *value = (uint8_t)durable_up;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_TOUCH_DISABLED)) {
        if (durable_touch < 0) return ESP_ERR_NVS_NOT_FOUND;
        *value = (uint8_t)durable_touch;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_READER_PROGRESS)) {
        if (durable_progress < 0) return ESP_ERR_NVS_NOT_FOUND;
        *value = (uint8_t)durable_progress;
        return ESP_OK;
    }
    if (strcmp(key, "home_regions")) return nvs_get_u8(h, key, value);
    if (durable_regions < 0) return ESP_FAIL;
    *value = (uint8_t)durable_regions;
    return ESP_OK;
}
esp_err_t backup_nvs_set_u8(nvs_handle_t h, const char *key, uint8_t value) {
    for (int off=0;off<2;++off) if (!strcmp(key,off?NVS_KEY_OFF_ART_FAST:NVS_KEY_LOCK_ART_FAST)) {
        pending_art_fast[off]=value; return ESP_OK;
    }
    for(int i=0;i<BOOK_GUIDE_FIELDS;++i) if(!strcmp(key,s_guide_keys[i])) {pending_guide[i]=value;return ESP_OK;}
    if (!strcmp(key,NVS_KEY_BOOK_TEXT_INK)) { pending_ink=value;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_AUTO_TURN)) { pending_auto_turn=value;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_GESTURES)) { pending_gestures=value;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_THEME_BG)) { pending_theme_bg=value;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_SHELF_PROGRESS)) { pending_shelf_progress=value; return ESP_OK; }
    if (!strcmp(key,NVS_KEY_POWER_DBL_LOCK)) {
        if (power_double_lock_write_fails) return ESP_FAIL;
        pending_power_double_lock=value;
        return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_VOLUME_REVERSE)) { pending_vol_rev=value;return ESP_OK; }
    if (!strcmp(key,NVS_KEY_LANDSCAPE_NOTICE)) { pending_land_tip=value;return ESP_OK; }
    if (!strcmp(key,"setup_state")) { pending_setup=value;return ESP_OK; }
    if (!strcmp(key, NVS_KEY_CHROME_VISIBLE)) {
        if (chrome_write_fail_bar >= 0) return ESP_FAIL;
        pending_chrome = value; return ESP_OK;
    }
    for (unsigned bar = 0; bar < 2; ++bar) {
        if (!strcmp(key, bar ? NVS_KEY_CHROME_FOOTER_VISIBLE : NVS_KEY_CHROME_HEADER_VISIBLE)) {
            if (chrome_write_fail_bar == (int)bar) return ESP_FAIL;
            pending_chrome_visible[bar] = value;
            return ESP_OK;
        }
    }
    if (!strcmp(key, NVS_KEY_BOOK_RULE)) { pending_rule = value; return ESP_OK; }
    if (!strcmp(key, NVS_KEY_BOOK_RULE_TEXT)) { pending_rule_follow = value; return ESP_OK; }
    if (!strcmp(key, NVS_KEY_LOCK_FACE)) { if (face_write_fails) return ESP_FAIL; pending_face = value; return ESP_OK; }
    if (!strcmp(key, NVS_KEY_TICKET_BACKGROUND)) {
        if (ticket_write_fails) return ESP_FAIL;
        pending_ticket = value;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_BOOK_STYLES)) {
        if (styles_write_fails) return ESP_FAIL;
        pending_styles = value;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_UP_ACTION)) {
        pending_up = value;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_TOUCH_DISABLED)) {
        if (touch_write_fails) return ESP_FAIL;
        pending_touch = value;
        return ESP_OK;
    }
    if (!strcmp(key, NVS_KEY_READER_PROGRESS)) {
        if (progress_write_fails) return ESP_FAIL;
        pending_progress = value;
        return ESP_OK;
    }
    if (strcmp(key, "home_regions")) return nvs_set_u8(h, key, value);
    if (regions_write_fails) return ESP_FAIL;
    pending_regions = value;
    return ESP_OK;
}
esp_err_t backup_nvs_get_str(nvs_handle_t h,const char *key,char *out,size_t *size) {
    if (!strcmp(key, NVS_KEY_ROTATION)) {
        if (!durable_rotation[0] || *size < strlen(durable_rotation)+1) return ESP_ERR_NVS_NOT_FOUND;
        *size = strlen(durable_rotation)+1;
        memcpy(out,durable_rotation,*size);
        return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_OFF_ART)) {
        if (!durable_off[0] || *size < strlen(durable_off) + 1) return ESP_FAIL;
        *size = strlen(durable_off) + 1; memcpy(out,durable_off,*size); return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_QUICK_LAYOUT)) {
        if (!durable_quick[0] || *size < strlen(durable_quick) + 1) return ESP_FAIL;
        *size = strlen(durable_quick) + 1; memcpy(out, durable_quick, *size); return ESP_OK;
    }
    if(strcmp(key,NVS_KEY_TAP_CONFIG))return nvs_get_str(h,key,out,size);
    if(!durable_tap[0]||*size<strlen(durable_tap)+1)return ESP_FAIL;
    *size=strlen(durable_tap)+1;memcpy(out,durable_tap,*size);return ESP_OK;
}
esp_err_t backup_nvs_set_str(nvs_handle_t h,const char *key,const char *value) {
    if (!strcmp(key,NVS_KEY_ROTATION)) {
        strlcpy(durable_rotation,value,sizeof(durable_rotation));
        return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_OFF_ART)) {
        if (off_write_fails) return ESP_FAIL;
        strlcpy(pending_off,value,sizeof(pending_off)); return ESP_OK;
    }
    if (!strcmp(key,NVS_KEY_QUICK_LAYOUT)) {
        if (quick_write_fails) return ESP_FAIL;
        strlcpy(pending_quick,value,sizeof(pending_quick)); return ESP_OK;
    }
    if(strcmp(key,NVS_KEY_TAP_CONFIG))return nvs_set_str(h,key,value);
    if(tap_write_fails)return ESP_FAIL;
    strlcpy(pending_tap,value,sizeof(pending_tap));return ESP_OK;
}
esp_err_t backup_nvs_commit(nvs_handle_t h) {
    esp_err_t err = nvs_commit(h);
    for(int i=0;i<BOOK_GUIDE_FIELDS;++i) if(err==ESP_OK && pending_guide[i]>=0) durable_guide[i]=pending_guide[i];
    if (err == ESP_OK && pending_ink>=0) durable_ink=pending_ink;
    if (err == ESP_OK && pending_auto_turn>=0) durable_auto_turn=pending_auto_turn;
    if (err == ESP_OK && pending_gestures>=0) durable_gestures=pending_gestures;
    if (err == ESP_OK && pending_theme_bg>=0) durable_theme_bg=pending_theme_bg;
    if (err == ESP_OK && pending_power_double_lock>=0) durable_power_double_lock=pending_power_double_lock;
    if (err == ESP_OK && pending_shelf_progress>=0) durable_shelf_progress=pending_shelf_progress;
    for (int off=0;off<2;++off) if (err==ESP_OK&&pending_art_fast[off]>=0) durable_art_fast[off]=pending_art_fast[off];
    if (err == ESP_OK && pending_vol_rev>=0) durable_vol_rev=pending_vol_rev;
    if (err == ESP_OK && pending_land_tip>=0) durable_land_tip=pending_land_tip;
    if (err == ESP_OK && pending_setup>=0) { durable_setup=pending_setup;missing_profile=false; }
    if (err == ESP_OK && screen_pending) has_screen = false;
    if (err == ESP_OK && pending_shelf_slot>=0) {
        memcpy(shelf_preferences[pending_shelf_slot].data,pending_shelf_data,sizeof(pending_shelf_data));
        shelf_preferences[pending_shelf_slot].size=sizeof(pending_shelf_data);
    }
    if (err == ESP_OK && pending_chrome >= 0) durable_chrome = pending_chrome;
    for (unsigned bar = 0; bar < 2; ++bar)
        if (err == ESP_OK && pending_chrome_visible[bar] >= 0)
            loaded_chrome_visible[bar] = pending_chrome_visible[bar];
    if (err == ESP_OK && pending_rule >= 0) durable_rule = pending_rule;
    if (err == ESP_OK && pending_rule_follow >= 0) durable_rule_follow = pending_rule_follow;
    if (err == ESP_OK && pending_off[0]) memcpy(durable_off,pending_off,sizeof(durable_off));
    if (err == ESP_OK && pending_quick[0]) memcpy(durable_quick,pending_quick,sizeof(durable_quick));
    if (err == ESP_OK && pending_tap[0]) memcpy(durable_tap,pending_tap,sizeof(durable_tap));
    if (err == ESP_OK && pending_face >= 0) durable_face = pending_face;
    if (err == ESP_OK && pending_regions >= 0) durable_regions = pending_regions;
    if (err == ESP_OK && pending_progress >= 0) durable_progress = pending_progress;
    if (err == ESP_OK && pending_styles >= 0) durable_styles = pending_styles;
    if (err == ESP_OK && pending_touch >= 0) durable_touch = pending_touch;
    if (err == ESP_OK && pending_ticket >= 0) durable_ticket = pending_ticket;
    if (err == ESP_OK && pending_up >= 0) durable_up = pending_up;
    return err;
}

// 去掉 v24/v25/v26 才有的本地扩展块，把文件还原成上游 v20 及更早的尾部布局。
// Drop the v24/v25/v26 local extension blocks to leave an upstream v20-or-earlier tail layout.
static void strip_local_extension_blocks(FILE *f) {
    const long local_at = (long)(sizeof(settings_backup_v1_t) + 7 +
        sizeof(settings_backup_profile_t) + sizeof(settings_backup_keys_t) + sizeof(settings_backup_hold_t) +
        sizeof(settings_backup_indent_adjust_t) + sizeof(settings_backup_weight_t) + sizeof(settings_backup_wifi_t) +
        sizeof(settings_backup_background_t) + sizeof(settings_backup_home_t) + sizeof(settings_backup_background_t));
    const long local_band = (long)(sizeof(settings_backup_open_full_t) + sizeof(settings_backup_title_style_t) +
                                   sizeof(settings_backup_title_size_t) + sizeof(settings_backup_double_t) +
                                   sizeof(settings_backup_volume_t) + sizeof(settings_backup_up_t) +
                                   sizeof(settings_backup_book_fonts_t) + sizeof(settings_backup_book_vertical_t) +
                                   sizeof(settings_backup_shutdown_style_t) + sizeof(settings_backup_haptic_t) +
                                   sizeof(settings_backup_margins_t) + sizeof(settings_backup_shake_t) +
                                  sizeof(settings_backup_chrome_t) + sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_tap_t) + sizeof(settings_backup_network_t));
    assert(fseek(f, 0, SEEK_END) == 0);
    const long end = ftell(f);
    assert(end >= local_at + local_band);
    const size_t tail = (size_t)(end - local_at - local_band);
    uint8_t *bytes = malloc(tail ? tail : 1);
    assert(bytes);
    assert(fseek(f, local_at + local_band, SEEK_SET) == 0 && fread(bytes, 1, tail, f) == tail);
    assert(fseek(f, local_at, SEEK_SET) == 0 && fwrite(bytes, 1, tail, f) == tail);
    free(bytes);
    assert(fflush(f) == 0 && ftruncate(fileno(f), end - local_band) == 0);
}

// 进度条设置覆盖持久化失败、重启、默认重置和备份兼容，坏块不得触发写入。
// Cover failed persistence, reboot, reset and backup compatibility; malformed blocks must not write.
static void test_reader_progress_bar(void) {
    durable_progress = -1;
    app_settings_init();
    assert(app_settings_reader_progress_bar());
    for (unsigned on = 0; on < 2; ++on) {
        assert(app_settings_set_reader_progress_bar(on != 0));
        assert(durable_progress == (int)on);
        s_reader_progress_bar = !on;
        app_settings_init();
        assert(app_settings_reader_progress_bar() == (bool)on);
        int commits = commit_count;
        assert(app_settings_set_reader_progress_bar(on != 0) && commit_count == commits);
        for (unsigned failure = 0; failure < 3; ++failure) {
            progress_write_fails = failure == 0;
            commit_fails = failure == 1;
            flash_failure = failure == 2;
            assert(!app_settings_set_reader_progress_bar(!on));
            assert(app_settings_reader_progress_bar() == (bool)on && durable_progress == (int)on);
            assert(!flash_depth);
            progress_write_fails = commit_fails = flash_failure = false;
        }
    }
    assert(app_settings_set_reader_chrome_default());
    assert(app_settings_set_reader_progress_bar(false));
    progress_write_fails = true;
    assert(!app_settings_set_reader_chrome_default() && !app_settings_reader_progress_bar());
    progress_write_fails = false;
    assert(app_settings_set_reader_chrome_default() && app_settings_reader_progress_bar());
    for (unsigned on = 0; on < 2; ++on) {
        assert(app_settings_set_reader_progress_bar(on != 0));
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_reader_progress_bar(!on));
        assert(app_settings_backup_restore() == ESP_OK && app_settings_reader_progress_bar() == (bool)on);
        s_reader_progress_bar = !on;
        app_settings_init();
        assert(app_settings_reader_progress_bar() == (bool)on);
    }
    assert(app_settings_set_reader_progress_bar(false));
    assert(app_settings_backup_save() == ESP_OK);
    FILE *file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, -(long)(8 + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END) == 0);
    long progress_at = ftell(file);
    settings_backup_progress_bar_t valid;
    assert(fread(&valid, 1, sizeof(valid), file) == sizeof(valid) && fclose(file) == 0);
    assert(valid.on == 0 && backup_progress_bar_valid(&valid));
    assert(app_settings_set_reader_progress_bar(true));
    for (unsigned failure = 0; failure < 2; ++failure) {
        progress_write_fails = failure == 0;
        commit_fails = failure == 1;
        assert(app_settings_backup_restore() == ESP_FAIL && app_settings_reader_progress_bar());
        assert(durable_progress == 1 && !flash_depth);
        progress_write_fails = commit_fails = false;
    }
    for (unsigned corruption = 0; corruption < 2; ++corruption) {
        settings_backup_progress_bar_t bad = valid;
        if (corruption) {
            bad.on = 2;
            uint32_t hash = backup_progress_bar_checksum(&bad);
            for (unsigned i = 0; i < 4; ++i) bad.checksum[i] = (uint8_t)(hash >> (8 * i));
        } else bad.checksum[0] ^= 1;
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && fseek(file, progress_at, SEEK_SET) == 0);
        assert(fwrite(&bad, 1, sizeof(bad), file) == sizeof(bad) && fclose(file) == 0);
        int commits = commit_count;
        unsigned imports = wifi_imports, history = history_restores;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && app_settings_reader_progress_bar());
        assert(commit_count == commits && wifi_imports == imports && history_restores == history);
    }
    for (unsigned cut = 0; cut < sizeof(valid); ++cut) {
        assert(app_settings_backup_save() == ESP_OK);
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && ftruncate(fileno(file), progress_at + cut) == 0 && fclose(file) == 0);
        int commits = commit_count;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == commits);
    }
    // v33 没有显隐块，应恢复显示并保留六槽、高度和首页组件。
    // V33 has no visibility block; restore visible progress while preserving chrome and Home layout.
    assert(app_settings_set_reader_progress_bar(false));
    assert(app_settings_backup_save() == ESP_OK);
    file = fopen(BACKUP_FILE, "r+b");
    settings_backup_v1_t header;
    uint8_t extension[7];
    settings_backup_profile_t profile;
    assert(file && fread(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fread(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fread(&profile, 1, sizeof(profile), file) == sizeof(profile));
    memcpy(header.magic, "PICOSETX", 8);
    backup_seal(&header);
    uint32_t hash = backup_shutdown_checksum(&header, extension[0], extension[1], extension[2]);
    for (unsigned i = 0; i < 4; ++i) extension[3 + i] = (uint8_t)(hash >> (8 * i));
    hash = backup_profile_checksum(&header, extension[0], extension[1], extension[2], &profile);
    for (unsigned i = 0; i < 4; ++i) profile.checksum[i] = (uint8_t)(hash >> (8 * i));
    rewind(file);
    assert(fwrite(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fwrite(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fwrite(&profile, 1, sizeof(profile), file) == sizeof(profile));
    assert(fseek(file, progress_at, SEEK_SET) == 0 && fwrite("RPHIST1", 1, 8, file) == 8);
    assert(fflush(file) == 0 && ftruncate(fileno(file), progress_at + 8) == 0 && fclose(file) == 0);
    assert(app_settings_backup_restore() == ESP_OK && app_settings_reader_progress_bar());
    app_settings_init();
    assert(app_settings_reader_progress_bar());
}

// 城市、自定义时区与旧备份的本机保留策略。/ City, custom offset and legacy restore policy.
static void test_zone(void) {
    app_settings_init();
    assert(device_zone_current() == ZONE_BEIJING && !app_settings_set_zone(99));
    assert(app_settings_set_zone(16));
    app_settings_init();
    assert(device_zone_current() == 16);
    commit_fails = true;
    assert(!app_settings_set_zone(8) && device_zone_current() == 16);
    commit_fails = false;
    assert(app_settings_set_zone(ZONE_FIXED + 71));
    assert((app_settings_backup_save)() == ESP_OK);
    assert(app_settings_set_zone(3));
    FILE *file = fopen(BACKUP_FILE, "r+b");
    assert(file && !fseek(file, journal_offset - 2, SEEK_SET));
    assert(fputc(99, file) == 99 && fputc(156, file) == 156 && !fclose(file));
    int before = commit_count;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == before);
    assert(device_zone_current() == 3);
    file = fopen(BACKUP_FILE, "r+b");
    const uint8_t id = ZONE_FIXED + 71;
    assert(file && !fseek(file, journal_offset - 2, SEEK_SET));
    assert(fputc(id, file) == id && fputc(255-id, file) == 255-id && !fclose(file));
    assert(app_settings_backup_restore() == ESP_OK && device_zone_current() == id);
    app_settings_init();
    assert(device_zone_current() == id);
    assert(app_settings_backup_save() == ESP_OK && app_settings_set_zone(8));
    assert(app_settings_backup_restore() == ESP_OK && device_zone_current() == 8);
    assert(app_settings_set_zone(ZONE_BEIJING));
    puts("PASS: time zone reboot, failed commit, v67 validation, roundtrip and legacy restore");
}

static void test_guide_levels(void) {
    const book_guide_t defaults=BOOK_GUIDE_DEFAULT, custom={{4,1,0,3,4}};
    durable_guide[0]=255;
    app_settings_init();
    assert(!memcmp(s_guide.level,defaults.level,BOOK_GUIDE_FIELDS));
    assert(!app_settings_set_guide_level(BOOK_GUIDE_FIELDS,0));
    assert(!app_settings_set_guide_level(BOOK_GUIDE_INK,5));
    commit_fails=true;
    assert(!app_settings_set_guide_level(BOOK_GUIDE_INK,4) && app_settings_guide_levels().level[0]==3);
    commit_fails=false;
    for(int i=0;i<BOOK_GUIDE_FIELDS;++i) assert(app_settings_set_guide_level(i,custom.level[i]));
    app_settings_init();
    assert(!memcmp(s_guide.level,custom.level,BOOK_GUIDE_FIELDS));
    assert((app_settings_backup_save)()==ESP_OK);
    for(int i=0;i<BOOK_GUIDE_FIELDS;++i) assert(app_settings_set_guide_level(i,defaults.level[i]));
    FILE *file=fopen(BACKUP_FILE,"r+b");
    const long pos=journal_offset-GUIDE_AND_ZONE_BYTES;
    assert(file&&pos>0&&!fseek(file,pos,SEEK_SET)&&fputc(5,file)==5&&fputc(250,file)==250&&!fclose(file));
    int commits=commit_count;
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commit_count==commits);
    file=fopen(BACKUP_FILE,"r+b");
    assert(file&&!fseek(file,pos,SEEK_SET)&&fputc(4,file)==4&&fputc(251,file)==251&&!fclose(file));
    assert(app_settings_backup_restore()==ESP_OK);
    app_settings_init();
    assert(!memcmp(s_guide.level,custom.level,BOOK_GUIDE_FIELDS));
    assert(app_settings_backup_save()==ESP_OK && app_settings_set_guide_level(BOOK_GUIDE_DOT_SIZE,1));
    assert(app_settings_backup_restore()==ESP_OK && app_settings_guide_levels().level[BOOK_GUIDE_DOT_SIZE]==1);
    for(int i=0;i<BOOK_GUIDE_FIELDS;++i) durable_guide[i]=-1;
    app_settings_init();
    puts("PASS: reading guide defaults, NVS, v65 levels, corrupt range and legacy restore");
}

static void test_book_text_ink(void) {
    durable_ink=-1;app_settings_init();assert(app_settings_book_text_ink());
    commit_fails=true;assert(!app_settings_set_book_text_ink(false)&&app_settings_book_text_ink());commit_fails=false;
    assert(app_settings_set_book_text_ink(false));app_settings_init();assert(!app_settings_book_text_ink());
    assert((app_settings_backup_save)()==ESP_OK && app_settings_set_book_text_ink(true));
    FILE *file=fopen(BACKUP_FILE,"r+b");const long pos=journal_offset-GUIDE_AND_ZONE_BYTES-5;
    assert(file&&pos>0&&!fseek(file,pos,SEEK_SET)&&fputc(0,file)==0&&!fclose(file));
    int commits=commit_count;
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commit_count==commits && app_settings_book_text_ink());
    file=fopen(BACKUP_FILE,"r+b");
    assert(file&&!fseek(file,pos,SEEK_SET)&&fputc(255,file)==255&&!fclose(file));
    assert(app_settings_backup_restore()==ESP_OK && !app_settings_book_text_ink() && durable_ink==0);
    assert(app_settings_backup_save()==ESP_OK && app_settings_set_book_text_ink(true));
    assert(app_settings_backup_restore()==ESP_OK && app_settings_book_text_ink());
    puts("PASS: text ink defaults, failed save, v62 restore, corruption rejection and legacy preservation");
}

static void test_reader_auto_turn_and_swipe(void) {
    durable_auto_turn=-1;app_settings_init();
    assert(app_settings_reader_auto_turn_sec()==APP_READER_AUTO_TURN_DEFAULT_SEC);
    const uint8_t invalid[]={0,1,4,6,12,25,31,60,255};
    for (unsigned i=0;i<sizeof(invalid);++i)
        assert(!app_settings_set_reader_auto_turn_sec(invalid[i]) &&
               app_settings_reader_auto_turn_sec()==APP_READER_AUTO_TURN_DEFAULT_SEC);
    commit_fails=true;
    assert(!app_settings_set_reader_auto_turn_sec(20) &&
           app_settings_reader_auto_turn_sec()==APP_READER_AUTO_TURN_DEFAULT_SEC);
    commit_fails=false;
    const uint8_t valid[]={5,10,15,20,30};
    for (unsigned i=0;i<sizeof(valid);++i) {
        assert(app_settings_set_reader_auto_turn_sec(valid[i]));
        app_settings_init();
        assert(app_settings_reader_auto_turn_sec()==valid[i]);
    }
    assert(app_settings_set_reader_auto_turn_sec(15));
    assert(app_settings_set_reader_tap_config(APP_READER_TAP_SWIPE,s_reader_tap_defaults));
    app_settings_init();
    assert(app_settings_reader_tap_mode()==APP_READER_TAP_SWIPE && !app_settings_reader_vertical_turn());
    assert((app_settings_backup_save)()==ESP_OK);
    assert(app_settings_set_reader_auto_turn_sec(30));
    assert(app_settings_set_reader_tap_config(APP_READER_TAP_HORIZONTAL,s_reader_tap_defaults));
    FILE *file=fopen(BACKUP_FILE,"r+b");const long pos=journal_offset-GUIDE_AND_ZONE_BYTES-3;
    assert(file&&pos>0&&!fseek(file,pos,SEEK_SET)&&fputc(0,file)==0&&!fclose(file));
    int commits=commit_count;
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commit_count==commits &&
           app_settings_reader_auto_turn_sec()==30);
    file=fopen(BACKUP_FILE,"r+b");
    assert(file&&!fseek(file,pos,SEEK_SET)&&fputc((uint8_t)~15u,file)==(int)(uint8_t)~15u&&!fclose(file));
    assert(app_settings_backup_restore()==ESP_OK && app_settings_reader_auto_turn_sec()==15 &&
           durable_auto_turn==15 && app_settings_reader_tap_mode()==APP_READER_TAP_SWIPE);
    // v64: 最近阅读卡片样式（书刊/画廊/叠层）往返与校验失败拦截 / v64: recent-reading style round-trip and corruption rejection.
    assert(app_home_set_reading_style(APP_HOME_READING_STYLE_LAYERED));
    assert((app_settings_backup_save)()==ESP_OK);
    assert(app_home_set_reading_style(APP_HOME_READING_STYLE_SIMPLE));
    file=fopen(BACKUP_FILE,"r+b");const long rpos=journal_offset-GUIDE_AND_ZONE_BYTES-1;
    assert(file&&rpos>0&&!fseek(file,rpos,SEEK_SET)&&fputc(0,file)==0&&!fclose(file));
    commits=commit_count;
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commit_count==commits &&
           app_home_reading_style()==APP_HOME_READING_STYLE_SIMPLE);
    file=fopen(BACKUP_FILE,"r+b");
    assert(file&&!fseek(file,rpos,SEEK_SET)&&fputc((uint8_t)~2u,file)==(int)(uint8_t)~2u&&!fclose(file));
    assert(app_settings_backup_restore()==ESP_OK && app_home_reading_style()==APP_HOME_READING_STYLE_LAYERED);
    assert(app_home_set_reading_style(APP_HOME_READING_STYLE_SIMPLE));
    assert(app_settings_set_reader_tap_config(APP_READER_TAP_HORIZONTAL,s_reader_tap_defaults));
    assert(app_settings_set_reader_auto_turn_sec(APP_READER_AUTO_TURN_DEFAULT_SEC));
    puts("PASS: auto-turn interval validation, persistence, v63/v64 backup/corruption checks and swipe-only tap mode round-trip");
}

static void test_book_styles(void) {
    durable_styles = -1; s_book_styles = false;
    app_settings_init();
    assert(app_settings_book_styles());
    for (int on = 0; on < 2; ++on) {
        assert(app_settings_set_book_styles(on != 0));
        assert(durable_styles == on && !flash_depth);
        s_book_styles = !on;
        app_settings_init();
        assert(app_settings_book_styles() == (bool)on);
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_book_styles(!on));
        assert(app_settings_backup_restore() == ESP_OK && app_settings_book_styles() == (bool)on);
    }
    for (int failure = 0; failure < 3; ++failure) {
        assert(app_settings_set_book_styles(true));
        styles_write_fails = failure == 0;
        commit_fails = failure == 1;
        flash_failure = failure == 2;
        int commits = commit_count;
        assert(!app_settings_set_book_styles(false) && app_settings_book_styles());
        assert(durable_styles == 1 && !flash_depth);
        assert(commit_count == commits + (failure == 1));
        styles_write_fails = commit_fails = flash_failure = false;
    }
    assert(app_settings_set_book_styles(false));
    assert(app_settings_backup_save() == ESP_OK);
    FILE *file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, -(long)(8 + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END) == 0);
    long styles_at = ftell(file);
    settings_backup_book_styles_t valid;
    assert(fread(&valid, 1, sizeof(valid), file) == sizeof(valid) && !fclose(file));
    assert(!valid.on && backup_book_styles_valid(&valid));
    assert(app_settings_set_book_styles(true));
    for (int failure = 0; failure < 2; ++failure) {
        styles_write_fails = failure == 0;
        commit_fails = failure == 1;
        unsigned imports = wifi_imports, history = history_restores;
        assert(app_settings_backup_restore() == ESP_FAIL && app_settings_book_styles());
        assert(durable_styles == 1 && !flash_depth && wifi_imports == imports && history_restores == history);
        styles_write_fails = commit_fails = false;
    }
    for (int corruption = 0; corruption < 2; ++corruption) {
        settings_backup_book_styles_t bad = valid;
        if (corruption) {
            bad.on = 2;
            uint32_t hash = backup_book_styles_checksum(&bad);
            for (unsigned i = 0; i < 4; ++i) bad.checksum[i] = (uint8_t)(hash >> (8 * i));
        } else bad.checksum[0] ^= 1;
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && !fseek(file, styles_at, SEEK_SET));
        assert(fwrite(&bad, 1, sizeof(bad), file) == sizeof(bad) && !fclose(file));
        int commits = commit_count;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && app_settings_book_styles());
        assert(commit_count == commits);
    }
    for (unsigned cut = 0; cut < sizeof(valid); ++cut) {
        assert(app_settings_backup_save() == ESP_OK);
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && !ftruncate(fileno(file), styles_at + cut) && !fclose(file));
        int commits = commit_count;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == commits);
    }
    // v34 不含样式块，恢复开启，同时保留原进度条设置。
    // V34 lacks the style block: restore enabled styles while retaining progress visibility.
    assert(app_settings_set_book_styles(false));
    assert(app_settings_set_reader_progress_bar(false));
    assert(app_settings_backup_save() == ESP_OK);
    file = fopen(BACKUP_FILE, "r+b");
    settings_backup_v1_t header; uint8_t extension[7]; settings_backup_profile_t profile;
    assert(file && fread(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fread(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fread(&profile, 1, sizeof(profile), file) == sizeof(profile));
    memcpy(header.magic, "PICOSETY", 8); backup_seal(&header);
    uint32_t hash = backup_shutdown_checksum(&header, extension[0], extension[1], extension[2]);
    for (unsigned i = 0; i < 4; ++i) extension[3 + i] = (uint8_t)(hash >> (8 * i));
    hash = backup_profile_checksum(&header, extension[0], extension[1], extension[2], &profile);
    for (unsigned i = 0; i < 4; ++i) profile.checksum[i] = (uint8_t)(hash >> (8 * i));
    rewind(file);
    assert(fwrite(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fwrite(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fwrite(&profile, 1, sizeof(profile), file) == sizeof(profile));
    assert(!fseek(file, styles_at, SEEK_SET) && fwrite("RPHIST1", 1, 8, file) == 8);
    assert(!fflush(file) && !ftruncate(fileno(file), styles_at + 8) && !fclose(file));
    assert(app_settings_backup_restore() == ESP_OK && app_settings_book_styles());
    assert(!app_settings_reader_progress_bar());
    app_settings_init(); assert(app_settings_book_styles());
}

static void test_home_regions_backup(void) {
    // 天气组件退役后旧开关不再写入天气槽；导出默认下槽留白，旧编码仍可恢复并按留白显示。
    // The retired weather switch no longer seeds the bottom slot; legacy codes still restore and display as Empty.
    s_loaded = false;
    durable_regions = -1;
    weather_view.enabled = true;
    assert(app_settings_backup_save() == ESP_OK);
    assert(app_home_components_value() == 0x18);
    unsigned valid_count = 0;
    for (unsigned value = 0; value < 256; ++value) {
        if (!app_home_components_value_valid((uint8_t)value)) continue;
        ++valid_count;
        app_home_components_apply((uint8_t)value);
        assert(app_settings_backup_save() == ESP_OK);
        app_home_components_apply(0x1a);
        durable_regions = 0x1a;
        int commits = commit_count;
        assert(app_settings_backup_restore() == ESP_OK);
        assert(commit_count == commits + 1 && durable_regions == (int)value);
        assert(app_home_components_value() == value);
        s_loaded = false;
        app_home_components_init(false);
        assert(app_home_components_value() == value);
    }
    assert(valid_count == 84);

    app_home_components_apply(0x11);
    assert(app_settings_backup_save() == ESP_OK);
    FILE *file = fopen(BACKUP_FILE, "rb");
    assert(file && fseek(file, -(long)(8 + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END) == 0);
    long regions_at = ftell(file);
    settings_backup_home_regions_t valid;
    assert(fread(&valid, 1, sizeof(valid), file) == sizeof(valid) && fclose(file) == 0);
    assert(valid.value == 0x11 && backup_home_regions_valid(&valid));
    app_home_components_apply(0x1a);
    durable_regions = 0x1a;
    // 校验和正确也不能接受未知版本、越界枚举或重复实际组件。
    // A sealed checksum must not admit unknown schemas, invalid enums or duplicate real widgets.
    for (unsigned value = 0; value < 256; ++value) {
        if (app_home_components_value_valid((uint8_t)value)) continue;
        settings_backup_home_regions_t bad = {.value = (uint8_t)value};
        uint32_t hash = backup_home_regions_checksum(&bad);
        for (unsigned i = 0; i < 4; ++i) bad.checksum[i] = (uint8_t)(hash >> (8 * i));
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && fseek(file, regions_at, SEEK_SET) == 0);
        assert(fwrite(&bad, 1, sizeof(bad), file) == sizeof(bad) && fclose(file) == 0);
        int commits = commit_count;
        unsigned imports = wifi_imports, history = history_restores;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE);
        assert(commit_count == commits && wifi_imports == imports && history_restores == history);
        assert(durable_regions == 0x1a && app_home_components_value() == 0x1a);
    }
    settings_backup_home_regions_t bad = valid;
    bad.checksum[0] ^= 1;
    file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, regions_at, SEEK_SET) == 0);
    assert(fwrite(&bad, 1, sizeof(bad), file) == sizeof(bad) && fclose(file) == 0);
    int commits = commit_count;
    unsigned imports = wifi_imports, history = history_restores;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE);
    assert(commit_count == commits && wifi_imports == imports && history_restores == history);
    assert(durable_regions == 0x1a && app_home_components_value() == 0x1a);

    for (unsigned cut = 0; cut < sizeof(valid); ++cut) {
        app_home_components_apply(0x11);
        assert(app_settings_backup_save() == ESP_OK);
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && ftruncate(fileno(file), regions_at + cut) == 0 && fclose(file) == 0);
        app_home_components_apply(0x1a);
        commits = commit_count;
        imports = wifi_imports; history = history_restores;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE);
        assert(commit_count == commits && wifi_imports == imports && history_restores == history);
        assert(durable_regions == 0x1a && app_home_components_value() == 0x1a);
    }

    app_home_components_apply(0x11);
    assert(app_settings_backup_save() == ESP_OK);
    app_home_components_apply(0x1a);
    for (unsigned failure = 0; failure < 3; ++failure) {
        regions_write_fails = failure == 0;
        commit_fails = failure == 1;
        flash_failure = failure == 2;
        commits = commit_count;
        imports = wifi_imports; history = history_restores;
        assert(app_settings_backup_restore() != ESP_OK);
        assert(commit_count == commits + (failure == 1) && wifi_imports == imports && history_restores == history);
        assert(durable_regions == 0x1a && app_home_components_value() == 0x1a && !flash_depth);
    }
    regions_write_fails = commit_fails = flash_failure = false;
    commits = commit_count;
    assert(app_settings_backup_restore() == ESP_OK);
    assert(commit_count == commits + 1 && durable_regions == 0x11 && app_home_components_value() == 0x11);

    // v32 只移除新块并重封旧校验；恢复不触碰当前布局及对应持久值。
    // Strip only the new block and reseal v32 checksums; restore preserves the live and durable layout.
    file = fopen(BACKUP_FILE, "r+b");
    settings_backup_v1_t header;
    uint8_t extension[7];
    settings_backup_profile_t profile;
    assert(file && fread(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fread(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fread(&profile, 1, sizeof(profile), file) == sizeof(profile));
    memcpy(header.magic, "PICOSETW", 8);
    backup_seal(&header);
    uint32_t hash = backup_shutdown_checksum(&header, extension[0], extension[1], extension[2]);
    for (unsigned i = 0; i < 4; ++i) extension[i + 3] = (uint8_t)(hash >> (8 * i));
    hash = backup_profile_checksum(&header, extension[0], extension[1], extension[2], &profile);
    for (unsigned i = 0; i < 4; ++i) profile.checksum[i] = (uint8_t)(hash >> (8 * i));
    rewind(file);
    assert(fwrite(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fwrite(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fwrite(&profile, 1, sizeof(profile), file) == sizeof(profile));
    assert(fseek(file, regions_at, SEEK_SET) == 0 && fwrite("RPHIST1", 1, 8, file) == 8);
    assert(fflush(file) == 0 && ftruncate(fileno(file), regions_at + 8) == 0 && fclose(file) == 0);
    app_home_components_apply(0x19);
    durable_regions = 0x19;
    commits = commit_count;
    assert(app_settings_backup_restore() == ESP_OK && commit_count == commits + 1);
    assert(durable_regions == 0x19 && app_home_components_value() == 0x19);
    assert(!flash_depth);
}

static void test_device_name_branding(void) {
    const struct { const char *stored; const char *expected; } cases[] = {
        {NULL, "mogo"}, {"", "mogo"}, {"Pico", "mogo"}, {"kiikoread", "mogo"},
        {"mogo", "mogo"}, {"My Reader", "My Reader"}, {"kiikoread-custom", "kiikoread-custom"}
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        loaded_device_name = cases[i].stored;
        app_settings_init();
        assert(!strcmp(app_settings_device_name(), cases[i].expected));
        if (!cases[i].stored || !cases[i].stored[0]) continue;
        loaded_device_name = NULL;
        written_device_name[0] = 0;
        strlcpy(s_device_name, cases[i].stored, sizeof(s_device_name));
        assert(app_settings_backup_save() == ESP_OK);
        strlcpy(s_device_name, "Keep current", sizeof(s_device_name));
        commit_fails = true;
        assert(app_settings_backup_restore() == ESP_FAIL);
        assert(!strcmp(app_settings_device_name(), "Keep current"));
        commit_fails = false;
        assert(app_settings_backup_restore() == ESP_OK);
        assert(!strcmp(app_settings_device_name(), cases[i].expected));
        assert(!strcmp(written_device_name, !strcmp(cases[i].expected, DEFAULT_DEVICE_NAME) ? "" : cases[i].expected));
    }
    loaded_device_name = NULL;
    app_settings_init();
    assert(!strcmp(app_settings_device_name(), "mogo"));
}

static bool set_touch_binding(unsigned slot, app_reader_key_action_t action) {
    if (slot < 3) return app_settings_set_reader_key_action(slot, action);
    if (slot == 3) return app_settings_set_reader_hold_action(action);
    if (slot == 4) return app_settings_set_reader_double_action(action);
    return app_settings_set_reader_up_action(action);
}

static void test_reader_touch_lock(void) {
    assert(app_settings_set_reader_touch_disabled(false));
    app_settings_set_reader_key_preset(1);
    assert(app_settings_set_reader_double_action(APP_READER_KEY_NONE));
    assert(app_settings_set_reader_up_action(APP_READER_KEY_NONE));
    int commits = commit_count;
    assert(!app_settings_reader_touch_toggle_bound());
    assert(!app_settings_set_reader_touch_disabled(true) && commit_count == commits);
    for (unsigned slot = 0; slot < 6; ++slot) {
        assert(set_touch_binding(slot, APP_READER_KEY_TOUCH));
        assert(app_settings_reader_touch_toggle_bound());
        for (unsigned failure = 0; failure < 3; ++failure) {
            touch_write_fails = failure == 0;
            commit_fails = failure == 1;
            flash_failure = failure == 2;
            assert(!app_settings_set_reader_touch_disabled(true) && !app_settings_reader_touch_disabled());
            assert(!flash_depth);
        }
        touch_write_fails = commit_fails = flash_failure = false;
        assert(app_settings_set_reader_touch_disabled(true) && durable_touch == 1);
        commits = commit_count;
        assert(!set_touch_binding(slot, APP_READER_KEY_NEXT) && commit_count == commits);
        app_settings_set_reader_key_preset(2);
        assert(app_settings_reader_touch_toggle_bound());
        unsigned alternate = (slot + 1) % 6;
        assert(set_touch_binding(alternate, APP_READER_KEY_TOUCH));
        assert(set_touch_binding(slot, APP_READER_KEY_NEXT));
        assert(!set_touch_binding(alternate, APP_READER_KEY_NEXT));
        assert(app_settings_set_reader_touch_disabled(false) && durable_touch == 0);
        assert(set_touch_binding(alternate, APP_READER_KEY_NEXT));
        app_settings_set_reader_key_preset(1);
        assert(app_settings_set_reader_double_action(APP_READER_KEY_NONE));
        assert(app_settings_set_reader_up_action(APP_READER_KEY_NONE));
    }
    // 每个可绑定位置均跨重启和备份保留；坏配置缺少恢复绑定时自动恢复触摸。
    // Every binding survives restart/backup; malformed preferences without a recovery binding restore touch.
    for (unsigned slot = 0; slot < 6; ++slot) {
        assert(set_touch_binding(slot, APP_READER_KEY_TOUCH));
        assert(app_settings_set_reader_touch_disabled(true));
        // 清空运行时映射，模拟断电后只从NVS恢复，不能依靠上次RAM值。
        // Reset runtime mappings so cold-boot recovery depends on NVS rather than retained RAM.
        s_reader_keys[0]=APP_READER_KEY_PREV;s_reader_keys[1]=APP_READER_KEY_TOOLS;s_reader_keys[2]=APP_READER_KEY_NEXT;
        s_reader_hold_action=APP_READER_KEY_HOME;s_reader_double_action=s_reader_up_action=APP_READER_KEY_NONE;
        app_settings_init();
        assert(app_settings_reader_touch_disabled() && app_settings_reader_touch_toggle_bound());
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_reader_touch_disabled(false));
        assert(set_touch_binding(slot, APP_READER_KEY_NONE));
        assert(app_settings_backup_restore() == ESP_OK && app_settings_reader_touch_disabled());
        assert(app_settings_set_reader_touch_disabled(false));
        assert(set_touch_binding(slot, APP_READER_KEY_NONE));
    }
    durable_touch = 1;
    app_settings_init();
    assert(!app_settings_reader_touch_disabled());
    assert(app_settings_backup_save() == ESP_OK);
    FILE *file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, -(long)(8 + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END) == 0);
    long at = ftell(file);
    settings_backup_touch_t unsafe = {.on = 1};
    uint32_t hash = backup_progress_bar_checksum(&unsafe);
    for (unsigned i = 0; i < 4; ++i) unsafe.checksum[i] = (uint8_t)(hash >> (8 * i));
    assert(fwrite(&unsafe, 1, sizeof(unsafe), file) == sizeof(unsafe) && fclose(file) == 0);
    assert(app_settings_backup_restore() == ESP_OK && !app_settings_reader_touch_disabled() && durable_touch == 0);
    for (unsigned cut = 0; cut < sizeof(unsafe); ++cut) {
        assert(app_settings_backup_save() == ESP_OK);
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && ftruncate(fileno(file), at + cut) == 0 && fclose(file) == 0);
        commits = commit_count;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == commits);
    }
    assert(app_settings_backup_save() == ESP_OK);
    file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, at, SEEK_SET) == 0);
    unsafe.checksum[0] ^= 1;
    assert(fwrite(&unsafe, 1, sizeof(unsafe), file) == sizeof(unsafe) && fclose(file) == 0);
    commits = commit_count;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == commits);
    // v36 两个开关独立保存；v35 仅有书内样式，不得被误读为禁触。
    // V36 stores the two flags independently; V35 contains only book styles and must never imply touch lock.
    for (unsigned styles = 0; styles < 2; ++styles) {
        for (unsigned locked = 0; locked < 2; ++locked) {
            assert(app_settings_set_reader_touch_disabled(false));
            assert(set_touch_binding(5, APP_READER_KEY_TOUCH));
            assert(app_settings_set_book_styles(styles != 0));
            assert(app_settings_set_reader_touch_disabled(locked != 0));
            assert(app_settings_backup_save() == ESP_OK);
            assert(app_settings_set_reader_touch_disabled(false));
            assert(app_settings_set_book_styles(styles == 0));
            assert(app_settings_backup_restore() == ESP_OK);
            assert(app_settings_book_styles() == (bool)styles && app_settings_reader_touch_disabled() == (bool)locked);
        }
        assert(app_settings_backup_save() == ESP_OK);
        file = fopen(BACKUP_FILE, "r+b");
        settings_backup_v1_t header; uint8_t extension[7]; settings_backup_profile_t profile;
        assert(file && fread(&header, 1, sizeof(header), file) == sizeof(header) && backup_version(&header) == 47);
        assert(fread(extension, 1, sizeof(extension), file) == sizeof(extension));
        assert(fread(&profile, 1, sizeof(profile), file) == sizeof(profile));
        memcpy(header.magic, "PICOSETZ", 8); backup_seal(&header);
        uint32_t legacy_hash = backup_shutdown_checksum(&header, extension[0], extension[1], extension[2]);
        for (unsigned i = 0; i < 4; ++i) extension[3 + i] = (uint8_t)(legacy_hash >> (8 * i));
        legacy_hash = backup_profile_checksum(&header, extension[0], extension[1], extension[2], &profile);
        for (unsigned i = 0; i < 4; ++i) profile.checksum[i] = (uint8_t)(legacy_hash >> (8 * i));
        rewind(file);
        assert(fwrite(&header, 1, sizeof(header), file) == sizeof(header));
        assert(fwrite(extension, 1, sizeof(extension), file) == sizeof(extension));
        assert(fwrite(&profile, 1, sizeof(profile), file) == sizeof(profile));
        assert(!fseek(file, -(long)(8 + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END));
        long history_at = ftell(file);
        assert(fwrite("RPHIST1", 1, 8, file) == 8 && !fflush(file));
        assert(!ftruncate(fileno(file), history_at + 8) && !fclose(file));
        assert(app_settings_set_book_styles(styles == 0));
        assert(app_settings_backup_restore() == ESP_OK && !app_settings_reader_touch_disabled() && durable_touch == 0);
        assert(app_settings_book_styles() == (bool)styles);
        assert(app_settings_set_reader_touch_disabled(false));
        assert(set_touch_binding(5, APP_READER_KEY_NONE));
    }
    puts("PASS: touch lock requires recovery on all six bindings; last binding/presets, NVS failures, reboot, backup and corrupt/orphaned states");
}

static void test_ticket_background(void) {
    durable_ticket = -1;
    s_ticket_background = APP_TICKET_BACKGROUND_COVER;
    app_settings_init();
    assert(app_settings_ticket_background() == APP_TICKET_BACKGROUND_TRANSPARENT);
    unsigned commits = commit_count;
    assert(!app_settings_set_ticket_background((app_ticket_background_t)-1));
    assert(!app_settings_set_ticket_background((app_ticket_background_t)2));
    assert((unsigned)commit_count == commits);
    for (unsigned failure = 0; failure < 3; ++failure) {
        ticket_write_fails = failure == 0;
        commit_fails = failure == 1;
        flash_failure = failure == 2;
        assert(!app_settings_set_ticket_background(APP_TICKET_BACKGROUND_COVER));
        assert(app_settings_ticket_background() == APP_TICKET_BACKGROUND_TRANSPARENT && durable_ticket < 0 && !flash_depth);
    }
    ticket_write_fails = commit_fails = flash_failure = false;
    for (unsigned background = 0; background < 2; ++background) {
        assert(app_settings_set_ticket_background((app_ticket_background_t)background));
        for (unsigned style = 0; style < 4; ++style) {
            app_settings_set_lock_style(style);
            s_ticket_background = (app_ticket_background_t)(1-background);
            app_settings_init();
            assert(app_settings_ticket_background() == (app_ticket_background_t)background && app_settings_lock_style() == style);
        }
        app_settings_set_lock_style(0);
        commits = commit_count;
        assert(app_settings_set_ticket_background((app_ticket_background_t)background) && (unsigned)commit_count == commits);
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_ticket_background((app_ticket_background_t)(1-background)));
        assert(app_settings_backup_restore() == ESP_OK && app_settings_ticket_background() == (app_ticket_background_t)background);
        s_ticket_background = (app_ticket_background_t)(1-background);
        app_settings_init();
        assert(app_settings_ticket_background() == (app_ticket_background_t)background);
    }
    durable_ticket = 255;
    app_settings_init();
    assert(app_settings_ticket_background() == APP_TICKET_BACKGROUND_TRANSPARENT);
    assert(app_settings_set_ticket_background(APP_TICKET_BACKGROUND_COVER));
    assert(app_settings_backup_save() == ESP_OK);
    FILE *file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, -(long)(8+sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END) == 0);
    long at = ftell(file);
    settings_backup_ticket_background_t original;
    assert(fread(&original, 1, sizeof(original), file) == sizeof(original) && fclose(file) == 0);
    for (unsigned corruption = 0; corruption < 3; ++corruption) {
        assert(app_settings_backup_save() == ESP_OK);
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && fseek(file, at, SEEK_SET) == 0);
        settings_backup_ticket_background_t bad = original;
        if (corruption == 0) bad.checksum[0] ^= 1;
        else {
            bad.on = corruption == 1 ? 2 : 255;
            uint32_t hash = backup_progress_bar_checksum(&bad);
            for (unsigned i=0; i<4; ++i) bad.checksum[i] = (uint8_t)(hash >> (8*i));
        }
        assert(fwrite(&bad, 1, sizeof(bad), file) == sizeof(bad) && fclose(file) == 0);
        commits = commit_count;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && (unsigned)commit_count == commits);
        assert(app_settings_ticket_background() == APP_TICKET_BACKGROUND_COVER && !flash_depth);
    }
    for (unsigned cut=0; cut<sizeof(original); ++cut) {
        assert(app_settings_backup_save() == ESP_OK);
        file = fopen(BACKUP_FILE, "r+b");
        assert(file && ftruncate(fileno(file), at+cut) == 0 && fclose(file) == 0);
        commits = commit_count;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && (unsigned)commit_count == commits);
    }
    // v36 没有背景尾块：恢复透明，同时保留旧版两个阅读开关。
    // V36 lacks the background tail: restore transparent while retaining its independent reader flags.
    assert(app_settings_set_book_styles(false));
    assert(app_settings_set_reader_touch_disabled(false));
    assert(app_settings_backup_save() == ESP_OK);
    file = fopen(BACKUP_FILE, "r+b");
    settings_backup_v1_t header; uint8_t extension[7]; settings_backup_profile_t profile;
    assert(file && fread(&header, 1, sizeof(header), file) == sizeof(header) && backup_version(&header) == 47);
    assert(fread(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fread(&profile, 1, sizeof(profile), file) == sizeof(profile));
    memcpy(header.magic, "PICOSETa", 8); backup_seal(&header);
    uint32_t hash = backup_shutdown_checksum(&header, extension[0], extension[1], extension[2]);
    for (unsigned i=0; i<4; ++i) extension[3+i] = (uint8_t)(hash >> (8*i));
    hash = backup_profile_checksum(&header, extension[0], extension[1], extension[2], &profile);
    for (unsigned i=0; i<4; ++i) profile.checksum[i] = (uint8_t)(hash >> (8*i));
    rewind(file);
    assert(fwrite(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fwrite(extension, 1, sizeof(extension), file) == sizeof(extension));
    assert(fwrite(&profile, 1, sizeof(profile), file) == sizeof(profile));
    assert(!fseek(file, at, SEEK_SET) && fwrite("RPHIST1", 1, 8, file) == 8 && !fflush(file));
    assert(!ftruncate(fileno(file), at+8) && !fclose(file));
    assert(app_settings_set_book_styles(true));
    assert(app_settings_backup_restore() == ESP_OK && !app_settings_book_styles() && !app_settings_reader_touch_disabled());
    assert(app_settings_ticket_background() == APP_TICKET_BACKGROUND_TRANSPARENT && durable_ticket == 0);
    puts("PASS: ticket backgrounds survive style switches, reboot and v37 backup; invalid values, write/commit/flash faults, corrupt/truncated tails and v36 migration");
}

// v40 adds the clock to the existing atomic lock-face field without new tail blocks.
static void test_clock_style(void) {
    for(unsigned calendar=0;calendar<2;++calendar){
        assert(app_settings_set_calendar_style((app_calendar_style_t)calendar));
        app_settings_set_lock_style(APP_LOCK_STYLE_CLOCK);
        assert(app_settings_lock_style()==APP_LOCK_STYLE_CLOCK&&durable_face==10+(int)calendar);
        s_lock_style=0;app_settings_init();
        assert(app_settings_lock_style()==APP_LOCK_STYLE_CLOCK&&app_settings_calendar_style()==(app_calendar_style_t)calendar);
        assert(app_settings_backup_save()==ESP_OK);
        app_settings_set_lock_style(2);assert(app_settings_backup_restore()==ESP_OK&&app_settings_lock_style()==APP_LOCK_STYLE_CLOCK);
        for(unsigned fault=0;fault<4;++fault){
            face_write_fails=fault==0;face_open_fails=fault==1;commit_fails=fault==2;flash_failure=fault==3;
            app_settings_set_lock_style(0);assert(app_settings_lock_style()==APP_LOCK_STYLE_CLOCK);
        }
        face_write_fails=face_open_fails=commit_fails=flash_failure=false;
        // Reject style 5 in old v39 even with a valid base checksum.
        settings_backup_v1_t header={0};memcpy(header.magic,"PICOSETd",8);
        FILE *f=fopen(BACKUP_FILE,"rb");assert(f&&fread(&header,1,sizeof(header),f)==sizeof(header)&&!fclose(f));
    assert(backup_version(&header)==47&&backup_valid(&header));
        memcpy(header.magic,"PICOSETd",8);backup_seal(&header);assert(!backup_valid(&header));
        header.flags[BK_LOCK]=4;backup_seal(&header);assert(backup_valid(&header));
    }
    assert(!app_settings_clock_landscape()&&!app_settings_select_lock(APP_LOCK_STYLE_CLOCK,NULL,2));
    commit_fails=true;
    assert(!app_settings_select_lock(APP_LOCK_STYLE_CLOCK,NULL,1)&&!app_settings_clock_landscape());
    commit_fails=false;
    assert(app_settings_select_lock(APP_LOCK_STYLE_CLOCK,NULL,1));
    app_settings_init();assert(app_settings_clock_landscape()&&durable_face==75);
    assert(app_settings_set_calendar_style(APP_CALENDAR_ALMANAC));
    app_settings_init();assert(app_settings_clock_landscape()&&app_settings_lock_style()==4);
    app_settings_set_lock_style(APP_LOCK_STYLE_CLOCK);
    assert((app_settings_backup_save)()==ESP_OK);
    settings_backup_v1_t clock_header;
    FILE *clock_file=fopen(BACKUP_FILE,"rb");
    assert(clock_file&&fread(&clock_header,1,sizeof(clock_header),clock_file)==sizeof(clock_header)&&!fclose(clock_file));
    assert(backup_version(&clock_header)==67&&clock_header.flags[BK_LOCK]==(APP_LOCK_STYLE_CLOCK|32));
    clock_header.magic[7]='.';backup_seal(&clock_header);assert(!backup_valid(&clock_header));
    clock_header.flags[BK_LOCK]=APP_LOCK_STYLE_CLOCK;backup_seal(&clock_header);assert(backup_valid(&clock_header));
    assert(app_settings_select_lock(APP_LOCK_STYLE_CLOCK,NULL,0));
    assert(app_settings_backup_restore()==ESP_OK&&app_settings_clock_landscape());
    app_settings_init();assert(app_settings_clock_landscape());
    assert(app_settings_backup_save()==ESP_OK&&app_settings_backup_restore()==ESP_OK&&app_settings_clock_landscape());
    assert(app_settings_select_lock(APP_LOCK_STYLE_CLOCK,NULL,0));
    unsigned commits=commit_count;app_settings_set_lock_style(APP_LOCK_STYLE_BOOK_COVER+1);app_settings_set_lock_style(255);
    assert(app_settings_lock_style()==APP_LOCK_STYLE_CLOCK&&(unsigned)commit_count==commits);
    app_settings_set_lock_style(2); // Leave legacy-format tests with a representable pre-v40 style.
    puts("PASS: v66 clock orientation, legacy preservation, calendar variant, save failures and v39/v65 rejection");
}

// 日历双字段须跨重启与备份保持一致，失败不发布半个选择。
// The two calendar fields stay coherent across reboot/backup and are not published on failure.
static void test_inline_lock_selection(void) {
    const char *old="/sdcard/pictures/old.jpg",*next="/sdcard/pictures/next.jpg";
    app_settings_set_wallpaper_path(old);app_settings_set_lock_style(1);
    for(unsigned fault=0;fault<4;++fault){
        face_write_fails=fault==0;face_open_fails=fault==1;commit_fails=fault==2;flash_failure=fault==3;
        assert(!app_settings_select_lock(1,next,0)&&!strcmp(app_settings_wallpaper_path(),old)&&app_settings_lock_style()==1);
        assert(!app_settings_select_lock(0,NULL,1)&&app_settings_lock_style()==1);
        assert(!app_settings_select_lock(4,NULL,1)&&app_settings_lock_style()==1);
        if(fault>0){app_settings_set_wallpaper_path(next);assert(!strcmp(app_settings_wallpaper_path(),old));}
    }
    face_write_fails=face_open_fails=commit_fails=flash_failure=false;
    assert(!app_settings_select_lock(1,NULL,0)&&!app_settings_select_lock(3,"/sdcard/pictures/next.gif",0));
    assert(!app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER+1,NULL,0)&&!app_settings_select_lock(4,NULL,2));
    assert(app_settings_select_lock(1,next,0)&&!strcmp(app_settings_wallpaper_path(),next));
    assert(app_settings_select_lock(1,next,APP_WALLPAPER_MODE_FIT)&&app_settings_wallpaper_mode()==APP_WALLPAPER_MODE_FIT);
    assert(loaded_wallpaper_mode==APP_WALLPAPER_MODE_FIT);
    assert(!app_settings_select_lock(1,next,2)&&app_settings_wallpaper_mode()==APP_WALLPAPER_MODE_FIT);
    assert(app_settings_select_lock(1,next,APP_WALLPAPER_MODE_CROP)&&app_settings_wallpaper_mode()==APP_WALLPAPER_MODE_CROP);
    unsigned before=commit_count;assert(app_settings_select_lock(1,next,0)&&(unsigned)commit_count==before);
    assert(app_settings_select_lock(3,"/sdcard/pictures/cover.png",0)&&app_settings_lock_style()==3);
    assert(app_settings_bookmark_mode()==APP_BOOKMARK_MODE_CROP && loaded_bookmark_mode==APP_BOOKMARK_MODE_CROP);
    assert(app_settings_select_lock(3,"/sdcard/pictures/cover.png",APP_BOOKMARK_MODE_FIT)&&
           app_settings_bookmark_mode()==APP_BOOKMARK_MODE_FIT && loaded_bookmark_mode==APP_BOOKMARK_MODE_FIT);
    assert(!app_settings_select_lock(3,"/sdcard/pictures/cover.png",2));
    app_settings_init();assert(app_settings_bookmark_mode()==APP_BOOKMARK_MODE_FIT);
    commit_fails=true;
    assert(!app_settings_set_bookmark_mode(APP_BOOKMARK_MODE_CROP)&&app_settings_bookmark_mode()==APP_BOOKMARK_MODE_FIT);
    assert(!app_settings_select_lock(3,"/sdcard/pictures/cover.png",APP_BOOKMARK_MODE_CROP)&&
           app_settings_bookmark_mode()==APP_BOOKMARK_MODE_FIT && loaded_bookmark_mode==APP_BOOKMARK_MODE_FIT);
    commit_fails=false;
    assert(app_settings_select_lock(0,NULL,1)&&app_settings_lock_style()==0&&app_settings_ticket_background()==1);
    assert(app_settings_select_lock(4,NULL,1)&&app_settings_calendar_style()==1&&app_settings_lock_style()==4);
    puts("PASS: inline lock choice publishes after save; failed open/write/commit retains style/path/options; duplicate choice skips flash");
}

static void test_calendar_style(void) {
    durable_face = -1;
    app_settings_set_lock_style(1);
    app_settings_init();
    assert(app_settings_calendar_style() == APP_CALENDAR_ALMANAC);
    unsigned commits = commit_count;
    assert(!app_settings_set_calendar_style((app_calendar_style_t)-1));
    assert(!app_settings_set_calendar_style((app_calendar_style_t)2));
    assert((unsigned)commit_count == commits);
    for (unsigned fault = 0; fault < 4; ++fault) {
        face_write_fails = fault == 0; face_open_fails = fault == 1;
        commit_fails = fault == 2; flash_failure = fault == 3;
        assert(!app_settings_set_calendar_style(APP_CALENDAR_MONTH));
        assert(app_settings_lock_style() == 1 && app_settings_calendar_style() == APP_CALENDAR_ALMANAC);
        assert(durable_face == 2 && !flash_depth);
    }
    face_write_fails = face_open_fails = commit_fails = flash_failure = false;
    for (unsigned choice=0; choice<2; ++choice) {
        assert(app_settings_set_calendar_style((app_calendar_style_t)choice));
        assert(app_settings_lock_style() == 4 && app_settings_calendar_style() == (app_calendar_style_t)choice);
        s_lock_style=0;s_calendar_style=(app_calendar_style_t)(1-choice);app_settings_init();
        assert(app_settings_lock_style() == 4 && app_settings_calendar_style() == (app_calendar_style_t)choice);
        commits=commit_count;
        assert(app_settings_set_calendar_style((app_calendar_style_t)choice) && (unsigned)commit_count==commits);
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_calendar_style((app_calendar_style_t)(1-choice)));
        commit_fails=true;assert(app_settings_backup_restore()!=ESP_OK);commit_fails=false;
        assert(app_settings_lock_style()==4 && app_settings_calendar_style()==(app_calendar_style_t)(1-choice));
        assert(app_settings_backup_restore() == ESP_OK);
        assert(app_settings_lock_style()==4 && app_settings_calendar_style()==(app_calendar_style_t)choice);
        for (unsigned style=0;style<4;++style) {app_settings_set_lock_style(style);app_settings_init();assert(app_settings_lock_style()==style&&app_settings_calendar_style()==(app_calendar_style_t)choice);}
    }
    durable_face=255;app_settings_init();assert(app_settings_calendar_style()==APP_CALENDAR_ALMANAC);
    assert(app_settings_set_calendar_style(APP_CALENDAR_MONTH));
    for(unsigned corruption=0;corruption<3;++corruption){
        assert(app_settings_backup_save()==ESP_OK);
        FILE *f=fopen(BACKUP_FILE,"r+b");assert(f&&!fseek(f,-(long)(8+sizeof(settings_backup_calendar_t)+sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))),SEEK_END));
        long at=ftell(f);settings_backup_calendar_t v;assert(fread(&v,1,sizeof(v),f)==sizeof(v));
        if(corruption==0)v.checksum[0]^=1;
        else {v.on=corruption==1?2:255;uint32_t hash=backup_progress_bar_checksum(&v);for(unsigned i=0;i<4;++i)v.checksum[i]=(uint8_t)(hash>>(8*i));}
        assert(!fseek(f,at,SEEK_SET)&&fwrite(&v,1,sizeof(v),f)==sizeof(v)&&!fclose(f));
        commits=commit_count;assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE&&(unsigned)commit_count==commits);
        assert(app_settings_lock_style()==4&&app_settings_calendar_style()==APP_CALENDAR_MONTH);
    }
    for(unsigned cut=0;cut<sizeof(settings_backup_calendar_t);++cut){
        assert(app_settings_backup_save()==ESP_OK);FILE *f=fopen(BACKUP_FILE,"r+b");assert(f&&!fseek(f,-(long)(8+sizeof(settings_backup_calendar_t)+sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))),SEEK_END));
        assert(!ftruncate(fileno(f),ftell(f)+cut)&&!fclose(f));commits=commit_count;
        assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE&&(unsigned)commit_count==commits);
    }
    // v37保留票根设置，但没有日历子样式；恢复默认老黄历，不强行启用日历。
    // V37 keeps ticket settings without a calendar variant; default to almanac without activating calendar mode.
    app_settings_set_lock_style(2);assert(app_settings_set_ticket_background(APP_TICKET_BACKGROUND_COVER));
    assert(app_settings_backup_save()==ESP_OK);
    FILE *f=fopen(BACKUP_FILE,"r+b");assert(f);settings_backup_v1_t h;uint8_t ext[7];settings_backup_profile_t profile;
    assert(fread(&h,1,sizeof(h),f)==sizeof(h)&&fread(ext,1,sizeof(ext),f)==sizeof(ext)&&fread(&profile,1,sizeof(profile),f)==sizeof(profile));
    memcpy(h.magic,"PICOSETb",8);backup_seal(&h);
    uint32_t hash=backup_shutdown_checksum(&h,ext[0],ext[1],ext[2]);for(unsigned i=0;i<4;++i)ext[3+i]=(uint8_t)(hash>>(8*i));
    hash=backup_profile_checksum(&h,ext[0],ext[1],ext[2],&profile);for(unsigned i=0;i<4;++i)profile.checksum[i]=(uint8_t)(hash>>(8*i));
    rewind(f);assert(fwrite(&h,1,sizeof(h),f)==sizeof(h)&&fwrite(ext,1,sizeof(ext),f)==sizeof(ext)&&fwrite(&profile,1,sizeof(profile),f)==sizeof(profile));
    assert(!fseek(f,-(long)(8+sizeof(settings_backup_calendar_t)+sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))),SEEK_END));long at=ftell(f);
    assert(fwrite("RPHIST1",1,8,f)==8&&!fflush(f)&&!ftruncate(fileno(f),at+8)&&!fclose(f));
    assert(app_settings_set_calendar_style(APP_CALENDAR_MONTH));
    esp_err_t result=app_settings_backup_restore();
    assert(result==ESP_OK&&app_settings_lock_style()==2&&app_settings_calendar_style()==APP_CALENDAR_ALMANAC&&app_settings_ticket_background()==APP_TICKET_BACKGROUND_COVER);
    puts("PASS: calendar atomic style/variant persistence, reboot/style switches, v38 backup, v37 migration, invalid/corrupt/truncated tails and write/commit/flash failures");
}


static void assert_tap(app_reader_tap_mode_t mode,const uint8_t actions[9]) {
    assert(app_settings_reader_tap_mode()==mode);
    assert(app_settings_reader_vertical_turn()==(mode==APP_READER_TAP_VERTICAL));
    for(unsigned i=0;i<9;++i)assert(app_settings_reader_tap_action(i)==(app_reader_key_action_t)actions[i]);
}
static void test_tap_grid(void) {
    uint8_t actions[9];
    const uint8_t order[]={APP_READER_KEY_PREV,APP_READER_KEY_NEXT,APP_READER_KEY_TOOLS,
        APP_READER_KEY_HOME,APP_READER_KEY_REFRESH,APP_READER_KEY_FRONTLIGHT,APP_READER_KEY_NONE,
        APP_READER_KEY_OPEN_TOC,APP_READER_KEY_TOGGLE_BOOKMARK};
    durable_tap[0]=0;loaded_vertical=1;app_settings_init();assert_tap(APP_READER_TAP_VERTICAL,s_reader_tap_defaults);
    loaded_vertical=0;app_settings_init();assert_tap(APP_READER_TAP_HORIZONTAL,s_reader_tap_defaults);
    for(unsigned mode=0;mode<3;++mode)for(unsigned shift=0;shift<9;++shift){
        for(unsigned i=0;i<9;++i)actions[i]=order[(i+shift)%9];
        assert(app_settings_set_reader_tap_config((app_reader_tap_mode_t)mode,actions));
        assert_tap((app_reader_tap_mode_t)mode,actions);
        s_reader_tap_mode=APP_READER_TAP_HORIZONTAL;memset(s_reader_tap_actions,0,9);app_settings_init();
        assert_tap((app_reader_tap_mode_t)mode,actions);
    }
    assert(app_settings_reader_tap_action(9)==APP_READER_KEY_NONE);
    assert(app_settings_reader_tap_action(~0u)==APP_READER_KEY_NONE);
    assert(app_settings_set_reader_tap_config(APP_READER_TAP_GRID,actions));
    assert(strchr(durable_tap, 'D') && strchr(durable_tap, 'E'));
    assert(!app_settings_set_key_binding(0,APP_KEY_SINGLE,APP_READER_KEY_OPEN_TOC));
    assert(!app_settings_set_key_binding(0,APP_KEY_SINGLE,APP_READER_KEY_TOGGLE_BOOKMARK));
    int commits=commit_count;char saved[11];memcpy(saved,durable_tap,11);
    assert(!app_settings_set_reader_tap_config((app_reader_tap_mode_t)-1,actions));
    assert(!app_settings_set_reader_tap_config((app_reader_tap_mode_t)4,actions));
    assert(!app_settings_set_reader_tap_config(APP_READER_TAP_GRID,NULL));
    for(unsigned bad=7;bad<=255;bad+=bad==7?2:246){
        uint8_t invalid[9];memcpy(invalid,actions,9);invalid[4]=(uint8_t)bad;
        assert(!app_settings_set_reader_tap_config(APP_READER_TAP_GRID,invalid));
        if(bad==255)break;
    }
    assert(commits==commit_count);
    for(unsigned fault=0;fault<4;++fault){
        tap_write_fails=fault==0;face_open_fails=fault==1;commit_fails=fault==2;flash_failure=fault==3;
        assert(!app_settings_set_reader_tap_config(APP_READER_TAP_HORIZONTAL,s_reader_tap_defaults));
        assert_tap(APP_READER_TAP_GRID,actions);assert(!memcmp(saved,durable_tap,11)&&!flash_depth);
    }
    tap_write_fails=face_open_fails=commit_fails=flash_failure=false;
    app_settings_init();assert_tap(APP_READER_TAP_GRID,actions);
    assert(app_settings_backup_save()==ESP_OK);
    assert(app_settings_set_reader_tap_config(APP_READER_TAP_HORIZONTAL,s_reader_tap_defaults));
    commit_fails=true;assert(app_settings_backup_restore()!=ESP_OK);commit_fails=false;
    assert_tap(APP_READER_TAP_HORIZONTAL,s_reader_tap_defaults);
    assert(app_settings_backup_restore()==ESP_OK);assert_tap(APP_READER_TAP_GRID,actions);
    app_settings_init();assert_tap(APP_READER_TAP_GRID,actions);
    // Range checks still reject a correctly re-sealed invalid payload before any NVS/history/WiFi writes.
    for(unsigned fault=0;fault<6;++fault){
        assert(app_settings_backup_save()==ESP_OK);FILE *f=fopen(BACKUP_FILE,"r+b");assert(f);
        assert(!fseek(f,-(long)(8+sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))),SEEK_END));long at=ftell(f);
        settings_backup_tap_t tap;assert(fread(&tap,1,sizeof(tap),f)==sizeof(tap));
        if(fault==0)tap.mode=4;
        if(fault==1)tap.actions[0]=APP_READER_KEY_LEGACY_BACK;
        if(fault==2)tap.actions[8]=APP_READER_KEY_TOUCH;
        if(fault==3)tap.actions[4]=255;
        uint32_t hash=backup_tap_checksum(&tap);for(unsigned i=0;i<4;++i)tap.checksum[i]=(uint8_t)(hash>>(8*i));
        if(fault==4)tap.checksum[3]^=0x80;
        if(fault==5)tap.actions[3]^=1;
        assert(!fseek(f,at,SEEK_SET)&&fwrite(&tap,1,sizeof(tap),f)==sizeof(tap)&&!fclose(f));
        commits=commit_count;unsigned imports=wifi_imports,restores=history_restores;
        assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
        assert(commits==commit_count&&imports==wifi_imports&&restores==history_restores);
        assert_tap(APP_READER_TAP_GRID,actions);
    }
    for(unsigned cut=0;cut<sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t));++cut){
        assert(app_settings_backup_save()==ESP_OK);FILE *f=fopen(BACKUP_FILE,"r+b");assert(f);
        assert(!fseek(f,-(long)(8+sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))),SEEK_END));
        assert(!ftruncate(fileno(f),ftell(f)+cut)&&!fclose(f));commits=commit_count;
        assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE&&commits==commit_count);
    }
    for(unsigned oldmode=0;oldmode<2;++oldmode){
        assert(app_settings_set_reader_tap_config((app_reader_tap_mode_t)oldmode,actions));
        assert(app_settings_backup_save()==ESP_OK);
        FILE *f=fopen(BACKUP_FILE,"r+b");assert(f);settings_backup_v1_t h;uint8_t ext[7];settings_backup_profile_t profile;
        assert(fread(&h,1,sizeof(h),f)==sizeof(h)&&fread(ext,1,7,f)==7&&fread(&profile,1,sizeof(profile),f)==sizeof(profile));
        memcpy(h.magic,"PICOSETc",8);backup_seal(&h);
        uint32_t hash=backup_shutdown_checksum(&h,ext[0],ext[1],ext[2]);for(unsigned i=0;i<4;++i)ext[3+i]=(uint8_t)(hash>>(8*i));
        hash=backup_profile_checksum(&h,ext[0],ext[1],ext[2],&profile);for(unsigned i=0;i<4;++i)profile.checksum[i]=(uint8_t)(hash>>(8*i));
        rewind(f);assert(fwrite(&h,1,sizeof(h),f)==sizeof(h)&&fwrite(ext,1,7,f)==7&&fwrite(&profile,1,sizeof(profile),f)==sizeof(profile));
        assert(!fseek(f,-(long)(8+sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))),SEEK_END));long at=ftell(f);
        assert(fwrite("RPHIST1",1,8,f)==8&&!fflush(f)&&!ftruncate(fileno(f),at+8)&&!fclose(f));
        assert(app_settings_set_reader_tap_config(APP_READER_TAP_GRID,actions));
        assert(app_settings_backup_restore()==ESP_OK);assert_tap((app_reader_tap_mode_t)oldmode,s_reader_tap_defaults);
        app_settings_init();assert_tap((app_reader_tap_mode_t)oldmode,s_reader_tap_defaults);
    }
    const char *bad_values[]={"2","9000000000","2000700000","2000900000","2000A00000","2000G00000","2000/00000"};
    for(unsigned i=0;i<sizeof(bad_values)/sizeof(*bad_values);++i){
        strlcpy(durable_tap,bad_values[i],11);loaded_vertical=1;app_settings_init();assert_tap(APP_READER_TAP_VERTICAL,s_reader_tap_defaults);
    }
    durable_tap[0]=0;loaded_vertical=0;app_settings_init();
    puts("PASS: nine tap cells/nine actions/three modes, reboot, atomic open/write/commit/flash faults, v39 roundtrip, invalid/checksum/truncated tails and v38 migration");
}

static void test_reading_guides(void) {
    FILE *file;
    app_settings_set_lock_style(2);
    for (unsigned style=0; style<4; ++style) for (unsigned follow=0; follow<2; ++follow) {
        app_settings_set_book_reading_line(style);
        app_settings_set_book_reading_line_follow_text(follow);
        app_settings_init();
        assert(app_settings_book_reading_line()==style && app_settings_book_reading_line_follow_text()==(bool)follow);
        assert(app_settings_backup_save()==ESP_OK);
        FILE *file=fopen(BACKUP_FILE,"rb");settings_backup_v1_t header;
        assert(file && fread(&header,1,sizeof(header),file)==sizeof(header) && !fclose(file));
        assert(backup_version(&header)==47 && header.flags[BK_READING_LINE]==(style|(follow?4:0)));
        app_settings_set_book_reading_line((style+1)%4);
        app_settings_set_book_reading_line_follow_text(!follow);
        commit_fails=true;assert(app_settings_backup_restore()==ESP_FAIL);commit_fails=false;
        assert(app_settings_book_reading_line()==(style+1)%4 && app_settings_book_reading_line_follow_text()==!follow);
        assert(app_settings_backup_restore()==ESP_OK);
        app_settings_init();
        assert(app_settings_book_reading_line()==style && app_settings_book_reading_line_follow_text()==(bool)follow);
        for(unsigned invalid=8;invalid<256;++invalid){header.flags[BK_READING_LINE]=invalid;backup_seal(&header);assert(!backup_valid(&header));}
        memcpy(header.magic,"PICOSETe",8);
        header.flags[BK_READING_LINE]=3;backup_seal(&header);assert(!backup_valid(&header));
        header.flags[BK_READING_LINE]=4;backup_seal(&header);assert(!backup_valid(&header));
    }
    // v42 carries the movable-network settings as an independently checked tail.
    app_settings_set_cellular_enabled(true);
    app_settings_set_network_route(NETWORK_ROUTE_CELLULAR);
    app_settings_set_network_auto_priority(NETWORK_AUTO_CELLULAR_FIRST);
    assert(app_settings_backup_save() == ESP_OK);
    app_settings_set_cellular_enabled(false);
    app_settings_set_network_route(NETWORK_ROUTE_WIFI);
    app_settings_set_network_auto_priority(NETWORK_AUTO_WIFI_FIRST);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_cellular_enabled() &&
           app_settings_network_route() == NETWORK_ROUTE_CELLULAR &&
           app_settings_network_auto_priority() == NETWORK_AUTO_CELLULAR_FIRST);
    file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, -(long)(8 + sizeof(settings_backup_network_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END) == 0);
    long network_at = ftell(file);
    settings_backup_network_t valid_network;
    assert(fread(&valid_network, 1, sizeof(valid_network), file) == sizeof(valid_network));
    valid_network.checksum[0] ^= 1;
    assert(fseek(file, network_at, SEEK_SET) == 0 &&
           fwrite(&valid_network, 1, sizeof(valid_network), file) == sizeof(valid_network) &&
           !fclose(file));
    int network_commits = commit_count;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == network_commits);
    assert(app_settings_backup_save() == ESP_OK);
    file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, -(long)(8 + sizeof(settings_backup_network_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END) == 0);
    network_at = ftell(file);
    assert(ftruncate(fileno(file), network_at + (long)sizeof(settings_backup_network_t) - 1) == 0 && !fclose(file));
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == network_commits);
    assert(app_settings_backup_save() == ESP_OK);
    // v40 has the same tail; reseal each header-dependent checksum and retain its full history.
    app_settings_set_book_reading_line(2);app_settings_set_book_reading_line_follow_text(false);
    assert(app_settings_backup_save()==ESP_OK);
    file=fopen(BACKUP_FILE,"r+b");settings_backup_v1_t header;uint8_t ext[7];settings_backup_profile_t profile;
    assert(file && fread(&header,1,sizeof(header),file)==sizeof(header) && fread(ext,1,7,file)==7 && fread(&profile,1,sizeof(profile),file)==sizeof(profile));
    memcpy(header.magic,"PICOSETe",8);backup_seal(&header);
    uint32_t hash=backup_shutdown_checksum(&header,ext[0],ext[1],ext[2]);for(unsigned i=0;i<4;++i)ext[i+3]=(uint8_t)(hash>>(8*i));
    hash=backup_profile_checksum(&header,ext[0],ext[1],ext[2],&profile);for(unsigned i=0;i<4;++i)profile.checksum[i]=(uint8_t)(hash>>(8*i));
    rewind(file);assert(fwrite(&header,1,sizeof(header),file)==sizeof(header) && fwrite(ext,1,7,file)==7 && fwrite(&profile,1,sizeof(profile),file)==sizeof(profile) && !fclose(file));
    file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long v40_end = ftell(file), v40_network_at = v40_end - 8 - (long)sizeof(settings_backup_network_t) - (long)(sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t));
    uint8_t v40_history[8];
    assert(v40_network_at >= 0 && fseek(file, v40_network_at + sizeof(settings_backup_network_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)), SEEK_SET) == 0 &&
           fread(v40_history, 1, sizeof(v40_history), file) == sizeof(v40_history) &&
           fseek(file, v40_network_at, SEEK_SET) == 0 &&
           fwrite(v40_history, 1, sizeof(v40_history), file) == sizeof(v40_history) &&
           fflush(file) == 0 && ftruncate(fileno(file), v40_end - (long)sizeof(settings_backup_network_t) - (long)(sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))) == 0 &&
           !fclose(file));
    app_settings_set_book_reading_line(3);app_settings_set_book_reading_line_follow_text(true);
    assert(app_settings_backup_restore()==ESP_OK);app_settings_init();
    assert(app_settings_book_reading_line()==2 && !app_settings_book_reading_line_follow_text());
    app_settings_set_book_reading_line(255);assert(app_settings_book_reading_line()==2);
    durable_rule_follow=2;app_settings_init();assert(!app_settings_book_reading_line_follow_text());
    app_settings_set_book_reading_line(0);durable_rule_follow=-1;
    puts("PASS: all guide styles/follow modes, restart, v42 backup, failed restore, invalid values and v40 migration");
}

static void assert_chrome_visibility(bool header, bool footer) {
    assert(app_settings_reader_chrome_visible(0) == header);
    assert(app_settings_reader_chrome_visible(1) == footer);
}

static bool test_reader_bars_hidden(void) {
    return !app_settings_reader_chrome_visible(0) && !app_settings_reader_chrome_visible(1);
}
static void test_set_reader_bars_hidden(bool on) {
    assert(app_settings_set_reader_chrome_visibility(!on, !on));
}
static void test_chrome_visibility(void) {
    loaded_open_full=0;has_open_full=true;
    for (unsigned bar = 0; bar < 2; ++bar) for (int value = -1; value <= 255; ++value) {
        durable_chrome=-1;
        loaded_chrome_visible[bar] = value;
        loaded_chrome_visible[1 - bar] = 0;
        app_settings_init();
        assert(app_settings_reader_chrome_visible(bar) == (value != 0));
        assert(!app_settings_reader_chrome_visible(1 - bar));
    }
    durable_chrome=-1;loaded_chrome_visible[0] = loaded_chrome_visible[1] = -1;
    app_settings_init();
    assert_chrome_visibility(true, true);
    for (unsigned mask = 0; mask < 4; ++mask) {
        const bool header = (mask & 1) != 0, footer = (mask & 2) != 0;
        assert(app_settings_set_reader_chrome_visibility(header, footer));
        app_settings_init();
        assert_chrome_visibility(header, footer);
        int commits = commit_count;
        assert(app_settings_set_reader_chrome_visibility(header, footer) && commit_count == commits);
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_reader_chrome_visibility(!header, !footer));
        commit_fails = true;
        assert(app_settings_backup_restore() == ESP_FAIL);
        commit_fails = false;
        assert_chrome_visibility(!header, !footer);
        app_settings_init();
        assert_chrome_visibility(!header, !footer);
        assert(app_settings_backup_restore() == ESP_OK);
        app_settings_init();
        assert_chrome_visibility(header, footer);
    }
    assert(app_settings_set_reader_chrome_visibility(false, true));
    for (unsigned fault = 0; fault < 5; ++fault) {
        chrome_write_fail_bar = fault < 2 ? (int)fault : -1;
        face_open_fails = fault == 2;
        commit_fails = fault == 3;
        flash_failure = fault == 4;
        assert(!app_settings_set_reader_chrome_visibility(true, false));
        assert_chrome_visibility(false, true);
        assert(durable_chrome == 2 && !flash_depth);
        assert(!app_settings_set_reader_chrome_default());
        assert_chrome_visibility(false, true);
        assert(durable_chrome == 2 && !flash_depth);
    }
    chrome_write_fail_bar = -1;
    face_open_fails = commit_fails = flash_failure = false;
    assert(app_settings_set_reader_chrome_default());
    app_settings_init();
    assert_chrome_visibility(true, true);

    for (unsigned fault = 0; fault < 4; ++fault) {
        assert(app_settings_backup_save() == ESP_OK);
        FILE *file = fopen(BACKUP_FILE, "r+b");
        assert(file && !fseek(file, -(long)(8 + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END));
        long at = ftell(file);
        settings_backup_chrome_visibility_t visibility;
        assert(fread(&visibility, 1, sizeof(visibility), file) == sizeof(visibility));
        if (fault < 2) {
            if (fault == 0) visibility.header = 2;
            else visibility.footer = 255;
            uint32_t hash = backup_chrome_visibility_checksum(&visibility);
            for (unsigned i = 0; i < 4; ++i) visibility.checksum[i] = (uint8_t)(hash >> (8 * i));
        } else if (fault == 2) visibility.checksum[0] ^= 1;
        else visibility.header ^= 1;
        assert(!fseek(file, at, SEEK_SET) &&
            fwrite(&visibility, 1, sizeof(visibility), file) == sizeof(visibility) && !fclose(file));
        int commits = commit_count;
        unsigned imports = wifi_imports, restores = history_restores;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE);
        assert(commit_count == commits && wifi_imports == imports && history_restores == restores);
        assert_chrome_visibility(true, true);
    }
    for (unsigned cut = 0; cut < sizeof(settings_backup_chrome_visibility_t); ++cut) {
        assert(app_settings_backup_save() == ESP_OK);
        FILE *file = fopen(BACKUP_FILE, "r+b");
        assert(file && !fseek(file, -(long)(8 + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END));
        assert(!ftruncate(fileno(file), ftell(file) + cut) && !fclose(file));
        int commits = commit_count;
        assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == commits);
    }

    // v42: remove only the new tail, retain networking/history, and reseal header-dependent checksums.
    assert(app_settings_set_reader_chrome_visibility(false, false));
    app_settings_set_network_route(NETWORK_ROUTE_CELLULAR);
    assert(app_settings_backup_save() == ESP_OK);
    FILE *file = fopen(BACKUP_FILE, "r+b");
    settings_backup_v1_t header;
    uint8_t ext[7], history[8];
    settings_backup_profile_t profile;
    assert(file && fread(&header, 1, sizeof(header), file) == sizeof(header) &&
        fread(ext, 1, sizeof(ext), file) == sizeof(ext) &&
        fread(&profile, 1, sizeof(profile), file) == sizeof(profile));
    assert(backup_version(&header) == 47);
    memcpy(header.magic, "PICOSETg", 8);
    backup_seal(&header);
    uint32_t hash = backup_shutdown_checksum(&header, ext[0], ext[1], ext[2]);
    for (unsigned i = 0; i < 4; ++i) ext[3 + i] = (uint8_t)(hash >> (8 * i));
    hash = backup_profile_checksum(&header, ext[0], ext[1], ext[2], &profile);
    for (unsigned i = 0; i < 4; ++i) profile.checksum[i] = (uint8_t)(hash >> (8 * i));
    rewind(file);
    assert(fwrite(&header, 1, sizeof(header), file) == sizeof(header) &&
        fwrite(ext, 1, sizeof(ext), file) == sizeof(ext) &&
        fwrite(&profile, 1, sizeof(profile), file) == sizeof(profile));
    assert(!fseek(file, -(long)sizeof(history), SEEK_END) &&
        fread(history, 1, sizeof(history), file) == sizeof(history));
    assert(!fseek(file, -(long)(sizeof(history) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))), SEEK_END));
    assert(fwrite(history, 1, sizeof(history), file) == sizeof(history) && !fflush(file));
    assert(!ftruncate(fileno(file), ftell(file)) && !fclose(file));
    app_settings_set_network_route(NETWORK_ROUTE_WIFI);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_network_route() == NETWORK_ROUTE_CELLULAR);
    app_settings_init();
    assert_chrome_visibility(true, true);
    puts("PASS: independent chrome visibility defaults, four combinations/restart, atomic failures, v44 backups, corrupt/truncated tails and v42 migration");
}

// Change only legacy fields in a real exported file and recompute its original seals.
static void rewrite_reader_legacy_backup(unsigned version, bool full, bool retired_actions) {
    FILE *file = fopen(BACKUP_FILE, "r+b");
    settings_backup_v1_t header;
    uint8_t ext[7];
    settings_backup_profile_t profile;
    assert(file && fread(&header, 1, sizeof(header), file) == sizeof(header));
    assert(fread(ext, 1, sizeof(ext), file) == sizeof(ext));
    assert(fread(&profile, 1, sizeof(profile), file) == sizeof(profile));
    header.magic[7] = version == 43 ? 'h' : 'i';
    backup_seal(&header);
    uint32_t hash = backup_shutdown_checksum(&header, ext[0], ext[1], ext[2]);
    for (unsigned i=0;i<4;++i) ext[3+i]=(uint8_t)(hash>>(8*i));
    hash = backup_profile_checksum(&header,ext[0],ext[1],ext[2],&profile);
    for (unsigned i=0;i<4;++i) profile.checksum[i]=(uint8_t)(hash>>(8*i));
    rewind(file);
    assert(fwrite(&header,1,sizeof(header),file)==sizeof(header));
    assert(fwrite(ext,1,sizeof(ext),file)==sizeof(ext));
    assert(fwrite(&profile,1,sizeof(profile),file)==sizeof(profile));
    const long keys_at=ftell(file);
    const long open_at=keys_at+sizeof(settings_backup_keys_t)+sizeof(settings_backup_hold_t)+
        sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t)+sizeof(settings_backup_wifi_t)+
        2*sizeof(settings_backup_background_t)+sizeof(settings_backup_home_t);
    settings_backup_open_full_t old={.open_full=full};
    hash=backup_open_full_checksum(&old);
    for(unsigned i=0;i<4;++i)old.checksum[i]=(uint8_t)(hash>>(8*i));
    assert(!fseek(file,open_at,SEEK_SET)&&fwrite(&old,1,sizeof(old),file)==sizeof(old));
    if(retired_actions){
        settings_backup_keys_t keys={.actions={3,3,3}};
        hash=backup_keys_checksum(&keys);
        for(unsigned i=0;i<4;++i)keys.checksum[i]=(uint8_t)(hash>>(8*i));
        assert(!fseek(file,keys_at,SEEK_SET)&&fwrite(&keys,1,sizeof(keys),file)==sizeof(keys));
        settings_backup_hold_t hold={.action=3};
        hash=backup_hold_checksum(&hold);
        for(unsigned i=0;i<4;++i)hold.checksum[i]=(uint8_t)(hash>>(8*i));
        assert(fwrite(&hold,1,sizeof(hold),file)==sizeof(hold));
        const long double_at=open_at+sizeof(old)+sizeof(settings_backup_title_style_t)+sizeof(settings_backup_title_size_t);
        settings_backup_double_t dbl={.action=3};
        hash=backup_double_checksum(&dbl);
        for(unsigned i=0;i<4;++i)dbl.checksum[i]=(uint8_t)(hash>>(8*i));
        assert(!fseek(file,double_at,SEEK_SET)&&fwrite(&dbl,1,sizeof(dbl),file)==sizeof(dbl));
        settings_backup_up_t up={.action=3};
        hash=backup_up_checksum(&up);
        for(unsigned i=0;i<4;++i)up.checksum[i]=(uint8_t)(hash>>(8*i));
        assert(!fseek(file,double_at+sizeof(dbl)+sizeof(settings_backup_volume_t),SEEK_SET));
        assert(fwrite(&up,1,sizeof(up),file)==sizeof(up));
        settings_backup_tap_t tap={.mode=APP_READER_TAP_GRID};
        for(unsigned i=0;i<9;++i)tap.actions[i]=i%2?3:APP_READER_KEY_NEXT;
        hash=backup_tap_checksum(&tap);
        for(unsigned i=0;i<4;++i)tap.checksum[i]=(uint8_t)(hash>>(8*i));
        const long end_tail=8+(sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t))+sizeof(settings_backup_network_t)+sizeof(tap);
        assert(!fseek(file,-end_tail,SEEK_END)&&fwrite(&tap,1,sizeof(tap),file)==sizeof(tap));
    }
    uint8_t history[8];
    assert(!fseek(file, -8, SEEK_END) && fread(history, 1, 8, file) == 8);
    assert(!fseek(file, -(long)(8 + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)), SEEK_END));
    assert(fwrite(history, 1, 8, file) == 8 && !fflush(file));
    assert(!ftruncate(fileno(file), ftell(file)));
    assert(!fclose(file));
}
static void test_unified_reader_migration(void) {
    // All old actual visibility combinations, including interrupted migration and stale keys.
    for(unsigned full=0;full<2;++full)for(unsigned mask=0;mask<4;++mask){
        durable_chrome=-1;loaded_open_full=full;has_open_full=true;
        loaded_chrome_visible[0]=!!(mask&1);loaded_chrome_visible[1]=!!(mask&2);
        const unsigned expected=full?0:mask;
        commit_fails=true;app_settings_init();commit_fails=false;
        assert(durable_chrome<0);assert_chrome_visibility(expected&1,expected&2);
        app_settings_init();assert(durable_chrome==(int)expected);
        const unsigned manual=mask^3;
        assert(app_settings_set_reader_chrome_visibility(manual&1,manual&2));
        loaded_open_full=!full;loaded_chrome_visible[0]=loaded_chrome_visible[1]=full;
        app_settings_init();assert_chrome_visibility(manual&1,manual&2);
    }
    // Retired IDs are normalized on NVS load; public setters cannot save them again.
    for(unsigned i=0;i<3;++i){loaded_keys[i]=3;has_keys[i]=true;}
    loaded_hold=loaded_double=3;has_hold=has_double=true;durable_up=3;
    strcpy(durable_tap,"2333333333");app_settings_init();
    for(unsigned i=0;i<3;++i)assert(app_settings_reader_key_action(i)==APP_READER_KEY_TOOLS);
    assert(app_settings_reader_hold_action()==APP_READER_KEY_TOOLS);
    assert(app_settings_reader_double_action()==APP_READER_KEY_TOOLS&&app_settings_reader_up_action()==APP_READER_KEY_TOOLS);
    uint8_t retired_tap[9];memset(retired_tap,3,sizeof(retired_tap));
    for(unsigned i=0;i<9;++i)assert(app_settings_reader_tap_action(i)==APP_READER_KEY_TOOLS);
    for(unsigned i=0;i<6;++i)assert(!app_settings_reader_key_action_allowed(i,APP_READER_KEY_LEGACY_FULLSCREEN));
    assert(!app_settings_set_reader_key_action(0,APP_READER_KEY_LEGACY_FULLSCREEN));
    assert(!app_settings_set_reader_hold_action(APP_READER_KEY_LEGACY_FULLSCREEN));
    assert(!app_settings_set_reader_double_action(APP_READER_KEY_LEGACY_FULLSCREEN));
    assert(!app_settings_set_reader_up_action(APP_READER_KEY_LEGACY_FULLSCREEN));
    assert(!app_settings_set_reader_tap_config(APP_READER_TAP_GRID,retired_tap));
    // v43 folds legacy full into visibility; v44 ignores the reserved byte, even when it is 1.
    for(unsigned version=43;version<=44;++version)for(unsigned full=0;full<2;++full)
    for(unsigned mask=0;mask<4;++mask){
        assert(app_settings_set_reader_chrome_visibility(mask&1,mask&2));
        app_settings_set_reader_statusbar(mask&1);
        assert(app_settings_backup_save()==ESP_OK);
        rewrite_reader_legacy_backup(version,full,true);
        assert(app_settings_set_reader_chrome_visibility(!(mask&1),!(mask&2)));
        assert(app_settings_backup_restore()==ESP_OK);
        const unsigned expected=version<44&&full?0:mask;
        assert_chrome_visibility(expected&1,expected&2);
        assert(app_settings_reader_statusbar()==!!(mask&1));
        for(unsigned i=0;i<3;++i)assert(app_settings_reader_key_action(i)==APP_READER_KEY_TOOLS);
        assert(app_settings_reader_hold_action()==APP_READER_KEY_TOOLS);
        assert(app_settings_reader_double_action()==APP_READER_KEY_TOOLS&&app_settings_reader_up_action()==APP_READER_KEY_TOOLS);
        for(unsigned i=0;i<9;++i)assert(app_settings_reader_tap_action(i)==(i%2?APP_READER_KEY_TOOLS:APP_READER_KEY_NEXT));
        app_settings_init();assert_chrome_visibility(expected&1,expected&2);
        assert(app_settings_backup_save()==ESP_OK&&app_settings_backup_restore()==ESP_OK);
        assert_chrome_visibility(expected&1,expected&2);
    }
    puts("PASS: one-time/failed NVS migration, stale keys, retired ID3 bindings, v43 effective visibility and v44 round trips");
}

static void test_quick_bar_layout(void) {
    const app_quick_layout_t defaults = APP_QUICK_LAYOUT_DEFAULT;
    // 10 项（含截屏）完整往返：NVS 重启 + v56 便携备份恢复；v45 旧备份自动补入隐藏截屏项。
    for (unsigned count = 0; count <= APP_QUICK_MAX_VISIBLE; ++count) {
        app_quick_layout_t custom = {.count = count};
        for (unsigned i = 0; i < APP_QUICK_ITEM_COUNT; ++i) custom.order[i] = (i + count) % APP_QUICK_ITEM_COUNT;
        assert(app_settings_set_quick_layout(&custom));
        app_settings_init(); assert(!memcmp(app_settings_quick_layout(), &custom, sizeof(custom)));
        assert(settings_backup_save_file(true) == ESP_OK);
        assert(app_settings_set_quick_layout(&defaults));
        assert(app_settings_backup_restore() == ESP_OK);
        assert(!memcmp(app_settings_quick_layout(), &custom, sizeof(custom)));
        app_settings_init(); assert(!memcmp(app_settings_quick_layout(), &custom, sizeof(custom)));
    }
    // 旧版 10 字符（9 项）NVS 布局升级自动补入隐藏的截屏项。
    strlcpy(durable_quick, "5012345678", sizeof(durable_quick));
    app_settings_init();
    assert(app_settings_quick_layout()->count == 5 && app_settings_quick_layout()->order[9] == APP_QUICK_SCREENSHOT);
    // v45 旧备份（9 项）往返自动补入隐藏的截屏项。
    {
        app_quick_layout_t legacy = {.count = 6, .order = {8, 7, 6, 5, 4, 3, 2, 1, 0, APP_QUICK_SCREENSHOT}};
        assert(app_settings_set_quick_layout(&legacy));
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_quick_layout(&defaults));
        assert(app_settings_backup_restore() == ESP_OK);
        assert(!memcmp(app_settings_quick_layout(), &legacy, sizeof(legacy)));
    }
    app_quick_layout_t previous = *app_settings_quick_layout(), changed = defaults;
    for (unsigned fault = 0; fault < 4; ++fault) {
        quick_write_fails = fault == 0; commit_fails = fault == 1;
        flash_failure = fault == 2; face_open_fails = fault == 3;
        assert(!app_settings_set_quick_layout(&changed));
        assert(!memcmp(app_settings_quick_layout(), &previous, sizeof(previous)) && !flash_depth);
        quick_write_fails = commit_fails = flash_failure = face_open_fails = false;
        app_settings_init(); assert(!memcmp(app_settings_quick_layout(), &previous, sizeof(previous)));
    }
    app_quick_layout_t bad = previous; bad.count = 9;
    int commits = commit_count; assert(!app_settings_set_quick_layout(&bad) && commit_count == commits);
    bad = previous; bad.order[1] = bad.order[0]; assert(!app_settings_set_quick_layout(&bad));
    const char *invalid[] = {"9012345678", "8012345677", "80123456x8", "short", ""};
    for (unsigned i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
        strlcpy(durable_quick,invalid[i],sizeof(durable_quick));app_settings_init();
        assert(!memcmp(app_settings_quick_layout(), &defaults, sizeof(defaults)));
    }
    for (unsigned fault = 0; fault < 3; ++fault) {
        assert(app_settings_backup_save() == ESP_OK);
        FILE *f=fopen(BACKUP_FILE,"r+b");assert(f&&!fseek(f,-(long)(8+sizeof(settings_backup_quick_v45_t)+sizeof(settings_backup_off_art_t)),SEEK_END));
        long at=ftell(f);settings_backup_quick_v45_t quick;
        assert(fread(&quick,1,sizeof(quick),f)==sizeof(quick));
        if(fault==0)quick.count=9;
        if(fault==1)quick.order[1]=quick.order[0];
        uint32_t hash=backup_quick_v45_checksum(&quick);
        for(unsigned i=0;i<4;++i)quick.checksum[i]=(uint8_t)(hash>>(8*i));
        if(fault==2)quick.checksum[0]^=1;
        assert(!fseek(f,at,SEEK_SET)&&fwrite(&quick,1,sizeof(quick),f)==sizeof(quick)&&!fclose(f));
        commits=commit_count;unsigned imports=wifi_imports,restores=history_restores;
        assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
        assert(commit_count==commits&&wifi_imports==imports&&history_restores==restores);
    }
    for(unsigned cut=0;cut<sizeof(settings_backup_quick_v45_t);++cut){
        assert(app_settings_backup_save()==ESP_OK);
        FILE *f=fopen(BACKUP_FILE,"r+b");assert(f&&!fseek(f,-(long)(8+sizeof(settings_backup_quick_v45_t)+sizeof(settings_backup_off_art_t)),SEEK_END));
        assert(!ftruncate(fileno(f),ftell(f)+cut)&&!fclose(f));
        commits=commit_count;assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE&&commit_count==commits);
    }
    assert(app_settings_backup_save()==ESP_OK);rewrite_reader_legacy_backup(44,false,false);
    changed.count=1;assert(app_settings_set_quick_layout(&changed));
    assert(app_settings_backup_restore()==ESP_OK);
    assert(!memcmp(app_settings_quick_layout(),&defaults,sizeof(defaults)));
    app_settings_init();assert(!memcmp(app_settings_quick_layout(),&defaults,sizeof(defaults)));
    puts("PASS: quick-bar selection/order survives reboot and v45 backups; invalid NVS, failed commits, corrupt/truncated tails and v44 default migration are safe");
}

// 旧键只清一次；写入失败可重试，备份恢复不得复活已撤回的偏移。
// Retire the legacy key once, retry after a failed write, and never resurrect it from a backup.
static void test_retired_screen_offset(void) {
    has_screen = true; durable_screen = UINT32_C(0x534f4000);
    assert(app_settings_backup_save() == ESP_OK);
    for (int failure = 0; failure < 4; ++failure) {
        screen_erase_fails = failure == 0; commit_fails = failure == 1;
        face_open_fails = failure == 2; flash_failure = failure == 3;
        app_settings_init(); assert(has_screen && !flash_depth);
        screen_erase_fails = commit_fails = face_open_fails = flash_failure = false;
    }
    app_settings_init(); assert(!has_screen);
    unsigned erases = screen_erases;
    assert(app_settings_backup_restore() == ESP_OK && !has_screen);
    app_settings_init(); assert(screen_erases == erases && !flash_depth);
    has_screen = true; durable_screen = UINT32_MAX;
    app_settings_init(); assert(!has_screen && screen_erases == erases + 1);
    puts("PASS: legacy screen offsets are retired, not restored from backups");
}

static void test_shutdown_wallpaper(void) {
    durable_off[0]=0;app_settings_init();
    assert(app_settings_shutdown_wallpaper()->style==APP_OFF_SYSTEM&&app_settings_shutdown_wallpaper()->show_hint==1);
    app_shutdown_wallpaper_t custom={.style=APP_OFF_CUSTOM,.fit=1,.show_hint=0,.slot=1,.image_id=0xfedcba98};
    strcpy(custom.path,"/sdcard/pictures/shutdown.png");
    unsigned lock=app_settings_lock_style();
    assert(app_settings_set_shutdown_wallpaper(&custom));app_settings_init();
    assert(!memcmp(app_settings_shutdown_wallpaper(),&custom,sizeof(custom))&&app_settings_lock_style()==lock);
    app_shutdown_wallpaper_t changed=custom;changed.style=APP_OFF_TICKET;changed.ticket_background=1;changed.calendar_style=1;
    for(unsigned fault=0;fault<3;++fault){
        flash_failure=fault==0;off_write_fails=fault==1;commit_fails=fault==2;
        assert(!app_settings_set_shutdown_wallpaper(&changed));
        flash_failure=off_write_fails=commit_fails=false;app_settings_init();
        assert(!memcmp(app_settings_shutdown_wallpaper(),&custom,sizeof(custom)));
    }
    app_shutdown_wallpaper_t invalid=custom;invalid.slot=2;assert(!app_settings_set_shutdown_wallpaper(&invalid));
    invalid=custom;invalid.fit=2;assert(!app_settings_set_shutdown_wallpaper(&invalid));
    invalid=custom;invalid.image_id=0;assert(!app_settings_set_shutdown_wallpaper(&invalid));
    invalid=custom;strcpy(invalid.path,"/flash/secret.png");assert(!app_settings_set_shutdown_wallpaper(&invalid));
    assert(app_settings_backup_save()==ESP_OK);
    assert(app_settings_set_shutdown_wallpaper(&changed));
    assert(app_settings_backup_restore()==ESP_OK);app_settings_init();
    assert(!memcmp(app_settings_shutdown_wallpaper(),&custom,sizeof(custom)));
    const unsigned modes[]={APP_OFF_TICKET,APP_OFF_COLLAGE,APP_OFF_CALENDAR};
    for(unsigned i=0;i<3;++i)for(unsigned bits=0;bits<4;++bits){
        app_shutdown_wallpaper_t generated=custom;generated.style=modes[i];
        generated.ticket_background=bits&1u;generated.calendar_style=bits>>1;
        assert(app_settings_set_shutdown_wallpaper(&generated));app_settings_init();
        assert(!memcmp(app_settings_shutdown_wallpaper(),&generated,sizeof(generated)));
        assert(app_settings_backup_save()==ESP_OK&&app_settings_set_shutdown_wallpaper(&custom));
        assert(app_settings_backup_restore()==ESP_OK);app_settings_init();
        assert(!memcmp(app_settings_shutdown_wallpaper(),&generated,sizeof(generated))&&app_settings_lock_style()==lock);
    }
    invalid=custom;invalid.style=2;assert(!app_settings_set_shutdown_wallpaper(&invalid));
    invalid=custom;invalid.ticket_background=2;assert(!app_settings_set_shutdown_wallpaper(&invalid));
    invalid=custom;invalid.calendar_style=2;assert(!app_settings_set_shutdown_wallpaper(&invalid));
    assert(app_settings_set_shutdown_wallpaper(&custom));
    // v46旧配置复用原始布局，留白迁移为默认；禁止伪装成旧版本的新值。
    // v46 retains its layout, migrates white to default and rejects new values disguised as old backups.
    for(unsigned legacy=0;legacy<4;++legacy){
        assert(app_settings_backup_save()==ESP_OK);FILE *old=fopen(BACKUP_FILE,"r+b");assert(old);
        settings_backup_v1_t h;uint8_t ext[7];settings_backup_profile_t profile;
        assert(fread(&h,1,sizeof(h),old)==sizeof(h)&&fread(ext,1,7,old)==7&&fread(&profile,1,sizeof(profile),old)==sizeof(profile));
        memcpy(h.magic,"PICOSETk",8);backup_seal(&h);
        uint32_t sum=backup_shutdown_checksum(&h,ext[0],ext[1],ext[2]);
        for(unsigned j=0;j<4;++j)ext[3+j]=(uint8_t)(sum>>(8*j));
        sum=backup_profile_checksum(&h,ext[0],ext[1],ext[2],&profile);
        for(unsigned j=0;j<4;++j)profile.checksum[j]=(uint8_t)(sum>>(8*j));
        rewind(old);assert(fwrite(&h,1,sizeof(h),old)==sizeof(h)&&fwrite(ext,1,7,old)==7&&fwrite(&profile,1,sizeof(profile),old)==sizeof(profile));
        assert(!fseek(old,-(long)(8+sizeof(settings_backup_off_art_t)),SEEK_END));long at=ftell(old);
        settings_backup_off_art_t art;assert(fread(&art,1,sizeof(art),old)==sizeof(art));
        art.encoded[0]=legacy==1?'2':legacy==2?'3':'1';art.encoded[1]=legacy==3?'7':'1';
        sum=backup_off_art_checksum(&art);for(unsigned j=0;j<4;++j)art.checksum[j]=(uint8_t)(sum>>(8*j));
        assert(!fseek(old,at,SEEK_SET)&&fwrite(&art,1,sizeof(art),old)==sizeof(art)&&!fclose(old));
        int commits=commit_count;
        if(legacy<2){assert(app_settings_backup_restore()==ESP_OK);app_settings_init();
            assert(app_settings_shutdown_wallpaper()->style==(legacy?APP_OFF_SYSTEM:APP_OFF_CUSTOM));
            assert(!strcmp(app_settings_shutdown_wallpaper()->path,custom.path));
        }else assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE&&commits==commit_count);
        assert(app_settings_set_shutdown_wallpaper(&custom));
    }
    char old_nvs[OFF_CONFIG_BYTES];off_art_encode(&custom,old_nvs);old_nvs[0]='2';
    strcpy(durable_off,old_nvs);app_settings_init();assert(app_settings_shutdown_wallpaper()->style==APP_OFF_SYSTEM);
    assert(app_settings_set_shutdown_wallpaper(&custom));
    for(unsigned fault=0;fault<3;++fault){
        assert(app_settings_backup_save()==ESP_OK);FILE *f=fopen(BACKUP_FILE,"r+b");assert(f);
        assert(!fseek(f,-(long)(8+sizeof(settings_backup_off_art_t)),SEEK_END));long at=ftell(f);
        settings_backup_off_art_t art;assert(fread(&art,1,sizeof(art),f)==sizeof(art));
        if(fault==0)art.encoded[0]='9';else if(fault==1)art.encoded[4]='x';
        uint32_t hash=backup_off_art_checksum(&art);for(unsigned i=0;i<4;++i)art.checksum[i]=(uint8_t)(hash>>(8*i));
        if(fault==2)art.checksum[0]^=1;
        assert(!fseek(f,at,SEEK_SET)&&fwrite(&art,1,sizeof(art),f)==sizeof(art)&&!fclose(f));
        int commits=commit_count;assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE&&commits==commit_count);
    }
    assert(app_settings_backup_save()==ESP_OK);FILE *f=fopen(BACKUP_FILE,"r+b");assert(f);
    settings_backup_v1_t header;assert(fread(&header,1,sizeof(header),f)==sizeof(header));
    uint8_t ext[7];settings_backup_profile_t profile;
    assert(fread(ext,1,sizeof(ext),f)==sizeof(ext)&&fread(&profile,1,sizeof(profile),f)==sizeof(profile));
    memcpy(header.magic,"PICOSETj",8);backup_seal(&header);
    uint32_t hash=backup_shutdown_checksum(&header,ext[0],ext[1],ext[2]);
    for(unsigned i=0;i<4;++i)ext[3+i]=(uint8_t)(hash>>(8*i));
    hash=backup_profile_checksum(&header,ext[0],ext[1],ext[2],&profile);
    for(unsigned i=0;i<4;++i)profile.checksum[i]=(uint8_t)(hash>>(8*i));
    rewind(f);assert(fwrite(&header,1,sizeof(header),f)==sizeof(header));
    assert(fwrite(ext,1,sizeof(ext),f)==sizeof(ext)&&fwrite(&profile,1,sizeof(profile),f)==sizeof(profile));
    char history[8];assert(!fseek(f,-8,SEEK_END)&&fread(history,1,8,f)==8);
    assert(!fseek(f,-(long)(8+sizeof(settings_backup_off_art_t)),SEEK_END));
    assert(fwrite(history,1,8,f)==8&&!fflush(f)&&!ftruncate(fileno(f),ftell(f))&&!fclose(f));
    assert(app_settings_backup_restore()==ESP_OK);app_settings_init();
    assert(app_settings_shutdown_wallpaper()->style==APP_OFF_SYSTEM&&!app_settings_shutdown_wallpaper()->path[0]);
    strcpy(durable_off,"9999ffffffff|/sdcard/bad.png");app_settings_init();assert(app_settings_shutdown_wallpaper()->style==APP_OFF_SYSTEM);
    puts("PASS: independent shutdown NVS, failed saves/reboots, v47 independent generated options, v46 migration/rejection, checked corruption and v45 migration");
}

static void test_shelf_titles(void) {
    app_settings_init();
    assert(app_settings_shelf_show_titles(APP_SHELF_STYLE_CLEAN) && !app_settings_shelf_show_titles(2));
    assert(!app_settings_set_shelf_show_titles(5, true) && !app_settings_shelf_show_titles(5));
    assert(app_settings_set_shelf_show_titles(APP_SHELF_STYLE_CLEAN, false) && loaded_shelf_titles == 0);
    assert(app_settings_set_shelf_show_titles(2, true) && loaded_shelf_titles == 2);
    assert(app_settings_set_shelf_show_titles(APP_SHELF_STYLE_CLEAN, true) && loaded_shelf_titles == 3);
    app_settings_init();
    assert(app_settings_shelf_show_titles(APP_SHELF_STYLE_CLEAN) && app_settings_shelf_show_titles(2));
    int commits = commit_count;
    assert(app_settings_set_shelf_show_titles(2, true) && commit_count == commits);
    shelf_title_write_fails = true;
    assert(!app_settings_set_shelf_show_titles(2, false) && app_settings_shelf_show_titles(2) && !flash_depth);
    shelf_title_write_fails = false;
    loaded_shelf_titles = 4;
    app_settings_init();
    assert(app_settings_shelf_show_titles(APP_SHELF_STYLE_CLEAN) && !app_settings_shelf_show_titles(2));
    loaded_shelf_titles = -1;
    puts("PASS: independent grid shelf title switches, boot, invalid values and failed writes");
}

static void test_shelf_cover_progress(void) {
    durable_shelf_progress=-1;
    app_settings_init();
    assert(app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN) && app_settings_shelf_show_cover_progress(2));
    assert(!app_settings_shelf_show_cover_progress(5) && !app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_NOTEPAD));
    int commits=commit_count;
    assert(!app_settings_set_shelf_show_cover_progress(5, true));
    assert(app_settings_set_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN, true) && commit_count==commits);
    assert(app_settings_set_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN, false) && durable_shelf_progress==2);
    assert(!app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN) && app_settings_shelf_show_cover_progress(2));
    assert(app_settings_set_shelf_show_cover_progress(2, false) && durable_shelf_progress==0);
    app_settings_init();
    assert(!app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN) && !app_settings_shelf_show_cover_progress(2));
    commit_fails=true;
    assert(!app_settings_set_shelf_show_cover_progress(2, true) && !app_settings_shelf_show_cover_progress(2));
    assert(durable_shelf_progress==0 && !flash_depth);
    commit_fails=false;
    durable_shelf_progress=4;
    app_settings_init();
    assert(app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN) && app_settings_shelf_show_cover_progress(2));
    durable_shelf_progress=-1;
    puts("PASS: independent cover progress preferences, reboot, defaults and failed commit");
}

static void test_portable_backup(void) {
    app_settings_init();
    assert(!app_settings_power_double_lock());
    durable_power_double_lock=2;
    app_settings_init();
    assert(!app_settings_power_double_lock());
    assert(app_settings_set_power_double_lock(true) && durable_power_double_lock==1);
    power_double_lock_write_fails=true;
    assert(!app_settings_set_power_double_lock(false) && app_settings_power_double_lock() && !flash_depth);
    power_double_lock_write_fails=false;
    app_settings_init();
    assert(app_settings_power_double_lock());
    for(unsigned k=0;k<4;++k) if(k!=1) for(unsigned g=1;g<3;++g) {
        assert(app_settings_key_binding(k,g)==APP_READER_KEY_NONE);
        assert(app_settings_set_key_binding(k,g,APP_READER_KEY_TOUCH));
        assert(app_settings_set_reader_touch_disabled(true));
        assert(!app_settings_set_key_binding(k,g,APP_READER_KEY_NONE));
        assert(app_settings_set_reader_touch_disabled(false));
        assert(app_settings_set_key_binding(k,g,APP_READER_KEY_NONE));
    }
    assert(!app_settings_reader_tap_action_valid(APP_READER_KEY_PREV_CHAPTER));
    assert(!app_settings_reader_tap_action_valid(APP_READER_KEY_NEXT_CHAPTER));
    assert(app_settings_set_key_binding(0,APP_KEY_HOLD,APP_READER_KEY_PREV_CHAPTER));
    assert(app_settings_set_key_binding(1,APP_KEY_DOUBLE,APP_READER_KEY_NEXT_CHAPTER));
    assert(app_settings_set_key_binding(APP_KEY_UP,APP_KEY_HOLD,APP_READER_KEY_TOUCH));
    assert(app_settings_gestures() && app_settings_gesture_width()==1);
    assert(!app_settings_reader_volume_reverse() && !app_settings_reader_landscape_notice_muted());
    commit_fails=true;
    assert(!app_settings_set_gestures(false,2) && app_settings_gestures());
    assert(!app_settings_set_reader_volume_reverse(true) && !app_settings_reader_volume_reverse());
    assert(!app_settings_set_reader_landscape_notice_muted(true) && !app_settings_reader_landscape_notice_muted());
    commit_fails=false;
    assert(!app_settings_set_gestures(false,3));
    assert(app_settings_set_gestures(false,2));
    assert(app_settings_set_reader_volume_reverse(true) && app_settings_reader_volume_reverse());
    assert(app_settings_set_reader_landscape_notice_muted(true) && app_settings_reader_landscape_notice_muted());
    app_settings_set_auto_time_sync(false);
    app_settings_set_auto_ota(false);
    app_settings_set_frontlight_on(true);
    app_settings_set_frontlight_brightness(67);
    app_settings_set_frontlight_cct(31);
    assert(app_settings_set_bookmark_mode(APP_BOOKMARK_MODE_CROP));
    assert(app_settings_set_shelf_show_titles(APP_SHELF_STYLE_CLEAN, true));
    assert(app_settings_set_shelf_show_titles(2, true));
    assert(app_settings_set_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN, false));
    weather_view.city = (weather_location_t){.id = "CITY123", .name = "Shanghai"};
    weather_view.has_city = true;
    weather_view.auto_refresh = false;
    saved_profiles = (wifi_transfer_profiles_backup_t){.count = 2, .items = {
        {.configured = 1, .ssid = "One", .password = "password1"},
        {.configured = 1, .ssid = "Two", .password = "password2"},
    }};
    assert(app_setup_save(UI_LANG_EN, SETUP_DONE));
    assert(app_settings_set_book_antialias(APP_BOOK_AA_WEAK));
    // 整擦后先导出，不经过书架；后续读写失败不替换此备份，仍可完整恢复。
    // Export before shelf setup on erased flash; subsequent source or card failures must leave this backup restorable.
    erased_volume = true; card_mounted = false;
    assert((app_settings_backup_save)() == ESP_ERR_INVALID_STATE && erased_volume);
    card_mounted = true;
    assert((app_settings_backup_save)() == ESP_OK && !erased_volume);
    mount_failure = true;
    assert((app_settings_backup_save)() == APP_BACKUP_INTERNAL_VOLUME);
    mount_failure = false; journal_unavailable = true;
    assert((app_settings_backup_save)() == APP_BACKUP_INTERNAL_VOLUME && access(BACKUP_TEMP, F_OK) != 0);
    journal_unavailable = false;
    assert(mkdir(BACKUP_TEMP, 0700) == 0);
    assert((app_settings_backup_save)() == APP_BACKUP_TF_WRITE && rmdir(BACKUP_TEMP) == 0);
    assert(app_settings_set_power_double_lock(false));
    assert(app_settings_set_book_antialias(APP_BOOK_AA_OFF));
    assert(app_settings_set_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN, true));
    assert(app_settings_set_shelf_show_cover_progress(2, false));
    assert(app_settings_set_gestures(true,0));
    assert(app_settings_set_reader_volume_reverse(false) && !app_settings_reader_volume_reverse());
    assert(app_settings_set_reader_landscape_notice_muted(false) && !app_settings_reader_landscape_notice_muted());
    assert(app_setup_save(UI_LANG_TW, SETUP_WIFI));
    app_settings_set_auto_time_sync(true);
    app_settings_set_auto_ota(true);
    app_settings_set_frontlight_on(false);
    app_settings_set_frontlight_brightness(18);
    app_settings_set_frontlight_cct(80);
    assert(app_settings_set_bookmark_mode(APP_BOOKMARK_MODE_FIT));
    assert(app_settings_set_shelf_show_titles(APP_SHELF_STYLE_CLEAN, false));
    assert(app_settings_set_shelf_show_titles(2, false));
    weather_view.has_city = false;
    weather_view.auto_refresh = true;
    saved_profiles = (wifi_transfer_profiles_backup_t){0};
    assert(app_settings_set_key_binding(0,APP_KEY_HOLD,APP_READER_KEY_NONE));
    assert(app_settings_set_key_binding(1,APP_KEY_DOUBLE,APP_READER_KEY_NONE));
    assert(app_settings_set_key_binding(APP_KEY_UP,APP_KEY_HOLD,APP_READER_KEY_NONE));
    int commits = commit_count;
    unsigned records = history_restores;
    const long v58_end = journal_offset - GUIDE_AND_ZONE_BYTES - 12;
    const long v57_end = v58_end - 2;
    const long v56_end = v57_end - 2;
    const long v55_end = v56_end - (long)sizeof(settings_backup_quick_t);
    FILE *bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && v55_end > 17 && fseek(bad, v55_end - 14 - 3, SEEK_SET) == 0);
    int inverse = fgetc(bad);
    assert(inverse == (uint8_t)~4 && fseek(bad, -1, SEEK_CUR) == 0 && fputc(0,bad) == 0 && fclose(bad) == 0);
    erased_volume = true;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == commits && records == history_restores);
    assert(erased_volume);
    erased_volume = false;
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && fseek(bad, v55_end - 14 - 3, SEEK_SET) == 0 && fputc(inverse,bad) == inverse && fclose(bad) == 0);
    // v53 尾部阅读开关（音量键反向 + 横屏提示静默）取反校验损坏不得触发写入。
    // Corrupted v53 reader-flags tail checksum must reject restore without writing NVS.
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && fseek(bad, v55_end - 14 - 1, SEEK_SET) == 0);
    int flags_inv = fgetc(bad);
    assert(flags_inv == (uint8_t)~3 && fseek(bad, -1, SEEK_CUR) == 0 && fputc(0,bad) == 0 && fclose(bad) == 0);
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commit_count == commits && records == history_restores);
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && fseek(bad, v55_end - 14 - 1, SEEK_SET) == 0 && fputc(flags_inv,bad) == flags_inv && fclose(bad) == 0);
    // v54 末尾按键、v55 主题背景及 v56 10 项快捷栏校验损坏都必须在写入前拒绝。
    // Reject damaged v54 final key, v55 theme-bg or v56 10-item quick-bar checksum before any writes.
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && !fseek(bad,v55_end-3,SEEK_SET));
    int key_inverse=fgetc(bad); assert(key_inverse==(uint8_t)~APP_READER_KEY_TOUCH);
    assert(!fseek(bad,-1,SEEK_CUR) && fputc(0,bad)==0 && !fclose(bad));
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commits==commit_count && records==history_restores);
    bad = fopen(BACKUP_FILE,"r+b");
    assert(bad && !fseek(bad,v55_end-3,SEEK_SET) && fputc(key_inverse,bad)==key_inverse && !fclose(bad));
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && !fseek(bad,v55_end-1,SEEK_SET));
    int theme_inverse=fgetc(bad); assert(theme_inverse==(uint8_t)~0u);
    assert(!fseek(bad,-1,SEEK_CUR) && fputc(0,bad)==0 && !fclose(bad));
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commits==commit_count && records==history_restores);
    bad = fopen(BACKUP_FILE,"r+b");
    assert(bad && !fseek(bad,v55_end-1,SEEK_SET) && fputc(theme_inverse,bad)==theme_inverse && !fclose(bad));
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && !fseek(bad,v56_end-1,SEEK_SET));
    int quick_v56_byte=fgetc(bad);
    assert(quick_v56_byte>=0 && !fseek(bad,-1,SEEK_CUR) && fputc(quick_v56_byte^1,bad)==(quick_v56_byte^1) && !fclose(bad));
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commits==commit_count && records==history_restores);
    bad = fopen(BACKUP_FILE,"r+b");
    assert(bad && !fseek(bad,v56_end-1,SEEK_SET) && fputc(quick_v56_byte,bad)==quick_v56_byte && !fclose(bad));
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && !fseek(bad,v57_end-1,SEEK_SET) && fputc(0,bad)==0 && !fclose(bad));
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commits==commit_count && records==history_restores);
    assert(!app_settings_power_double_lock() && durable_power_double_lock==0);
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && !fseek(bad,v57_end-1,SEEK_SET) && fputc(254,bad)==254 && !fclose(bad));
    const uint8_t invalid_progress[][2] = {{2, 0}, {4, (uint8_t)~4}};
    for (unsigned i=0; i<2; ++i) {
        bad = fopen(BACKUP_FILE, "r+b");
        assert(bad && !fseek(bad,v57_end,SEEK_SET) && fwrite(invalid_progress[i], 1, 2, bad)==2 && !fclose(bad));
        assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE && commits==commit_count && records==history_restores);
        assert(app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN) && !app_settings_shelf_show_cover_progress(2) && durable_shelf_progress==1);
    }
    const uint8_t original_progress[2] = {2, (uint8_t)~2};
    bad = fopen(BACKUP_FILE, "r+b");
    assert(bad && !fseek(bad,v57_end,SEEK_SET) && fwrite(original_progress, 1, 2, bad)==2 && !fclose(bad));
    mount_failure = true;
    assert(app_settings_backup_restore() == APP_RESTORE_INTERNAL_VOLUME && commits == commit_count && records == history_restores);
    mount_failure = false;
    staging_full = true; assert(app_settings_backup_restore() == ESP_FAIL && commits == commit_count && records == history_restores); staging_full = false;
    history_too_large = true;
    assert(app_settings_backup_restore() == ESP_ERR_NVS_NOT_ENOUGH_SPACE && commits == commit_count && records == history_restores);
    history_too_large = false;
    weather_no_space = true;
    assert(app_settings_backup_restore() == ESP_ERR_NVS_NOT_ENOUGH_SPACE && commits == commit_count && records == history_restores);
    assert(!saved_profiles.count && !weather_view.has_city && !flash_depth);
    weather_no_space = false;
    wifi_capacity_full = true;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_SIZE);
    assert(commits == commit_count && records == history_restores);
    wifi_capacity_full = false;
    pressure = true;
    // 模拟整擦后未扫书架，带阅读记录段的备份可直接恢复。
    // Simulate a full erase without a shelf scan: a backup with a history section restores directly.
    erased_volume = true;
    assert(app_settings_backup_restore() == ESP_OK && !erased_volume && records + 1 == history_restores);
    assert(app_settings_power_double_lock() && durable_power_double_lock==1);
    pressure = false;
    mount_failure = empty_volume_payload = true;
    assert(app_settings_backup_restore() == APP_RESTORE_INTERNAL_VOLUME);
    mount_failure = empty_volume_payload = false;
    assert(app_settings_book_antialias()==APP_BOOK_AA_WEAK && loaded_aa==2);
    assert(weather_view.has_city && !weather_view.auto_refresh && !strcmp(weather_view.city.id, "CITY123"));
    assert(saved_profiles.count == 2 && !strcmp(saved_profiles.items[1].ssid, "Two"));
    app_settings_init();
    assert(app_settings_power_double_lock());
    assert(app_settings_key_binding(APP_KEY_UP,APP_KEY_HOLD)==APP_READER_KEY_TOUCH);
    assert(app_settings_key_binding(0,APP_KEY_HOLD)==APP_READER_KEY_PREV_CHAPTER);
    assert(app_settings_key_binding(1,APP_KEY_DOUBLE)==APP_READER_KEY_NEXT_CHAPTER);
    assert(!app_settings_gestures() && app_settings_gesture_width()==2);
    assert(app_settings_reader_volume_reverse() && app_settings_reader_landscape_notice_muted());
    assert(ui_language()==UI_LANG_EN && app_setup_step()==SETUP_WIFI);
    assert(!app_settings_auto_time_sync() && !app_settings_auto_ota());
    assert(app_settings_frontlight_on() && app_settings_frontlight_brightness() == 67 &&
        app_settings_frontlight_cct() == 31 && app_settings_bookmark_mode() == APP_BOOKMARK_MODE_CROP);
    assert(app_settings_shelf_show_titles(APP_SHELF_STYLE_CLEAN) && app_settings_shelf_show_titles(2));
    assert(!app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN) && app_settings_shelf_show_cover_progress(2) && durable_shelf_progress==2);
    // 逐个移除新增尾块，验证旧版手账偏移和本机偏好保留。
    // Remove one tail block at a time to verify legacy journal offsets and device-local preference retention.
    FILE *file;
    assert(app_settings_set_zone(16));
    for (const char *versions = "/wvu"; *versions; ++versions) {
        const char version_magic = *versions;
        const long source_end = version_magic=='/' ? journal_offset : version_magic=='w' ? journal_offset - 2 :
                                version_magic=='v' ? v58_end : v57_end;
        const long target_end = version_magic=='w' ? v58_end : source_end - 2;
        file = fopen(BACKUP_FILE, "r+b");
        settings_backup_v1_t legacy_header;
        uint8_t legacy_ext[7];
        settings_backup_profile_t legacy_profile;
        assert(file && fread(&legacy_header, sizeof(legacy_header), 1, file)==1);
        assert(fread(legacy_ext, sizeof(legacy_ext), 1, file)==1);
        assert(fread(&legacy_profile, sizeof(legacy_profile), 1, file)==1);
        assert(!fseek(file, 0, SEEK_END));
        const long tail_size = ftell(file) - source_end;
        assert(tail_size>0);
        uint8_t *tail = malloc((size_t)tail_size);
        assert(tail && !fseek(file, source_end, SEEK_SET) && fread(tail, (size_t)tail_size, 1, file)==1);
        legacy_header.magic[7] = version_magic;
        if (version_magic=='w') {
            assert(legacy_header.flags[BK_SHAKE]==2);
            backup_seal(&legacy_header);
            assert(!backup_valid(&legacy_header));
            legacy_header.magic[7] = 'x';
            legacy_header.flags[BK_SHAKE] = 3;
            backup_seal(&legacy_header);
            assert(!backup_valid(&legacy_header));
            legacy_header.magic[7] = version_magic;
        }
        if (version_magic != '/') legacy_header.flags[BK_SHAKE] = 0;
        backup_seal(&legacy_header);
        uint32_t legacy_hash = backup_shutdown_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2]);
        for (unsigned i=0; i<4; ++i) legacy_ext[3+i]=(uint8_t)(legacy_hash >> (8*i));
        legacy_hash = backup_profile_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2], &legacy_profile);
        for (unsigned i=0; i<4; ++i) legacy_profile.checksum[i]=(uint8_t)(legacy_hash >> (8*i));
        assert(!fseek(file, 0, SEEK_SET) && fwrite(&legacy_header, sizeof(legacy_header), 1, file)==1);
        assert(fwrite(legacy_ext, sizeof(legacy_ext), 1, file)==1);
        assert(fwrite(&legacy_profile, sizeof(legacy_profile), 1, file)==1);
        assert(!fseek(file, target_end, SEEK_SET) && fwrite(tail, (size_t)tail_size, 1, file)==1);
        assert(!fflush(file) && !ftruncate(fileno(file), target_end+tail_size) && !fclose(file));
        free(tail);
        if (version_magic=='v') {
            assert(app_settings_set_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN, true));
            assert(app_settings_set_power_double_lock(false));
        }
        assert(app_settings_backup_restore()==ESP_OK && app_settings_power_double_lock());
        assert(device_zone_current() == 16);
        if (version_magic == '/') continue;
        assert(app_settings_book_antialias()==APP_BOOK_AA_STANDARD && loaded_aa==1);
        assert(app_settings_shelf_show_cover_progress(APP_SHELF_STYLE_CLEAN)==(version_magic<'w'));
        assert(app_settings_shelf_show_cover_progress(2) && durable_shelf_progress==(version_magic=='w' ? 2 : 3));
    }
    assert(app_settings_set_zone(ZONE_BEIJING));
    file = fopen(BACKUP_FILE, "r+b");
    assert(file && fseek(file, -(long)(12 + 10 + BACKUP_PORTABLE_BYTES), SEEK_END) == 0);
    assert(fputc('X', file) == 'X' && fclose(file) == 0);
    commits = commit_count;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE && commits == commit_count);
    assert(app_settings_backup_save() == ESP_OK);
    assert(app_settings_set_gestures(true,0));
    assert(app_settings_set_reader_volume_reverse(false));
    assert(app_settings_set_reader_landscape_notice_muted(false));
    app_settings_set_auto_time_sync(true);
    assert(app_settings_set_shelf_show_titles(APP_SHELF_STYLE_CLEAN, false));
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_auto_time_sync() && !app_settings_shelf_show_titles(APP_SHELF_STYLE_CLEAN));
    assert(app_settings_gestures() && app_settings_gesture_width()==0);
    assert(!app_settings_reader_volume_reverse() && !app_settings_reader_landscape_notice_muted());
    assert(app_settings_key_binding(APP_KEY_UP, APP_KEY_HOLD)==APP_READER_KEY_NONE);
    assert(app_settings_power_double_lock() && durable_power_double_lock==1);
    puts("PASS: v59 Weak antialiasing round trip and v58 Standard migration");
    puts("PASS: v58 cover progress and v57 power double-lock round trips, corruption and legacy preservation");
    puts("PASS: v54 key recovery and corruption, v53 reader flags, v52 gestures, portable preference and multi-network round trip, preflight, corruption and v47 preservation");
}

static void test_wallpaper_refresh_preferences(void) {
    durable_art_fast[0]=durable_art_fast[1]=-1;
    app_settings_init();
    assert(!app_settings_wallpaper_fast(false,1)&&!app_settings_wallpaper_fast(true,APP_OFF_CUSTOM));
    assert(app_settings_wallpaper_fast(false,2)&&app_settings_wallpaper_fast(false,3));
    assert(app_settings_wallpaper_fast(true,APP_OFF_COLLAGE));
    assert(!app_settings_set_wallpaper_fast(false,3,false)&&!app_settings_set_wallpaper_fast(true,255,true));
    assert(app_settings_set_ticket_background(APP_TICKET_BACKGROUND_TRANSPARENT));
    assert(!app_settings_wallpaper_refresh_selectable(false,0)&&app_settings_wallpaper_fast(false,0));
    assert(app_settings_set_ticket_background(APP_TICKET_BACKGROUND_COVER));
    assert(app_settings_wallpaper_refresh_selectable(false,0)&&!app_settings_wallpaper_fast(false,0));
    assert(app_settings_set_wallpaper_fast(false,1,true));
    assert(app_settings_set_wallpaper_fast(true,APP_OFF_SYSTEM,true));
    commit_fails=true;
    assert(!app_settings_set_wallpaper_fast(false,1,false)&&app_settings_wallpaper_fast(false,1));
    commit_fails=false;
    app_settings_init();
    assert(app_settings_wallpaper_fast(false,1)&&app_settings_wallpaper_fast(true,APP_OFF_SYSTEM));
    assert(!app_settings_wallpaper_fast(true,APP_OFF_CUSTOM)&&!app_settings_wallpaper_fast(false,4));
    assert((app_settings_backup_save)()==ESP_OK);
    const long modes=journal_offset-GUIDE_AND_ZONE_BYTES-10;
    assert(app_settings_set_wallpaper_fast(false,1,false)&&app_settings_set_wallpaper_fast(true,APP_OFF_SYSTEM,false));
    FILE *file=fopen(BACKUP_FILE,"r+b");
    assert(file&&modes>=0&&!fseek(file,modes+1,SEEK_SET)&&fputc(0,file)==0&&!fclose(file));
    const int commits=commit_count;
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE&&commit_count==commits);
    file=fopen(BACKUP_FILE,"r+b");
    assert(file&&!fseek(file,modes+1,SEEK_SET)&&fputc(253,file)==253&&!fclose(file));
    assert(app_settings_backup_restore()==ESP_OK);
    app_settings_init();
    assert(app_settings_wallpaper_fast(false,1)&&app_settings_wallpaper_fast(true,APP_OFF_SYSTEM));
    assert(app_settings_backup_save()==ESP_OK);
    assert(app_settings_set_wallpaper_fast(false,1,false)&&app_settings_set_wallpaper_fast(true,APP_OFF_SYSTEM,false));
    assert(app_settings_backup_restore()==ESP_OK&&!app_settings_wallpaper_fast(false,1)&&!app_settings_wallpaper_fast(true,APP_OFF_SYSTEM));
    puts("PASS: wallpaper refresh choices: defaults, fixed modes, independent persistence, failed commit, v61 round trip and corruption, legacy preservation");
}

static void test_cover_wallpaper_backup(void) {
    assert(app_settings_set_calendar_style(APP_CALENDAR_MONTH));
    assert(!app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 2));
    commit_fails = true;
    assert(!app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 0));
    commit_fails = false;
    app_settings_init();
    assert(app_settings_lock_style() == 4);
    assert(app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 0));
    app_shutdown_wallpaper_t off = {.style=APP_OFF_BOOK_COVER,.show_hint=1,
        .calendar_style=1,.ticket_background=1,.fit=1};
    assert(app_settings_set_shutdown_wallpaper(&off));
    assert(durable_face==13&&durable_off[1]=='7');
    durable_face |= 16;
    durable_off[1]='f';
    app_settings_init();
    assert(app_settings_lock_style()==APP_LOCK_STYLE_BOOK_COVER && app_settings_calendar_style()==APP_CALENDAR_MONTH);
    assert(app_settings_shutdown_wallpaper()->style==APP_OFF_BOOK_COVER);
    assert((app_settings_backup_save)() == ESP_OK);
    FILE *file=fopen(BACKUP_FILE,"rb");settings_backup_v1_t header;
    assert(file && fread(&header,1,sizeof(header),file)==sizeof(header) && fclose(file)==0);
    assert(!memcmp(header.magic,"PICOSET:",8) && header.flags[BK_LOCK]==APP_LOCK_STYLE_BOOK_COVER);
    app_settings_set_lock_style(APP_LOCK_STYLE_CLOCK);
    assert(app_settings_shutdown_wallpaper()->style==APP_OFF_BOOK_COVER);
    off.style=APP_OFF_SYSTEM;
    assert(app_settings_set_shutdown_wallpaper(&off));
    assert(app_settings_backup_restore() == ESP_OK);
    app_settings_init();
    assert(app_settings_lock_style() == APP_LOCK_STYLE_BOOK_COVER && app_settings_calendar_style() == APP_CALENDAR_MONTH);
    const app_shutdown_wallpaper_t *saved = app_settings_shutdown_wallpaper();
    assert(saved->style == APP_OFF_BOOK_COVER && saved->fit && saved->ticket_background && saved->calendar_style && saved->show_hint);
    assert(durable_face==13&&durable_off[1]=='7');
    assert(!app_settings_lock_cover_crop() && !saved->cover_crop);
    commit_fails = true;
    assert(!app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 1));
    commit_fails = false;
    assert(!app_settings_lock_cover_crop());
    assert(app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 1));
    app_settings_init();
    assert(app_settings_lock_cover_crop() && !app_settings_shutdown_wallpaper()->cover_crop);
    assert(durable_face==45 && app_settings_calendar_style()==APP_CALENDAR_MONTH);
    off=*app_settings_shutdown_wallpaper();off.cover_crop=1;
    assert(app_settings_set_shutdown_wallpaper(&off));
    assert(app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 0));
    app_settings_init();
    assert(!app_settings_lock_cover_crop() && app_settings_shutdown_wallpaper()->cover_crop);
    assert(app_settings_shutdown_wallpaper()->fit && durable_off[1]=='n');
    assert(app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 1));
    app_settings_set_lock_style(APP_LOCK_STYLE_CLOCK);
    off.style=APP_OFF_SYSTEM;
    assert(app_settings_set_shutdown_wallpaper(&off));
    assert(app_settings_set_theme_bg_raw((1u << 5) | 15u));
    assert(!app_settings_set_theme_bg_raw((3u << 5) | 0u));
    assert(!app_settings_set_theme_bg_raw((0u << 5) | 24u));
    assert(app_home_set_stats_style(2));
    assert((app_settings_backup_save)() == ESP_OK);
    file=fopen(BACKUP_FILE,"rb");
    assert(file && fread(&header,1,sizeof(header),file)==sizeof(header) && fclose(file)==0);
    assert(!memcmp(header.magic,"PICOSET:",8) && header.flags[BK_LOCK]==(APP_LOCK_STYLE_CLOCK|64));
    assert(app_home_set_stats_style(0));
    assert(app_settings_set_theme_bg_raw((2u << 5) | 0u));
    off.cover_crop=0;
    assert(app_settings_set_shutdown_wallpaper(&off));
    assert(app_settings_select_lock(APP_LOCK_STYLE_BOOK_COVER, NULL, 0));
    assert(app_settings_backup_restore() == ESP_OK);
    app_settings_init();
    assert(app_settings_theme_bg_raw() == ((1u << 5) | 15u));
    assert(app_settings_set_theme_bg_raw(0));
    // 截屏动作在实体键、扩展手势与九宫格中完整往返，且保留旧动作编号兼容。
    assert(app_settings_set_key_binding(0, APP_KEY_SINGLE, APP_READER_KEY_SCREENSHOT));
    assert(app_settings_set_key_binding(APP_KEY_UP, APP_KEY_HOLD, APP_READER_KEY_SCREENSHOT));
    uint8_t shot_tap[APP_READER_TAP_CELLS] = {
        APP_READER_KEY_SCREENSHOT, APP_READER_KEY_NEXT, APP_READER_KEY_OPEN_TOC,
        APP_READER_KEY_PREV, APP_READER_KEY_TOOLS, APP_READER_KEY_TOGGLE_BOOKMARK,
        APP_READER_KEY_FRONTLIGHT, APP_READER_KEY_REFRESH, APP_READER_KEY_NONE};
    assert(app_settings_set_reader_tap_config(APP_READER_TAP_GRID, shot_tap));
    assert((app_settings_backup_save)() == ESP_OK);
    assert(app_settings_set_key_binding(0, APP_KEY_SINGLE, APP_READER_KEY_PREV));
    assert(app_settings_set_key_binding(APP_KEY_UP, APP_KEY_HOLD, APP_READER_KEY_NONE));
    assert(app_settings_set_reader_tap_config(APP_READER_TAP_HORIZONTAL, s_reader_tap_defaults));
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_key_binding(0, APP_KEY_SINGLE) == APP_READER_KEY_SCREENSHOT);
    assert(app_settings_key_binding(APP_KEY_UP, APP_KEY_HOLD) == APP_READER_KEY_SCREENSHOT);
    assert(app_settings_reader_tap_mode() == APP_READER_TAP_GRID &&
           app_settings_reader_tap_action(0) == APP_READER_KEY_SCREENSHOT &&
           app_settings_reader_tap_action(2) == APP_READER_KEY_OPEN_TOC &&
           app_settings_reader_tap_action(5) == APP_READER_KEY_TOGGLE_BOOKMARK);
    app_settings_init();
    assert(app_settings_key_binding(0, APP_KEY_SINGLE) == APP_READER_KEY_SCREENSHOT &&
           app_settings_key_binding(APP_KEY_UP, APP_KEY_HOLD) == APP_READER_KEY_SCREENSHOT &&
           app_settings_reader_tap_action(0) == APP_READER_KEY_SCREENSHOT);
    // 锁屏只属于上键：三个手势都可持久化、备份和恢复，九宫格及其他键拒绝该值。
    // Lock is Up-only: round-trip all three gestures, and reject it for other keys and tap zones.
    for (unsigned key = 0; key <= APP_KEY_UP; ++key) for (unsigned g = 0; g < APP_KEY_GESTURES; ++g)
        assert(app_settings_set_key_binding(key, g, APP_READER_KEY_LOCK) == (key == APP_KEY_UP));
    shot_tap[1] = APP_READER_KEY_LOCK;
    assert(!app_settings_set_reader_tap_config(APP_READER_TAP_GRID, shot_tap));
    app_settings_init();
    for (unsigned g = 0; g < APP_KEY_GESTURES; ++g)
        assert(app_settings_key_binding(APP_KEY_UP, g) == APP_READER_KEY_LOCK);
    assert((app_settings_backup_save)() == ESP_OK);
    for (unsigned g = 0; g < APP_KEY_GESTURES; ++g)
        assert(app_settings_set_key_binding(APP_KEY_UP, g, APP_READER_KEY_NONE));
    assert(app_settings_backup_restore() == ESP_OK);
    for (unsigned g = 0; g < APP_KEY_GESTURES; ++g) {
        assert(app_settings_key_binding(APP_KEY_UP, g) == APP_READER_KEY_LOCK);
        assert(app_settings_set_key_binding(APP_KEY_UP, g, APP_READER_KEY_NONE));
    }
    // 夜间绑定在十二个槽均可重载、备份和恢复，但不是九宫格动作。
    // Night bindings reload and round-trip in all twelve slots, but are not tap-grid actions.
    _Static_assert(APP_READER_KEY_LOCK == 16 && APP_READER_KEY_NIGHT == 17, "stored key IDs");
    app_reader_key_action_t previous[APP_KEY_UP + 1][APP_KEY_GESTURES];
    for (unsigned key = 0; key <= APP_KEY_UP; ++key) for (unsigned g = 0; g < APP_KEY_GESTURES; ++g) {
        previous[key][g] = app_settings_key_binding(key, g);
        assert(app_settings_set_key_binding(key, g, APP_READER_KEY_NIGHT));
    }
    shot_tap[1] = APP_READER_KEY_NIGHT;
    assert(!app_settings_set_reader_tap_config(APP_READER_TAP_GRID, shot_tap));
    app_settings_init();
    for (unsigned key = 0; key <= APP_KEY_UP; ++key) for (unsigned g = 0; g < APP_KEY_GESTURES; ++g)
        assert(app_settings_key_binding(key, g) == APP_READER_KEY_NIGHT);
    assert((app_settings_backup_save)() == ESP_OK);
    for (unsigned key = 0; key <= APP_KEY_UP; ++key) for (unsigned g = 0; g < APP_KEY_GESTURES; ++g)
        assert(app_settings_set_key_binding(key, g, previous[key][g]));
    assert(app_settings_backup_restore() == ESP_OK);
    for (unsigned key = 0; key <= APP_KEY_UP; ++key) for (unsigned g = 0; g < APP_KEY_GESTURES; ++g) {
        assert(app_settings_key_binding(key, g) == APP_READER_KEY_NIGHT);
        assert(app_settings_set_key_binding(key, g, previous[key][g]));
    }
    assert(app_settings_lock_style()==APP_LOCK_STYLE_CLOCK && app_settings_lock_cover_crop());
    assert(app_settings_shutdown_wallpaper()->style==APP_OFF_SYSTEM && app_settings_shutdown_wallpaper()->cover_crop);
    puts("PASS: v49 cover wallpaper and independent crop options round trip, legacy/prototype defaults and failed commit");
}

static void test_setup_resume(void) {
    missing_profile=true;legacy_boot=true;load_setup();assert(app_setup_step()==SETUP_DONE);
    missing_profile=false;legacy_boot=false;load_setup();assert(app_setup_step()==SETUP_DONE);
    empty_profile=true;load_setup();assert(app_setup_step()==SETUP_LANGUAGE);empty_profile=false;durable_setup=-1;
    missing_profile=true;load_setup();assert(app_setup_step()==SETUP_LANGUAGE && ui_language()==UI_LANG_CN);
    const setup_step_t steps[] = { SETUP_LANGUAGE, SETUP_WIFI, SETUP_FONT, SETUP_HOME, SETUP_DONE };
    for (unsigned i = 1; i < sizeof(steps)/sizeof(steps[0]); ++i) {
        commit_fails=true;assert(!app_setup_save(UI_LANG_EN,steps[i]));commit_fails=false;
        load_setup();assert(app_setup_step()==steps[i-1]);
        assert(app_setup_save(UI_LANG_TW,steps[i]));load_setup();assert(ui_language()==UI_LANG_TW && app_setup_step()==steps[i]);
    }
    const setup_step_t legacy[] = { SETUP_LANGUAGE, SETUP_FONT, SETUP_HOME, SETUP_DONE };
    for (unsigned i = 0; i < sizeof(legacy)/sizeof(legacy[0]); ++i) {
        durable_setup=0x82 | (i << 2);load_setup();assert(ui_language()==UI_LANG_EN && app_setup_step()==legacy[i]);
    }
    durable_setup=0x96;load_setup();assert(ui_language()==UI_LANG_CN && app_setup_step()==SETUP_DONE);
    assert(app_setup_save(UI_LANG_CN,SETUP_DONE));commit_count=0;
}
esp_err_t nvs_find_key(nvs_handle_t h, const char *key, nvs_type_t *type) {
    uint8_t scalar;
    char text[512]; size_t size = sizeof(text);
    if (existing_compact_key ? !strcmp(existing_compact_key, key) : backup_nvs_get_u8(h, key, &scalar) == ESP_OK) {
        *type = NVS_TYPE_U8; return ESP_OK;
    }
    if (!existing_compact_key && backup_nvs_get_str(h, key, text, &size) == ESP_OK) {
        *type = NVS_TYPE_STR; return ESP_OK;
    }
    return ESP_ERR_NVS_NOT_FOUND;
}
static void test_compact_settings(void) {
    // 已有键即使要恢复默认值也得覆盖；非默认值和依赖旧键的设置必须保留。/ Keep stored overrides, non-default values, and legacy-dependent settings.
    existing_compact_key = NVS_KEY_FRONTLIGHT_BRI;
    restore_settings_t plan = {0};
    assert(!restore_add(&plan, NVS_KEY_VOLUME_TURN, NULL, 0));
    assert(!restore_add(&plan, NVS_KEY_FRONTLIGHT_BRI, NULL, 40));
    assert(!restore_add(&plan, NVS_KEY_BOOK_PX, NULL, 60));
    assert(!restore_add(&plan, NVS_KEY_BOOK_MARGIN_R, NULL, 24));
    assert(!restore_add(&plan, NVS_KEY_FONT, "", 0));
    assert(!restore_compact(&plan) && plan.count == 3);
    assert(!strcmp(plan.items[0].key, NVS_KEY_FRONTLIGHT_BRI) && plan.items[0].u8 == 40);
    assert(!strcmp(plan.items[1].key, NVS_KEY_BOOK_PX) && plan.items[1].u8 == 60);
    assert(!strcmp(plan.items[2].key, NVS_KEY_BOOK_MARGIN_R));
    free(plan.items); existing_compact_key = NULL;

    // 清除旧字体既不需要写空字符串，也不能在删除失败时丢弃运行态；预检使用同一操作。
    // Clearing a legacy font must not write an empty string or discard live state on erase failure; rehearse the same erase.
    strlcpy(s_font, "/sdcard/fonts/keep.ttf", sizeof(s_font));
    live_erased = shadow_erased = NULL;
    erase_text_error = ESP_FAIL;
    app_settings_set_font_path("");
    assert(live_erased && !strcmp(live_erased, NVS_KEY_FONT) && !strcmp(s_font, "/sdcard/fonts/keep.ttf") && !flash_depth);
    restore_nvs_t image = {0}; live_erased = NULL;
    assert(write_text(0, &image, NVS_KEY_FONT, "") == ESP_FAIL && !live_erased && shadow_erased && !strcmp(shadow_erased, NVS_KEY_FONT));
    erase_text_error = ESP_ERR_NVS_NOT_FOUND;
    app_settings_set_font_path(""); assert(!s_font[0] && !flash_depth);
    erase_text_error = ESP_OK;
    assert(!omit_empty_text(NVS_KEY_TAP_CONFIG, "") && !omit_empty_text(NVS_KEY_SYS_FONT, "/sdcard/fonts/keep.ttf"));
}
static void test_wallpaper_rotation(void) {
    const char *first = WALLPAPER_DIR "/first.png", *second = WALLPAPER_DIR "/second.jpg";
    assert(!app_settings_rotation().mode);
    wallpaper_rotation_t v = {.mode=WALL_ROTATE_COUNT,.count_idx=4,.time_idx=3,.used=10,
                              .seed=0xebabf021,.position=252,.shuffle=1};
    assert(!app_settings_save_rotation(v, "/sdcard/pictures/other.jpg"));
    assert(app_settings_save_rotation(v, first));
    app_settings_init();
    wallpaper_rotation_t saved = app_settings_rotation();
    assert(saved.mode==v.mode && saved.time_idx==3 && saved.count_idx==4 && saved.used==10);
    assert(saved.seed==v.seed && saved.position==252 && saved.shuffle==1);
    commit_fails=true;
    assert(!app_settings_select_lock(1,second,0));
    commit_fails=false;
    app_settings_init();assert(app_settings_rotation().used==10);
    assert(app_settings_select_lock(1,second,0));
    assert(!s_rotation.used && !s_rotation.position && s_rotation.mode==WALL_ROTATE_COUNT);
    assert(app_settings_select_lock(1,"/sdcard/pictures/other.jpg",0)&&!s_rotation.mode);
    assert(app_settings_save_rotation(v,first));
    durable_rotation[2]='f';app_settings_init();assert(!s_rotation.mode);
    assert(app_settings_save_rotation(v,first));
    assert(app_settings_backup_restore()==ESP_OK && !s_rotation.mode);
    app_settings_init();assert(!s_rotation.mode);
    puts("PASS: wallpaper rotation presets, reboot, rollback, manual restart, corrupt settings and restore");
}

int main(void) {
    test_setup_resume();
    // 重新读取持久记录模拟重启；同名ID在不同书库间隔离，失败不覆盖原选择。
    // Re-read durable records as after a reboot; isolate equal IDs across libraries and retain choices after failures.
    assert(app_settings_shelf_category("card-a")==UINT32_MAX);
    assert(app_settings_set_shelf_category("card-a",42));
    assert(app_settings_set_shelf_category("card-b",7));
    assert(app_settings_set_shelf_category("builtin",0));
    assert(app_settings_shelf_category("card-a")==42 && app_settings_shelf_category("card-b")==7);
    assert(app_settings_shelf_category("builtin")==0);
    int preference_commits=commit_count;
    assert(app_settings_set_shelf_category("card-a",42) && commit_count==preference_commits);
    for (int failure=0;failure<4;++failure) {
        shelf_write_fails=failure==0;commit_fails=failure==1;flash_failure=failure==2;face_open_fails=failure==3;
        assert(!app_settings_set_shelf_category("card-a",UINT32_MAX) && !flash_depth);
        assert(app_settings_shelf_category("card-a")==42);
        shelf_write_fails=commit_fails=flash_failure=face_open_fails=false;
    }
    assert(app_settings_set_shelf_category("card-a",UINT32_MAX));
    assert(app_settings_shelf_category("card-a")==UINT32_MAX);
    shelf_preferences[1].data[4]='x';
    assert(app_settings_shelf_category("card-b")==UINT32_MAX);
    assert(app_settings_set_shelf_category("card-b",7));
    shelf_preferences[1].size=43;
    assert(app_settings_shelf_category("card-b")==UINT32_MAX);
    assert(!app_settings_set_shelf_category("",3) && !app_settings_set_shelf_category(NULL,3));
    assert(!app_settings_set_shelf_category("1234567890123456789012345678901234567890",3));
    assert(!strcmp(app_settings_device_name(), "mogo"));
    flash_failure = true;
    nvs_handle_t rejected = 0;
    assert(settings_write_open(&rejected) == ESP_ERR_INVALID_STATE && !flash_depth && !rejected);
    flash_failure = false;

    app_settings_init();
    assert(app_settings_network_route() == NETWORK_ROUTE_AUTO);
    assert(app_settings_network_auto_priority() == NETWORK_AUTO_WIFI_FIRST);
    for (int route = NETWORK_ROUTE_WIFI; route <= NETWORK_ROUTE_AUTO; ++route) {
        loaded_network_route = route;
        loaded_network_priority = NETWORK_AUTO_CELLULAR_FIRST;
        app_settings_init();
        assert(app_settings_network_route() == (network_route_t)route);
        assert(app_settings_network_auto_priority() == NETWORK_AUTO_CELLULAR_FIRST);
    }
    loaded_network_route = loaded_network_priority = 255;
    app_settings_init();
    assert(app_settings_network_route() == NETWORK_ROUTE_AUTO);
    assert(app_settings_network_auto_priority() == NETWORK_AUTO_WIFI_FIRST);
    loaded_network_route = NETWORK_ROUTE_CELLULAR;
    loaded_network_priority = NETWORK_AUTO_CELLULAR_FIRST;
    app_settings_init();
    loaded_network_route = loaded_network_priority = -1;
    app_settings_init();
    assert(app_settings_network_route() == NETWORK_ROUTE_AUTO);
    assert(app_settings_network_auto_priority() == NETWORK_AUTO_WIFI_FIRST);

    loaded_home=3;app_settings_init();assert(app_settings_home_component()==APP_HOME_CLOCK);
    loaded_home=APP_HOME_MOON;app_settings_init();assert(app_settings_home_component()==APP_HOME_MOON);
    loaded_home=-1;keys_v2=false;

    assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME);
    app_settings_set_book_margin_left(0);assert(app_settings_book_margin_left()==0);
    app_settings_set_book_margin_left(24);assert(app_settings_book_margin_left()==24);
    app_settings_set_book_margin_left(96);assert(app_settings_book_margin_left()==96);
    app_settings_set_book_margin_left(97);assert(app_settings_book_margin_left()==96);
    app_settings_set_book_margin_right(12);assert(app_settings_book_margin_right()==12);
    app_settings_set_book_margin_top(18);assert(app_settings_book_margin_top()==18);
    app_settings_set_book_margin_bottom(30);assert(app_settings_book_margin_bottom()==30);
    app_settings_set_book_margin_top(138);assert(app_settings_book_margin_top()==138);
    app_settings_set_book_margin_top(139);assert(app_settings_book_margin_top()==138);
    app_settings_set_book_margin_bottom(138);assert(app_settings_book_margin_bottom()==138);
    app_settings_set_book_margin_bottom(139);assert(app_settings_book_margin_bottom()==138);
    app_settings_set_book_margin_top(18);assert(app_settings_book_margin_top()==18);
    app_settings_set_book_margin_bottom(0);assert(app_settings_book_margin_bottom()==0);
    // 旧单一边距只在左右新键都缺失时接管；只写过一边时另一边回到默认，不被旧键带跑。
    // The legacy single margin takes over both sides only when neither new key exists; after one
    // side has been written the other returns to its default instead of following the legacy key.
    loaded_margin=36;
    app_settings_init();
    assert(app_settings_book_margin_left()==36&&app_settings_book_margin_right()==36&&
           app_settings_book_margin_top()==0&&app_settings_book_margin_bottom()==0);
    loaded_margin=48;loaded_margin_l=96;
    app_settings_init();
    assert(app_settings_book_margin_left()==96&&app_settings_book_margin_right()==24);
    loaded_margin_l=-1;loaded_margin_r=12;
    app_settings_init();
    assert(app_settings_book_margin_left()==24&&app_settings_book_margin_right()==12);
    loaded_margin_l=6;loaded_margin_r=12;loaded_margin_t=138;loaded_margin_b=30;
    app_settings_init();
    assert(app_settings_book_margin_left()==6&&app_settings_book_margin_right()==12&&
           app_settings_book_margin_top()==138&&app_settings_book_margin_bottom()==30);
    loaded_margin=loaded_margin_l=loaded_margin_r=loaded_margin_t=loaded_margin_b=-1;
    app_settings_init();
    assert(app_settings_book_margin_left()==24&&app_settings_book_margin_right()==24&&
           app_settings_book_margin_top()==0&&app_settings_book_margin_bottom()==0);
    // 上面的初始化会提交按键迁移标记；恢复测试夹具的初始状态。
    // The initializations above commit the key-migration marker; restore the fixture state.
    keys_v2=false;
    assert(app_settings_set_book_background_path("/sdcard/pictures/bg.png"));
    assert(!app_settings_set_book_background_path("/sdcard/pictures/../bad.png"));
    assert(!app_settings_set_book_background_path("builtin:unknown"));
    commit_fails = true;
    assert(!app_settings_relocate_book_background("/sdcard/PICTURES/backgrounds/new.png"));
    assert(!strcmp(app_settings_book_background_path(), "/sdcard/pictures/bg.png"));
    assert(!app_settings_relocate_book_background("/sdcard/outside.png"));
    assert(!strcmp(app_settings_book_background_path(), "/sdcard/pictures/bg.png"));
    commit_fails = false;
    assert(app_settings_relocate_book_background("/sdcard/PICTURES/backgrounds/new.png"));
    assert(!strcmp(app_settings_book_background_path(), "/sdcard/pictures/backgrounds/new.png"));
    assert(app_settings_relocate_book_background("/sdcard/outside.png"));
    assert(!app_settings_book_background_path()[0]);
    assert(app_settings_book_background_is_builtin(APP_BOOK_BACKGROUND_BUILTIN_GRID));
    assert(app_settings_book_background_is_builtin(APP_BOOK_BACKGROUND_BUILTIN_DOTS));
    assert(!app_settings_book_background_is_builtin("/sdcard/pictures/bg.png"));
    assert(app_settings_set_book_background_path(APP_BOOK_BACKGROUND_BUILTIN_GRID));
    assert(!strcmp(app_settings_book_background_path(), APP_BOOK_BACKGROUND_BUILTIN_GRID));
    assert(app_settings_set_book_background_path(APP_BOOK_BACKGROUND_BUILTIN_DOTS));
    assert(!strcmp(app_settings_book_background_path(), APP_BOOK_BACKGROUND_BUILTIN_DOTS));
    assert(app_settings_set_book_background_path("/sdcard/pictures/bg.png"));
    has_hold=true;loaded_hold=APP_READER_KEY_REFRESH;
    has_keys[0]=has_keys[1]=has_keys[2]=true;
    loaded_keys[0]=APP_READER_KEY_PREV;loaded_keys[1]=APP_READER_KEY_TOOLS;loaded_keys[2]=APP_READER_KEY_NEXT;
    app_settings_init();assert(keys_v2&&app_settings_reader_hold_action()==APP_READER_KEY_HOME&&loaded_hold==APP_READER_KEY_HOME);
    // A later explicit refresh mapping survives subsequent starts.
    assert(app_settings_set_reader_hold_action(APP_READER_KEY_REFRESH));
    app_settings_init();assert(app_settings_reader_hold_action()==APP_READER_KEY_REFRESH);
    has_hold=false;
    app_settings_init();assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME);
    assert(app_settings_book_weight()==0);
    assert(app_settings_set_book_weight(2)&&loaded_weight==4);
    s_book_weight=2;app_settings_init();assert(app_settings_book_weight()==2);
    assert(!app_settings_set_book_weight(3));
    commit_fails=true;assert(!app_settings_set_book_weight(-1)&&app_settings_book_weight()==2);commit_fails=false;
    assert(app_settings_set_book_weight(-1));
    loaded_weight=255;has_fine=false;app_settings_init();assert(app_settings_book_weight()==0);
    // Missing/invalid legacy preference preserves the historical hidden bars, once only.
    for (int legacy=-1;legacy<=2;++legacy) {
        durable_chrome=-1;has_open_full=legacy>=0;loaded_open_full=legacy;
        loaded_chrome_visible[0]=loaded_chrome_visible[1]=-1;
        app_settings_init();
        assert_chrome_visibility(legacy==0,legacy==0);
        assert(durable_chrome==(legacy==0?3:0));
        assert(app_settings_set_reader_chrome_visibility(true,false));
        loaded_open_full=1;has_open_full=true;app_settings_init();
        assert_chrome_visibility(true,false); // New switches override the stale fullscreen key.
    }
    durable_chrome=-1;loaded_open_full=1;chrome_write_fail_bar=0;app_settings_init();
    assert_chrome_visibility(false,false);assert(durable_chrome<0);
    chrome_write_fail_bar=-1;app_settings_init();assert(durable_chrome==0);
    assert(app_settings_set_reader_chrome_visibility(false,true));
    app_settings_init();assert_chrome_visibility(false,true);
    assert(app_settings_set_book_weight_fine(1)&&app_settings_book_weight_fine()==1&&loaded_fine==33);
    app_settings_init();assert(app_settings_book_weight_fine()==1);
    assert(!app_settings_set_book_weight_fine(33)&&app_settings_book_weight_fine()==1);
    commit_fails=true;assert(!app_settings_set_book_weight_fine(2)&&app_settings_book_weight_fine()==1);commit_fails=false;
    has_fine=false;loaded_weight=4;app_settings_init();assert(app_settings_book_weight_fine()==32);
    assert(app_settings_set_book_weight(1));
    assert(app_settings_book_antialias()==APP_BOOK_AA_STANDARD);
    assert(app_settings_set_book_antialias(APP_BOOK_AA_OFF)&&loaded_aa==0);
    app_settings_init();assert(app_settings_book_antialias()==APP_BOOK_AA_OFF);
    commit_fails=true;
    assert(!app_settings_set_book_antialias(APP_BOOK_AA_WEAK)&&app_settings_book_antialias()==APP_BOOK_AA_OFF);
    commit_fails=false;
    assert(app_settings_set_book_antialias(APP_BOOK_AA_WEAK)&&loaded_aa==2);
    app_settings_init();assert(app_settings_book_antialias()==APP_BOOK_AA_WEAK);
    assert(!app_settings_set_book_antialias((app_book_antialias_t)3));
    loaded_aa=255;app_settings_init();assert(app_settings_book_antialias()==APP_BOOK_AA_STANDARD);
    assert(app_settings_set_book_antialias(APP_BOOK_AA_OFF));
    app_settings_set_reader_key_preset(1);assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME);
    assert(app_settings_system_contrast() == 100);
    assert(app_settings_book_line_spacing() == 130);
    for (int line=100;line<=200;++line) {
        app_settings_set_book_line_spacing(line);
        s_book_line=130;app_settings_init();
        assert(app_settings_book_line_spacing()==line);
    }
    app_settings_set_book_line_spacing(130);
    // 默认 5 分钟；存过 0（关闭）必须保留，不能被默认值覆盖。
    // The default is five minutes; a stored 0 (off) must survive the default.
    has_idle=false;app_settings_init();assert(app_settings_auto_lock_minutes()==5);
    loaded_idle=0;has_idle=true;app_settings_init();assert(app_settings_auto_lock_minutes()==0);
    loaded_idle=1;app_settings_init();assert(app_settings_auto_lock_minutes()==1);
    has_idle=false;
    // 关机样式默认仅浅睡。/ Shutdown style defaults to light-only.
    assert(app_settings_shutdown_style()==APP_SHUTDOWN_LIGHT);
    assert(app_settings_touch_haptics() && app_settings_haptic_intensity()==APP_HAPTIC_WEAK);

    assert(app_settings_book_indent_adjust()==0);
    app_settings_set_book_indent_adjust(-20);assert(loaded_adjust==0);
    s_book_indent_adjust=20;app_settings_init();assert(app_settings_book_indent_adjust()==-20);
    app_settings_set_book_indent_adjust(20);app_settings_set_book_indent_adjust(21);assert(loaded_adjust==41);
    app_settings_set_book_indent_adjust(-100);assert(loaded_adjust==200&&app_settings_book_indent_adjust()==-100);
    app_settings_set_book_indent_adjust(100);assert(loaded_adjust==120&&app_settings_book_indent_adjust()==100);
    loaded_adjust=255;app_settings_init();assert(app_settings_book_indent_adjust()==0);
    app_settings_set_book_indent_adjust(-7);
    has_keys[0]=has_keys[1]=has_keys[2]=true;
    loaded_keys[0]=APP_READER_KEY_PREV;loaded_keys[1]=APP_READER_KEY_HOME;loaded_keys[2]=APP_READER_KEY_NONE;
    app_settings_init();assert(app_settings_reader_key_action(1)==APP_READER_KEY_HOME);
    loaded_hold=APP_READER_KEY_TOOLS;has_hold=true;
    app_settings_init();assert(app_settings_reader_key_action(1)==APP_READER_KEY_HOME && app_settings_reader_hold_action()==APP_READER_KEY_TOOLS);
    loaded_double=APP_READER_KEY_REFRESH;has_double=true;
    app_settings_init();assert(app_settings_reader_double_action()==APP_READER_KEY_REFRESH);
    loaded_double=APP_READER_KEY_COUNT;
    app_settings_init();assert(app_settings_reader_double_action()==APP_READER_KEY_NONE);
    loaded_hold=APP_READER_KEY_REFRESH;app_settings_init();assert(app_settings_reader_key_action(1)==APP_READER_KEY_HOME);
    test_loaded_fast = 1;
    app_settings_init();
    assert(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER);
    app_settings_set_main_refresh_mode(APP_MAIN_REFRESH_FAST);
    assert(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER && !app_settings_main_fast_refresh());
    loaded_main_mode=1;has_main_mode=true;s_main_refresh=APP_MAIN_REFRESH_NORMAL;
    app_settings_init();assert(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER);
    loaded_main_mode=3;app_settings_init();assert(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER);
    app_settings_set_main_refresh_mode(APP_MAIN_REFRESH_WATER);
    s_main_refresh=APP_MAIN_REFRESH_NORMAL;app_settings_init();assert(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER);
    assert(!app_settings_main_fast_refresh());
    (void)mkdir(APP_SETTINGS_BACKUP_ROOT, 0700);
    (void)remove(BACKUP_FILE);
    (void)remove(BACKUP_PREVIOUS);
    (void)remove(BACKUP_TEMP);
    card_mounted = false;
    assert(app_settings_backup_save() == ESP_ERR_INVALID_STATE);
    card_mounted = true;
    app_settings_set_reader_key_preset(2);
    memset(s_reader_keys,0,sizeof(s_reader_keys));app_settings_init();
    assert(app_settings_reader_key_action(0)==APP_READER_KEY_HOME && app_settings_reader_key_action(1)==APP_READER_KEY_TOOLS && app_settings_reader_key_action(2)==APP_READER_KEY_TOOLS);
    app_settings_set_reader_key_preset(99);assert(app_settings_reader_key_action(0)==APP_READER_KEY_HOME);
    app_settings_set_reader_key_action(0,APP_READER_KEY_COUNT);assert(app_settings_reader_key_action(0)==APP_READER_KEY_HOME);
    int guard_commits=commit_count;
    assert(app_settings_reader_key_action_allowed(2,APP_READER_KEY_REFRESH));
    assert(app_settings_set_reader_key_action(2,APP_READER_KEY_REFRESH));
    assert(commit_count==guard_commits+1&&app_settings_reader_key_action(2)==APP_READER_KEY_REFRESH);
    assert(app_settings_set_reader_hold_action(APP_READER_KEY_TOOLS));
    assert(app_settings_set_reader_key_action(2,APP_READER_KEY_REFRESH));
    assert(app_settings_set_reader_hold_action(APP_READER_KEY_HOME));
    assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME);
    assert(app_settings_set_reader_key_action(0,APP_READER_KEY_TOOLS));
    assert(app_settings_set_reader_hold_action(APP_READER_KEY_REFRESH));
    assert(app_settings_set_reader_key_action(2,APP_READER_KEY_REFRESH));
    commit_fails=true;assert(!app_settings_set_reader_key_action(1,APP_READER_KEY_HOME));
    assert(app_settings_reader_key_action(1)==APP_READER_KEY_TOOLS);commit_fails=false;
    loaded_keys[1]=APP_READER_KEY_LEGACY_FULLSCREEN;

    assert(app_settings_reader_hold_action()==APP_READER_KEY_REFRESH);
    app_settings_set_reader_hold_action(APP_READER_KEY_HOME);
    s_reader_hold_action=APP_READER_KEY_REFRESH;app_settings_init();
    assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME);
    s_system_size = 200;
    s_book_px = 62;
    s_book_tracking = 8;
    s_book_indent = 3;
    app_settings_set_book_indent_adjust(-7);
    s_book_rule_offset = 7; /* +6 px */
    s_reader_full_pages = 5;
    s_reader_turn_effect = 1;
    s_reader_power_turn = true;
    s_reader_volume_turn = true;
    s_reader_up_action = APP_READER_KEY_PREV;
    s_reader_statusbar = false; /* bit BK_IMMERSIVE saves 1 = hidden */
    test_set_reader_bars_hidden(false); /* v18 band remembers windowed entries */
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_MARK); /* v19 band carries the heading style */
    app_settings_set_book_title_size(APP_BOOK_TITLE_SIZE_MAX); /* v20 band carries the heading size */
    s_shelf_style = 3;
    s_shutdown_style = APP_SHUTDOWN_STAGED;
    s_auto_lock_minutes = 5;
    s_home_full_refresh = true;
    s_ble_turner = true;
    s_reader_hold_refresh = true;
    app_settings_set_reader_vertical_turn(true);
    assert(app_settings_reader_vertical_turn());

    strlcpy(s_device_name, "Kiiko Pico", sizeof(s_device_name));
    strlcpy(s_status_signature, "今天也要读书", sizeof(s_status_signature));
    strlcpy(s_avatar, "/sdcard/pictures/missing-avatar.jpg", sizeof(s_avatar));
    strlcpy(s_font, "/sdcard/fonts/missing.ttf", sizeof(s_font));
    s_lock_style = 1;
    strlcpy(s_wallpaper, "/sdcard/pictures/missing.jpg", sizeof(s_wallpaper));
    s_touch_haptics = false;
    s_haptic_intensity = APP_HAPTIC_STRONG;
    // v29 尾部保存四向边距；v30 尾部保存晃动翻页。恢复前先改值，确认都能回来。
    // The v29 tail carries all four margins and the v30 tail the shake switch; change them before restoring so each must return.
    app_settings_set_book_margin_left(96);
    app_settings_set_book_margin_right(12);
    app_settings_set_book_margin_top(18);
    app_settings_set_book_margin_bottom(30);
    app_settings_set_reader_shake_turn(true);
    const uint8_t custom_chrome[6]={APP_READER_SLOT_PAGE,APP_READER_SLOT_DATE,APP_READER_SLOT_BATTERY_ICON,
        APP_READER_SLOT_TITLE,APP_READER_SLOT_CLOCK,APP_READER_SLOT_PERCENT};
    for(unsigned i=0;i<6;++i)assert(app_settings_set_reader_chrome_item(i/3,i%3,custom_chrome[i]));
    assert(app_settings_set_reader_chrome_heights(144,121));
    for(unsigned h=0;h<256;++h)for(unsigned f=0;f<256;++f){
        bool valid=reader_chrome_heights_valid(h,f);
        if(!valid)assert(!app_settings_set_reader_chrome_heights(h,f));
    }
    commit_fails=true;
    assert(!app_settings_set_reader_chrome_heights(80,57));
    assert(app_settings_reader_chrome_height(0)==144&&app_settings_reader_chrome_height(1)==121);
    assert(!app_settings_set_reader_chrome_default()&&!memcmp(s_reader_chrome,custom_chrome,6));
    assert(!app_settings_set_reader_chrome_item(0,0,APP_READER_SLOT_BLANK)&&s_reader_chrome[0]==custom_chrome[0]);
    commit_fails=false;
    assert(app_settings_backup_save() == ESP_OK);
    assert(history_saves == 1);
    FILE *saved = fopen(BACKUP_FILE, "rb");
    assert(saved && fseek(saved, sizeof(settings_backup_v1_t) + 7, SEEK_SET) == 0);
    settings_backup_profile_t saved_profile;
    assert(fread(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    settings_backup_keys_t saved_keys;
    assert(fread(&saved_keys,1,sizeof(saved_keys),saved)==sizeof(saved_keys) && backup_keys_valid(&saved_keys));
    settings_backup_hold_t saved_hold;
    assert(fread(&saved_hold,1,sizeof(saved_hold),saved)==sizeof(saved_hold) && backup_hold_valid(&saved_hold));
    settings_backup_indent_adjust_t saved_adjust;
    assert(fread(&saved_adjust,1,sizeof(saved_adjust),saved)==sizeof(saved_adjust)&&backup_indent_adjust_valid(&saved_adjust));
    settings_backup_weight_t saved_weight;
    assert(fread(&saved_weight,1,sizeof(saved_weight),saved)==sizeof(saved_weight)&&backup_weight_valid(&saved_weight));
    assert(saved_weight.encoded==176);
    settings_backup_wifi_t saved_network;
    assert(fread(&saved_network, 1, sizeof(saved_network), saved) == sizeof(saved_network));
    assert(fclose(saved) == 0);
    assert(!strcmp(saved_profile.device_name, "Kiiko Pico") &&
           !strcmp(saved_profile.status_signature, "今天也要读书") &&
           !strcmp(saved_profile.avatar, "/sdcard/pictures/missing-avatar.jpg"));
    assert(!(saved_profile.home_full_refresh & 64));
    assert(test_loaded_fast == 1);
    assert(backup_wifi_valid(&saved_network) && saved_network.credentials.configured &&
           !strcmp(saved_network.credentials.ssid, "Home_2.4G") &&
           !strcmp(saved_network.credentials.password, "password123"));
    // 旧备份仍可恢复，但退出的极速测试位被忽略；其他配置与网络继续恢复。
    // Accept old backups while ignoring the retired fast-test bit; restore other settings and WiFi.
    saved = fopen(BACKUP_FILE, "r+b");
    settings_backup_v1_t legacy_header; uint8_t legacy_ext[7];
    assert(saved && fread(&legacy_header, 1, sizeof(legacy_header), saved) == sizeof(legacy_header));
    assert(fread(legacy_ext, 1, sizeof(legacy_ext), saved) == sizeof(legacy_ext));
    saved_profile.home_full_refresh |= 64;
    uint32_t legacy_hash = backup_profile_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2], &saved_profile);
    for (int i=0;i<4;++i) saved_profile.checksum[i]=(uint8_t)(legacy_hash>>(8*i));
    assert(fseek(saved, sizeof(legacy_header) + sizeof(legacy_ext), SEEK_SET) == 0);
    assert(fwrite(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    assert(fclose(saved) == 0);
    memset(&saved_wifi, 0, sizeof(saved_wifi));
    saved = fopen(BACKUP_FILE, "r+b");
    assert(saved && fseek(saved, sizeof(settings_backup_v1_t) + 7 +
                            sizeof(settings_backup_profile_t) + sizeof(settings_backup_keys_t) + sizeof(settings_backup_hold_t) + (sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t)) +
                            offsetof(settings_backup_wifi_t, credentials.password), SEEK_SET) == 0);
    assert(fputc('X', saved) != EOF && fclose(saved) == 0);
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE);
    assert(!saved_wifi.configured && wifi_imports == 0);
    saved = fopen(BACKUP_FILE, "r+b");
    assert(saved && fseek(saved, sizeof(settings_backup_v1_t) + 7 +
                            sizeof(settings_backup_profile_t) + sizeof(settings_backup_keys_t) + sizeof(settings_backup_hold_t) + (sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t)), SEEK_SET) == 0);
    assert(fwrite(&saved_network, 1, sizeof(saved_network), saved) == sizeof(saved_network));
    assert(fclose(saved) == 0);
    // 映射损坏或截断必须在任何设置/网络/阅读资料写入前拒绝。
    // Reject damaged mappings before writing settings, networks or history.
    long adjust_at=sizeof(settings_backup_v1_t)+7+sizeof(settings_backup_profile_t)+sizeof(settings_backup_keys_t)+sizeof(settings_backup_hold_t);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,adjust_at,SEEK_SET)==0);
    assert(fputc(41,saved)!=EOF&&fclose(saved)==0);
    int before_bad_adjust=commit_count;assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
    assert(commit_count==before_bad_adjust&&wifi_imports==0&&history_restores==0);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,adjust_at,SEEK_SET)==0);
    assert(fwrite(&saved_adjust,1,sizeof(saved_adjust),saved)==sizeof(saved_adjust)&&fclose(saved)==0);
    long weight_at=adjust_at+(long)sizeof(saved_adjust);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,weight_at,SEEK_SET)==0);
    assert(fputc(5,saved)!=EOF&&fclose(saved)==0);
    int before_bad_weight=commit_count;assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
    assert(commit_count==before_bad_weight&&wifi_imports==0&&history_restores==0);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,weight_at,SEEK_SET)==0);
    assert(fwrite(&saved_weight,1,sizeof(saved_weight),saved)==sizeof(saved_weight)&&fclose(saved)==0);
    long keys_at=sizeof(settings_backup_v1_t)+7+sizeof(settings_backup_profile_t);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,keys_at,SEEK_SET)==0);
    assert(fputc(APP_READER_KEY_COUNT,saved)!=EOF&&fclose(saved)==0);
    int rejected_commits=commit_count;assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
    assert(commit_count==rejected_commits && wifi_imports==0 && history_restores==0);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,keys_at,SEEK_SET)==0);
    assert(fwrite(&saved_keys,1,sizeof(saved_keys),saved)==sizeof(saved_keys)&&fclose(saved)==0);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,keys_at+(long)sizeof(saved_keys),SEEK_SET)==0);
    assert(fputc(APP_READER_KEY_COUNT,saved)!=EOF&&fclose(saved)==0);
    rejected_commits=commit_count;assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
    assert(commit_count==rejected_commits && wifi_imports==0 && history_restores==0);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,keys_at+(long)sizeof(saved_keys),SEEK_SET)==0);
    assert(fwrite(&saved_hold,1,sizeof(saved_hold),saved)==sizeof(saved_hold)&&fclose(saved)==0);
    s_reader_hold_action=APP_READER_KEY_REFRESH;
    s_book_weight=2;
    s_system_size = 120;
    s_book_px = 48;
    s_book_tracking = 2;
    s_book_indent = 0;
    s_book_indent_adjust = 40;
    s_book_rule_offset = 4;
    s_reader_full_pages = 15;
    s_reader_turn_effect = 0;
    s_reader_power_turn = false;
    s_reader_volume_turn = false;
    s_reader_shake_turn = false;
    memset(s_reader_chrome,0,sizeof(s_reader_chrome));
    s_reader_chrome_heights[0]=80;s_reader_chrome_heights[1]=57;
    s_reader_up_action = APP_READER_KEY_NONE;
    s_reader_statusbar = true;
    s_reader_chrome_visible[0] = s_reader_chrome_visible[1] = false; /* dirty value must come back from the backup */
    s_shelf_style = 2;
    s_shutdown_style = APP_SHUTDOWN_FULL;
    s_auto_lock_minutes = 0;
    s_main_refresh=APP_MAIN_REFRESH_NORMAL;
    s_home_full_refresh = false;
    s_ble_turner = false;
    s_reader_hold_refresh = false;
    app_settings_set_reader_vertical_turn(false);

    strlcpy(s_device_name, "Pico", sizeof(s_device_name));
    s_status_signature[0] = 0;
    s_avatar[0] = 0;
    s_lock_style = 0;
    s_wallpaper[0] = 0;
    s_touch_haptics = true;
    s_haptic_intensity = APP_HAPTIC_WEAK;
    app_settings_set_book_margin_left(0);
    app_settings_set_book_margin_right(0);
    app_settings_set_book_margin_top(0);
    app_settings_set_book_margin_bottom(0);
    app_settings_set_reader_key_preset(1);
    const int prior_restore_commits = commit_count;
    assert(app_settings_backup_restore() == ESP_OK);
    assert(history_restores == 1);
    assert(app_settings_book_weight()==1&&app_settings_book_weight_fine()==16);
    assert(app_settings_book_antialias()==APP_BOOK_AA_OFF&&loaded_aa==0);
    assert(app_settings_reader_key_action(0)==APP_READER_KEY_TOOLS && app_settings_reader_key_action(1)==APP_READER_KEY_TOOLS && app_settings_reader_key_action(2)==APP_READER_KEY_REFRESH);
    assert(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER && loaded_main_mode==2);
    assert(app_settings_system_font_size() == 200);
    assert(wifi_imports == 1 && saved_wifi.configured &&
           !strcmp(saved_wifi.ssid, "Home_2.4G") &&
           !strcmp(saved_wifi.password, "password123"));
    assert(app_settings_book_indent_adjust()==-7&&loaded_adjust==13);
    assert(!app_settings_touch_haptics() && app_settings_haptic_intensity()==APP_HAPTIC_STRONG);
    assert(app_settings_book_margin_left()==96 && app_settings_book_margin_right()==12 &&
           app_settings_book_margin_top()==18 && app_settings_book_margin_bottom()==30);
    assert(s_book_px == 62 && s_book_tracking == 8 && s_book_indent == 3 &&
           s_book_rule_offset == 7 && s_reader_full_pages == 5);
    assert(s_reader_turn_effect == 1 && s_reader_power_turn && !s_reader_statusbar && s_shelf_style == 2);
    assert(app_settings_reader_volume_turn());
    assert(app_settings_reader_up_action() == APP_READER_KEY_PREV);
    assert(!test_reader_bars_hidden());
    assert(app_settings_book_title_style() == APP_BOOK_TITLE_STYLE_MARK);
    assert(app_settings_book_title_size() == APP_BOOK_TITLE_SIZE_MAX);
    assert(s_shutdown_style == APP_SHUTDOWN_STAGED && app_settings_auto_lock_minutes() == 5);
    assert(s_ble_turner);
    assert(s_reader_hold_refresh);
    assert(app_settings_reader_vertical_turn());
    assert(app_settings_reader_shake_turn());
    assert(!memcmp(s_reader_chrome,custom_chrome,6));
    assert(app_settings_reader_chrome_height(0)==144&&app_settings_reader_chrome_height(1)==121);

    assert(s_home_full_refresh && !strcmp(s_device_name, "Kiiko Pico") &&
           !strcmp(s_status_signature, "今天也要读书"));
    assert(!s_avatar[0]); /* Missing avatar falls back to the default mark. */
    assert(!s_font[0]); /* Missing external font falls back to built-in. */
    assert(s_lock_style == 0 && !s_wallpaper[0]); /* Missing wallpaper uses ticket. */
    assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME);
    assert(commit_count == prior_restore_commits + 1); /* Restore commits exactly once. */
    app_settings_set_main_refresh_mode(APP_MAIN_REFRESH_FAST);
    assert(app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER);
    assert(app_settings_backup_save()==ESP_OK);
    app_settings_set_main_refresh_mode(APP_MAIN_REFRESH_NORMAL);
    assert(app_settings_backup_restore()==ESP_OK&&app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER);
    // 新格式 v24：题头样式、字号、全屏偏好与中键双击一起往返。
    // New v24 format: heading style, heading size, full-screen preference and middle double press round-trip together.
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_FRAME);
    app_settings_set_book_title_size(APP_BOOK_TITLE_SIZE_MAX);
    test_set_reader_bars_hidden(false);
    app_settings_set_reader_double_action(APP_READER_KEY_TOOLS);
    assert(app_settings_backup_save() == ESP_OK);
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_EMBLEM);
    app_settings_set_book_title_size(APP_BOOK_TITLE_SIZE_MIN);
    test_set_reader_bars_hidden(true);
    app_settings_set_reader_double_action(APP_READER_KEY_NONE);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_book_title_style() == APP_BOOK_TITLE_STYLE_FRAME);
    assert(app_settings_book_title_size() == APP_BOOK_TITLE_SIZE_MAX);
    assert(!test_reader_bars_hidden());
    assert(app_settings_reader_double_action() == APP_READER_KEY_TOOLS);
    assert(app_settings_backup_save() == ESP_OK);
    // 上游 K=20 备份只有 bookmark，没有本地 21..24 扩展：降级后其余字段照旧，本地扩展回落默认。
    // An upstream K=20 backup has only bookmark, not the local 21..24 extensions; drop them and expect defaults.
    saved = fopen(BACKUP_FILE, "r+b");
    assert(saved && fread(&legacy_header, 1, sizeof(legacy_header), saved) == sizeof(legacy_header));
    assert(fread(legacy_ext, 1, sizeof(legacy_ext), saved) == sizeof(legacy_ext));
    assert(fread(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    assert(fread(&saved_keys, 1, sizeof(saved_keys), saved) == sizeof(saved_keys));
    assert(fread(&saved_hold, 1, sizeof(saved_hold), saved) == sizeof(saved_hold));
    long local_fields_at = ftell(saved) + (long)(sizeof(settings_backup_indent_adjust_t) + sizeof(settings_backup_weight_t) +
                                               sizeof(settings_backup_wifi_t) + sizeof(settings_backup_background_t) +
                                               sizeof(settings_backup_home_t) + sizeof(settings_backup_background_t));
    const long local_band = (long)(sizeof(settings_backup_open_full_t) + sizeof(settings_backup_title_style_t) +
                                   sizeof(settings_backup_title_size_t) + sizeof(settings_backup_double_t) +
                                   sizeof(settings_backup_volume_t) + sizeof(settings_backup_up_t) +
                                   sizeof(settings_backup_book_fonts_t) + sizeof(settings_backup_book_vertical_t) +
                                   sizeof(settings_backup_shutdown_style_t) + sizeof(settings_backup_haptic_t) +
                                   sizeof(settings_backup_margins_t) + sizeof(settings_backup_shake_t) +
                                  sizeof(settings_backup_chrome_t) + sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t));
    assert(fseek(saved, 0, SEEK_END) == 0);
    long newest_end = ftell(saved);
    size_t newest_tail = (size_t)(newest_end - local_fields_at - local_band);
    uint8_t *newest_bytes = malloc(newest_tail ? newest_tail : 1);
    assert(newest_bytes);
    assert(fseek(saved, local_fields_at + local_band, SEEK_SET) == 0 &&
           fread(newest_bytes, 1, newest_tail, saved) == newest_tail);
    memcpy(legacy_header.magic, "PICOSETK", 8);
    backup_seal(&legacy_header);
    uint32_t k_ext_hash = backup_shutdown_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2]);
    for (int i = 0; i < 4; ++i) legacy_ext[i + 3] = (uint8_t)(k_ext_hash >> (8 * i));
    uint32_t k_profile_hash = backup_profile_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2], &saved_profile);
    for (int i = 0; i < 4; ++i) saved_profile.checksum[i] = (uint8_t)(k_profile_hash >> (8 * i));
    rewind(saved);
    assert(fwrite(&legacy_header, 1, sizeof(legacy_header), saved) == sizeof(legacy_header));
    assert(fwrite(legacy_ext, 1, sizeof(legacy_ext), saved) == sizeof(legacy_ext));
    assert(fwrite(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    assert(fwrite(&saved_keys, 1, sizeof(saved_keys), saved) == sizeof(saved_keys));
    assert(fwrite(&saved_hold, 1, sizeof(saved_hold), saved) == sizeof(saved_hold));
    assert(fseek(saved, local_fields_at, SEEK_SET) == 0);
    assert(fwrite(newest_bytes, 1, newest_tail, saved) == newest_tail);
    free(newest_bytes);
    assert(fflush(saved) == 0 && ftruncate(fileno(saved), newest_end - local_band) == 0 && fclose(saved) == 0);
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_EMBLEM);
    app_settings_set_book_title_size(APP_BOOK_TITLE_SIZE_MIN);
    test_set_reader_bars_hidden(false);
    app_settings_set_reader_double_action(APP_READER_KEY_NONE);
    app_settings_set_reader_up_action(APP_READER_KEY_NEXT);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_book_title_style() == APP_BOOK_TITLE_STYLE_PLAIN);
    assert(app_settings_book_title_size() == APP_BOOK_TITLE_SIZE_DEFAULT);
    assert(test_reader_bars_hidden());
    assert(app_settings_reader_double_action() == APP_READER_KEY_NONE);
    assert(app_settings_reader_up_action() == APP_READER_KEY_NONE);
    assert(app_settings_backup_save() == ESP_OK);
    // 旧本地 L=21：18 open_full、19 title_style、20 title_size、21 double_action，且无 bookmark。
    // Old local L=21: 18 open_full, 19 title_style, 20 title_size, 21 double_action, without bookmark.
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_FRAME);
    app_settings_set_book_title_size(APP_BOOK_TITLE_SIZE_MAX);
    test_set_reader_bars_hidden(false);
    app_settings_set_reader_double_action(APP_READER_KEY_TOOLS);
    app_settings_set_book_margin_left(48);
    app_settings_set_book_margin_right(48);
    app_settings_set_book_margin_top(48);
    app_settings_set_book_margin_bottom(48);
    app_settings_set_book_tracking(15);
    assert(app_settings_backup_save() == ESP_OK);
    saved = fopen(BACKUP_FILE, "r+b");
    assert(saved && fread(&legacy_header, 1, sizeof(legacy_header), saved) == sizeof(legacy_header));
    assert(fread(legacy_ext, 1, sizeof(legacy_ext), saved) == sizeof(legacy_ext));
    assert(fread(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    assert(fread(&saved_keys, 1, sizeof(saved_keys), saved) == sizeof(saved_keys));
    assert(fread(&saved_hold, 1, sizeof(saved_hold), saved) == sizeof(saved_hold));
    long bookmark_at = ftell(saved) + (long)(sizeof(settings_backup_indent_adjust_t) + sizeof(settings_backup_weight_t) +
        sizeof(settings_backup_wifi_t) + sizeof(settings_backup_background_t) + sizeof(settings_backup_home_t));
    long local_at = bookmark_at + (long)sizeof(settings_backup_background_t);
    assert(fseek(saved, 0, SEEK_END) == 0);
    long legacy_end = ftell(saved);
    size_t legacy_tail = (size_t)(legacy_end - local_at);
    const size_t l_band = sizeof(settings_backup_open_full_t) + sizeof(settings_backup_title_style_t) +
                          sizeof(settings_backup_title_size_t) + sizeof(settings_backup_double_t);
    uint8_t *legacy_bytes = malloc(legacy_tail ? legacy_tail : 1);
    assert(legacy_bytes);
    assert(fseek(saved, local_at, SEEK_SET) == 0 && fread(legacy_bytes, 1, legacy_tail, saved) == legacy_tail);
    // L=21 在双击块后没有音量键、上键与 v27 块：摘掉它们，历史块紧跟双击块。
    // The L=21 layout has none of the volume, up-key or v27 blocks after the double press: drop
    // them so history follows directly.
    const size_t dropped_blocks = sizeof(settings_backup_volume_t) + sizeof(settings_backup_up_t) +
                                  sizeof(settings_backup_book_fonts_t) + sizeof(settings_backup_book_vertical_t) +
                                  sizeof(settings_backup_shutdown_style_t) + sizeof(settings_backup_haptic_t) +
                                  sizeof(settings_backup_margins_t) + sizeof(settings_backup_shake_t) +
                                  sizeof(settings_backup_chrome_t) + sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t);
    memmove(legacy_bytes + l_band, legacy_bytes + l_band + dropped_blocks,
            legacy_tail - l_band - dropped_blocks);
    legacy_tail -= dropped_blocks;
    legacy_end -= (long)dropped_blocks;
    memcpy(legacy_header.magic, "PICOSETL", 8);
    legacy_header.flags[BK_TRACKING] = 2; // 旧本地 0 px / old local 0 px
    legacy_header.flags[BK_MARGIN] = 60;  // 恢复时夹到 48 / clamped to 48 on restore
    backup_seal(&legacy_header);
    uint32_t l_ext_hash = backup_shutdown_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2]);
    for (int i = 0; i < 4; ++i) legacy_ext[i + 3] = (uint8_t)(l_ext_hash >> (8 * i));
    uint32_t l_profile_hash = backup_profile_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2], &saved_profile);
    for (int i = 0; i < 4; ++i) saved_profile.checksum[i] = (uint8_t)(l_profile_hash >> (8 * i));
    rewind(saved);
    assert(fwrite(&legacy_header, 1, sizeof(legacy_header), saved) == sizeof(legacy_header));
    assert(fwrite(legacy_ext, 1, sizeof(legacy_ext), saved) == sizeof(legacy_ext));
    assert(fwrite(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    assert(fwrite(&saved_keys, 1, sizeof(saved_keys), saved) == sizeof(saved_keys));
    assert(fwrite(&saved_hold, 1, sizeof(saved_hold), saved) == sizeof(saved_hold));
    assert(fseek(saved, bookmark_at, SEEK_SET) == 0);
    assert(fwrite(legacy_bytes, 1, legacy_tail, saved) == legacy_tail);
    free(legacy_bytes);
    assert(fflush(saved) == 0 && ftruncate(fileno(saved), legacy_end - (long)sizeof(settings_backup_background_t)) == 0 && fclose(saved) == 0);
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_EMBLEM);
    app_settings_set_book_title_size(APP_BOOK_TITLE_SIZE_MIN);
    test_set_reader_bars_hidden(true);
    app_settings_set_reader_double_action(APP_READER_KEY_NONE);
    app_settings_set_book_margin_left(0);
    app_settings_set_book_margin_right(0);
    app_settings_set_book_margin_top(0);
    app_settings_set_book_margin_bottom(0);
    app_settings_set_book_tracking(0);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_book_title_style() == APP_BOOK_TITLE_STYLE_FRAME);
    assert(app_settings_book_title_size() == APP_BOOK_TITLE_SIZE_MAX);
    assert(!test_reader_bars_hidden());
    assert(app_settings_reader_double_action() == APP_READER_KEY_TOOLS);
    assert(app_settings_book_margin_left() == 48 && app_settings_book_margin_right() == 48 &&
           app_settings_book_margin_top() == 0 && app_settings_book_margin_bottom() == 0);
    assert(app_settings_book_tracking() == 15);
    assert(app_settings_backup_save() == ESP_OK);
    // v11 没有微调块；保留映射、网络及阅读记录，微调安全回到0。
    // V11 lacks the adjustment block; retain keys/network/history, defaulting adjustment to zero.
    saved=fopen(BACKUP_FILE,"r+b");assert(saved);
    assert(fread(&legacy_header,1,sizeof(legacy_header),saved)==sizeof(legacy_header));
    assert(fread(legacy_ext,1,sizeof(legacy_ext),saved)==sizeof(legacy_ext));
    assert(fread(&saved_profile,1,sizeof(saved_profile),saved)==sizeof(saved_profile));
    assert(fread(&saved_keys,1,sizeof(saved_keys),saved)==sizeof(saved_keys));
    assert(fread(&saved_hold,1,sizeof(saved_hold),saved)==sizeof(saved_hold));
    long v11_adjust_at=ftell(saved);
    assert(fseek(saved,(long)(sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t)),SEEK_CUR)==0);
    long v11_network_at=ftell(saved);assert(fseek(saved,0,SEEK_END)==0);long v12_end=ftell(saved);
    size_t v11_tail_bytes=(size_t)(v12_end-v11_network_at);uint8_t *v11_tail=malloc(v11_tail_bytes);assert(v11_tail);
    assert(fseek(saved,v11_network_at,SEEK_SET)==0&&fread(v11_tail,1,v11_tail_bytes,saved)==v11_tail_bytes);
    /* 旧格式没有背景和首页组件块。/ Legacy tails omit background and Home blocks. */
    memmove(v11_tail+sizeof(settings_backup_wifi_t), v11_tail+sizeof(settings_backup_wifi_t)+(LEGACY_TAIL_BLOCKS), v11_tail_bytes-sizeof(settings_backup_wifi_t)-(LEGACY_TAIL_BLOCKS));
    v11_tail_bytes-=(LEGACY_TAIL_BLOCKS);v12_end-=(long)(LEGACY_TAIL_BLOCKS);
    memcpy(legacy_header.magic,"PICOSETB",8);legacy_header.flags[BK_TRACKING]=2;backup_seal(&legacy_header);    uint32_t v11_hash=backup_shutdown_checksum(&legacy_header,legacy_ext[0],legacy_ext[1],legacy_ext[2]);
    for(int i=0;i<4;++i)legacy_ext[i+3]=(uint8_t)(v11_hash>>(8*i));
    v11_hash=backup_profile_checksum(&legacy_header,legacy_ext[0],legacy_ext[1],legacy_ext[2],&saved_profile);
    for(int i=0;i<4;++i)saved_profile.checksum[i]=(uint8_t)(v11_hash>>(8*i));
    rewind(saved);assert(fwrite(&legacy_header,1,sizeof(legacy_header),saved)==sizeof(legacy_header));
    assert(fwrite(legacy_ext,1,sizeof(legacy_ext),saved)==sizeof(legacy_ext));
    assert(fwrite(&saved_profile,1,sizeof(saved_profile),saved)==sizeof(saved_profile));
    assert(fwrite(&saved_keys,1,sizeof(saved_keys),saved)==sizeof(saved_keys));
    assert(fwrite(&saved_hold,1,sizeof(saved_hold),saved)==sizeof(saved_hold));
    assert(ftell(saved)==v11_adjust_at&&fwrite(v11_tail,1,v11_tail_bytes,saved)==v11_tail_bytes);free(v11_tail);
    assert(fflush(saved)==0&&ftruncate(fileno(saved),v12_end-(long)(sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t)))==0&&fclose(saved)==0);
    app_settings_set_book_indent_adjust(12);
    assert(app_settings_backup_restore()==ESP_OK&&app_settings_book_indent_adjust()==0&&loaded_adjust==20&&app_settings_book_weight()==0&&app_settings_book_antialias()==APP_BOOK_AA_STANDARD);
    assert(app_settings_reader_hold_action()==saved_hold.action&&app_settings_reader_key_action(0)==saved_keys.actions[0]);
    assert(app_settings_backup_save()==ESP_OK);
    // v10 按键/网络/阅读数据不变；缺少长按块时恢复返回首页。
    // Preserve v10 mappings/network/history; absent hold blocks default to home.
    saved=fopen(BACKUP_FILE,"r+b");assert(saved);
    assert(fread(&legacy_header,1,sizeof(legacy_header),saved)==sizeof(legacy_header));
    assert(fread(legacy_ext,1,sizeof(legacy_ext),saved)==sizeof(legacy_ext));
    assert(fread(&saved_profile,1,sizeof(saved_profile),saved)==sizeof(saved_profile));
    assert(fread(&saved_keys,1,sizeof(saved_keys),saved)==sizeof(saved_keys));
    long v10_tail_start=ftell(saved)+(long)sizeof(settings_backup_hold_t)+(long)(sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t));
    assert(fseek(saved,0,SEEK_END)==0);long v11_end=ftell(saved);
    size_t v10_tail_size=(size_t)(v11_end-v10_tail_start);uint8_t *v10_tail=malloc(v10_tail_size);assert(v10_tail);
    assert(fseek(saved,v10_tail_start,SEEK_SET)==0&&fread(v10_tail,1,v10_tail_size,saved)==v10_tail_size);
    /* 旧格式没有背景和首页组件块。/ Legacy tails omit background and Home blocks. */
    memmove(v10_tail+sizeof(settings_backup_wifi_t), v10_tail+sizeof(settings_backup_wifi_t)+(LEGACY_TAIL_BLOCKS), v10_tail_size-sizeof(settings_backup_wifi_t)-(LEGACY_TAIL_BLOCKS));
    v10_tail_size-=(LEGACY_TAIL_BLOCKS);v11_end-=(long)(LEGACY_TAIL_BLOCKS);    saved_keys.actions[0]=APP_READER_KEY_HOME;saved_keys.actions[1]=APP_READER_KEY_LEGACY_FULLSCREEN;saved_keys.actions[2]=APP_READER_KEY_REFRESH;
    uint32_t missing_tools_hash=backup_keys_checksum(&saved_keys);
    for(int i=0;i<4;++i)saved_keys.checksum[i]=(uint8_t)(missing_tools_hash>>(i*8));
    memcpy(legacy_header.magic,"PICOSETA",8);legacy_header.flags[BK_TRACKING]=4;backup_seal(&legacy_header);
    uint32_t v10_ext_hash=backup_shutdown_checksum(&legacy_header,legacy_ext[0],legacy_ext[1],legacy_ext[2]);
    for(int i=0;i<4;++i)legacy_ext[i+3]=(uint8_t)(v10_ext_hash>>(i*8));
    uint32_t v10_profile_hash=backup_profile_checksum(&legacy_header,legacy_ext[0],legacy_ext[1],legacy_ext[2],&saved_profile);
    for(int i=0;i<4;++i)saved_profile.checksum[i]=(uint8_t)(v10_profile_hash>>(i*8));
    rewind(saved);assert(fwrite(&legacy_header,1,sizeof(legacy_header),saved)==sizeof(legacy_header));
    assert(fwrite(legacy_ext,1,sizeof(legacy_ext),saved)==sizeof(legacy_ext));
    assert(fwrite(&saved_profile,1,sizeof(saved_profile),saved)==sizeof(saved_profile));
    assert(fwrite(&saved_keys,1,sizeof(saved_keys),saved)==sizeof(saved_keys));
    assert(fwrite(v10_tail,1,v10_tail_size,saved)==v10_tail_size);free(v10_tail);assert(fflush(saved)==0);
    assert(ftruncate(fileno(saved),v11_end-(long)sizeof(settings_backup_hold_t)-(long)(sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t)))==0&&fclose(saved)==0);
    unsigned prior_wifi=wifi_imports,prior_history=history_restores;
    s_reader_hold_action=APP_READER_KEY_HOME;assert(app_settings_backup_restore()==ESP_OK);
    assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME && app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER && app_settings_book_indent_adjust()==0);
    assert(wifi_imports==prior_wifi+1&&history_restores==prior_history+1);
    assert(app_settings_reader_key_action(0)==saved_keys.actions[0]&&app_settings_reader_key_action(1)==reader_action_migrate(saved_keys.actions[1])&&app_settings_reader_key_action(2)==saved_keys.actions[2]);
    assert(app_settings_backup_save()==ESP_OK); // Continue v8 conversion from current v11.
    // v8 的旧实验位不启用新模式，既有备份仍可恢复。
    // A v8 retired-test bit cannot enable a new mode; existing backups remain readable.
    saved=fopen(BACKUP_FILE,"r+b");assert(saved);
    assert(fread(&legacy_header,1,sizeof(legacy_header),saved)==sizeof(legacy_header));
    assert(fread(legacy_ext,1,sizeof(legacy_ext),saved)==sizeof(legacy_ext));
    assert(fread(&saved_profile,1,sizeof(saved_profile),saved)==sizeof(saved_profile));
    memcpy(legacy_header.magic,"PICOSET8",8);legacy_header.flags[BK_TRACKING]=4;backup_seal(&legacy_header);legacy_ext[2]&=7;
    uint32_t ext_hash=backup_shutdown_checksum(&legacy_header,legacy_ext[0],legacy_ext[1],legacy_ext[2]);
    for(int i=0;i<4;++i)legacy_ext[i+3]=(uint8_t)(ext_hash>>(i*8));
    saved_profile.home_full_refresh=(saved_profile.home_full_refresh&127)|64;
    legacy_hash=backup_profile_checksum(&legacy_header,legacy_ext[0],legacy_ext[1],legacy_ext[2],&saved_profile);
    for(int i=0;i<4;++i)saved_profile.checksum[i]=(uint8_t)(legacy_hash>>(i*8));
    long tail_start=ftell(saved)+(long)sizeof(settings_backup_keys_t)+(long)sizeof(settings_backup_hold_t)+(long)(sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t));
    assert(fseek(saved,0,SEEK_END)==0);long file_end=ftell(saved);
    size_t tail_size=(size_t)(file_end-tail_start);uint8_t *tail=malloc(tail_size);assert(tail);
    assert(fseek(saved,tail_start,SEEK_SET)==0&&fread(tail,1,tail_size,saved)==tail_size);
    /* 旧格式没有背景和首页组件块。/ Legacy tails omit background and Home blocks. */
    memmove(tail+sizeof(settings_backup_wifi_t), tail+sizeof(settings_backup_wifi_t)+(LEGACY_TAIL_BLOCKS), tail_size-sizeof(settings_backup_wifi_t)-(LEGACY_TAIL_BLOCKS));
    tail_size-=(LEGACY_TAIL_BLOCKS);file_end-=(long)(LEGACY_TAIL_BLOCKS);    rewind(saved);assert(fwrite(&legacy_header,1,sizeof(legacy_header),saved)==sizeof(legacy_header));
    assert(fwrite(legacy_ext,1,sizeof(legacy_ext),saved)==sizeof(legacy_ext));
    assert(fwrite(&saved_profile,1,sizeof(saved_profile),saved)==sizeof(saved_profile));
    assert(fwrite(tail,1,tail_size,saved)==tail_size);free(tail);assert(fflush(saved)==0);
    assert(ftruncate(fileno(saved),file_end-(long)sizeof(settings_backup_keys_t)-(long)sizeof(settings_backup_hold_t)-(long)(sizeof(settings_backup_indent_adjust_t)+sizeof(settings_backup_weight_t)))==0);assert(fclose(saved)==0);
    assert(app_settings_backup_restore()==ESP_OK&&app_settings_main_refresh_mode()==APP_MAIN_REFRESH_WATER);
    assert(app_settings_reader_key_action(0)==APP_READER_KEY_PREV && app_settings_reader_key_action(1)==APP_READER_KEY_TOOLS && app_settings_reader_key_action(2)==APP_READER_KEY_NEXT);
    assert(app_settings_reader_hold_action()==APP_READER_KEY_HOME);
    app_settings_set_reader_full_pages(30);
    assert(s_reader_full_pages == 30);
    app_settings_set_reader_full_pages(0);
    assert(s_reader_full_pages == 0);
    app_settings_set_book_reading_line_offset(-8);
    assert(app_settings_book_reading_line_offset() == -8);
    app_settings_set_book_reading_line_offset(7); /* Reject odd-pixel shifts. */
    assert(app_settings_book_reading_line_offset() == -8);

    // 长按是唯一工具栏入口的完整备份必须保持三键自定义，而不能强制覆盖中键短按。
    // A backup with hold as its only toolbar entry must retain all three short actions.
    assert(app_settings_set_reader_hold_action(APP_READER_KEY_TOOLS));
    assert(app_settings_set_reader_key_action(1,APP_READER_KEY_HOME));
    assert(app_settings_backup_save()==ESP_OK);
    app_settings_set_reader_key_preset(1);
    assert(app_settings_backup_restore()==ESP_OK);
    assert(app_settings_reader_key_action(1)==APP_READER_KEY_HOME && app_settings_reader_hold_action()==APP_READER_KEY_TOOLS);
    // 中键双击与单击/长按一起保存、恢复；提交失败不改内存。
    // The middle double action saves and restores alongside click/hold, and a failed commit keeps RAM unchanged.
    assert(app_settings_set_reader_double_action(APP_READER_KEY_TOOLS));
    assert(app_settings_reader_double_action()==APP_READER_KEY_TOOLS);
    assert(app_settings_backup_save()==ESP_OK);
    app_settings_set_reader_double_action(APP_READER_KEY_NONE);
    assert(app_settings_backup_restore()==ESP_OK);
    assert(app_settings_reader_double_action()==APP_READER_KEY_TOOLS);
    commit_fails=true;assert(!app_settings_set_reader_double_action(APP_READER_KEY_HOME));commit_fails=false;
    assert(app_settings_reader_double_action()==APP_READER_KEY_TOOLS);
    app_settings_set_reader_double_action(APP_READER_KEY_NONE);
    assert(app_settings_set_reader_hold_action(APP_READER_KEY_NONE));
    // 无工具栏按键的映射在保存、恢复和重启后保持不变；固定上滑入口由阅读控制测试覆盖。
    // A mapping without toolbar keys survives save/restore/reboot; reader-control tests cover the invariant swipe entry.
    assert(app_settings_set_reader_key_action(0,APP_READER_KEY_PREV));
    assert(app_settings_set_reader_key_action(1,APP_READER_KEY_HOME));
    assert(app_settings_set_reader_key_action(2,APP_READER_KEY_NEXT));
    assert(app_settings_backup_save()==ESP_OK);app_settings_set_reader_key_preset(1);
    assert(app_settings_backup_restore()==ESP_OK);app_settings_init();
    assert(app_settings_reader_hold_action()==APP_READER_KEY_NONE&&app_settings_reader_key_action(1)==APP_READER_KEY_HOME);
    assert(app_settings_reader_key_action_allowed(4,APP_READER_KEY_TOOLS));
    assert(app_settings_reader_key_action_allowed(5,APP_READER_KEY_TOOLS));
    assert(!app_settings_reader_key_action_allowed(6,APP_READER_KEY_TOOLS));
    assert(!app_settings_reader_key_action_allowed(0,APP_READER_KEY_COUNT));
    app_settings_set_reader_key_preset(1);
    s_book_px = 70;
    assert(app_settings_backup_save() == ESP_OK); /* Overwrite an existing backup. */
    s_book_px = 48;
    commit_fails = true;
    strlcpy(saved_wifi.ssid, "Other_2.4G", sizeof(saved_wifi.ssid));
    assert(app_settings_backup_restore() == ESP_FAIL);
    assert(s_book_px == 48); /* RAM state is unchanged on commit failure. */
    assert(!strcmp(saved_wifi.ssid, "Other_2.4G"));
    commit_fails = false;
    assert(app_settings_backup_restore() == ESP_OK && s_book_px == 70 &&
           s_reader_full_pages == 0 && app_settings_book_reading_line_offset() == -8 &&
           s_shutdown_style == APP_SHUTDOWN_STAGED);
    assert(!strcmp(saved_wifi.ssid, "Home_2.4G"));

    /* PICOSET3 backups predate the shutdown choice and restore the safe off default. */
    FILE *file = fopen(BACKUP_FILE, "rb");
    assert(file);
    settings_backup_v1_t legacy;
    assert(fread(&legacy, 1, sizeof(legacy), file) == sizeof(legacy));
    assert(fclose(file) == 0);
    memcpy(legacy.magic, "PICOSET3", sizeof(legacy.magic));
    if(backup_version(&legacy)<19)legacy.flags[BK_TRACKING]=4;
    strlcpy(legacy.books_dir,"/sdcard/legacy/books",sizeof(legacy.books_dir));
    strlcpy(legacy.fonts_dir,"/sdcard/legacy/fonts",sizeof(legacy.fonts_dir));
    backup_seal(&legacy);
    uint8_t v3_extension[6] = {3, 4};
    uint32_t v3_hash = backup_rule_offset_checksum(&legacy, v3_extension[0], v3_extension[1]);
    for (int i = 0; i < 4; ++i) v3_extension[i + 2] = (uint8_t)(v3_hash >> (i * 8));
    file = fopen(BACKUP_FILE, "wb");
    assert(file);
    assert(fwrite(&legacy, 1, sizeof(legacy), file) == sizeof(legacy));
    assert(fwrite(v3_extension, 1, sizeof(v3_extension), file) == sizeof(v3_extension));
    assert(fclose(file) == 0);
    /* 彻底断电档已移除：旧备份里的 FULL 一律迁移为彻底关机。/ Full-off is retired: legacy FULL in backups migrates to full off. */
    assert(app_settings_backup_restore() == ESP_OK && s_shutdown_style == APP_SHUTDOWN_STAGED);
    assert(!strcmp(app_settings_device_name(), "mogo"));
    assert(!strcmp(app_settings_books_dir(),"/sdcard/books")&&!strcmp(app_settings_fonts_dir(),"/sdcard/fonts"));
    app_settings_init();
    assert(!strcmp(app_settings_books_dir(),"/sdcard/books")&&!strcmp(app_settings_fonts_dir(),"/sdcard/fonts"));
    assert(!s_home_full_refresh && !strcmp(s_device_name, "mogo") && !s_status_signature[0]);
    assert(!strcmp(saved_wifi.ssid, "Home_2.4G")); /* Old backups leave network alone. */

    /* Existing PICOSET2 backups remain readable, with centered guide lines. */
    file = fopen(BACKUP_FILE, "rb");
    assert(file);
    assert(fread(&legacy, 1, sizeof(legacy), file) == sizeof(legacy));
    assert(fclose(file) == 0);
    memcpy(legacy.magic, "PICOSET2", sizeof(legacy.magic));
    if(backup_version(&legacy)<19)legacy.flags[BK_TRACKING]=4;
    backup_seal(&legacy);
    uint8_t old_extension[5] = {3};
    uint32_t old_hash = backup_indent_checksum(&legacy, old_extension[0]);
    for (int i = 0; i < 4; ++i) old_extension[i + 1] = (uint8_t)(old_hash >> (i * 8));
    file = fopen(BACKUP_FILE, "wb");
    assert(file);
    assert(fwrite(&legacy, 1, sizeof(legacy), file) == sizeof(legacy));
    assert(fwrite(old_extension, 1, sizeof(old_extension), file) == sizeof(old_extension));
    assert(fclose(file) == 0);
    s_book_rule_offset = 0;
    assert(app_settings_backup_restore() == ESP_OK && s_book_rule_offset == 4 && !s_reader_hold_refresh);
    assert(!app_settings_reader_vertical_turn());

    /* Existing PICOSET1 backups remain readable and use the two-em default. */
    file = fopen(BACKUP_FILE, "rb");
    assert(file);
    assert(fread(&legacy, 1, sizeof(legacy), file) == sizeof(legacy));
    assert(fclose(file) == 0);
    memcpy(legacy.magic, "PICOSET1", sizeof(legacy.magic));
    if(backup_version(&legacy)<19)legacy.flags[BK_TRACKING]=4;
    backup_seal(&legacy);
    file = fopen(BACKUP_FILE, "wb");
    assert(file);
    assert(fwrite(&legacy, 1, sizeof(legacy), file) == sizeof(legacy));
    assert(fclose(file) == 0);
    s_book_indent = 0;
    assert(app_settings_backup_restore() == ESP_OK && s_book_indent == 2);
    /* A backup without a configured network clears an existing saved network. */
    memset(&saved_wifi, 0, sizeof(saved_wifi));
    assert(app_settings_backup_save() == ESP_OK);
    saved_wifi.configured = 1;
    strlcpy(saved_wifi.ssid, "Temporary", sizeof(saved_wifi.ssid));
    strlcpy(saved_wifi.password, "temporary123", sizeof(saved_wifi.password));
    assert(app_settings_backup_restore() == ESP_OK && saved_wifi.configured && !strcmp(saved_wifi.ssid, "Temporary"));

    file = fopen(BACKUP_FILE, "r+b");
    assert(file);
    assert(fputc('X', file) != EOF);
    assert(fclose(file) == 0);
    s_book_px = 48;
    assert(app_settings_backup_restore() == ESP_ERR_INVALID_RESPONSE);
    assert(s_book_px == 48);
    assert(remove(BACKUP_FILE) == 0);
    assert(app_settings_backup_restore() == ESP_ERR_NOT_FOUND);
    for (int percent = 100; percent <= 200; percent += 10) {
        app_settings_set_system_font_size((uint8_t)percent);
        assert(app_settings_system_font_size() == percent);
    }
    app_settings_set_system_font_size(210);
    app_settings_set_system_font_size(195);
    assert(app_settings_system_font_size() == 200);
    // 保存失败保留当前字体和字号；同步阅读字体只在确认后单独保存。
    // Failed commits retain the current fonts and scale; reading-font sync is a separate confirmed write.
    app_settings_set_system_font_path("/sdcard/fonts/System.ttf");
    app_settings_set_font_path("/sdcard/fonts/Reading.ttf");
    app_settings_set_system_font_size(150);
    commit_fails = true;
    app_settings_set_system_font_path("/sdcard/fonts/Other.ttf");
    app_settings_set_font_path("/sdcard/fonts/Other.ttf");
    app_settings_set_system_font_size(200);
    assert(!strcmp(app_settings_system_font_path(), "/sdcard/fonts/System.ttf"));
    assert(!strcmp(app_settings_font_path(), "/sdcard/fonts/Reading.ttf"));
    assert(app_settings_system_font_size() == 150);
    commit_fails = false;
    char too_long_font[256];
    memset(too_long_font, 'x', sizeof(too_long_font)-1);
    too_long_font[sizeof(too_long_font)-1] = 0;
    app_settings_set_system_font_path(too_long_font);
    app_settings_set_font_path(too_long_font);
    assert(!strcmp(app_settings_system_font_path(), "/sdcard/fonts/System.ttf"));
    assert(!strcmp(app_settings_font_path(), "/sdcard/fonts/Reading.ttf"));
    app_settings_set_system_font_path("");
    app_settings_set_font_path("");
    assert(!app_settings_system_font_path()[0] && !app_settings_font_path()[0]);
    test_loaded_system_size = 180; s_system_size = 120;
    app_settings_init(); assert(app_settings_system_font_size() == 180);
    test_loaded_system_size = 200; s_system_size = 120;
    app_settings_init(); assert(app_settings_system_font_size() == 200);


    // 已删除的3/4样式回退到亚克力，深色书轨1迁移到无架九宫格，其余保持原选择。
    // Retired styles 3/4 fall back to acrylic, dark-rail 1 migrates to the clean grid.
    for (int style=1;style<=APP_SHELF_STYLE_CLEAN;++style) {
        const int expect_style=style==1?APP_SHELF_STYLE_CLEAN:(style==3||style==4)?2:style;
        loaded_shelf=style;loaded_shelf_v22=true;s_shelf_style=1;
        app_settings_init();assert(app_settings_shelf_style()==expect_style);
        assert(loaded_shelf==expect_style);
        if (style == APP_SHELF_STYLE_NOTEPAD) {
            app_settings_set_shelf_style(1);
            app_settings_set_shelf_style(style);
            app_settings_set_shelf_style(style + 2);
            assert(s_shelf_style == style && loaded_shelf == style);
            assert(settings_backup_save_file(true)==ESP_OK);
        } else {
            s_shelf_style=(uint8_t)style;
            assert(app_settings_backup_save()==ESP_OK);
        }
        s_shelf_style=1;assert(app_settings_backup_restore()==ESP_OK);
        assert(app_settings_shelf_style()==expect_style);
    }
    for (unsigned style=0;style<3;++style) {
        app_settings_set_lock_style((uint8_t)style);
        s_lock_style=99;app_settings_init();assert(app_settings_lock_style()==style);
    }
    app_settings_set_lock_style(2);s_wallpaper[0]=0;
    assert(app_settings_backup_save()==ESP_OK);
    s_lock_style=0;assert(app_settings_backup_restore()==ESP_OK&&app_settings_lock_style()==2);
    assert(loaded_lock==2&&!s_wallpaper[0]);
    s_home_component=(app_home_component_t)3;assert(app_settings_backup_save()==ESP_OK);
    s_home_component=APP_HOME_KEHAI;assert(app_settings_backup_restore()==ESP_OK&&app_settings_home_component()==APP_HOME_CLOCK);
    assert(remove(BACKUP_FILE)==0);
    for(unsigned old=0;old<=4;++old){has_tracking=true;loaded_tracking=old;app_settings_init();assert(app_settings_book_tracking()==old*2-4-APP_BOOK_TRACK_MIN);}
    for(unsigned old=128;old<=148;++old){
        has_tracking=true;loaded_tracking=old;app_settings_init();
        int px=(int)old-128-4;if(px>15)px=15;
        assert(app_settings_book_tracking()==px-APP_BOOK_TRACK_MIN);
    }
    for(unsigned track=0;track<APP_BOOK_TRACK_COUNT;++track){
        s_book_tracking=255;app_settings_set_book_tracking(track);assert(loaded_tracking==192+track);
        s_book_tracking=255;app_settings_init();assert(app_settings_book_tracking()==track);
    }
    const uint8_t invalid_tracks[]={5,127,149,191,223,255};
    for(unsigned i=0;i<sizeof(invalid_tracks);++i){loaded_tracking=invalid_tracks[i];s_book_tracking=255;app_settings_init();assert(s_book_tracking==-APP_BOOK_TRACK_MIN);}
    assert(APP_BOOK_TRACK_COUNT==31&&-APP_BOOK_TRACK_MIN==APP_BOOK_TRACK_COUNT/2);
    for(unsigned track=0;track<APP_BOOK_TRACK_COUNT;++track){
        app_settings_set_book_tracking(track);assert(app_settings_backup_save()==ESP_OK);
        s_book_tracking=255;assert(app_settings_backup_restore()==ESP_OK);
        assert(s_book_tracking==track&&loaded_tracking==192+track);
    }
    // V19备份按实际像素迁移，超过新上限的+16px收敛为+15px。/ V19 backups retain physical spacing, clamping +16px to +15px.
    for(unsigned old=0;old<=20;++old){
        app_settings_set_book_paragraph_spacing(25);assert(app_settings_backup_save()==ESP_OK);
        FILE *legacy_file=fopen(BACKUP_FILE,"r+b");assert(legacy_file);
        settings_backup_v1_t header;uint8_t ext[7];settings_backup_profile_t profile;
        assert(fread(&header,1,sizeof(header),legacy_file)==sizeof(header));
        assert(fread(ext,1,sizeof(ext),legacy_file)==sizeof(ext));
        assert(fread(&profile,1,sizeof(profile),legacy_file)==sizeof(profile));
        memcpy(header.magic,"PICOSETJ",8);header.flags[BK_TRACKING]=(uint8_t)old;backup_seal(&header);
        uint32_t hash=backup_shutdown_checksum(&header,ext[0],ext[1],ext[2]);
        for(int i=0;i<4;++i)ext[3+i]=(uint8_t)(hash>>(8*i));
        hash=backup_profile_checksum(&header,ext[0],ext[1],ext[2],&profile);
        for(int i=0;i<4;++i)profile.checksum[i]=(uint8_t)(hash>>(8*i));
        rewind(legacy_file);assert(fwrite(&header,1,sizeof(header),legacy_file)==sizeof(header));
        assert(fwrite(ext,1,sizeof(ext),legacy_file)==sizeof(ext));
        assert(fwrite(&profile,1,sizeof(profile),legacy_file)==sizeof(profile));
        strip_local_extension_blocks(legacy_file);
        assert(fclose(legacy_file)==0);
        s_book_tracking=255;assert(app_settings_backup_restore()==ESP_OK);
        int px=(int)old-4;if(px>15)px=15;
        assert(s_book_tracking==px-APP_BOOK_TRACK_MIN&&loaded_tracking==192+s_book_tracking);
    }
    const uint8_t paragraph_stops[]={0,5,10,15,20,25,30,40,50,75,100};
    assert(APP_BOOK_PARAGRAPH_COUNT==11);
    for(unsigned i=0;i<APP_BOOK_PARAGRAPH_COUNT;++i){
        assert(app_settings_book_paragraph_value(i)==paragraph_stops[i]);
        assert(app_settings_book_paragraph_level(paragraph_stops[i])==i);
        app_settings_set_book_paragraph_spacing(paragraph_stops[i]);
        assert(app_settings_book_paragraph_spacing()==paragraph_stops[i]);
        s_book_para=255;app_settings_init();assert(s_book_para==paragraph_stops[i]);
        assert(app_settings_backup_save()==ESP_OK);s_book_para=255;
        assert(app_settings_backup_restore()==ESP_OK&&s_book_para==paragraph_stops[i]);
    }
    assert(app_settings_book_paragraph_value(APP_BOOK_PARAGRAPH_COUNT/2)==25);
    has_tracking=false;s_book_tracking=-APP_BOOK_TRACK_MIN;
    // PNG/JPG书签独立于壁纸保存；恢复缺失图片时退票根，不能留无效锁屏入口。
    // PNG/JPG bookmarks persist independently of wallpapers; a missing restored image falls back to a usable ticket.
    app_settings_set_bookmark_path("/sdcard/pictures/cover.jpg");
    assert(!strcmp(app_settings_bookmark_path(),"/sdcard/pictures/cover.jpg"));
    app_settings_set_bookmark_path("/sdcard/pictures/not-image.gif");
    assert(!strcmp(app_settings_bookmark_path(),"/sdcard/pictures/cover.jpg"));
    app_settings_set_bookmark_path("/sdcard/pictures/marker.png");app_settings_set_lock_style(3);
    assert(app_settings_lock_style()==3&&!strcmp(app_settings_bookmark_path(),"/sdcard/pictures/marker.png"));
    app_settings_set_bookmark_path("/sdcard/pictures/not-image.gif");
    assert(!strcmp(app_settings_bookmark_path(),"/sdcard/pictures/marker.png"));
    assert(app_settings_backup_save()==ESP_OK);s_bookmark[0]=0;s_lock_style=0;
    assert(app_settings_backup_restore()==ESP_OK&&app_settings_lock_style()==0&&!app_settings_bookmark_path()[0]);
    // v27：书内字体、竖排正文与完整关机方式往返保存；旧 v26 备份缺少这些块时回落开启/横排/扩展位。
    // V27 round-trips book fonts, vertical text and every shutdown state; a v26 backup without
    // those blocks falls back to on, horizontal and the extension bit.
    app_settings_set_book_fonts(false);
    app_settings_set_book_vertical(true);
    app_settings_set_shutdown_style(APP_SHUTDOWN_LIGHT);
    assert(app_settings_backup_save() == ESP_OK);
    app_settings_set_book_fonts(true);
    app_settings_set_book_vertical(false);
    app_settings_set_shutdown_style(APP_SHUTDOWN_STAGED);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(!app_settings_book_fonts() && app_settings_book_vertical() &&
           app_settings_shutdown_style() == APP_SHUTDOWN_LIGHT);
    saved = fopen(BACKUP_FILE, "r+b");
    assert(saved && fread(&legacy_header, 1, sizeof(legacy_header), saved) == sizeof(legacy_header));
    assert(fread(legacy_ext, 1, sizeof(legacy_ext), saved) == sizeof(legacy_ext));
    assert(fread(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    const long v26_tail_at = ftell(saved);
    assert(fseek(saved, 0, SEEK_END) == 0);
    size_t v26_tail = (size_t)(ftell(saved) - v26_tail_at);
    uint8_t *v26_bytes = malloc(v26_tail);
    assert(v26_bytes && fseek(saved, v26_tail_at, SEEK_SET) == 0 &&
           fread(v26_bytes, 1, v26_tail, saved) == v26_tail);
    const long v27_at = (long)(sizeof(settings_backup_keys_t) + sizeof(settings_backup_hold_t) +
        sizeof(settings_backup_indent_adjust_t) + sizeof(settings_backup_weight_t) + sizeof(settings_backup_wifi_t) +
        sizeof(settings_backup_background_t) + sizeof(settings_backup_home_t) + sizeof(settings_backup_background_t) +
        sizeof(settings_backup_open_full_t) + sizeof(settings_backup_title_style_t) + sizeof(settings_backup_title_size_t) +
        sizeof(settings_backup_double_t) + sizeof(settings_backup_volume_t) + sizeof(settings_backup_up_t));
    const size_t v27_blocks = sizeof(settings_backup_book_fonts_t) + sizeof(settings_backup_book_vertical_t) +
                              sizeof(settings_backup_shutdown_style_t) + sizeof(settings_backup_haptic_t) +
                              sizeof(settings_backup_margins_t) + sizeof(settings_backup_shake_t) +
                                  sizeof(settings_backup_chrome_t) + sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t);
    assert(v26_tail > (size_t)v27_at + v27_blocks);
    memmove(v26_bytes + v27_at, v26_bytes + v27_at + v27_blocks, v26_tail - v27_at - v27_blocks);
    v26_tail -= v27_blocks;
    memcpy(legacy_header.magic, "PICOSETQ", 8);
    backup_seal(&legacy_header);
    uint32_t v26_ext_hash = backup_shutdown_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2]);
    for (int i = 0; i < 4; ++i) legacy_ext[i + 3] = (uint8_t)(v26_ext_hash >> (8 * i));
    uint32_t v26_profile_hash = backup_profile_checksum(&legacy_header, legacy_ext[0], legacy_ext[1], legacy_ext[2], &saved_profile);
    for (int i = 0; i < 4; ++i) saved_profile.checksum[i] = (uint8_t)(v26_profile_hash >> (8 * i));
    rewind(saved);
    assert(fwrite(&legacy_header, 1, sizeof(legacy_header), saved) == sizeof(legacy_header));
    assert(fwrite(legacy_ext, 1, sizeof(legacy_ext), saved) == sizeof(legacy_ext));
    assert(fwrite(&saved_profile, 1, sizeof(saved_profile), saved) == sizeof(saved_profile));
    assert(fwrite(v26_bytes, 1, v26_tail, saved) == v26_tail);
    free(v26_bytes);
    assert(fflush(saved) == 0 && ftruncate(fileno(saved), v26_tail_at + (long)v26_tail) == 0 && fclose(saved) == 0);
    app_settings_set_book_fonts(true);
    app_settings_set_book_vertical(false);
    app_settings_set_shutdown_style(APP_SHUTDOWN_LIGHT);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_book_fonts() && !app_settings_book_vertical() &&
           app_settings_shutdown_style() == APP_SHUTDOWN_STAGED);
    // v26 老备份没有晃动块，恢复回落默认关闭。
    // A v26 backup has no shake block; restore falls back to the off default.
    assert(!app_settings_reader_shake_turn());
    assert(!memcmp(s_reader_chrome,s_reader_chrome_defaults,6));
    assert(app_settings_reader_chrome_height(0)==80&&app_settings_reader_chrome_height(1)==57);
    // 损坏枚举或校验和在任何提交前拒绝；还原合法尾块后仍能往返。
    // Reject invalid enums/checksums before committing; restoring the valid tail keeps round trips working.
    for(unsigned i=0;i<6;++i)assert(app_settings_set_reader_chrome_item(i/3,i%3,custom_chrome[i]));
    assert(app_settings_backup_save()==ESP_OK);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved);
    assert(fseek(saved,-(long)(8+sizeof(settings_backup_chrome_t) + sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t)),SEEK_END)==0);
    long chrome_at=ftell(saved);settings_backup_chrome_t valid_chrome;
    assert(fread(&valid_chrome,1,sizeof(valid_chrome),saved)==sizeof(valid_chrome));
    assert(backup_chrome_valid(&valid_chrome)&&!memcmp(valid_chrome.items,custom_chrome,6));
    assert(fclose(saved)==0);
    for(unsigned fault=0;fault<2;++fault){
        settings_backup_chrome_t bad=valid_chrome;
        if(fault==0)bad.checksum[0]^=1;
        else{
            bad.items[0]=APP_READER_SLOT_COUNT;
            uint32_t hash=backup_chrome_checksum(&bad);
            for(unsigned j=0;j<4;++j)bad.checksum[j]=(uint8_t)(hash>>(8*j));
        }
        saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,chrome_at,SEEK_SET)==0);
        assert(fwrite(&bad,1,sizeof(bad),saved)==sizeof(bad)&&fclose(saved)==0);
        int commits_before=commit_count;unsigned imports_before=wifi_imports,history_before=history_restores;
        assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
        assert(commit_count==commits_before&&wifi_imports==imports_before&&history_restores==history_before&&!memcmp(s_reader_chrome,custom_chrome,6));
    }
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,chrome_at,SEEK_SET)==0);
    assert(fwrite(&valid_chrome,1,sizeof(valid_chrome),saved)==sizeof(valid_chrome)&&fclose(saved)==0);
    assert(app_settings_set_reader_chrome_default());
    assert(app_settings_backup_restore()==ESP_OK&&!memcmp(s_reader_chrome,custom_chrome,6));
    // 新高度块损坏必须在 NVS、网络凭据和历史恢复前拒绝。
    // Reject a corrupted height block before NVS, credentials or history restoration.
    assert(app_settings_set_reader_chrome_heights(96,73));
    assert(app_settings_backup_save()==ESP_OK);
    saved=fopen(BACKUP_FILE,"r+b");assert(saved);
    assert(fseek(saved,-(long)(8+sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_network_t) + sizeof(settings_backup_tap_t)),SEEK_END)==0);
    long height_at=ftell(saved);settings_backup_chrome_heights_t valid_height;
    assert(fread(&valid_height,1,sizeof(valid_height),saved)==sizeof(valid_height)&&fclose(saved)==0);
    for(unsigned fault=0;fault<3;++fault){
        settings_backup_chrome_heights_t bad=valid_height;
        if(fault==0)bad.checksum[0]^=1;
        else{
            if(fault==1)bad.header=65;else bad.footer=122;
            uint32_t hash=backup_chrome_heights_checksum(&bad);
            for(unsigned j=0;j<4;++j)bad.checksum[j]=(uint8_t)(hash>>(8*j));
        }
        saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,height_at,SEEK_SET)==0);
        assert(fwrite(&bad,1,sizeof(bad),saved)==sizeof(bad)&&fclose(saved)==0);
        int before=commit_count;unsigned imports=wifi_imports,history=history_restores;
        assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
        assert(commit_count==before&&wifi_imports==imports&&history_restores==history);
        assert(app_settings_reader_chrome_height(0)==96&&app_settings_reader_chrome_height(1)==73);
    }
    saved=fopen(BACKUP_FILE,"r+b");assert(saved&&fseek(saved,height_at,SEEK_SET)==0);
    assert(fwrite(&valid_height,1,sizeof(valid_height),saved)==sizeof(valid_height)&&fclose(saved)==0);
    assert(app_settings_set_reader_chrome_default());
    assert(app_settings_backup_restore()==ESP_OK);
    assert(app_settings_reader_chrome_height(0)==96&&app_settings_reader_chrome_height(1)==73);
    // 旧 v31 保留六槽，但没有高度块；恢复时必须重置高度而不是沿用当前值。
    // Legacy v31 retains slots without heights; restore must reset heights rather than keep current values.
    saved=fopen(BACKUP_FILE,"r+b");assert(saved);
    settings_backup_v1_t v31_header;uint8_t v31_ext[7];settings_backup_profile_t v31_profile;
    assert(fread(&v31_header,1,sizeof(v31_header),saved)==sizeof(v31_header));
    assert(fread(v31_ext,1,sizeof(v31_ext),saved)==sizeof(v31_ext));
    assert(fread(&v31_profile,1,sizeof(v31_profile),saved)==sizeof(v31_profile));
    memcpy(v31_header.magic,"PICOSETV",8);backup_seal(&v31_header);
    uint32_t v31_hash=backup_shutdown_checksum(&v31_header,v31_ext[0],v31_ext[1],v31_ext[2]);
    for(unsigned j=0;j<4;++j)v31_ext[j+3]=(uint8_t)(v31_hash>>(8*j));
    v31_hash=backup_profile_checksum(&v31_header,v31_ext[0],v31_ext[1],v31_ext[2],&v31_profile);
    for(unsigned j=0;j<4;++j)v31_profile.checksum[j]=(uint8_t)(v31_hash>>(8*j));
    rewind(saved);
    assert(fwrite(&v31_header,1,sizeof(v31_header),saved)==sizeof(v31_header));
    assert(fwrite(v31_ext,1,sizeof(v31_ext),saved)==sizeof(v31_ext));
    assert(fwrite(&v31_profile,1,sizeof(v31_profile),saved)==sizeof(v31_profile));
    assert(fseek(saved,height_at,SEEK_SET)==0&&fwrite("RPHIST1",1,8,saved)==8);
    assert(fflush(saved)==0&&ftruncate(fileno(saved),height_at+8)==0&&fclose(saved)==0);
    assert(app_settings_backup_restore()==ESP_OK);
    assert(app_settings_reader_chrome_height(0)==80&&app_settings_reader_chrome_height(1)==57);
    assert(!memcmp(s_reader_chrome,custom_chrome,6));
    for(int h=40;h<=144;h+=8)for(int f=41;f<=121;f+=8){
        assert(app_settings_set_reader_chrome_heights(h,f));
        s_reader_chrome_heights[0]=s_reader_chrome_heights[1]=0;app_settings_init();
        assert(app_settings_reader_chrome_height(0)==h&&app_settings_reader_chrome_height(1)==f);
    }
    assert(!app_settings_set_reader_chrome_heights(32,41)&&!app_settings_set_reader_chrome_heights(40,33));
    assert(app_settings_set_reader_chrome_heights(40,41)&&app_settings_backup_save()==ESP_OK);
    assert(app_settings_set_reader_chrome_default()&&app_settings_backup_restore()==ESP_OK);
    assert(app_settings_reader_chrome_height(0)==40&&app_settings_reader_chrome_height(1)==41);
    loaded_chrome_heights[0]=65;loaded_chrome_heights[1]=122;app_settings_init();
    assert(app_settings_reader_chrome_height(0)==80&&app_settings_reader_chrome_height(1)==57);
    loaded_chrome_heights[0]=loaded_chrome_heights[1]=-1;
    s_reader_chrome_heights[0]=144;s_reader_chrome_heights[1]=121;app_settings_init();
    assert(app_settings_reader_chrome_height(0)==80&&app_settings_reader_chrome_height(1)==57);
    // 所有阅读字号都可保存与备份恢复，范围外仍使用默认48。
    // Every reader size survives settings/backup restore; out-of-range values still use default 48.
    for(int px=18;px<=90;++px){
        app_settings_set_book_px((uint8_t)px);assert(app_settings_book_px()==px);
        assert(app_settings_backup_save()==ESP_OK);s_book_px=0;
        assert(app_settings_backup_restore()==ESP_OK&&app_settings_book_px()==px);
    }
    app_settings_set_book_px(17);assert(app_settings_book_px()==48);
    app_settings_set_book_px(91);assert(app_settings_book_px()==48);
    // 新旧档位均能重启读取和备份往返，未知值与旧 FULL 仍回落立即关机。
    // Old/new styles survive reboot reads and backup round-trips; unknown values and legacy FULL still fall back to immediate off.
    const uint8_t durations[] = {0, 0, 0, 10, 30, 60};
    for(unsigned style=APP_SHUTDOWN_STAGED;style<=APP_SHUTDOWN_LIGHT_60;++style){
        app_settings_set_shutdown_style((app_shutdown_style_t)style);
        s_shutdown_style=APP_SHUTDOWN_FULL;app_settings_init();
        assert(app_settings_shutdown_style()==(app_shutdown_style_t)style);
        assert(app_settings_shutdown_minutes()==durations[style]);
        assert(app_settings_backup_save()==ESP_OK);
        app_settings_set_shutdown_style(style==APP_SHUTDOWN_STAGED?APP_SHUTDOWN_LIGHT:APP_SHUTDOWN_STAGED);
        assert(app_settings_backup_restore()==ESP_OK);
        assert(app_settings_shutdown_style()==(app_shutdown_style_t)style&&loaded_shutdown==style);
        s_shutdown_style=APP_SHUTDOWN_FULL;app_settings_init();
        assert(app_settings_shutdown_minutes()==durations[style]);
    }
    const unsigned invalid_styles[]={APP_SHUTDOWN_FULL,6,255};
    for(unsigned i=0;i<sizeof(invalid_styles)/sizeof(invalid_styles[0]);++i){
        loaded_shutdown=invalid_styles[i];has_shutdown=true;app_settings_init();
        assert(app_settings_shutdown_style()==APP_SHUTDOWN_STAGED&&!app_settings_shutdown_minutes());
        app_settings_set_shutdown_style(APP_SHUTDOWN_LIGHT);
        app_settings_set_shutdown_style((app_shutdown_style_t)invalid_styles[i]);
        assert(app_settings_shutdown_style()==APP_SHUTDOWN_STAGED&&loaded_shutdown==APP_SHUTDOWN_STAGED);
    }
    settings_backup_shutdown_style_t bad_shutdown={.style=6};
    uint32_t bad_hash=backup_shutdown_style_checksum(&bad_shutdown);
    for(unsigned i=0;i<4;++i)bad_shutdown.checksum[i]=(uint8_t)(bad_hash>>(8*i));
    assert(!backup_shutdown_style_valid(&bad_shutdown));
    saved=fopen(BACKUP_FILE,"r+b");assert(saved);
    const long shutdown_tail=(long)(sizeof(settings_backup_shutdown_style_t)+sizeof(settings_backup_haptic_t)+
        sizeof(settings_backup_margins_t)+sizeof(settings_backup_shake_t)+sizeof(settings_backup_chrome_t) + sizeof(settings_backup_chrome_heights_t) + (sizeof(settings_backup_chrome_visibility_t) + sizeof(settings_backup_quick_v45_t) + sizeof(settings_backup_off_art_t)) + sizeof(settings_backup_home_regions_t) + sizeof(settings_backup_progress_bar_t) + sizeof(settings_backup_book_styles_t) + sizeof(settings_backup_touch_t) + sizeof(settings_backup_ticket_background_t) + sizeof(settings_backup_calendar_t) + sizeof(settings_backup_tap_t) + sizeof(settings_backup_network_t));
    assert(fseek(saved,-shutdown_tail,SEEK_END)==0);
    assert(fwrite(&bad_shutdown,1,sizeof(bad_shutdown),saved)==sizeof(bad_shutdown)&&fclose(saved)==0);
    int commits_before_bad_shutdown=commit_count;
    unsigned imports_before_bad_shutdown=wifi_imports;
    assert(app_settings_backup_restore()==ESP_ERR_INVALID_RESPONSE);
    assert(commit_count==commits_before_bad_shutdown&&wifi_imports==imports_before_bad_shutdown&&
           app_settings_shutdown_style()==APP_SHUTDOWN_STAGED);
    test_book_styles();
    test_zone();
    test_guide_levels();
    test_book_text_ink();
    test_reader_auto_turn_and_swipe();
    test_reader_progress_bar();
    for (int line=100;line<=200;line+=50) {
        app_settings_set_book_line_spacing(line);
        assert(app_settings_backup_save()==ESP_OK);
        app_settings_set_book_line_spacing(130);
        assert(app_settings_backup_restore()==ESP_OK && app_settings_book_line_spacing()==line);
    }
    app_settings_set_book_line_spacing(201);
    assert(app_settings_book_line_spacing()==200);
    app_settings_set_book_line_spacing(130);
    test_home_regions_backup();
    test_device_name_branding();
    test_reader_touch_lock();
    assert(app_settings_set_reader_touch_disabled(false));
    for (unsigned i=0;i<6;++i) assert(set_touch_binding(i, APP_READER_KEY_BACK));
    assert(app_settings_backup_save()==ESP_OK);
    for (unsigned i=0;i<6;++i) assert(set_touch_binding(i, APP_READER_KEY_TOOLS));
    assert(app_settings_backup_restore()==ESP_OK);
    memset(s_reader_keys,0,sizeof(s_reader_keys));app_settings_init();
    for (unsigned i=0;i<3;++i) assert(app_settings_reader_key_action(i)==APP_READER_KEY_BACK);
    assert(app_settings_reader_hold_action()==APP_READER_KEY_BACK && app_settings_reader_double_action()==APP_READER_KEY_BACK &&
        app_settings_reader_up_action()==APP_READER_KEY_BACK && !app_settings_reader_tap_action_valid(APP_READER_KEY_BACK));
    test_inline_lock_selection();
    test_ticket_background();
    test_calendar_style();
    test_reading_guides();
    test_clock_style();
    test_tap_grid();
    test_quick_bar_layout();
    test_chrome_visibility();
    test_unified_reader_migration();
    test_retired_screen_offset();
    test_shutdown_wallpaper();
    puts("settings backup host test passed (legacy formats, Home regions, 200% sizes, retired shelf migration)");
    test_shelf_titles();
    test_shelf_cover_progress();
    test_portable_backup();
    test_wallpaper_refresh_preferences();
    test_cover_wallpaper_backup();
    // 验证内置方格与点阵随配置备份导出与无卡文件恢复，且透明书封拒绝内置标识。
    // Verify built-in Grid and Dots survive backup/restore without an SD file while bookmark rejects them.
    for (int bi = 0; bi < 2; ++bi) {
        const char *token = bi == 0 ? APP_BOOK_BACKGROUND_BUILTIN_GRID : APP_BOOK_BACKGROUND_BUILTIN_DOTS;
        assert(app_settings_set_book_background_path(token));
        assert(app_settings_backup_save() == ESP_OK);
        assert(app_settings_set_book_background_path(""));
        assert(app_settings_backup_restore() == ESP_OK);
        assert(!strcmp(app_settings_book_background_path(), token));
        s_book_background[0] = 0;
        app_settings_init();
        assert(!strcmp(app_settings_book_background_path(), token));
    }
    {
        settings_backup_background_t bm = {0};
        strlcpy(bm.path, APP_BOOK_BACKGROUND_BUILTIN_GRID, sizeof(bm.path));
        uint32_t h = backup_background_checksum(&bm);
        for (unsigned i = 0; i < 4; ++i) bm.checksum[i] = (uint8_t)(h >> (8 * i));
        assert(backup_background_valid(&bm, true));
        assert(!backup_background_valid(&bm, false));
    }
    test_compact_settings();
    // 新原书档保留数值 4，不覆盖旧四档；显式设置可以备份还原。
    // Follow-book uses its own value without replacing any legacy choice, and survives backup/restore.
    assert(APP_BOOK_TITLE_STYLE_DEFAULT == APP_BOOK_TITLE_STYLE_ORIGINAL && APP_BOOK_TITLE_STYLE_PLAIN == 3);
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_ORIGINAL);
    assert(app_settings_backup_save() == ESP_OK);
    app_settings_set_book_title_style(APP_BOOK_TITLE_STYLE_EMBLEM);
    assert(app_settings_backup_restore() == ESP_OK);
    assert(app_settings_book_title_style() == APP_BOOK_TITLE_STYLE_ORIGINAL);
    test_wallpaper_rotation();
    return 0;
}
