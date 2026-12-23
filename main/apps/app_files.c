/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：TF 卡文件入口、目录浏览及 USB/Wi-Fi 传输入口。
 * English: SD file entry, directory browser and USB/Wi-Fi transfer routes.
 * 用户修订：文件管理上行显示 WiFi、热点、USB（有接入 ID 时含 CloudZao）圆角传文件卡片；已去除阅读同步通栏卡片。
 * User revision: show WiFi, hotspot, USB (and CloudZao when configured) in framed file-transfer cards; the reading-sync banner was removed.
 * 用户授权新输入法：文件改名使用共用九宫格/全键盘及常亮光标；离页释放候选。
 * Authorized keyboard revision: rename uses shared T9/QWERTY and a steady caret; exit frees candidates.
 * 用户修订：输入只刷新变化区域，布局切换局部灰阶，避免打字累计整屏清残影。
 * User revision: input refreshes changed regions; layout switches use local grayscale, without accumulating whole-page cleanup.
 * 用户修订：存储卡未挂载时点信息区手动重挂；保留格式化二次确认。
 * User revision: tap the storage information to remount; retain two-tap format confirmation.
 * 用户修订：文件主页取消根目录直铺列表与主页翻页，改为 2×3 分类快捷卡片（书籍、字体、常规壁纸、透明书封、阅读背景、图片总目录）加底部「全部文件」通栏，点击进入完整二级目录浏览。
 * User revision: replace the inline root listing and home pager with six 2x3 category shortcut cards (Books, Fonts, Wallpapers, Covers, Reading Backgrounds, Pictures) plus a bottom All Files banner opening the full secondary browser.
 */
#include "../ui/ui_locale.h"
#include "storage_jobs.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "app.h"
#include "sdkconfig.h"
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
#include "assets/cloudzao_badge.h"
#include "cloudzao_service.h"
#endif
#include "app_content_open.h"
#include "app_transfer_mode.h"
#include "book_store.h"
#include "book_progress.h"
#include "book_highlight_store.h"
#include "book_title.h"
#include "display.h"
#include "display_refresh.h"
#include "file_tree.h"
#include "board_sd.h"
#include "book_search.h"
#include "settings.h"
#include "ttf_font.h"
#include "app_font_context.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "ui_text_input.h"
#include "ui_keyboard.h"
#include "esp_timer.h"
#include "ui_nav.h"
#include "ui_header_bg.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"

#define FILE_ROWS 9
typedef struct { char path[288]; char name[128]; off_t size; bool is_dir; } file_item_t;
// 文件列表放 PSRAM：内部 RAM 已被静态占用到约 90%，而 BLE 控制器只能用内部 RAM，
// 列表这类大数组没必要跟它抢。
// The file list lives in PSRAM. Internal RAM is already around 90% statically used and the BLE
// controller can only use internal RAM, so a list this big has no business holding any of it.
static file_item_t *s_files;
static size_t s_files_capacity;

