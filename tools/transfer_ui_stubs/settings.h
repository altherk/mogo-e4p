#pragma once
#include "transfer_ui_test_env.h"
static inline const char *app_settings_books_dir(void) {return "/sdcard/books";}
static inline const char *app_settings_fonts_dir(void) {return "/sdcard/fonts";}
static inline const char *app_settings_system_font_path(void) {return "";}
static inline const char *app_settings_font_path(void) {return "";}
static char test_wallpaper_path[288], test_bookmark_path[288], test_avatar_path[288], test_background_path[288];
static uint8_t test_lock_style = 1;
static bool test_media_setting_fail;
static inline const char *app_settings_wallpaper_path(void) {return test_wallpaper_path;}
static inline const char *app_settings_bookmark_path(void) {return test_bookmark_path;}
static inline const char *app_settings_avatar_path(void) {return test_avatar_path;}
static inline const char *app_settings_book_background_path(void) {return test_background_path;}
static inline void app_settings_set_system_font_path(const char *path) {(void)path;}
static inline void app_settings_set_font_path(const char *path) {(void)path;}
static inline void app_settings_set_wallpaper_path(const char *path) {
    if (!test_media_setting_fail) snprintf(test_wallpaper_path, sizeof(test_wallpaper_path), "%s", path);
}
static inline void app_settings_set_bookmark_path(const char *path) {
    if (!test_media_setting_fail) snprintf(test_bookmark_path, sizeof(test_bookmark_path), "%s", path);
}
static inline void app_settings_set_avatar_path(const char *path) {
    if (!test_media_setting_fail) snprintf(test_avatar_path, sizeof(test_avatar_path), "%s", path);
}
static inline bool app_settings_set_book_background_path(const char *path) {
    if (test_media_setting_fail) return false;
    snprintf(test_background_path, sizeof(test_background_path), "%s", path);
    return true;
}
static inline bool app_settings_relocate_book_background(const char *path) {
    return app_settings_set_book_background_path(path);
}
static inline void app_settings_set_lock_style(uint8_t style) {test_lock_style = style;}
static inline uint8_t app_settings_lock_style(void) {return test_lock_style;}
static unsigned test_wallpaper_mode;
static inline unsigned app_settings_wallpaper_mode(void) {return test_wallpaper_mode;}
static inline bool app_settings_select_lock(uint8_t style, const char *path, unsigned option) {
    if (test_media_setting_fail || !path || strlen(path) >= sizeof(test_wallpaper_path)) return false;
    app_settings_set_wallpaper_path(path);
    app_settings_set_lock_style(style);
    test_wallpaper_mode = option;
    return true;
}