static bool files_alloc(size_t needed) {
    if (needed <= s_files_capacity) return true;
    const size_t limit = SIZE_MAX / sizeof(*s_files) < INT_MAX - FILE_ROWS
        ? SIZE_MAX / sizeof(*s_files) : INT_MAX - FILE_ROWS;
    if (needed > limit) return false;
    size_t capacity = s_files_capacity ? s_files_capacity : 32;
    while (capacity < needed) {
        if (capacity > limit / 2) { capacity = needed; break; }
        capacity *= 2;
    }
    file_item_t *files = heap_caps_realloc(s_files, capacity * sizeof(*files),
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    // 预留增长失败时只申请实际所需，避免空余容量提前耗尽内存。
    // If growth slack cannot fit, request only the required entries before failing.
    if (!files && capacity != needed) {
        capacity = needed;
        files = heap_caps_realloc(s_files, capacity * sizeof(*files),
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!files) return false;
    s_files = files;
    s_files_capacity = capacity;
    return true;
}

static void files_free(void) {
    heap_caps_free(s_files);
    s_files = NULL;
    s_files_capacity = 0;
}
static int s_count, s_folder, s_page;
static int s_requested_folder = -1;
enum {
    FILE_FOLDER_BOOKS = 0,
    FILE_FOLDER_FONTS = 1,
    FILE_FOLDER_WALLPAPERS = 2,
    FILE_FOLDER_COVERS = 3,
    FILE_FOLDER_BACKGROUNDS = 4,
    FILE_FOLDER_PICTURES = 5,
    FILE_FOLDER_SHORTCUT_COUNT = 6,
    FILE_FOLDER_ALL = 6,
};
static int s_counts[FILE_FOLDER_SHORTCUT_COUNT];
static bool s_scan_pending;
static int s_pager_pressed=UI_PAGER_NONE;
static bool s_pager_paint_pending;
static int64_t s_space_poll_ms;
static char s_message[96];
static char s_dir[288] = "/sdcard";
static board_sd_info_t s_sd;
// 卡在、挂不上、又不是超时，多半是文件系统本机不认（exFAT 之类）。这种卡仍然格得动，
// 所以卡片本身变成可点的：第一次点只是问，第二次点才真的格。
// A card is in the slot but will not mount and it is not a timeout: most likely a filesystem this
// firmware does not read, exFAT for instance. Such a card can still be formatted, so the card
// itself becomes a tap target -- the first tap asks, the second one does it.
static bool s_sd_format_confirm;
// 格式化尝试的反馈，显示在卡片的信息行上；为空时回到提示语。
// Feedback from a format attempt, shown on the card's info line; empty falls back to the hint.
static char s_sd_notice[64];
typedef enum { FILE_VIEW_LIST, FILE_VIEW_ACTIONS, FILE_VIEW_RENAME, FILE_VIEW_MOVE } file_view_t;
static file_view_t s_view;
static file_item_t s_selected;
static bool s_delete_confirm;
static int s_move_origin_folder, s_move_origin_page;
static char s_move_origin_dir[288];
static char s_editor[121], s_editor_ext[16], s_editor_notice[96];
static ui_text_edit_t s_editor_input;
static void scan_folder(int folder);
static void refresh_home_counts(void);

static const char *const names[] = {
    "书籍", "字体", "常规壁纸", "透明书封", "阅读背景", "图片总目录", "全部文件"
};
static const char *const shortcut_dirs[] = {
    "books", "fonts", "wallpapers", "covers", "backgrounds", "pictures"
};
static const char *const shortcut_units[] = {
    "%d 本 · %s", "%d 个 · %s", "%d 张 · %s", "%d 张 · %s", "%d 张 · %s", "%d 张 · %s"
};
static const ui_icon_t shortcut_icons[] = {
    UI_ICON_BOOK_OPEN, UI_ICON_TYPE, UI_ICON_TICKET,
    UI_ICON_BOOKMARK, UI_ICON_CONTRAST, UI_ICON_FOLDER
};

static const char *folder_entry_root(int folder) {
    if (folder == FILE_FOLDER_BOOKS) return app_settings_books_dir();
    if (folder == FILE_FOLDER_FONTS) return app_settings_fonts_dir();
    if (folder == FILE_FOLDER_WALLPAPERS) return "/sdcard/pictures/wallpapers";
    if (folder == FILE_FOLDER_COVERS) return "/sdcard/pictures/covers";
    if (folder == FILE_FOLDER_BACKGROUNDS) return "/sdcard/pictures/backgrounds";
    if (folder == FILE_FOLDER_PICTURES) return "/sdcard/pictures";
    return "/sdcard";
}
static const char *folder_root(int folder) {
    (void)folder;
    return s_dir;
}
static int visible_rows(void) { return s_view == FILE_VIEW_MOVE ? 7 : FILE_ROWS; }
// 绘制、分页和触摸使用同一行几何；二级列表九行排布，移动页保留七行与原操作栏。
// Share row geometry across drawing and hits; secondary lists show nine rows and move view keeps seven rows with the move toolbar.
static EpdRect file_row_rect(int row) {
    if (s_view == FILE_VIEW_MOVE) return (EpdRect){36, 214 + row * 88, 612, 88};
    return (EpdRect){36, 215 + row * 86, 612, 86};
}
static int file_row_index(int x, int y) {
    if (s_folder < 0) return -1;
    int rows = visible_rows();
    for (int row = 0; row < rows; ++row) {
        int index = s_page * rows + row;
        if (index >= s_count) break;
        if (ui_rect_hit(file_row_rect(row), x, y)) return index;
    }
    return -1;
}
static int file_pager_pages(void) {
    int rows = visible_rows();
    return s_count ? 1 + (s_count - 1) / rows : 1;
}
static void draw_file_pager(uint8_t *fb) {
    char label[48];snprintf(label,sizeof(label),ui_tr("第 %d 页 · 共 %d 页"),s_page+1,file_pager_pages());
    ui_pager_draw(fb,label,s_page,file_pager_pages(),false,s_pager_pressed);
}
static app_redraw_t file_pager_paint(app_ctx_t *ctx) {
    ui_fill_rect_fast(ui_pager_area(),UI_GRAY_WHITE,ctx->fb);
    draw_file_pager(ctx->fb);s_pager_paint_pending=true;
    return APP_REDRAW_AREA;
}
// 四键共用命中和目标计算；只在抬手提交，同一按钮外移/长按/取消只恢复箭头。
// Share hits/targets across four controls; commit on release, while leaving/holding/cancelling only restores arrows.
static bool file_pager_event(app_ctx_t *ctx,const ui_gesture_event_t *ev,app_redraw_t *redraw) {
    if(s_folder<0||(s_view!=FILE_VIEW_LIST&&s_view!=FILE_VIEW_MOVE))return false;
    int start=ui_pager_hit(ev->x0,ev->y0),end=ui_pager_hit(ev->x,ev->y);
    if(start<0&&s_pager_pressed<0)return false;
    *redraw=APP_REDRAW_NONE;
    if(s_scan_pending)return true;
    if(ev->type==UI_GESTURE_PRESS){s_pager_pressed=start;*redraw=file_pager_paint(ctx);return true;}
    if(ev->type==UI_GESTURE_MOVE&&start==end)return true;
    bool decorated=s_pager_pressed>=0;s_pager_pressed=UI_PAGER_NONE;
    if(ev->type==UI_GESTURE_TAP&&start>=0&&start==end){
        int target=ui_pager_target(start,s_page,file_pager_pages());
        if(target!=s_page){s_page=target;*redraw=APP_REDRAW_PAGE;return true;}
    }
    if(decorated)*redraw=file_pager_paint(ctx);
    return true;
}
static int home_transfer_count(void) {
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
    return cloudzao_available() ? 4 : 3;
#else
    return 3;
#endif
}

static EpdRect home_transfer_rect(int index) {
    const int count = home_transfer_count();
    const int gap = 12;
    const int width = (612 - gap * (count - 1)) / count;
    return (EpdRect){36 + index * (width + gap), 248, width, 116};
}

static EpdRect home_shortcut_rect(int index) {
    const int col = index % 2;
    const int row = index / 2;
    return (EpdRect){36 + col * (298 + 16), 532 + row * (134 + 14), 298, 134};
}

static EpdRect home_all_files_rect(void) {
    return (EpdRect){36, 982, 612, 86};
}

#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
static void draw_cloudzao_logo(uint8_t *fb, int cx, int cy) {
    const int left = cx - CLOUDZAO_BADGE_SIZE / 2;
    const int top = cy - CLOUDZAO_BADGE_SIZE / 2;
    for (int y = 0; y < CLOUDZAO_BADGE_SIZE; ++y) {
        for (int x = 0; x < CLOUDZAO_BADGE_SIZE; ++x) {
            const uint8_t pair = cloudzao_badge_gray4[(y * CLOUDZAO_BADGE_SIZE + x) / 2];
            const uint8_t gray = (x & 1) ? pair & 0x0f : pair >> 4;
            if (gray != 15) epd_draw_pixel(left + x, top + y, (uint8_t)(gray << 4), fb);
        }
    }
}
#endif

// 无边框存储信息区，包含容量条，完整落在 200px 题头背景渐变带内；绘制与命中共用。
// Unframed storage information and capacity bar inside the 200px header band, shared by rendering and hits.
static EpdRect storage_card_rect(void) { return (EpdRect){36, 84, 612, 118}; }

// 需要格式化：卡在、没挂上、而且不是超时。超时是接触或供电问题，格式化解决不了，那种情况下
// 说"格式化可能可以解决"会把用户带偏。
// Needs formatting: the card is present, will not mount, and the failure is not a timeout. A
// timeout is a contact or power problem that formatting cannot fix, so offering it there would
// point the user at the wrong thing.
static bool sd_needs_format(void) { return s_sd.present && !s_sd.mounted && s_sd.needs_format; }

static void copy_utf8(char *dst, size_t cap, const char *src) {
    src = ui_tr(src);
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
        while (n && ((unsigned char)src[n] & 0xc0) == 0x80) --n;
    }
    memcpy(dst, src, n); dst[n] = 0;
}

static bool is_book_path(const char *path) {
    const char *ext = strrchr(path, '.');
    return ext && (!strcasecmp(ext, ".epub") || !strcasecmp(ext, ".txt") || !strcasecmp(ext, ".mobi") || !strcasecmp(ext, ".azw3"));
}

static bool sibling_path(const char *name, char out[288]) {
    const char *slash = strrchr(s_selected.path, '/');
    if (!slash || strchr(name, '/') || strchr(name, '\\') || strchr(name, ':')) return false;
    size_t parent = (size_t)(slash - s_selected.path);
    if (!name[0] || name[0] == '.' || parent + 1 + strlen(name) >= 288) return false;
    memcpy(out, s_selected.path, parent);
    out[parent] = '/';
    strcpy(out + parent + 1, name);
    return true;
}

static bool migrate_book_state(const char *old_path, const char *new_path) {
    if (!is_book_path(old_path)) return true;
    struct stat st;
    uint32_t size = stat(new_path, &st) == 0 ? (uint32_t)st.st_size : 0;
    (void)book_highlight_store_relocate(old_path, new_path, size, NULL);
    return book_progress_move_path(old_path, new_path) == ESP_OK && book_title_clear(old_path) == ESP_OK;
}

static esp_err_t copy_selected_item(char out_name[128]) {
    const char *dot = s_selected.is_dir ? NULL : strrchr(s_selected.name, '.');
    size_t stem_len = dot && dot != s_selected.name ? (size_t)(dot - s_selected.name) : strlen(s_selected.name);
    char stem[100], candidate[128], destination[288];
    if (stem_len >= sizeof(stem)) stem_len = sizeof(stem) - 1;
    memcpy(stem, s_selected.name, stem_len); stem[stem_len] = 0;
    const char *ext = dot && dot != s_selected.name ? dot : "";
    for (int number = 1; number < 100; ++number) {
        int used = number == 1 ? snprintf(candidate, sizeof(candidate), ui_tr("%s 副本%s"), stem, ext) :
            snprintf(candidate, sizeof(candidate), ui_tr("%s 副本 %d%s"), stem, number, ext);
        if (used < 0 || used >= (int)sizeof(candidate)) return ESP_ERR_INVALID_SIZE;
        if (!sibling_path(candidate, destination)) return ESP_ERR_INVALID_ARG;
        struct stat exists;
        if (stat(destination, &exists) != 0) {
            if (errno == ENOENT) break;
            return ESP_FAIL;
        }
        if (number == 99) return ESP_ERR_INVALID_SIZE;
    }
    board_sd_get_info(&s_sd);
    if (!s_sd.mounted) return ESP_ERR_INVALID_STATE;
    esp_err_t err = file_tree_copy(s_selected.path, destination, s_sd.free_bytes);
    if (err != ESP_OK) return err;
    copy_utf8(out_name, 128, candidate);
    book_store_notify_changed();
    return ESP_OK;
}

static bool rebased_path(const char *path, const char *old_path, const char *new_path,
                         char *out, size_t cap) {
    const char *suffix = board_sd_path_suffix(path, old_path);
    if (!suffix) return false;
    int n = snprintf(out, cap, "%s%s", new_path, suffix);
    return n >= 0 && (size_t)n < cap;
}

static bool moved_settings_fit(const char *old_path, const char *new_path) {
    char updated[288];
    const char *paths[] = {
        app_settings_system_font_path(),
        app_settings_font_path(),
        app_settings_wallpaper_path(),
        app_settings_bookmark_path(),
        app_settings_book_background_path(),
        app_settings_avatar_path(),
    };
    const size_t limits[] = {160, 160, 288, 288, 288, 288};
    for (int i = 0; i < 6; ++i) {
        if (!board_sd_path_suffix(paths[i], old_path)) continue;
        if (!rebased_path(paths[i], old_path, new_path, updated, sizeof(updated)) ||
            strlen(updated) >= limits[i]) return false;
    }
    return true;
}

static bool sync_moved_settings(const char *old_path, const char *new_path) {
    char updated[288];
    bool saved = true;
    if (rebased_path(app_settings_system_font_path(), old_path, new_path, updated, sizeof(updated))) {
        app_settings_set_system_font_path(updated);
        if (!strcmp(app_settings_system_font_path(), updated)) app_font_activate_system();
        else saved = false;
    }
    if (rebased_path(app_settings_font_path(), old_path, new_path, updated, sizeof(updated))) {
        app_settings_set_font_path(updated);
        if (strcmp(app_settings_font_path(), updated)) saved = false;
    }
    if (rebased_path(app_settings_wallpaper_path(), old_path, new_path, updated, sizeof(updated))) {
        app_settings_set_wallpaper_path(updated);
        if (strcmp(app_settings_wallpaper_path(), updated)) saved = false;
    }
    if (rebased_path(app_settings_bookmark_path(), old_path, new_path, updated, sizeof(updated))) {
        app_settings_set_bookmark_path(updated);
        if (strcmp(app_settings_bookmark_path(), updated)) saved = false;
    }
    if (rebased_path(app_settings_book_background_path(), old_path, new_path, updated, sizeof(updated))) {
        if (!app_settings_relocate_book_background(updated)) saved = false;
    }
    if (rebased_path(app_settings_avatar_path(), old_path, new_path, updated, sizeof(updated))) {
        app_settings_set_avatar_path(updated);
        if (strcmp(app_settings_avatar_path(), updated)) saved = false;
    }
    return saved;
}

static bool notify_moved_tree(const char *old_path, const char *new_path, unsigned depth) {
    if (depth > 8) return false;
    struct stat st;
    if (stat(new_path, &st)) return false;
    if (S_ISREG(st.st_mode)) {
        return migrate_book_state(old_path, new_path);
    }
    if (!S_ISDIR(st.st_mode)) return true;
    DIR *dir = opendir(new_path);
    if (!dir) return false;
    char *paths = heap_caps_malloc(576, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!paths) { closedir(dir); return false; }
    char *old_child = paths, *new_child = paths + 288;
    bool ok = true;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) { if (errno) ok = false; break; }
        if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..")) continue;
        if (snprintf(old_child, 288, "%s/%s", old_path, entry->d_name) >= 288 ||
            snprintf(new_child, 288, "%s/%s", new_path, entry->d_name) >= 288) { ok = false; continue; }
        if (!notify_moved_tree(old_child, new_child, depth + 1)) ok = false;
    }
    free(paths);
    return closedir(dir) == 0 && ok;
}

static void file_deleted(const char *path, bool directory, void *ctx) {
    (void)ctx;
    if (directory) return;
    if (is_book_path(path)) {
        (void)book_progress_forget(path);
        (void)book_highlight_store_remove(path);
    }
    (void)book_title_clear(path);
    if (board_sd_path_equal(app_settings_system_font_path(), path)) {
        app_settings_set_system_font_path("");
        app_font_activate_system();
    }
    if (board_sd_path_equal(app_settings_font_path(), path)) app_settings_set_font_path("");
    if (board_sd_path_equal(app_settings_book_background_path(), path)) (void)app_settings_set_book_background_path("");
    if (board_sd_path_equal(app_settings_avatar_path(), path)) app_settings_set_avatar_path("");
    if (board_sd_path_equal(app_settings_bookmark_path(), path)) {
        app_settings_set_bookmark_path("");
        if (app_settings_lock_style() == 3) app_settings_set_lock_style(0);
    }
    if (board_sd_path_equal(app_settings_wallpaper_path(), path)) {
        app_settings_set_wallpaper_path("");
        if (app_settings_lock_style() == 1) app_settings_set_lock_style(0);
    }
}

static void ensure_standard_dirs(void) {
    static const char *const pic_dirs[] = {
        "/sdcard/pictures",
        "/sdcard/pictures/wallpapers",
        "/sdcard/pictures/covers",
        "/sdcard/pictures/backgrounds",
    };
    struct stat st;
    if (stat(app_settings_books_dir(), &st) || !S_ISDIR(st.st_mode)) {
        (void)mkdir("/sdcard/books", 0775);
    }
    if (stat(app_settings_fonts_dir(), &st) || !S_ISDIR(st.st_mode)) {
        (void)mkdir("/sdcard/fonts", 0775);
    }
    for (unsigned i = 0; i < sizeof(pic_dirs) / sizeof(pic_dirs[0]); ++i) {
        if (stat(pic_dirs[i], &st) || !S_ISDIR(st.st_mode)) {
            (void)mkdir(pic_dirs[i], 0775);
        }
    }
}

static void repair_deleted_directories(void) {
    struct stat st;
    bool fonts_missing = stat(app_settings_fonts_dir(), &st) || !S_ISDIR(st.st_mode);
    ensure_standard_dirs();
    if (fonts_missing) ttf_font_scan();
}

static void start_move(void) {
    s_move_origin_folder = s_folder;
    s_move_origin_page = s_page;
    copy_utf8(s_move_origin_dir, sizeof(s_move_origin_dir), s_dir);
    copy_utf8(s_dir, sizeof(s_dir), "/sdcard");
    s_folder = FILE_FOLDER_ALL;
    s_view = FILE_VIEW_MOVE;
    scan_folder(FILE_FOLDER_ALL);
}

static void leave_move(bool changed) {
    s_folder = s_move_origin_folder;
    copy_utf8(s_dir, sizeof(s_dir), s_move_origin_dir);
    s_view = FILE_VIEW_LIST;
    if (s_folder >= 0) {
        scan_folder(s_folder);
        if (!changed) s_page = s_move_origin_page;
    } else {
        files_free();
        s_count = s_page = 0;
        refresh_home_counts();
    }
}

static app_redraw_t move_selected(void) {
    board_sd_get_info(&s_sd);
    if (!s_sd.mounted) {
        snprintf(s_message, sizeof(s_message), ui_tr("TF 卡不可用")); return APP_REDRAW_PAGE;
    }
    char destination[288];
    if (snprintf(destination, sizeof(destination), "%s/%s", s_dir, s_selected.name) >= sizeof(destination)) {
        snprintf(s_message, sizeof(s_message), ui_tr("目标路径过长")); return APP_REDRAW_PAGE;
    }
    if (!strcmp(destination, s_selected.path)) {
        snprintf(s_message, sizeof(s_message), ui_tr("已在此文件夹")); return APP_REDRAW_PAGE;
    }
    if (!moved_settings_fit(s_selected.path, destination)) {
        snprintf(s_message, sizeof(s_message), ui_tr("设置路径过长，无法移动")); return APP_REDRAW_PAGE;
    }
    esp_err_t err = file_tree_move(s_selected.path, destination);
    if (err != ESP_OK) {
        snprintf(s_message, sizeof(s_message), err == ESP_ERR_INVALID_STATE ? ui_tr("目标已有同名项目") :
                 err == ESP_ERR_INVALID_ARG ? ui_tr("不能移入自身文件夹") : ui_tr("移动失败，请检查 TF 卡"));
        return APP_REDRAW_PAGE;
    }
    bool saved = sync_moved_settings(s_selected.path, destination);
    if (!notify_moved_tree(s_selected.path, destination, 0)) saved = false;
    book_store_notify_changed();
    leave_move(true);
    snprintf(s_message, sizeof(s_message), saved ? ui_tr("移动完成") : ui_tr("文件已改名或移动，但关联数据未保存"));
    return APP_REDRAW_PAGE;
}

void app_files_request_folder(int folder) {
    if (folder >= 0 && folder <= FILE_FOLDER_ALL) s_requested_folder = folder;
}

static bool supported(int folder, const char *name) {
    if (!name[0] || name[0] == '.' || !strncmp(name, "._", 2)) return false;
    const char *ext = strrchr(name, '.');
    if (!ext) return false;
    if (folder == FILE_FOLDER_BOOKS)
        return !strcasecmp(ext, ".epub") || !strcasecmp(ext, ".txt") || !strcasecmp(ext, ".mobi") || !strcasecmp(ext, ".azw3");
    if (folder == FILE_FOLDER_FONTS)
        return !strcasecmp(ext, ".ttf") || !strcasecmp(ext, ".otf");
    return !strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg") || !strcasecmp(ext, ".png");
}

static int compare_files(const void *left, const void *right) {
    const file_item_t *a = left, *b = right;
    if (a->is_dir != b->is_dir) return a->is_dir ? -1 : 1;
    return strcasecmp(a->name, b->name);
}

// 扫描遇到卡上读错时稍后自动重扫；一次瞬时读错不该把目录留成空的。
// Rescan soon after a card read error: one transient failure must not leave the listing empty.
#define FILE_SCAN_RETRY_MS 1500
static int64_t s_scan_retry_ms;

static void scan_folder(int folder) {
    files_free();
    s_count = s_page = 0;
    s_message[0] = 0;
    s_scan_retry_ms = 0;
    board_sd_get_info(&s_sd);
    if (!s_sd.mounted) { snprintf(s_message, sizeof(s_message), ui_tr("TF 卡尚未挂载")); return; }
    const char *root = folder_root(folder);
    errno = 0;
    DIR *dir = opendir(root);
    if (!dir) {
        // 「没有这个目录」和「卡读不出来」不能给同一个结论。
        // "No such directory" and "the card cannot be read" are different answers.
        if (errno == ENOENT || errno == ENOTDIR)
            snprintf(s_message, sizeof(s_message), ui_tr("目录不存在：%.60s"), root);
        else {
            snprintf(s_message, sizeof(s_message), ui_tr("TF 卡读取失败，请稍后重试"));
            s_scan_retry_ms = esp_timer_get_time() / 1000 + FILE_SCAN_RETRY_MS;
        }
        return;
    }
    int failed = 0;
    for (;;) {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) { if (errno) ++failed; break; }
        if (entry->d_name[0] == '.' || !strncmp(entry->d_name, "._", 2)) continue;
        file_item_t candidate = {0};
        file_item_t *item = &candidate;
        int length = snprintf(item->path, sizeof(item->path), "%s/%s", root, entry->d_name);
        if (length < 0 || (size_t)length >= sizeof(item->path)) continue;
        struct stat st;
        bool is_dir = false, is_file = false;
        if (!stat(item->path, &st)) {
            is_dir = S_ISDIR(st.st_mode);
            is_file = S_ISREG(st.st_mode);
            item->size = st.st_size;
        } else {
            DIR *probe = opendir(item->path);
            if (probe) { is_dir = true; item->size = 0; closedir(probe); }
            else { ++failed; continue; }
        }
        if (!is_dir && !is_file) continue;
        if (s_view == FILE_VIEW_MOVE && !is_dir) continue;
        if (strnlen(entry->d_name, sizeof(item->name)) >= sizeof(item->name)) continue;
        strcpy(item->name, entry->d_name);
        item->is_dir = is_dir;
        if (!files_alloc((size_t)s_count + 1)) {
            closedir(dir);
            files_free();
            s_count = 0;
            snprintf(s_message, sizeof(s_message), ui_tr("内存不足，无法加载目录"));
            return;
        }
        s_files[s_count++] = candidate;
    }
    closedir(dir);
    // 多数条目都读不出来才重扫：单个坏条目不该让页面每 1.5 秒重画一次。
    // Retry only when most entries failed: one odd entry must not repaint the page every 1.5 s.
    if (failed && (s_count == 0 || failed > s_count)) {
        s_scan_retry_ms = esp_timer_get_time() / 1000 + FILE_SCAN_RETRY_MS;
        if (!s_count) snprintf(s_message, sizeof(s_message), ui_tr("TF 卡读取失败，请稍后重试"));
    }
    if (s_count > 1) qsort(s_files, s_count, sizeof(s_files[0]), compare_files);
}

static void rescan_current(void) {
    if (s_folder >= 0) scan_folder(s_folder);
    else refresh_home_counts();
}

static int count_dir_files(const char *path, int folder, int max_depth) {
    DIR *dir = opendir(path);
    if (!dir) return 0;
    int count = 0;
    size_t prefix_len = strlen(path) + 1;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!entry->d_name[0] || entry->d_name[0] == '.') continue;
        size_t len = strnlen(entry->d_name, sizeof(s_files[0].name));
        if (len >= sizeof(s_files[0].name) || prefix_len + len >= sizeof(s_files[0].path)) continue;
        bool matches = supported(folder, entry->d_name);
        if (entry->d_type == DT_REG) {
            if (matches) ++count;
            continue;
        }
        if (!(entry->d_type == DT_DIR && max_depth > 0) &&
            !(entry->d_type == DT_UNKNOWN && (matches || max_depth > 0))) continue;
        char child[288];
        if (snprintf(child, sizeof(child), "%s/%s", path, entry->d_name) >= (int)sizeof(child)) continue;
        bool is_dir = entry->d_type == DT_DIR;
        if (entry->d_type == DT_UNKNOWN) {
            struct stat st;
            if (stat(child, &st) != 0) continue;
            is_dir = S_ISDIR(st.st_mode);
            if (matches && S_ISREG(st.st_mode)) ++count;
        }
        if (is_dir && max_depth > 0) count += count_dir_files(child, folder, max_depth - 1);
    }
    closedir(dir);
    return count;
}

static int count_root(int folder) {
    if (!s_sd.mounted || folder < 0 || folder >= FILE_FOLDER_SHORTCUT_COUNT) return 0;
    // 书籍统计直属及一层分类子目录；图片总目录汇总直属及三类专用子目录。
    // Books count root + one level of category folders; Pictures summarizes root + its dedicated subfolders.
    const int depth = (folder == FILE_FOLDER_BOOKS || folder == FILE_FOLDER_PICTURES) ? 1 : 0;
    return count_dir_files(folder_entry_root(folder), folder, depth);
}

static void refresh_home_counts(void) {
    if (s_sd.mounted) ensure_standard_dirs();
    for (int i = 0; i < FILE_FOLDER_SHORTCUT_COUNT; ++i) s_counts[i] = count_root(i);
}

static void enter_folder(int folder) {
    if (folder < 0 || folder > FILE_FOLDER_ALL) return;
    if (s_sd.mounted) ensure_standard_dirs();
    s_folder = folder;
    copy_utf8(s_dir, sizeof(s_dir), folder_entry_root(folder));
    scan_folder(folder);
}

// 列表行的文件夹 / 文档图标，来自 Lucide；盒子 46 像素，中心对到原来的图形中心。
// Lucide folder / file marks for list rows; a 46 px box centred on the old artwork.
#define FILE_ICON_PX 46

static void file_icon(uint8_t *fb, int x, int y, bool folder) {
    ui_draw_icon(
        fb, x + 21, y + 21, FILE_ICON_PX,
        folder ? UI_ICON_FOLDER : UI_ICON_FILE, UI_GRAY_BLACK
    );
}

static void file_detail(char *dst, size_t cap, const file_item_t *item) {
    if (item->is_dir) snprintf(dst, cap, ui_tr("文件夹"));
    else if (item->size >= 1024 * 1024) snprintf(dst, cap, "%.1f MB", item->size / 1048576.0);
    else if (item->size >= 1024) snprintf(dst, cap, "%.1f KB", item->size / 1024.0);
    else snprintf(dst, cap, "%lld B", (long long)item->size);
}

// 文件列表的分隔线保持两像素，墨水屏上比浅色发丝线更容易辨认。
// Two-pixel file dividers stay legible on the panel without changing the layout.
static void file_rule(uint8_t *fb, int x, int y, int width) {
    ui_draw_separator(fb, y, x, width, 0x60);
}

// 大卡片用双层描边，避免单像素浅灰线在低对比度屏上消失。
// Double-stroke large cards so their outlines survive low-contrast E-ink rendering.
static void file_card_border(uint8_t *fb, EpdRect rect, int radius) {
    ui_draw_control_frame(fb, rect, radius, 0x50);
}

static void fit_name(char *name, int px, int width) {
    while (*name && ui_text_fixed_width_px(ui_text_effective_px(px), name) > width) {
        size_t n = strlen(name) - 1;
        while (n && ((unsigned char)name[n] & 0xc0) == 0x80) --n;
        name[n] = 0;
    }
}

static void file_list_name(char out[160], const file_item_t *item, int px, int width) {
    copy_utf8(out, 160, item->name);
    if (ui_text_fixed_width_px(px, out) <= width) return;
    char stem[128], suffix[16] = "";
    copy_utf8(stem, sizeof(stem), item->name);
    char *dot = item->is_dir ? NULL : strrchr(stem, '.');
    if (dot && dot != stem && strlen(dot) < sizeof(suffix)) {
        copy_utf8(suffix, sizeof(suffix), dot);
        *dot = 0;
    }
    // 扩展名太宽时也必须保证边界；不切断 UTF-8 字符。
    // Even an oversized extension must fit; never split a UTF-8 character.
    snprintf(out, 160, "…%s", suffix);
    if (ui_text_fixed_width_px(px, out) > width) {
        suffix[0] = 0;
        copy_utf8(stem, sizeof(stem), item->name);
    }
    do {
        size_t n = strlen(stem);
        if (n) {
            --n;
            while (n && ((unsigned char)stem[n] & 0xc0) == 0x80) --n;
            stem[n] = 0;
        }
        snprintf(out, 160, "%s…%s", stem, suffix);
    } while (*stem && ui_text_fixed_width_px(px, out) > width);
    if (ui_text_fixed_width_px(px, out) > width) out[0] = 0;
}

static void draw_file_row(uint8_t *fb, int row, int index) {
    const file_item_t *item = &s_files[index];
    EpdRect rect = file_row_rect(row);
    int cy = rect.y + rect.height / 2;
    ui_draw_icon(fb, 58, cy, 40, item->is_dir ? UI_ICON_FOLDER : UI_ICON_FILE, UI_GRAY_BLACK);
    const char *tag = !item->is_dir ? NULL :
        !strcmp(item->path, app_settings_books_dir()) ? "书籍目录" :
        !strcmp(item->path, app_settings_fonts_dir()) ? "字体目录" :
        !strcmp(item->path, "/sdcard/pictures") ? "图片总目录" :
        !strcmp(item->path, "/sdcard/pictures/wallpapers") ? "常规壁纸" :
        !strcmp(item->path, "/sdcard/pictures/covers") ? "透明书封" :
        !strcmp(item->path, "/sdcard/pictures/backgrounds") ? "阅读背景" : NULL;
    char name[160], detail[48];
    int px = ui_text_effective_px(23);
    file_list_name(name, item, px, 492);
    bool two_lines = !item->is_dir || tag;
    ui_text_box(fb, (EpdRect){100, cy - (two_lines ? 32 : 20), 492, two_lines ? 34 : 40},
                23, name, EPD_DRAW_ALIGN_LEFT, false);
    if (two_lines) {
        file_detail(detail, sizeof(detail), item);
        ui_text_box(fb, (EpdRect){100, cy + 6, 492, 28}, 16,
                    tag ? tag : detail, EPD_DRAW_ALIGN_LEFT, false);
    }
    ui_draw_icon(fb, 630, cy, 26, UI_ICON_CHEVRON_RIGHT, 0x50);
    int rows = visible_rows();
    if (row + 1 < rows)
        ui_fill_rect_fast((EpdRect){100, rect.y + rect.height - 2, 548, 2}, 0xc0, fb);
}



static void editor_start(void) {
    if (strlen(s_selected.name) >= sizeof(s_editor)) {
        snprintf(s_message, sizeof(s_message), ui_tr("名称过长，无法在设备上编辑"));
        return;
    }
    copy_utf8(s_editor, sizeof(s_editor), s_selected.name);
    s_editor_ext[0] = 0;
    char *dot = strrchr(s_editor, '.');
    if (!s_selected.is_dir && dot && dot != s_editor) {
        copy_utf8(s_editor_ext, sizeof(s_editor_ext), dot);
        *dot = 0;
    }
    ui_text_edit_init(&s_editor_input, s_editor, sizeof(s_editor));
    s_editor_notice[0] = 0;
    ui_keyboard_begin(&s_editor_input, false);
    s_view = FILE_VIEW_RENAME;
}







static void render_actions(uint8_t *fb) {
    // S03：保留当前目录作背景，只叠加文件操作底部面板。/ S03: keep the directory visible and overlay a file-action sheet.
    EpdRect sheet = {20, 430, 644, 626};
    ui_fill_round_rect(fb, sheet, 28, UI_GRAY_WHITE);
    file_card_border(fb, sheet, 28);
    ui_fill_round_rect(fb, (EpdRect){604, 454, 38, 38}, 19, 0xe0);
    ui_text_vc(fb, 623, 473, 24, "×", EPD_DRAW_ALIGN_CENTER, false);
    char name[128]; copy_utf8(name, sizeof(name), s_selected.name); fit_name(name, 28, 488);
    file_icon(fb, 48, 467, s_selected.is_dir);
    ui_text(fb, 102, 462, 28, name, EPD_DRAW_ALIGN_LEFT, false);
    char detail[48]; file_detail(detail, sizeof(detail), &s_selected);
    ui_text(fb, 102, 507, 20, detail, EPD_DRAW_ALIGN_LEFT, false);
    char path[128]; copy_utf8(path, sizeof(path), s_selected.path); fit_name(path, 19, 585);
    ui_text(fb, 50, 552, 19, path, EPD_DRAW_ALIGN_LEFT, false);
    file_rule(fb, 42, 590, 600);
    if (s_message[0]) ui_text(fb, 50, 608, 20, s_message, EPD_DRAW_ALIGN_LEFT, false);
    if (s_delete_confirm) {
        ui_text_box(fb, (EpdRect){46, 674, 592, 76}, s_selected.is_dir ? 23 : 28,
                   s_selected.is_dir ? "将删除文件夹内所有内容，无法恢复" : "删除后无法恢复，是否继续？",
                   EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, (EpdRect){50, 788, 278, 76}, "取消", false);
        ui_draw_button(fb, (EpdRect){356, 788, 278, 76}, "确认删除", true);
    } else {
        static const char *labels[] = {"重命名", "复制", "移动", "删除"};
        for (int i = 0; i < 4; ++i) {
            EpdRect button = {40 + (i % 2) * 312, 648 + (i / 2) * 122, 292, 100};
            ui_fill_round_rect(fb, button, 20, 0xe8);
            ui_draw_control_frame(fb, button, 20, 0x60);
            ui_text_box(fb, (EpdRect){button.x+10,button.y+8,button.width-20,84}, 25,
                       labels[i], EPD_DRAW_ALIGN_CENTER, false);
        }
        ui_text_box(fb, (EpdRect){48, 872, 588, 56}, 20, "长按文件或文件夹打开操作", EPD_DRAW_ALIGN_CENTER, false);
        ui_fill_round_rect(fb, (EpdRect){40, 930, 604, 76}, 26, 0xe0);
        ui_text_vc(fb, 342, 968, 23, "取消", EPD_DRAW_ALIGN_CENTER, false);
    }
}

static void render_rename(uint8_t *fb) {
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, 342, 107, 34, "重命名", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_vc(fb, 646, 107, 25, "完成", EPD_DRAW_ALIGN_RIGHT, false);
    file_rule(fb, 36, 157, 612);
    ui_text(fb, 36, 202, 22, "文件名", EPD_DRAW_ALIGN_LEFT, false);
    EpdRect field = {36, 242, 612, 82};
    ui_text_input_draw(fb, &s_editor_input, field, 29, false, s_editor_ext);
    if (s_editor_notice[0]) ui_text_fixed_vc(fb, 36, 510, 22, s_editor_notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_keyboard_draw(fb, 560);
}

static bool storage_space_valid(const board_sd_info_t *info) {
    return info->mounted && info->space_valid && info->filesystem_bytes &&
           info->free_bytes<=info->filesystem_bytes && info->filesystem_bytes<=info->capacity_bytes;
}
static void storage_amount(char *text,size_t size,uint64_t bytes) {
    if (bytes>=1073741824ULL) snprintf(text,size,"%.2f GB",bytes/1073741824.0);
    else if (bytes>=1048576ULL) snprintf(text,size,"%.1f MB",bytes/1048576.0);
    else if (bytes) snprintf(text,size,"%.1f KB",bytes/1024.0);
    else snprintf(text,size,"0 MB");
}
static void storage_usage(const board_sd_info_t *info,char *total,size_t total_size,char *usage,size_t usage_size) {
    storage_amount(total,total_size,info->space_valid?info->filesystem_bytes:info->capacity_bytes);
    if (!storage_space_valid(info)) { snprintf(usage,usage_size,ui_tr("空间统计暂不可用，请重新进入此页")); return; }
    char used[24],available[24];
    storage_amount(used,sizeof(used),info->filesystem_bytes-info->free_bytes);
    storage_amount(available,sizeof(available),info->free_bytes);
    snprintf(usage,usage_size,ui_tr("已用 %s · 可用 %s"),used,available);
}
static void render(app_ctx_t *ctx, uint8_t *fb) {
    if (s_view == FILE_VIEW_ACTIONS) {
        file_view_t restore = s_view;
        s_view = FILE_VIEW_LIST;
        render(ctx, fb);
        s_view = restore;
        render_actions(fb);
        return;
    }
    (void)ctx;
    ui_clear_page(fb);
    ui_nav_status(fb);
    if (s_view == FILE_VIEW_RENAME) {
        render_rename(fb);
        ui_nav_draw(fb, 2);
        return;
    }
    if (s_folder >= 0) {
        ui_nav_back(fb, 36, 79);
        const char *title = names[s_folder <= FILE_FOLDER_ALL ? s_folder : FILE_FOLDER_ALL];
        if (s_view == FILE_VIEW_MOVE) {
            title = "选择目标文件夹";
        } else if (strcmp(s_dir, folder_entry_root(s_folder))) {
            const char *slash = strrchr(s_dir, '/');
            if (slash && slash[1]) title = slash + 1;
        }
        ui_text_box(fb, (EpdRect){112, 90, s_view == FILE_VIEW_MOVE ? 536 : 270, 48}, 28,
                    title, EPD_DRAW_ALIGN_LEFT, false);
        char path[144];
        snprintf(path, sizeof(path), ui_tr("TF卡%s"), s_dir[7] ? s_dir + 7 : "/");
        fit_name(path, 18, 612);
        ui_text_box(fb, (EpdRect){36, 160, 612, 40}, 18,
                    s_message[0] ? s_message : path, EPD_DRAW_ALIGN_LEFT, false);
        int folders = 0, files = 0;
        for (int i = 0; i < s_count; ++i) s_files[i].is_dir ? ++folders : ++files;
        char summary[64];
        if (folders) snprintf(summary, sizeof(summary), ui_tr("%d 个文件夹 · %d 个文件"), folders, files);
        else snprintf(summary, sizeof(summary), ui_tr("%d 个文件"), files);
        if (s_view != FILE_VIEW_MOVE)
            ui_text_box(fb, (EpdRect){398, 94, 250, 40}, 18, summary, EPD_DRAW_ALIGN_RIGHT, false);
        ui_fill_rect_fast((EpdRect){36, 211, 612, 2}, 0xc0, fb);
        if (!s_count && !s_message[0])
            ui_text_box(fb, (EpdRect){36, 342, 612, 48}, 20, "此目录还没有文件", EPD_DRAW_ALIGN_CENTER, false);
        for (int row = 0; row < visible_rows(); ++row) {
            int index = s_page * visible_rows() + row;
            if (index >= s_count) break;
            draw_file_row(fb, row, index);
        }
        if (s_view == FILE_VIEW_MOVE) {
            ui_draw_control_frame(fb, (EpdRect){36, 875, 293, 76}, 8, UI_GRAY_BLACK);
            ui_draw_control_frame(fb, (EpdRect){355, 875, 293, 76}, 8, UI_GRAY_BLACK);
            ui_text_box(fb, (EpdRect){46, 883, 272, 60}, 24, "取消移动", EPD_DRAW_ALIGN_CENTER, false);
            ui_text_box(fb, (EpdRect){365, 883, 272, 60}, 24, "移动到此处", EPD_DRAW_ALIGN_CENTER, false);
        }
        draw_file_pager(fb);
    } else {
        EpdRect storage = storage_card_rect();
        ui_text_box(fb, (EpdRect){storage.x, storage.y + 6, 250, 38}, 21, "存储卡", EPD_DRAW_ALIGN_LEFT, false);
        char total[32], usage[80];
        if (s_sd.mounted) {
            storage_usage(&s_sd,total,sizeof(total),usage,sizeof(usage));
        } else if (sd_needs_format()) {
            // 卡在但读不了：说清是文件系统的问题，并给出可点的出路。
            // Present but unreadable: say the filesystem is the problem and offer the way out.
            snprintf(total, sizeof(total), ui_tr("需要格式化"));
            snprintf(usage, sizeof(usage), "%s", s_sd_notice[0] ? s_sd_notice
                     : (s_sd_format_confirm ? ui_tr("将清空卡内全部数据，再点确认") : ui_tr("格式化可能可以解决此问题")));
        } else {
            snprintf(total, sizeof(total), ui_tr("未挂载"));
            // 探测失败不会自动重试，卡片本身就是重挂入口：提示语直接写出来。
            // A failed probe never retries on its own and the card is the remount entry: say so in the hint.
            snprintf(usage, sizeof(usage),
                     s_scan_pending ? ui_tr("正在尝试挂载…") : ui_tr("请检查 TF 卡，点击重新挂载"));
        }
        ui_text_box(fb, (EpdRect){348, storage.y + 6, 300, 38}, 20, total, EPD_DRAW_ALIGN_RIGHT, false);
        ui_text_box(fb, (EpdRect){storage.x, storage.y + 48, storage.width, 34}, 16, usage, EPD_DRAW_ALIGN_LEFT, false);
        EpdRect capacity = {storage.x, storage.y + 94, storage.width, 6};
        ui_fill_rect_fast(capacity, 0xd0, fb);
        if (storage_space_valid(&s_sd)) {
            capacity.width = (int)((s_sd.filesystem_bytes - s_sd.free_bytes) * storage.width / s_sd.filesystem_bytes);
            if (capacity.width > 0) ui_fill_rect_fast(capacity, UI_GRAY_BLACK, fb);
        }
        if (ui_header_bg_active())
            ui_header_bg_apply_fade(fb, (EpdRect){0, 0, UI_LOCK_WIDTH, UI_HEADER_BG_HEIGHT}, NULL,
                                    UI_HEADER_BG_HEIGHT, UI_HEADER_BG_FADE_OTHER_PX);
        ui_text_box(fb, (EpdRect){36, 210, 612, 32}, 18, "传输文件", EPD_DRAW_ALIGN_LEFT, false);
        static const char *const methods[] = {"WiFi传输", "热点传输", "USB传输",
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
            "CloudZao",
#endif
        };
        static const char *const details[] = {"同一网络", "连接设备热点", "连接电脑",
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
            "接收推送",
#endif
        };
        static const ui_icon_t icons[] = {UI_ICON_WIFI, UI_ICON_RADIO_TOWER, UI_ICON_USB};
        const int count = home_transfer_count(), inner = home_transfer_rect(0).width - 14;
        int method_px = ui_text_effective_px(20), detail_px = ui_text_effective_px(15);
        for (int i = 0; i < count; ++i) {
            method_px = ui_text_fit_px(method_px, inner, 28, methods[i]);
            detail_px = ui_text_fit_px(detail_px, inner, 24, details[i]);
        }
        for (int i = 0; i < count; ++i) {
            EpdRect card = home_transfer_rect(i);
            const int cx = card.x + card.width / 2;
            ui_draw_round_rect(fb, card, 16, UI_GRAY_LIGHT);
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
            if (i == 3) draw_cloudzao_logo(fb, cx, card.y + 29);
            else
#endif
                ui_draw_icon(fb, cx, card.y + 29, 36, icons[i], UI_GRAY_BLACK);
            ui_text_fixed_vc(fb, cx, card.y + 67, method_px, methods[i], EPD_DRAW_ALIGN_CENTER, false);
            ui_text_fixed_vc(fb, cx, card.y + 96, detail_px, details[i], EPD_DRAW_ALIGN_CENTER, false);
        }
        ui_fill_rect_fast((EpdRect){36, 476, 612, 2}, 0xc0, fb);
        ui_text_box(fb, (EpdRect){36, 488, 612, 34}, 18, "快捷目录", EPD_DRAW_ALIGN_LEFT, false);
        const uint8_t icon_gray = s_sd.mounted ? UI_GRAY_BLACK : 0x80;
        for (int i = 0; i < FILE_FOLDER_SHORTCUT_COUNT; ++i) {
            EpdRect card = home_shortcut_rect(i);
            file_card_border(fb, card, 16);
            ui_draw_icon(fb, card.x + 38, card.y + card.height / 2, 36, shortcut_icons[i], icon_gray);
            ui_text_box(fb, (EpdRect){card.x + 74, card.y + 24, card.width - 86, 44}, 22,
                        names[i], EPD_DRAW_ALIGN_LEFT, false);
            char detail[48];
            if (s_sd.mounted) snprintf(detail, sizeof(detail), ui_tr(shortcut_units[i]), s_counts[i], shortcut_dirs[i]);
            else snprintf(detail, sizeof(detail), "— · %s", shortcut_dirs[i]);
            ui_text_box(fb, (EpdRect){card.x + 74, card.y + 72, card.width - 86, 38}, 16,
                        detail, EPD_DRAW_ALIGN_LEFT, false);
        }
        {
            EpdRect all_files = home_all_files_rect();
            file_card_border(fb, all_files, 18);
            ui_draw_icon(fb, all_files.x + 42, all_files.y + all_files.height / 2,
                         38, UI_ICON_FOLDER_OPEN, icon_gray);
            ui_text_box(fb, (EpdRect){all_files.x + 80, all_files.y + 11, 482, 34}, 22,
                        "全部文件", EPD_DRAW_ALIGN_LEFT, false);
            ui_text_box(fb, (EpdRect){all_files.x + 80, all_files.y + 47, 482, 28}, 16,
                        s_sd.mounted ? "浏览 TF 卡完整目录" : "TF 卡未挂载", EPD_DRAW_ALIGN_LEFT, false);
            ui_draw_icon(fb, all_files.x + all_files.width - 26, all_files.y + all_files.height / 2,
                         26, UI_ICON_CHEVRON_RIGHT, 0x50);
        }
    }
    ui_nav_draw(fb, 2);
}

static void on_enter(app_ctx_t *ctx) {
    (void)ctx;
    ui_header_bg_sync();
    s_pager_pressed=UI_PAGER_NONE;s_pager_paint_pending=false;
    s_folder = s_requested_folder; s_requested_folder = -1;
    s_view = FILE_VIEW_LIST;
    s_delete_confirm = false;
    snprintf(s_dir, sizeof(s_dir), "/sdcard");
    s_page = 0; s_scan_pending = true;
    board_sd_start_probe();
    if (board_sd_get_info(&s_sd)==ESP_OK && s_sd.mounted) {
        (void)board_sd_refresh_space(); board_sd_get_info(&s_sd);
    }
    s_space_poll_ms=ctx->now_ms;
    s_sd_format_confirm = false;
    s_sd_notice[0] = 0;
    refresh_home_counts();
    if (s_folder >= 0) enter_folder(s_folder);
    else { files_free(); s_count = s_page = 0; }
}
static void on_media_lost(app_ctx_t *ctx) {
    files_free();
    s_pager_pressed=UI_PAGER_NONE;s_pager_paint_pending=false;
    (void)ctx; ui_keyboard_end(); s_folder = -1; s_count = s_page = 0; s_scan_pending = false;
    s_view = FILE_VIEW_LIST; s_delete_confirm = false;
    snprintf(s_dir, sizeof(s_dir), "/sdcard");
    memset(s_counts, 0, sizeof(s_counts)); board_sd_get_info(&s_sd);
}
static void on_media_ready(app_ctx_t *ctx) {
    (void)ctx;
    s_scan_pending = true;
}
static app_redraw_t rename_paint(app_ctx_t *ctx, bool field);
static app_redraw_t on_tick(app_ctx_t *ctx) {
    if (s_view == FILE_VIEW_RENAME) {
        if (ctx->consumed) return APP_REDRAW_NONE;
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0,
            ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED) return rename_paint(ctx, false);
        return ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED
            ? rename_paint(ctx, false) : APP_REDRAW_NONE;
    }
    // 上一次扫描读错时到点自动重扫，用户不用离开再进来。
    // A scan that hit a read error reschedules itself; the user need not leave and re-enter.
    if (!s_scan_pending && s_scan_retry_ms && ctx->now_ms >= s_scan_retry_ms) {
        s_scan_retry_ms = 0;
        s_scan_pending = true;
    }
    if (!s_scan_pending) {
        if (s_folder<0 && s_sd.mounted && !(ctx->touch && ctx->touch->touched) && ctx->now_ms-s_space_poll_ms>=15000) {
            s_space_poll_ms=ctx->now_ms;
            board_sd_info_t previous=s_sd;
            (void)board_sd_refresh_space(); board_sd_get_info(&s_sd);
            if (previous.space_valid!=s_sd.space_valid || previous.filesystem_bytes!=s_sd.filesystem_bytes || previous.free_bytes!=s_sd.free_bytes)
                return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (board_sd_get_info(&s_sd) == ESP_ERR_NOT_FINISHED) return APP_REDRAW_NONE;
    s_scan_pending = false;
    if (s_sd.mounted) { (void)board_sd_refresh_space(); board_sd_get_info(&s_sd); }
    s_space_poll_ms=ctx->now_ms;
    refresh_home_counts();
    if (s_folder >= 0) scan_folder(s_folder);
    return APP_REDRAW_PAGE;
}

static void open_selected(app_ctx_t *ctx) {
    const char *ext = strrchr(s_selected.name, '.');
    if (!ext) { snprintf(s_message, sizeof(s_message), ui_tr("没有可用的打开方式")); return; }
    if (!strcasecmp(ext, ".epub") || !strcasecmp(ext, ".txt") || !strcasecmp(ext, ".mobi") || !strcasecmp(ext, ".azw3")) {
        extern const app_desc_t app_book;
        if (app_book_request_open(s_selected.path)) ctx->request_app = &app_book;
    } else if (!strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg") || !strcasecmp(ext, ".png")) {
        extern const app_desc_t app_image;
        if (app_image_request_open(s_selected.path)) ctx->request_app = &app_image;
    } else if (!strcasecmp(ext, ".ttf") || !strcasecmp(ext, ".otf")) {
        if (ttf_font_open(s_selected.path) == ESP_OK) {
            app_settings_set_system_font_path(s_selected.path);
            app_font_activate_system();
            snprintf(s_message, sizeof(s_message), ui_tr("已设为系统字体"));
        } else snprintf(s_message, sizeof(s_message), ui_tr("字体无法加载"));
    } else snprintf(s_message, sizeof(s_message), ui_tr("没有可用的打开方式"));
}

static void delete_selected(void) {
    char old_path[288]; copy_utf8(old_path, sizeof(old_path), s_selected.path);
    esp_err_t err = file_tree_delete(old_path, file_deleted, NULL);
    if (err != ESP_OK) {
        s_delete_confirm = false;
        repair_deleted_directories();
        book_store_notify_changed();
        rescan_current();
        snprintf(s_message, sizeof(s_message), ui_tr("删除未完成，请检查 TF 卡"));
        return;
    }
    repair_deleted_directories();
    book_store_notify_changed();
    s_view = FILE_VIEW_LIST; s_delete_confirm = false;
    rescan_current();
    snprintf(s_message, sizeof(s_message), s_selected.is_dir ? ui_tr("文件夹已删除") : ui_tr("文件已删除"));
}

static app_redraw_t save_rename(void) {
    if (ui_keyboard_pending()) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("请先选择候选字"));
        return APP_REDRAW_PAGE;
    }
    char *start = s_editor;
    while (*start == ' ') ++start;
    if (start != s_editor) memmove(s_editor, start, strlen(start) + 1);
    size_t len = strlen(s_editor);
    while (len && (s_editor[len - 1] == ' ' || s_editor[len - 1] == '.')) s_editor[--len] = 0;
    if (!len || strchr(s_editor, '/') || strchr(s_editor, '\\') || strchr(s_editor, ':')) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("请输入有效文件名"));
        return APP_REDRAW_PAGE;
    }
    char name[128], destination[288];
    if (snprintf(name, sizeof(name), "%s%s", s_editor, s_editor_ext) >= sizeof(name) ||
        !sibling_path(name, destination)) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("文件名过长"));
        return APP_REDRAW_PAGE;
    }
    if (!strcmp(destination, s_selected.path)) { s_view = FILE_VIEW_ACTIONS; return APP_REDRAW_PAGE; }
    struct stat existing;
    if (stat(destination, &existing) == 0) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("同名文件已经存在"));
        return APP_REDRAW_PAGE;
    }
    char old_path[288]; copy_utf8(old_path, sizeof(old_path), s_selected.path);
    if (!moved_settings_fit(old_path, destination)) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("设置路径过长"));
        return APP_REDRAW_PAGE;
    }
    if (file_tree_move(old_path, destination) != ESP_OK) {
        snprintf(s_editor_notice, sizeof(s_editor_notice), ui_tr("重命名失败，请检查 TF 卡"));
        return APP_REDRAW_PAGE;
    }
    bool saved = sync_moved_settings(old_path, destination);
    if (!notify_moved_tree(old_path, destination, 0)) saved = false;
    book_store_notify_changed();
    copy_utf8(s_selected.path, sizeof(s_selected.path), destination);
    copy_utf8(s_selected.name, sizeof(s_selected.name), name);
    s_view = FILE_VIEW_ACTIONS;
    ui_keyboard_end();
    snprintf(s_message, sizeof(s_message), saved ? ui_tr("重命名完成") : ui_tr("文件已改名或移动，但关联数据未保存"));
    return APP_REDRAW_PAGE;
}

static app_redraw_t action_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    if (ev->y0 < 430 || (ev->x0 >= 596 && ev->y0 < 510) || ev->y0 >= 918) {
        s_view = FILE_VIEW_LIST; s_delete_confirm = false; rescan_current(); return APP_REDRAW_PAGE;
    }
    if (s_delete_confirm) {
        if (ev->y0 >= 788 && ev->y0 < 864) {
            if (ev->x0 < 342) s_delete_confirm = false;
            else delete_selected();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (ev->y0 >= 648 && ev->y0 < 870) {
        int action = (ev->y0 >= 770 ? 2 : 0) + (ev->x0 >= 352 ? 1 : 0);
        if (action == 0) editor_start();
        else if (action == 1) {
            char copied[128] = {0};
            esp_err_t err = copy_selected_item(copied);
            if (err == ESP_OK) snprintf(s_message, sizeof(s_message), ui_tr("已复制：%.74s"), copied);
            else snprintf(s_message, sizeof(s_message), err == ESP_ERR_NO_MEM ? ui_tr("内存不足，复制失败") : ui_tr("复制失败，请检查空间"));
        } else if (action == 2) start_move();
        else { s_delete_confirm = true; s_message[0] = 0; }
        return ctx->request_app ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}

static EpdRect s_input_area;
static bool s_input_layout, s_input_settle;
static app_redraw_t rename_paint(app_ctx_t *ctx, bool field) {
    ui_keyboard_update_t update = ui_keyboard_update(ctx->fb, 560, (EpdRect){36, 242, 612, 82}, 29, false, s_editor_ext, field);
    s_input_area = update.area; s_input_layout = update.layout; s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
static bool files_present(app_ctx_t *ctx, app_redraw_t redraw) {
    bool pager=s_pager_paint_pending;s_pager_paint_pending=false;
    if(pager&&redraw==APP_REDRAW_AREA&&!ctx->request_app&&
        (s_view==FILE_VIEW_LIST||s_view==FILE_VIEW_MOVE)){
        guard_draw_result(ctx->hl,display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, ui_pager_area(), DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if (redraw != APP_REDRAW_AREA || s_view != FILE_VIEW_RENAME) return false;
    if (s_input_settle) {
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_SETTLE, s_input_area, DISPLAY_REFRESH_DEFAULT));
        s_input_settle = false;
        return true;
    }
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, s_input_layout ? DISPLAY_REFRESH_DETAIL : DISPLAY_REFRESH_FEEDBACK, s_input_area, DISPLAY_REFRESH_DEFAULT));
    return true;
}
static app_redraw_t rename_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_PRESS)
        return ui_keyboard_press(ev->x0, ev->y0, 560, ctx->now_ms) ? rename_paint(ctx, false) : APP_REDRAW_NONE;
    bool feedback = ev->type != UI_GESTURE_LONG_PRESS && ui_keyboard_release();
    if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
        bool page = ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
        return (page || feedback) ? rename_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (ev->type != UI_GESTURE_TAP) return feedback ? rename_paint(ctx, false) : APP_REDRAW_NONE;
    int x = ev->x0, y = ev->y0;
    if (y < 160 && x < 160) { ui_keyboard_end(); s_view = FILE_VIEW_ACTIONS; return APP_REDRAW_PAGE; }
    if (y < 160 && x > 510) return save_rename();
    if (ui_text_input_tap(&s_editor_input, (EpdRect){36, 242, 612, 82}, 29,
                          false, s_editor_ext, x, y)) return rename_paint(ctx, true);
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, 560, esp_timer_get_time() / 1000);
    if (result == UI_KEYBOARD_DONE) return save_rename();
    return result == UI_KEYBOARD_CHANGED ? rename_paint(ctx, false) : APP_REDRAW_NONE;
}

static void leave_folder(void) {
    const char *root = folder_entry_root(s_folder);
    if (s_folder >= 0 && strcmp(s_dir, root)) {
        char *slash = strrchr(s_dir, '/');
        if (slash && slash > s_dir) {
            *slash = 0;
            if (!strncmp(s_dir, root, strlen(root))) {
                scan_folder(s_folder);
                return;
            }
        }
    }
    s_folder = -1;
    copy_utf8(s_dir, sizeof(s_dir), "/sdcard");
    s_count = s_page = 0;
    s_message[0] = 0;
    files_free();
    refresh_home_counts();
}

static app_redraw_t on_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    app_redraw_t pager;
    if(file_pager_event(ctx,ev,&pager))return pager;
    if (s_view == FILE_VIEW_ACTIONS) return action_gesture(ctx, ev);
    if (s_view == FILE_VIEW_RENAME) return rename_gesture(ctx, ev);
    if (s_view == FILE_VIEW_MOVE) {
        if (ev->type == UI_GESTURE_SWIPE_L && (s_page + 1) * visible_rows() < s_count) {
            ++s_page; return APP_REDRAW_PAGE;
        }
        if (ev->type == UI_GESTURE_SWIPE_R && s_page > 0) { --s_page; return APP_REDRAW_PAGE; }
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        if (ev->y0 < 185) {
            if (strcmp(s_dir, "/sdcard")) {
                char *slash = strrchr(s_dir, '/'); if (slash) *slash = 0;
                scan_folder(FILE_FOLDER_ALL);
            } else leave_move(false);
            return APP_REDRAW_PAGE;
        }
        if (ev->y0 >= 875 && ev->y0 < 951) {
            if (ev->x0 < 342) leave_move(false);
            else return move_selected();
            return APP_REDRAW_PAGE;
        }
        int index = file_row_index(ev->x0, ev->y0);
        if (index >= 0) {
            copy_utf8(s_dir, sizeof(s_dir), s_files[index].path);
            scan_folder(FILE_FOLDER_ALL);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_SWIPE_L && s_folder >= 0 && (s_page + 1) * visible_rows() < s_count) { ++s_page; return APP_REDRAW_PAGE; }
    if (ev->type == UI_GESTURE_SWIPE_R && s_folder >= 0 && s_page > 0) { --s_page; return APP_REDRAW_PAGE; }
    if (ev->type != UI_GESTURE_TAP && ev->type != UI_GESTURE_LONG_PRESS) return APP_REDRAW_NONE;
    bool long_press = ev->type == UI_GESTURE_LONG_PRESS;
    if (long_press && file_row_index(ev->x0, ev->y0) < 0) return APP_REDRAW_NONE;
    int tab = ui_nav_hit(ev->x0, ev->y0);
    if (!long_press && tab >= 0) { ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
    if (s_folder >= 0) {
        if (!long_press && ev->y0 < 185) {
            leave_folder();
            return APP_REDRAW_PAGE;
        }
        int index = file_row_index(ev->x0, ev->y0);
        if (index >= 0) {
            if (long_press) {
                s_selected = s_files[index]; s_view = FILE_VIEW_ACTIONS;
                s_delete_confirm = false; s_message[0] = 0;
                return APP_REDRAW_PAGE;
            }
            if (s_files[index].is_dir) {
                if (strlen(s_files[index].path) >= sizeof(s_dir)) {
                    snprintf(s_message, sizeof(s_message), ui_tr("目录路径过长")); return APP_REDRAW_PAGE;
                }
                snprintf(s_dir, sizeof(s_dir), "%s", s_files[index].path);
                scan_folder(s_folder);
                return APP_REDRAW_PAGE;
            }
            s_selected = s_files[index];
            open_selected(ctx);
            return ctx->request_app ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    // 存储卡卡片：只有"卡在但读不了"时响应，点第一次问、点第二次格。
    // The storage card answers only when the card is present but unreadable: the first tap asks,
    // the second one formats.
    if (!long_press && sd_needs_format() && ui_rect_hit(storage_card_rect(), ev->x0, ev->y0)) {
        if (!s_sd_format_confirm) {
            s_sd_format_confirm = true;
            s_sd_notice[0] = 0;
        } else {
            s_sd_format_confirm = false;
            snprintf(s_sd_notice, sizeof(s_sd_notice), ui_tr("正在格式化…"));
            esp_err_t err = storage_jobs_quiesce(2000) ? board_sd_format() : ESP_ERR_NOT_FINISHED;
            board_sd_get_info(&s_sd);
            if (err == ESP_OK) {
                s_sd_notice[0] = 0;
                s_scan_pending = true;
            } else {
                snprintf(s_sd_notice, sizeof(s_sd_notice), ui_tr("格式化失败：%s"), esp_err_to_name(err));
            }
        }
        return APP_REDRAW_PAGE;
    }
    // 未挂载时点存储卡手动重挂：探测失败的锁存没有任何自动重试，这里是用户侧出路。
    // Tap the storage card to remount while unmounted: a latched probe failure has no automatic
    // retry anywhere, so this tap is the user-side way out.
    if (!long_press && !s_sd.mounted && !sd_needs_format() && !s_scan_pending &&
        ui_rect_hit(storage_card_rect(), ev->x0, ev->y0)) {
        // 后台封面/头像任务可能占着卡，静默成功才动手；忙时保留原提示，用户可再点。
        // Cover/avatar jobs may hold the card; remount only after a clean quiesce and let the
        // user tap again when busy.
        if (!storage_jobs_quiesce(2000)) return APP_REDRAW_NONE;
        (void)board_sd_remount();
        s_scan_pending = true;
        return APP_REDRAW_PAGE;
    }
    // 点别处就撤销确认，免得提示一直停在"再点一次"。
    // A tap elsewhere cancels the confirmation, so the prompt does not stay armed.
    bool format_cancelled = !long_press && s_sd_format_confirm;
    if (format_cancelled) {
        s_sd_format_confirm = false;
        s_sd_notice[0] = 0;
    }
    for (int i = 0; !long_press && i < home_transfer_count(); ++i) {
        EpdRect card = home_transfer_rect(i);
        if (!ui_rect_hit(card, ev->x0, ev->y0) || !ui_rect_hit(card, ev->x, ev->y)) continue;
        extern const app_desc_t app_transfer;
        if (i == 0) app_transfer_request_wifi_upload();
        else if (i == 1) app_transfer_request_hotspot_start();
        else if (i == 2) app_transfer_request_usb_start();
#ifdef CONFIG_MOGO_CLOUDZAO_TRANSFER
        else app_transfer_request_cloudzao();
#endif
        ctx->request_app = &app_transfer;
        return APP_REDRAW_NONE;
    }
    if (!long_press && s_sd.mounted) {
        for (int i = 0; i < FILE_FOLDER_SHORTCUT_COUNT; ++i) {
            EpdRect card = home_shortcut_rect(i);
            if (!ui_rect_hit(card, ev->x0, ev->y0) || !ui_rect_hit(card, ev->x, ev->y)) continue;
            enter_folder(i);
            return APP_REDRAW_PAGE;
        }
        EpdRect all_files = home_all_files_rect();
        if (ui_rect_hit(all_files, ev->x0, ev->y0) && ui_rect_hit(all_files, ev->x, ev->y)) {
            enter_folder(FILE_FOLDER_ALL);
            return APP_REDRAW_PAGE;
        }
    }
    return format_cancelled ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}

static app_redraw_t files_back_level(void) {
    if (s_view == FILE_VIEW_MOVE) { leave_move(false); return APP_REDRAW_PAGE; }
    if (s_view == FILE_VIEW_RENAME) { ui_keyboard_end(); s_view = FILE_VIEW_ACTIONS; return APP_REDRAW_PAGE; }
    if (s_view == FILE_VIEW_ACTIONS) {
        s_view = FILE_VIEW_LIST; s_delete_confirm = false; rescan_current(); return APP_REDRAW_PAGE;
    }
    if (s_folder >= 0) {
        leave_folder();
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t on_key(app_ctx_t *ctx, int key) {
    if (s_view != FILE_VIEW_MOVE && (key == 1 || (s_view == FILE_VIEW_LIST && s_folder < 0))) {
        ui_nav_request(ctx, 0); return APP_REDRAW_NONE;
    }
    return files_back_level();
}
static app_horizontal_zone_t horizontal_zone(app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    if (s_sd_format_confirm || s_delete_confirm) return APP_HORIZONTAL_BLOCK;
    if (s_view == FILE_VIEW_RENAME) return ui_keyboard_contains(x, y, 560) ? APP_HORIZONTAL_LOCAL : APP_HORIZONTAL_BLOCK;
    return APP_HORIZONTAL_DEFAULT;
}
static app_back_result_t files_back(app_ctx_t *ctx) {
    (void)ctx;
    if (s_sd_format_confirm) { s_sd_format_confirm = false; s_sd_notice[0] = 0; return (app_back_result_t){APP_REDRAW_PAGE, true}; }
    if (s_delete_confirm) { s_delete_confirm = false; return (app_back_result_t){APP_REDRAW_PAGE, true}; }
    if (s_view == FILE_VIEW_LIST && s_folder < 0) return (app_back_result_t){APP_REDRAW_NONE, false};
    if (s_view == FILE_VIEW_MOVE && strcmp(s_dir, "/sdcard")) {
        char *slash = strrchr(s_dir, '/');
        if (slash) *slash = 0;
        scan_folder(FILE_FOLDER_ALL); return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    return (app_back_result_t){files_back_level(), true};
}
static bool no_menu_handle(app_ctx_t *ctx) { (void)ctx; return false; }
static bool main_page_visible(app_ctx_t *ctx) {
    (void)ctx;
    return s_view == FILE_VIEW_LIST && s_folder < 0 && !strcmp(s_dir, "/sdcard") && !s_delete_confirm;
}
static void files_before_lock(app_ctx_t *ctx) { (void)ctx;s_pager_pressed=UI_PAGER_NONE;s_pager_paint_pending=false; }
static void files_exit(app_ctx_t *ctx) {
    files_before_lock(ctx);
    ui_keyboard_end();
    files_free();
    s_count = s_page = 0;
}

const app_desc_t app_files = {
    .title = "文件管理 Files", .detail = "TF 卡文件与传输", .enter_full = false,
    .owns_keys = true, .menu_handle_enabled = no_menu_handle,
    .horizontal_zone = horizontal_zone, .edge_back = files_back, .main_page_visible = main_page_visible,
    .on_enter = on_enter, .on_media_lost = on_media_lost, .on_media_ready = on_media_ready,
    .on_exit = files_exit, .on_before_lock=files_before_lock, .render = render, .on_tick = on_tick,
    .on_gesture = on_gesture, .on_key = on_key, .present = files_present,
};
