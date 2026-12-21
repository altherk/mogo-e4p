/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 用户2026-12-17确认：为减少密集缩图，主页改用大预览与样式列表；更换图片进入三图相册，点选应用、长按预览。
 * Approved: replace the crowded grid with a preview and style list. Change Image opens a three-up album; tap applies, hold previews.
 * 用户实屏反馈修订：小图跨页面复用，后台结果攒齐后一次整屏定稿，禁止逐张局刷。
 * Device-feedback revision: reuse thumbnails across visits and settle each completed visible batch once.
 * 用户2026-11-17确认：壁纸入口分为待机壁纸与关机壁纸，选择相互独立，关机图片缓存在TF卡。
 * User-approved 2026-11-17: one wallpaper entry with separate standby/shutdown tabs, selections and SD-cached shutdown art.
 */
#include "../ui/ui_locale.h"
#include "../time/device_zone.h"
#include "ui_lock_style.h"
#include "lock_style_images.h"
#include "wallpaper_order.h"
#include "esp_random.h"
#include "shutdown_wallpaper.h"
#include "memory_manager.h"
#include "settings.h"
#include "ui_kit.h"
#include "ui_nav.h"
#include "ui_calendar.h"
#include "ui_lock_clock.h"
#include "book_ticket.h"
#include "book_progress.h"
#include "book_lock_bookmark.h"
#include "book_lock_collage.h"
#include "book_lock_cover.h"
#include "ttf_font.h"
#include "device_power.h"
#include "board_sd.h"
#include "esp_heap_caps.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

enum { TAB_BOOK_COVER = 6, FACE_BOOK_COVER = 7, FACE_BOOK_COVER_CROP, FACE_COUNT };
static const uint8_t values[] = { 1, 0, 2, 3, 4, APP_LOCK_STYLE_CLOCK, APP_LOCK_STYLE_BOOK_COVER };
static const char* const names[] = { "自定义图片", "阅读票根", "书架拼贴", "透明书封",
                                     "日历",       "简约时钟", "书籍封面" };
static const uint8_t off_values[] = { APP_OFF_CUSTOM,   APP_OFF_TICKET,     APP_OFF_COLLAGE,
                                      APP_OFF_CALENDAR, APP_OFF_BOOK_COVER, APP_OFF_SYSTEM };
static const char* const off_names[] = { "自定义图片", "阅读票根", "书架拼贴",
                                         "日历",       "书籍封面", "系统默认" };
enum {
    STANDBY_STYLE_COUNT = sizeof(values) / sizeof(values[0]),
    OFF_STYLE_COUNT = sizeof(off_values) / sizeof(off_values[0])
};
// 用户要求去除壁纸页的日历与时钟入口，但保留其源码：这里只做可见项过滤。
// 待机壁纸隐藏日历(索引4)、简约时钟(索引5)；关机壁纸隐藏日历(索引3)。
// Hide calendar/clock entries from the wallpaper UI while keeping their implementation intact.
static const uint8_t standby_visible[] = { 0, 1, 2, 3, 6 };
static const uint8_t off_visible[] = { 0, 1, 2, 4, 5 };
enum {
    STANDBY_VISIBLE_COUNT = sizeof(standby_visible) / sizeof(standby_visible[0]),
    OFF_VISIBLE_COUNT = sizeof(off_visible) / sizeof(off_visible[0])
};
static bool s_album, s_rotation_open, s_rotation_current;
static int s_rotation_items[3], s_rotation_count;
static unsigned s_rotation_used;
static int s_tab, s_pages[2], s_preview = -1, s_pending = -1, s_count;
static unsigned s_seen;
static bool s_open, s_catalogue_ready, s_scan_pending, s_offline, s_batch_changed;
static unsigned s_cache_epoch;
static lock_image_item_t* s_items;
static uint8_t *s_faces[FACE_COUNT], *s_background;
static bool s_face_done[FACE_COUNT];
static uint64_t s_face_keys[FACE_COUNT];
static char s_notice[96];
static EpdRect s_dirty;
static lock_image_state_t s_image_states[3];
static bool s_states_valid;
static bool s_off_tab, s_off_commit, s_off_loading;
static bool s_show_all_wall, s_show_all_cover, s_show_all_off;
static unsigned s_off_browse;
static int s_off_page;
static uint8_t* s_off_thumb;
// 可见样式映射：定义在 s_off_tab 之后，供列表绘制与手势命中共享。/ Visible style mapping, declared after s_off_tab.
static int visible_style_count(void) { return s_off_tab ? OFF_VISIBLE_COUNT : STANDBY_VISIBLE_COUNT; }
static uint8_t visible_style_at(int slot) { return s_off_tab ? off_visible[slot] : standby_visible[slot]; }
EpdRect ui_lock_style_dirty(void) {
    return s_dirty;
}
/* ---- 布局与命中 / Shared layout and hit targets ---- */
static const EpdRect hero = { 36, 270, 288, 512 };
static const EpdRect gallery_exit = { 400, 249, 248, 88 };
static const EpdRect album_area = { 24, 346, 636, 535 };
static EpdRect purpose_rect(int i) {
    return (EpdRect){ 36 + i * 306, 148, 306, 82 };
}
static EpdRect style_rect(int i) {
    int n = visible_style_count();
    int top = i * hero.height / n;
    return (EpdRect){ 356, hero.y + top, 292, (i + 1) * hero.height / n - top };
}
static EpdRect image_rect(int i) {
    return (EpdRect){ 36 + i * 210, 431, 192, 390 };
}
static EpdRect scope_rect(void) {
    return (EpdRect){ 36, 348, 322, 68 };
}
static EpdRect arrow_rect(int i) {
    return (EpdRect){ 448 + i * 150, 350, 64, 64 };
}
static uint8_t browsed_style(void) {
    return s_off_tab ? (uint8_t)s_off_browse : values[s_tab];
}
static uint8_t saved_style(void) {
    return s_off_tab ? app_settings_shutdown_wallpaper()->style : app_settings_lock_style();
}
static bool is_bookmark(void) {
    return !s_off_tab && s_tab == 3;
}
static bool is_cover(void) {
    return s_off_tab ? s_off_browse == APP_OFF_BOOK_COVER : s_tab == TAB_BOOK_COVER;
}
static bool is_ticket(void) {
    return s_off_tab ? s_off_browse == APP_OFF_TICKET : s_tab == 1;
}
static bool is_clock(void) {
    return !s_off_tab && values[s_tab] == APP_LOCK_STYLE_CLOCK;
}
static bool is_calendar(void) {
    return s_off_tab ? s_off_browse == APP_OFF_CALENDAR : s_tab == 4;
}
static bool images_tab(void) {
    return s_off_tab ? s_off_browse == APP_OFF_CUSTOM : s_tab == 0 || s_tab == 3;
}
static bool cover_crop(void) {
    return s_off_tab ? app_settings_shutdown_wallpaper()->cover_crop
                     : app_settings_lock_cover_crop();
}
static int framing(void) {
    if (is_cover()) return cover_crop() ? 0 : 1;
    if (s_off_tab) return app_settings_shutdown_wallpaper()->fit;
    return is_bookmark() ? (int)app_settings_bookmark_mode() : (int)app_settings_wallpaper_mode();
}
static int variant(void) {
    const app_shutdown_wallpaper_t* off = app_settings_shutdown_wallpaper();
    if (is_ticket())
        return s_off_tab ? off->ticket_background : (int)app_settings_ticket_background();
    return s_off_tab ? off->calendar_style : (int)app_settings_calendar_style();
}
// 下方最多四行，按可用功能紧排；相册只显示取景和刷新。/ Pack up to four rows; the album only offers framing and refresh.
typedef enum { ROW_IMAGE, ROW_ROTATION, ROW_FIT, ROW_VARIANT, ROW_REFRESH, ROW_HINT } row_kind_t;
typedef struct {
    row_kind_t kind;
    EpdRect area;
} setting_row_t;
static int setting_rows(setting_row_t rows[4]) {
    int n = 0;
    if (!s_album && images_tab()) rows[n++].kind = ROW_IMAGE;
    if (!s_album && !s_off_tab && s_tab == 0) rows[n++].kind = ROW_ROTATION;
    if (images_tab() || is_cover()) rows[n++].kind = ROW_FIT;
    if (is_ticket() || is_calendar() || is_clock()) rows[n++].kind = ROW_VARIANT;
    if (app_settings_wallpaper_refresh_selectable(s_off_tab, browsed_style()))
        rows[n++].kind = ROW_REFRESH;
    if (!s_album && s_off_tab && s_off_browse != APP_OFF_SYSTEM) rows[n++].kind = ROW_HINT;
    int top = s_album ? 896 : 816, step = s_album ? 98 : n == 4 ? 68 : 90;
    for (int i = 0; i < n; ++i) rows[i].area = (EpdRect){ 36, top + step * i, 612, step };
    return n;
}
static EpdRect segment(EpdRect row, int i) {
    int h = row.height < 80 ? 54 : 62;
    return (EpdRect){ 310 + i * 169, row.y + (row.height - h) / 2, 169, h };
}
bool ui_lock_style_preview_open(void) {
    return s_preview >= 0;
}
bool ui_lock_style_preview_ready(void) {
    return ui_lock_style_preview_open() && s_states_valid && s_image_states[0] == LOCK_IMAGE_READY;
}
static bool bookmark_image_path(const char* path) {
    const char* ext = path ? strrchr(path, '.') : NULL;
    return ext &&
           (!strcasecmp(ext, ".png") || !strcasecmp(ext, ".jpg") || !strcasecmp(ext, ".jpeg"));
}
static bool active_show_all(void) {
    if (s_off_tab) return s_show_all_off;
    return s_tab == 3 ? s_show_all_cover : s_show_all_wall;
}
static bool path_in_dedicated(const char* path, bool bookmark) {
    const char* root = bookmark ? "/sdcard/pictures/covers" : "/sdcard/pictures/wallpapers";
    const char* suffix = board_sd_path_suffix(path, root);
    return suffix && *suffix == '/';
}
static const char* selected_path(void) {
    return s_off_tab    ? app_settings_shutdown_wallpaper()->path
           : s_tab == 3 ? app_settings_bookmark_path()
                        : app_settings_wallpaper_path();
}
static bool matches_for(int i, bool bookmark, bool show_all) {
    if (bookmark && !bookmark_image_path(s_items[i].path)) return false;
    return show_all || path_in_dedicated(s_items[i].path, bookmark);
}
static bool matches(int i) {
    return matches_for(i, !s_off_tab && s_tab == 3, active_show_all());
}
static int image_count(void) {
    int n = 0;
    for (int i = 0; i < s_count; ++i)
        if (matches(i)) ++n;
    return n;
}
static int album_page_count(void) {
    return (image_count() + 2) / 3;
}
static int image_index(int at) {
    for (int i = 0; i < s_count; ++i)
        if (matches(i) && at-- == 0) return i;
    return -1;
}
static int locate_page(const char* path, bool bookmark, bool show_all) {
    if (!path || !path[0]) return 0;
    for (int i = 0, n = 0; i < s_count; ++i) {
        if (!matches_for(i, bookmark, show_all)) continue;
        if (board_sd_path_equal(s_items[i].path, path)) return n / 3;
        ++n;
    }
    return 0;
}
static int page(void) {
    return s_off_tab ? s_off_page : s_pages[s_tab == 3];
}
/* ---- 按可见画面取图 / Requests follow the visible view ---- */
static lock_image_mode_t image_mode(void) {
    if (is_bookmark()) return framing() ? LOCK_IMAGE_BOOKMARK : LOCK_IMAGE_BOOKMARK_CROP;
    return framing() ? LOCK_IMAGE_FIT : LOCK_IMAGE_CROP;
}
static const uint8_t* image_pixels(const char* path, bool large, lock_image_state_t* state) {
    if (s_offline || !path[0]) {
        *state = LOCK_IMAGE_FAILED;
        return NULL;
    }
    return lock_images_pixels(path, image_mode(), large, state);
}
// 主页仅取已选图片；关机页从独立 TF 成品读取，不要求原图仍在。用同一顺序采样状态与排队。
// Request only the saved image on the main view; shutdown uses its independent SD result. Sample and queue in the same order.
static const char* visible_path(int i) {
    if (s_offline || !images_tab()) return NULL;
    if (s_preview >= 0) return i == 0 ? s_items[s_preview].path : NULL;
    if (s_rotation_open) return s_rotation_items[i] < 0 ? NULL : s_items[s_rotation_items[i]].path;
    if (!s_album) return i == 0 && !s_off_tab && selected_path()[0] ? selected_path() : NULL;
    int at = image_index(page() * 3 + i);
    return at >= 0 ? s_items[at].path : NULL;
}
static void visible_states(lock_image_state_t states[3]) {
    for (int i = 0; i < 3; ++i) {
        states[i] = LOCK_IMAGE_FAILED;
        const char* path = visible_path(i);
        if (path) image_pixels(path, s_preview >= 0, &states[i]);
    }
}
// 只在请求变更时建立预览索引，绘制时不扫描、不洗牌。/ Plan previews only on retarget, never scan or shuffle while painting.
static void rotation_preview(void) {
    s_rotation_count = s_rotation_used = 0;
    s_rotation_current = false;
    for (int i = 0; i < 3; ++i) s_rotation_items[i] = -1;
    if (!s_count || s_offline) return;
    int *indices = heap_caps_malloc(sizeof(int) * s_count, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!indices) return;
    wallpaper_rotation_t v = app_settings_rotation();
    if (!v.mode) v.shuffle = 0;
    wallpaper_order_t o;
    wallpaper_order_begin(&o, s_items, s_count, indices, v, selected_path());
    s_rotation_count = o.count;
    if (o.count) {
        s_rotation_current = board_sd_path_equal(s_items[indices[o.at]].path, selected_path());
        if (v.mode == WALL_ROTATE_COUNT && o.state.used >= wallpaper_locks(v.count_idx))
            wallpaper_order_next(&o);
        s_rotation_used = o.state.used;
        for (int i = 0; i < 3 && i < o.count; ++i) {
            s_rotation_items[i] = indices[o.at];
            if (i < 2 && i + 1 < o.count) wallpaper_order_next(&o);
        }
    }
    free(indices);
}
static void queue_images(void) {
    if (s_rotation_open) rotation_preview();
    lock_image_request_t requests[LOCK_IMAGE_REQUESTS];
    int n = 0;
    if (!s_offline) {
        bool in_album = s_album && s_preview < 0;
        int count = (in_album || s_rotation_open) ? 3 : 1;
        for (int i = 0; i < count; ++i) {
            const char* path = visible_path(i);
            if (!path) break;
            requests[n++] = (lock_image_request_t){ path, image_mode(), s_preview >= 0 };
        }
        // 末页只显示剩余图片，首页只作预读。/ On a partial last page, prefetch the first page without filling empty cells.
        int pages = in_album ? album_page_count() : 0;
        if (pages > 1) {
            int start = ((page() + 1) % pages) * 3;
            for (int i = 0; i < 3; ++i) {
                int at = image_index(start + i);
                if (at < 0) break;
                requests[n++] = (lock_image_request_t){ s_items[at].path, image_mode(), false };
            }
        }
        lock_images_request(requests, n);
    }
    // 先取版本再取状态，避免并发完成的最后一张被标记为已显示。
    // Read the revision first so a racing final completion cannot be acknowledged unseen.
    s_seen = lock_images_revision();
    visible_states(s_image_states);
    s_states_valid = true;
}
static void request_images(void) {
    // 新视图由手势立即重绘，不继承上一批的刷新。/ A gesture paints the new view immediately; discard the previous batch's redraw.
    s_batch_changed = false;
    queue_images();
}
void ui_lock_style_close(void) {
    shutdown_wallpaper_cancel();
    s_off_commit = s_off_loading = false;
    mm_free(s_off_thumb);
    s_off_thumb = NULL;
    lock_images_pause();
    free(s_background);
    s_background = NULL;
    s_album = s_rotation_open = false;
    s_open = false;
    s_pending = s_preview = -1;
    s_states_valid = false;
}
static void invalidate_cache(void) {
    mm_free(s_off_thumb);
    s_off_thumb = NULL;
    free(s_items);
    s_items = NULL;
    s_count = 0;
    s_catalogue_ready = false;
    for (int i = 0; i < FACE_COUNT; ++i) {
        free(s_faces[i]);
        s_faces[i] = NULL;
        s_face_done[i] = false;
    }
    s_cache_epoch = lock_images_epoch();
}
static time_t preview_time(void) {
    time_t utc = time(NULL);
    const pmu_snapshot_t* power = device_power_get();
    if (utc < 1704067200 && power && power->time_synced) utc = power->unix_sec;
    return utc;
}
static void validate_faces(void) {
    uint64_t font = UINT64_C(14695981039346656037);
    const char* path = ttf_font_path();
    for (const unsigned char* p = (const unsigned char*)(path ? path : ""); *p; ++p)
        font = (font ^ *p) * UINT64_C(1099511628211);
    font = (font ^ app_settings_system_font_size()) * UINT64_C(1099511628211);
    font = (font ^ app_settings_system_contrast()) * UINT64_C(1099511628211);
    time_t utc = preview_time();
    uint64_t local = utc >= 1704067200 ? (uint64_t)device_local_seconds(utc) : 0;
    uint64_t day = local / 86400;
    uint64_t progress = book_progress_revision();
    for (int i = 0; i < FACE_COUNT; ++i) {
        uint64_t data = i >= FACE_BOOK_COVER ? progress
                        : (i < 2 || i == 6)  ? (progress << 32) ^ day
                        : i < 4              ? day
                        : i == 4             ? local / 60
                                             : book_lock_collage_preview_revision();
        if (i == 4) data = (data << 1) | app_settings_clock_landscape();
        uint64_t key = (font ^ data) * UINT64_C(1099511628211);
        if (key != s_face_keys[i]) {
            s_face_done[i] = false;
            s_face_keys[i] = key;
            if (i >= FACE_BOOK_COVER) {
                free(s_faces[i]);
                s_faces[i] = NULL;
            }
        }
    }
}
void ui_lock_style_open(const uint8_t* background) {
    ui_lock_style_close();
    if (s_cache_epoch != lock_images_epoch()) invalidate_cache();
    s_open = true;
    s_offline = false;
    s_scan_pending = true;
    s_notice[0] = 0;
    s_states_valid = false;
    s_batch_changed = false;
    validate_faces();
    s_pages[0] = s_pages[1] = s_off_page = 0;
    s_tab = 1;
    s_off_tab = false;
    s_show_all_wall = s_show_all_cover = s_show_all_off = false;
    s_off_browse = app_settings_shutdown_wallpaper()->style;
    for (int slot = 0; slot < STANDBY_VISIBLE_COUNT; ++slot) {
        int i = visible_style_at(slot);
        if (values[i] == app_settings_lock_style()) { s_tab = i; break; }
    }
    s_pages[0] = locate_page(app_settings_wallpaper_path(), false, s_show_all_wall);
    s_pages[1] = locate_page(app_settings_bookmark_path(), true, s_show_all_cover);
    s_off_page = locate_page(app_settings_shutdown_wallpaper()->path, false, s_show_all_off);
    if (!s_face_done[0] || !s_face_done[1])
        s_background = heap_caps_malloc(684u * 1216u / 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_background) {
        if (background)
            memcpy(s_background, background, 684u * 1216u / 2);
        else
            memset(s_background, 255, 684u * 1216u / 2);
    }
    lock_images_open();
    request_images();
}
static void restore_off_preview(void);
void ui_lock_style_media_lost(void) {
    shutdown_wallpaper_cancel();
    s_off_commit = s_off_loading = false;
    lock_images_close();
    invalidate_cache();
    s_catalogue_ready = true;
    s_scan_pending = false;
    s_offline = true;
    if (s_rotation_open) rotation_preview();
    s_states_valid = false;
    s_pages[0] = s_pages[1] = s_off_page = 0;
    s_preview = s_pending = -1;
    s_batch_changed = true;
    free(s_background);
    s_background = NULL;
    snprintf(s_notice, sizeof(s_notice), ui_tr("TF 卡已断开"));
}
void ui_lock_style_media_ready(void) {
    shutdown_wallpaper_cancel();
    s_off_commit = s_off_loading = false;
    lock_images_close();
    invalidate_cache();
    s_pending = s_preview = -1;
    if (s_open) {
        s_scan_pending = true;
        s_offline = false;
        s_notice[0] = 0;
        validate_faces();
        lock_images_open();
        restore_off_preview();
        request_images();
        s_batch_changed = true;
    }
}
static void outline(uint8_t* fb, EpdRect r, int radius, int width, uint8_t gray) {
    for (int i = 0; i < width; ++i)
        ui_draw_round_rect_raw(
            fb, (EpdRect){ r.x + i, r.y + i, r.width - 2 * i, r.height - 2 * i },
            radius > i ? radius - i : 0, gray);
}
static void draw_label(
    uint8_t* fb, EpdRect r, int px, const char* text, enum EpdFontFlags align, bool inverse) {
    // 大字号受卡片边界约束，缩图本身保持物理尺寸；文字测量和绘制使用同一字库。
    // Bound enlarged labels by their card while keeping the artwork's physical size fixed.
    px = ui_text_effective_px(px);
    if (px > r.height - 2) px = r.height - 2;
    while (px > 18 && ui_text_fixed_width_px(px, text) > r.width) --px;
    char fit[288];
    snprintf(fit, sizeof(fit), "%s", ui_tr(text));
    while (fit[0] && ui_text_fixed_width_px(px, fit) > r.width) {
        size_t n = strlen(fit) - 1;
        while (n && ((unsigned char)fit[n] & 0xc0) == 0x80) --n;
        fit[n] = 0;
    }
    int x = align == EPD_DRAW_ALIGN_CENTER  ? r.x + r.width / 2
            : align == EPD_DRAW_ALIGN_RIGHT ? r.x + r.width
                                            : r.x;
    ui_text_fixed_context_aa_vc(
        fb, x, r.y + r.height / 2, px, fit, fit, align, inverse ? 255 : 0, inverse ? 0 : 255);
}
static void label(uint8_t* fb, EpdRect r, int px, const char* text, bool center) {
    draw_label(fb, r, px, text, center ? EPD_DRAW_ALIGN_CENTER : EPD_DRAW_ALIGN_LEFT, false);
}
static void checkmark(uint8_t* fb, int x, int y) {
    epd_fill_circle(x, y, 21, 255, fb);
    epd_fill_circle(x, y, 17, 0, fb);
    for (int i = -1; i <= 1; ++i) {
        epd_draw_line(x - 8, y + i, x - 2, y + 6 + i, 255, fb);
        epd_draw_line(x - 2, y + 6 + i, x + 9, y - 7 + i, 255, fb);
    }
}
static void paint_pixels(
    uint8_t* fb, const uint8_t* pixels, unsigned width, unsigned height, EpdRect area) {
    for (int y = 0; y < area.height; ++y)
        for (int x = 0; x < area.width; ++x) {
            unsigned at =
                (unsigned)y * height / area.height * width + (unsigned)x * width / area.width;
            uint8_t gray = ((pixels[at / 2] >> ((at & 1) * 4)) & 15) * 17;
            epd_draw_pixel(area.x + x, area.y + y, gray, fb);
        }
}
static void placeholder(uint8_t* fb, EpdRect r, const char* text) {
    outline(fb, r, 0, 1, 0xd0);
    int x = r.x + r.width / 2, y = r.y + r.height / 2;
    ui_draw_icon(fb, x, y - 14, r.width > 100 ? 36 : 28, UI_ICON_FILE, 0x90);
    if (r.width > 110) label(fb, (EpdRect){ r.x + 4, y + 22, r.width - 8, 32 }, 22, text, true);
}
static void paint_image(uint8_t* fb, const char* path, bool large, EpdRect r) {
    lock_image_state_t state;
    const uint8_t* p = image_pixels(path, large, &state);
    if (p)
        paint_pixels(fb, p, large ? 342 : 160, large ? 608 : 284, r);
    else
        placeholder(fb, r, state == LOCK_IMAGE_FAILED ? "无法加载" : "加载中");
}
static int current_face(void) {
    if (s_album || images_tab()) return -1;
    if (is_cover()) return cover_crop() ? FACE_BOOK_COVER_CROP : FACE_BOOK_COVER;
    if (is_ticket()) return variant() ? 1 : s_off_tab ? 6 : 0;
    if (is_calendar()) return 2 + variant();
    if (s_off_tab) return s_off_browse == APP_OFF_COLLAGE ? 5 : -1;
    return s_tab == 5 ? 4 : 5;
}
static bool visible_ready(void) {
    if (!s_states_valid || ((s_album || images_tab()) && s_scan_pending)) return false;
    for (int i = 0; i < 3; ++i)
        if (s_image_states[i] == LOCK_IMAGE_PENDING) return false;
    int face = current_face();
    return (face < 0 || s_face_done[face]) && !s_off_loading;
}

/* ---- 壁纸主页 / Wallpaper overview ---- */
static void draw_hero(uint8_t* fb) {
    int face = current_face();
    if (images_tab()) {
        if (s_offline)
            placeholder(fb, hero, "请插入 TF 卡");
        else if (!selected_path()[0])
            placeholder(fb, hero, "未设置");
        else if (!s_off_tab)
            paint_image(fb, selected_path(), false, hero);
        else if (s_off_thumb)
            paint_pixels(fb, s_off_thumb, LOCK_THUMB_WIDTH, LOCK_THUMB_HEIGHT, hero);
        else
            placeholder(fb, hero, s_off_loading ? "加载中" : "无法加载");
    } else if (face < 0) {
        ui_draw_icon(fb, 180, 455, 60, UI_ICON_POWER, 0);
        label(fb, (EpdRect){ 46, 511, 268, 50 }, 28, "貉在已关机", true);
        label(fb, (EpdRect){ 46, 574, 268, 44 }, 22, "长按电源键开机", true);
    } else if (s_faces[face]) {
        paint_pixels(fb, s_faces[face], LOCK_THUMB_WIDTH, LOCK_THUMB_HEIGHT, hero);
    } else {
        const char* empty = is_cover() ? "暂无封面" : is_ticket() ? "暂无阅读" : "暂无预览";
        placeholder(fb, hero, s_face_done[face] ? empty : "准备中");
    }
    outline(fb, hero, 0, 2, 0xa0);
}
static void draw_style_icon(uint8_t* fb, int x, int y, int style, uint8_t ink) {
    static const ui_icon_t icons[] = { UI_ICON_FILE,      UI_ICON_TICKET, UI_ICON_LIBRARY_BIG,
                                       UI_ICON_COPY,      UI_ICON_CLOCK,  UI_ICON_CLOCK,
                                       UI_ICON_BOOK_OPEN, UI_ICON_POWER };
    if (style == 2) {
        for (int i = 0; i < 4; ++i)
            outline(
                fb, (EpdRect){ x - 14 + 16 * (i % 2), y - 14 + 16 * (i / 2), 13, 13 }, 3, 2, ink);
        return;
    }
    if (style != 0 && style != 4) {
        ui_draw_icon(fb, x, y, 32, icons[style], ink);
        return;
    }
    outline(fb, (EpdRect){ x - 14, y - 12, 29, 26 }, 4, 2, ink);
    if (style == 0) {
        epd_fill_circle(x - 6, y - 5, 2, ink, fb);
        for (int dy = 0; dy < 3; ++dy) {
            epd_draw_line(x - 12, y + 7 + dy, x - 5, y + dy, ink, fb);
            epd_draw_line(x - 5, y + dy, x, y + 5 + dy, ink, fb);
            epd_draw_line(x, y + 5 + dy, x + 7, y - 3 + dy, ink, fb);
            epd_draw_line(x + 7, y - 3 + dy, x + 12, y + 2 + dy, ink, fb);
        }
    } else {
        ui_fill_rect_fast((EpdRect){ x - 13, y - 5, 27, 2 }, ink, fb);
        for (int i = -1; i <= 1; ++i) {
            if (i) ui_fill_rect_fast((EpdRect){ x + 7 * i - 1, y - 15, 3, 8 }, ink, fb);
            for (int j = 0; j < 2; ++j)
                ui_fill_rect_fast((EpdRect){ x + 7 * i - 1, y + 1 + j * 6, 3, 3 }, ink, fb);
        }
    }
}
static void draw_styles(uint8_t* fb) {
    static const int off_icons[] = { 0, 1, 2, 4, 6, 7 };
    draw_hero(fb);
    for (int slot = 0; slot < visible_style_count(); ++slot) {
        int i = visible_style_at(slot);
        int value = s_off_tab ? off_values[i] : values[i];
        bool selected = value == browsed_style();
        uint8_t ink = selected ? 255 : 0;
        EpdRect r = style_rect(slot);
        int y = r.y + r.height / 2;
        if (selected) ui_fill_round_rect_raw(fb, (EpdRect){ r.x, y - 32, r.width, 64 }, 12, 0);
        draw_style_icon(fb, 390, y, s_off_tab ? off_icons[i] : i, ink);
        draw_label(
            fb, (EpdRect){ 423, y - 26, 176, 52 }, 33, s_off_tab ? off_names[i] : names[i],
            EPD_DRAW_ALIGN_LEFT, selected);
        if (value == saved_style()) ui_draw_icon(fb, 618, y, 30, UI_ICON_CHECK, ink);
    }
}
static void draw_pair(
    uint8_t* fb, EpdRect r, const char* title, const char* a, const char* b, int active) {
    label(fb, (EpdRect){ 36, r.y + 6, 260, r.height - 12 }, 33, title, false);
    EpdRect box = segment(r, 0);
    box.width *= 2;
    outline(fb, box, 14, 2, 0x80);
    for (int i = 0; i < 2; ++i) {
        EpdRect pos = segment(r, i);
        if (i == active) ui_fill_round_rect_raw(fb, pos, 14, 0);
        draw_label(fb, ui_inset_rect(pos, 7), 30, i ? b : a, EPD_DRAW_ALIGN_CENTER, i == active);
    }
}
static void draw_settings(uint8_t* fb) {
    setting_row_t rows[4];
    int count = setting_rows(rows);
    for (int i = 0; i < count; ++i) {
        EpdRect r = rows[i].area;
        int y = r.y + r.height / 2;
        ui_fill_rect_fast((EpdRect){ 36, r.y, 612, 2 }, 0xc0, fb);
        switch (rows[i].kind) {
            case ROW_IMAGE: {
                const char* file = strrchr(selected_path(), '/');
                label(fb, (EpdRect){ 36, y - 26, 245, 52 }, 33, "更换图片", false);
                draw_label(
                    fb, (EpdRect){ 292, y - 25, 310, 50 }, 29, file ? file + 1 : "未设置",
                    EPD_DRAW_ALIGN_RIGHT, false);
                ui_draw_icon(fb, 634, y, 32, UI_ICON_CHEVRON_RIGHT, 0);
                break;
            }
            case ROW_ROTATION: {
                wallpaper_rotation_t v = app_settings_rotation();
                char summary[64];
                if (v.mode == WALL_ROTATE_COUNT)
                    snprintf(summary, sizeof(summary), ui_tr("每锁屏 %u 次"), wallpaper_locks(v.count_idx));
                else if (v.mode == WALL_ROTATE_TIME)
                    snprintf(summary, sizeof(summary), ui_tr("每 %u 分钟"), wallpaper_minutes(v.time_idx));
                else snprintf(summary, sizeof(summary), "%s", ui_tr("关闭"));
                label(fb, (EpdRect){36, y - 26, 245, 52}, 33, "自动轮换", false);
                draw_label(fb, (EpdRect){292, y - 25, 310, 50}, 29, summary, EPD_DRAW_ALIGN_RIGHT, false);
                ui_draw_icon(fb, 634, y, 32, UI_ICON_CHEVRON_RIGHT, 0);
                break;
            }
            case ROW_FIT: draw_pair(fb, r, "显示方式", "裁剪填满", "完整显示", framing()); break;
            case ROW_VARIANT:
                if (is_clock())
                    draw_pair(fb, r, "时钟方向", "竖屏", "横屏", app_settings_clock_landscape());
                else if (is_ticket())
                    draw_pair(
                        fb, r, "票根背景", s_off_tab ? "纯白背景" : "透明背景", "封面背景",
                        variant());
                else
                    draw_pair(fb, r, "日历版式", "老黄历", "万年历", variant());
                break;
            case ROW_REFRESH:
                draw_pair(
                    fb, r, "刷新方式", "快速", "标准",
                    app_settings_wallpaper_fast(s_off_tab, browsed_style()) ? 0 : 1);
                break;
            case ROW_HINT: {
                bool on = app_settings_shutdown_wallpaper()->show_hint;
                label(fb, (EpdRect){ 36, y - 26, 494, 52 }, 33, "显示关机提示", false);
                EpdRect track = { 558, y - 25, 90, 50 };
                if (on)
                    ui_fill_round_rect_raw(fb, track, 25, 0);
                else
                    outline(fb, track, 25, 2, 0);
                epd_fill_circle(on ? 623 : 583, y, 19, on ? 255 : 0, fb);
                break;
            }
        }
    }
    if (!s_album && count < 3) {
        const char* hint = NULL;
        if (is_cover())
            hint = "最近阅读的封面";
        else if (is_ticket())
            hint = s_off_tab ? "关机时使用最新阅读记录" : "保留票面、书摘与阅读统计";
        else if (is_calendar())
            hint = "按待机时的日期生成";
        else if (is_clock())
            hint = "每分钟更新";
        else if (current_face() == 5)
            hint = s_faces[5] ? "预览为上次生成效果" : "首次锁屏后显示预览";
        if (hint) label(fb, (EpdRect){ 36, 836 + 90 * count, 612, 50 }, 28, hint, false);
    }
}

/* ---- 三图相册与长按预览 / Three-up album and hold preview ---- */
static void draw_album(uint8_t* fb) {
    bool bookmark = is_bookmark();
    draw_style_icon(fb, 54, 295, bookmark ? 3 : 0, 0);
    label(fb, (EpdRect){ 92, 267, 296, 56 }, 38, bookmark ? "透明书封" : "自定义图片", false);
    draw_label(fb, (EpdRect){ 400, 270, 206, 50 }, 30, "切换样式", EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_icon(fb, 634, 295, 32, UI_ICON_CHEVRON_RIGHT, 0);
    if (!s_offline) {
        ui_draw_icon(fb, 52, 382, 31, UI_ICON_FOLDER, 0);
        const char* scope = active_show_all() ? "全部图片" : bookmark ? "书封目录" : "壁纸目录";
        label(fb, (EpdRect){ 84, 356, 215, 52 }, 30, scope, false);
        int w = ui_text_fixed_width_px(ui_text_effective_px(30), scope);
        ui_draw_icon(fb, 106 + (w < 215 ? w : 215), 382, 28, UI_ICON_CHEVRON_DOWN, 0);
    }
    int pages = album_page_count();
    for (int i = 0; i < 2; ++i) {
        EpdRect a = arrow_rect(i);
        ui_draw_icon(
            fb, a.x + 32, a.y + 32, 32, i ? UI_ICON_CHEVRON_RIGHT : UI_ICON_CHEVRON_LEFT,
            pages > 1 ? 0 : 0xb0);
    }
    char position[28];
    snprintf(position, sizeof(position), "%d / %d", page() + 1, pages ? pages : 1);
    label(fb, (EpdRect){ 512, 359, 86, 46 }, 27, position, true);
    if (!pages) {
        const char* empty = active_show_all()
                                ? (bookmark ? "将 PNG / JPG 书封放入 pictures 文件夹"
                                            : "将 JPG / PNG 放入 pictures 文件夹")
                                : (bookmark ? "将书封放入 pictures/covers，或切全部图片"
                                            : "将壁纸放入 pictures/wallpapers，或切全部图片");
        label(
            fb, (EpdRect){ 36, 552, 612, 60 }, 30,
            !s_catalogue_ready ? "正在查找图片"
            : s_offline        ? "请插入 TF 卡"
                               : "暂无可选图片",
            true);
        if (!s_offline && s_catalogue_ready)
            label(fb, (EpdRect){ 36, 622, 612, 50 }, 24, empty, true);
    }
    for (int i = 0; i < 3; ++i) {
        int at = image_index(page() * 3 + i);
        if (at < 0) break;
        EpdRect r = image_rect(i), picture = { r.x + 6, r.y + 6, 180, 320 };
        bool active = saved_style() == browsed_style() &&
                      board_sd_path_equal(selected_path(), s_items[at].path);
        paint_image(fb, s_items[at].path, false, picture);
        outline(fb, picture, 0, 1, 0xa0);
        if (active) {
            outline(fb, (EpdRect){ r.x, r.y, 192, 332 }, 10, 4, 0);
            checkmark(fb, r.x + 166, r.y + 28);
        }
        label(fb, (EpdRect){ r.x, 773, r.width, 46 }, 27, s_items[at].name, true);
    }
    if (pages)
        label(
            fb, (EpdRect){ 36, 832, 612, 44 }, 28,
            s_notice[0] ? s_notice : "点选即用 · 长按图片预览", true);
}
/* ---- 自动轮换 / Rotation ---- */
static EpdRect rotation_mode_rect(int i) {
    return (EpdRect){36 + i * 204, 172, 204, 72};
}
static EpdRect rotation_interval_rect(int i) {
    return (EpdRect){36 + i * 125, 829, 112, 66};
}
static const EpdRect order_row = {36, 932, 612, 98};
static void rotation_duration(char *out, size_t size, unsigned minutes) {
    if (minutes < 60) snprintf(out, size, ui_tr("%u 分钟"), minutes);
    else snprintf(out, size, ui_tr("%u 小时"), minutes / 60);
}
static void draw_rotation(uint8_t *fb) {
    wallpaper_rotation_t v = app_settings_rotation();
    bool timed = v.mode == WALL_ROTATE_TIME;
    const char *modes[] = {"关闭", "按锁屏次数", "按锁屏时长"};
    outline(fb, (EpdRect){36, 172, 612, 72}, 14, 2, 0x88);
    for (int i = 0; i < 3; ++i) {
        EpdRect r = rotation_mode_rect(i);
        if (i == v.mode) ui_fill_round_rect_raw(fb, r, 14, 0);
        else if (i && i - 1 != v.mode) ui_fill_rect_fast((EpdRect){r.x, 192, 2, 32}, 0xbb, fb);
        draw_label(fb, ui_inset_rect(r, 7), 35, modes[i], EPD_DRAW_ALIGN_CENTER, i == v.mode);
    }
    char buf[128];
    ui_draw_icon(fb, 52, 299, 31, UI_ICON_FOLDER, 0);
    label(fb, (EpdRect){84, 273, 320, 52}, 30, "壁纸目录", false);
    snprintf(buf, sizeof(buf), ui_tr("共 %u 张"), (unsigned)s_rotation_count);
    draw_label(fb, (EpdRect){420, 273, 228, 52}, 30, buf, EPD_DRAW_ALIGN_RIGHT, false);
    if (!s_rotation_count) {
        label(fb, (EpdRect){36, 448, 612, 60}, 32, s_offline ? "请插入 TF 卡" :
            s_scan_pending ? "正在查找图片" : "暂无可选图片", true);
        if (!s_offline && !s_scan_pending)
            label(fb, (EpdRect){36, 520, 612, 56}, 26, "将壁纸放入 pictures/wallpapers", true);
        return;
    }
    unsigned locks = wallpaper_locks(v.count_idx);
    for (int i = 0; i < 3 && s_rotation_items[i] >= 0; ++i) {
        const lock_image_item_t *item = &s_items[s_rotation_items[i]];
        EpdRect r = {42 + 210 * i, 342, 180, 320};
        paint_image(fb, item->path, false, r);
        outline(fb, r, 0, 1, 0x99);
        if (!v.mode || s_rotation_count == 1) snprintf(buf, sizeof(buf), "%s", item->name);
        else if (timed) {
            if (!i) snprintf(buf, sizeof(buf), "%s", ui_tr("刚锁屏"));
            else snprintf(buf, sizeof(buf), ui_tr("%u 分钟后"), i * wallpaper_minutes(v.time_idx));
        } else {
            unsigned end = (i + 1) * locks - s_rotation_used;
            unsigned start = i ? end - locks + 1 : 1;
            if (start == end) snprintf(buf, sizeof(buf), ui_tr("第 %u 次"), end);
            else snprintf(buf, sizeof(buf), ui_tr("第 %u–%u 次"), start, end);
        }
        label(fb, (EpdRect){r.x, 671, r.width, 52}, 31, buf, true);
    }
    ui_fill_rect_fast((EpdRect){36, 740, 612, 2}, 0xbb, fb);
    if (!v.mode) {
        label(fb, (EpdRect){36, 772, 612, 64}, 30, "选择轮换方式后自动更换待机壁纸", true);
        return;
    }
    label(fb, (EpdRect){36, 758, 612, 58}, 34, "轮换间隔", false);
    for (int i = 0; i < 5; ++i) {
        EpdRect r = rotation_interval_rect(i);
        bool active = i == (timed ? v.time_idx : v.count_idx);
        if (active) ui_fill_round_rect_raw(fb, r, 13, 0);
        else outline(fb, r, 13, 2, 0x88);
        if (timed) rotation_duration(buf, sizeof(buf), wallpaper_minutes(i));
        else snprintf(buf, sizeof(buf), ui_tr("%u 次"), wallpaper_locks(i));
        draw_label(fb, ui_inset_rect(r, 6), 30, buf, EPD_DRAW_ALIGN_CENTER, active);
    }
    ui_fill_rect_fast((EpdRect){36, 929, 612, 2}, 0xbb, fb);
    draw_pair(fb, order_row, "轮换顺序", "按文件名", "随机", v.shuffle);
    if (s_rotation_count == 1) snprintf(buf, sizeof(buf), "%s", ui_tr("仅一张壁纸，保持固定显示"));
    else if (timed) snprintf(buf, sizeof(buf), "%s", ui_tr("锁屏期间定时换图，会增加耗电。"));
    else if (locks == 1) snprintf(buf, sizeof(buf), "%s", ui_tr("每次锁屏更换壁纸"));
    else snprintf(buf, sizeof(buf), ui_tr("同一张壁纸显示 %u 次，第 %u 次锁屏时换图。"), locks, locks + 1);
    label(fb, (EpdRect){36, 1035, 612, 58}, 29, buf, false);
}
static bool rotation_tap(int x, int y) {
    wallpaper_rotation_t v = app_settings_rotation(), old = v;
    bool activate = false;
    for (int i = 0; i < 3; ++i) {
        if (!ui_rect_hit(rotation_mode_rect(i), x, y)) continue;
        v.mode = i;
        activate = i && saved_style() != 1;
    }
    if (old.mode && s_rotation_count) {
        for (int i = 0; i < 5; ++i) {
            if (!ui_rect_hit(rotation_interval_rect(i), x, y)) continue;
            if (v.mode == WALL_ROTATE_TIME) v.time_idx = i;
            else v.count_idx = i;
        }
        for (int i = 0; i < 2; ++i)
            if (ui_rect_hit(segment(order_row, i), x, y)) v.shuffle = i;
    }
    if (!activate && old.mode == v.mode && old.count_idx == v.count_idx && old.time_idx == v.time_idx && old.shuffle == v.shuffle)
        return false;
    if (v.mode && (!s_rotation_count || s_scan_pending)) return false;
    const char *path = selected_path();
    if (v.mode && !s_rotation_current) path = s_items[s_rotation_items[0]].path;
    v.used = v.position = 0;
    if (!old.mode || old.shuffle != v.shuffle) v.seed = esp_random() | 1u;
    bool ok = app_settings_save_rotation(v, path);
    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(ok ? "已保存" : "保存失败，请重试"));
    if (ok) {
        s_pages[0] = locate_page(selected_path(), false, s_show_all_wall);
        request_images();
    }
    return true;
}
void ui_lock_style_render(uint8_t* fb) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_draw_icon(fb, 53, 115, 44, UI_ICON_CHEVRON_LEFT, 0);
    label(
        fb, (EpdRect){ 92, 80, s_preview >= 0 ? 500 : 208, 64 }, 49,
        s_preview >= 0 ? "图片预览" : s_rotation_open ? "自动轮换" : "壁纸", false);
    if (s_rotation_open) {
        if (s_notice[0]) draw_label(fb, (EpdRect){312, 91, 336, 46}, 27, s_notice, EPD_DRAW_ALIGN_RIGHT, false);
        draw_rotation(fb);
    } else if (s_preview >= 0) {
        EpdRect preview = { 90, 184, 504, 896 };
        if (ui_lock_style_preview_ready())
            paint_image(fb, s_items[s_preview].path, true, preview);
        else
            placeholder(
                fb, preview, s_image_states[0] == LOCK_IMAGE_FAILED ? "无法加载" : "加载中");
        label(fb, (EpdRect){ 36, 142, 612, 36 }, 24, s_items[s_preview].name, true);
    } else {
        if (s_notice[0] && !s_album)
            draw_label(
                fb, (EpdRect){ 312, 91, 336, 46 }, 27, s_notice, EPD_DRAW_ALIGN_RIGHT, false);
        ui_fill_rect_fast((EpdRect){ 36, 229, 612, 2 }, 0xb0, fb);
        for (int i = 0; i < 2; ++i) {
            EpdRect r = purpose_rect(i);
            label(fb, (EpdRect){ r.x, 160, r.width, 58 }, 36, i ? "关机壁纸" : "待机壁纸", true);
            if (i == (int)s_off_tab)
                ui_fill_round_rect_raw(fb, (EpdRect){ r.x + 88, 225, 130, 7 }, 3, 0);
        }
        if (s_album)
            draw_album(fb);
        else
            draw_styles(fb);
        draw_settings(fb);
    }
    ui_nav_draw(fb, 3);
}
static uint8_t frame_gray(const uint8_t* fb, int x, int y) {
    int px = x, py = y;
    switch (epd_get_rotation()) {
        case EPD_ROT_PORTRAIT:
            px = epd_width() - y - 1;
            py = x;
            break;
        case EPD_ROT_INVERTED_PORTRAIT:
            px = y;
            py = epd_height() - x - 1;
            break;
        case EPD_ROT_INVERTED_LANDSCAPE:
            px = epd_width() - x - 1;
            py = epd_height() - y - 1;
            break;
        default: break;
    }
    return epd_get_pixel(px, py, epd_width(), epd_height(), fb) >> 4;
}
static uint8_t* reduce_frame(const uint8_t* fb) {
    uint8_t* pixels = heap_caps_malloc(LOCK_THUMB_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pixels) return NULL;
    for (unsigned y = 0; y < 284; ++y)
        for (unsigned x = 0; x < 160; x += 2) {
            unsigned pair = 0;
            for (unsigned i = 0; i < 2; ++i) {
                unsigned sum = 0;
                for (unsigned dy = 0; dy < 2; ++dy)
                    for (unsigned dx = 0; dx < 2; ++dx)
                        sum += frame_gray(
                            fb, ((x + i) * 4 + 1 + dx * 2) * 684 / (160 * 4),
                            (y * 4 + 1 + dy * 2) * 1216 / (284 * 4));
                pair |= ((sum + 2) / 4) << (i * 4);
            }
            pixels[(y * 160 + x) / 2] = pair;
        }
    return pixels;
}
static void prepare_face(int face) {
    if (s_offline && (face < 2 || face >= 5)) {
        s_face_done[face] = true;
        return;
    }
    if (face >= FACE_BOOK_COVER) {
        uint8_t* pixels =
            heap_caps_malloc(BOOK_LOCK_PREVIEW_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (pixels && !book_lock_cover_preview(pixels, face == FACE_BOOK_COVER_CROP)) {
            free(pixels);
            pixels = NULL;
        }
        free(s_faces[face]);
        s_faces[face] = pixels;
        s_face_done[face] = true;
        if (!pixels) s_face_keys[face] = 0;
        return;
    }
    uint8_t* canvas = heap_caps_malloc(684u * 1216u / 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_face_done[face] = true;
    if (!canvas) {
        free(s_faces[face]);
        s_faces[face] = NULL;
        s_face_keys[face] = 0;
        if (s_face_done[0] && s_face_done[1]) {
            free(s_background);
            s_background = NULL;
        }
        return;
    }
    memset(canvas, 255, 684u * 1216u / 2);
    bool ok = true;
    if (face < 2 || face == 6) {
        if (face != 6 && s_background) memcpy(canvas, s_background, 684u * 1216u / 2);
        ok = book_ticket_preview(canvas, face == 1);
    } else if (face < 5) {
        time_t utc = preview_time();
        calendar_date_t date;
        bool valid = calendar_from_utc((int64_t)utc * 1000, &date);
        if (face < 4)
            ui_calendar_draw(canvas, valid ? &date : NULL, face == 3);
        else {
            time_t civil = device_local_seconds(utc);
            struct tm tm = { 0 };
            gmtime_r(&civil, &tm);
            ui_lock_clock_face_t clock = { .valid = valid,
                                           .hour = tm.tm_hour,
                                           .minute = tm.tm_min,
                                           .month = tm.tm_mon + 1,
                                           .day = tm.tm_mday,
                                           .weekday = tm.tm_wday };
            ui_lock_clock_draw(canvas, &clock);
        }
    } else
        ok = book_lock_collage_preview(canvas);
    uint8_t* pixels = ok ? reduce_frame(canvas) : NULL;
    free(s_faces[face]);
    s_faces[face] = pixels;
    // 失效后无法重建不能继续展示旧书；本次结束等待，下次进入再尝试。
    // Failed replacement must not display a stale book; settle now and retry on the next visit.
    if (!pixels) s_face_keys[face] = 0;
    free(canvas);
    if (s_face_done[0] && s_face_done[1]) {
        free(s_background);
        s_background = NULL;
    }
}
static bool save_choice(const char* path, unsigned option) {
    if (s_tab == 0) option = (unsigned)app_settings_wallpaper_mode();
    if (s_tab == 3) option = (unsigned)app_settings_bookmark_mode();
    bool rotate_clock = is_clock() && option != app_settings_clock_landscape();
    bool ok = app_settings_select_lock(values[s_tab], path, option);
    if (ok && rotate_clock) validate_faces();
    if (ok && s_tab == 3)
        book_lock_bookmark_prepare_mode(
            app_settings_bookmark_path(), app_settings_bookmark_mode() == APP_BOOKMARK_MODE_CROP);
    snprintf(s_notice, sizeof(s_notice), "%s", ok ? ui_tr("已保存") : ui_tr("保存失败，请重试"));
    return ok;
}
static bool save_wallpaper_mode(unsigned mode) {
    bool ok = app_settings_set_wallpaper_mode((app_wallpaper_mode_t)mode);
    snprintf(
        s_notice, sizeof(s_notice), "%s", ok ? ui_tr("显示方式已保存") : ui_tr("保存失败，请重试"));
    return ok;
}
static bool save_bookmark_mode(unsigned mode) {
    bool ok = app_settings_set_bookmark_mode((app_bookmark_mode_t)mode);
    if (ok)
        book_lock_bookmark_prepare_mode(
            app_settings_bookmark_path(), mode == APP_BOOKMARK_MODE_CROP);
    snprintf(
        s_notice, sizeof(s_notice), "%s", ok ? ui_tr("显示方式已保存") : ui_tr("保存失败，请重试"));
    return ok;
}
static void off_cancel(void) {
    shutdown_wallpaper_cancel();
    s_off_commit = s_off_loading = false;
}
static void off_request(app_shutdown_wallpaper_t value, bool rebuild) {
    if (rebuild) value.slot = (uint8_t)(1u - app_settings_shutdown_wallpaper()->slot);
    s_off_commit = rebuild;
    s_off_loading = true;
    shutdown_wallpaper_request(&value, rebuild);
    if (rebuild) snprintf(s_notice, sizeof(s_notice), ui_tr("正在保存到TF卡，可继续挑选"));
}
static void off_select_image(const char* path) {
    app_shutdown_wallpaper_t value = *app_settings_shutdown_wallpaper();
    value.style = APP_OFF_CUSTOM;
    snprintf(value.path, sizeof(value.path), "%s", path);
    off_request(value, true);
}
static bool off_save(app_shutdown_wallpaper_t value) {
    off_cancel();
    bool ok = app_settings_set_shutdown_wallpaper(&value);
    snprintf(s_notice, sizeof(s_notice), "%s", ok ? ui_tr("已保存") : ui_tr("保存失败，请重试"));
    return ok;
}
bool ui_lock_style_tick(int64_t now_ms) {
    (void)now_ms;
    if (!s_open) return false;
    bool changed = false;
    s_dirty = (EpdRect){ 0 };
    app_shutdown_wallpaper_t off_value;
    bool off_ok = false;
    uint8_t* off_thumb = NULL;
    if (shutdown_wallpaper_take(&off_value, &off_ok, &off_thumb)) {
        const char* error = off_ok ? "设置保存失败" : shutdown_wallpaper_error();
        if (s_off_commit && off_ok) off_ok = app_settings_set_shutdown_wallpaper(&off_value);
        if (off_ok) {
            mm_free(s_off_thumb);
            s_off_thumb = off_thumb;
            off_thumb = NULL;
        }
        mm_free(off_thumb);
        if (off_ok)
            snprintf(
                s_notice, sizeof(s_notice), "%s",
                s_off_commit ? ui_tr("壁纸已保存到TF卡") : ui_tr("TF壁纸已就绪"));
        else
            snprintf(s_notice, sizeof(s_notice), ui_tr("%s，保留原选择"), error);
        s_off_commit = s_off_loading = false;
        if (s_off_tab) {
            changed = true;
            queue_images();
        }
    }
    if (s_scan_pending) {
        bool finished = false;
        int count = 0;
        lock_image_item_t* items = lock_images_catalogue(&count, &finished);
        if (finished) {
            bool rescan = !s_catalogue_ready;
            if (items) {
                bool same = s_count == count;
                for (int i = 0; same && i < count; ++i)
                    same =
                        !strcmp(s_items[i].path, items[i].path) && s_items[i].key == items[i].key;
                if (!same) {
                    free(s_items);
                    s_items = items;
                    s_count = count;
                    s_pending = s_preview = -1;
                    rescan = true;
                } else
                    free(items);
            }
            s_catalogue_ready = true;
            s_scan_pending = false;
            if (rescan) {
                if (s_album || s_rotation_open) changed = true;
                s_pages[0] = locate_page(app_settings_wallpaper_path(), false, s_show_all_wall);
                s_pages[1] = locate_page(app_settings_bookmark_path(), true, s_show_all_cover);
                s_off_page =
                    locate_page(app_settings_shutdown_wallpaper()->path, false, s_show_all_off);
            }
            // 旧像素可能刚因源身份变化退休；和上次状态比较后才替换快照。
            // Retired source pixels must be compared with the previous visible snapshot.
            lock_image_state_t previous[3];
            memcpy(previous, s_image_states, sizeof(previous));
            queue_images();
            if (memcmp(previous, s_image_states, sizeof(previous))) changed = true;
        }
    }
    if (s_pending >= 0) {
        lock_image_state_t state;
        const uint8_t* p = image_pixels(s_items[s_pending].path, false, &state);
        if (p) {
            save_choice(s_items[s_pending].path, 0);
            s_pending = -1;
            changed = true;
        } else if (state == LOCK_IMAGE_FAILED) {
            snprintf(s_notice, sizeof(s_notice), ui_tr("图片无法加载，请换一张"));
            s_pending = -1;
            changed = true;
        }
    }
    // 仅准备左侧正在看的样式，隐藏的书封与相册预读不阻塞定稿。
    // Prepare only the visible face. Hidden covers and album prefetch never hold up presentation.
    int face = current_face();
    if (face >= 0 && !s_face_done[face]) {
        prepare_face(face);
        changed = true;
    }
    unsigned revision = lock_images_revision();
    if (revision != s_seen || !s_states_valid) {
        lock_image_state_t states[3];
        visible_states(states);
        if (!s_states_valid || memcmp(states, s_image_states, sizeof(states))) changed = true;
        memcpy(s_image_states, states, sizeof(states));
        s_states_valid = true;
        s_seen = revision;
    }
    s_batch_changed = s_batch_changed || changed;
    if (!s_batch_changed || !visible_ready()) return false;
    s_batch_changed = false;
    s_dirty = (EpdRect){ 0, 0, 684, 1216 };
    return true;
}
/* ---- 返回、切签与点按 / Back, tabs and taps ---- */
static void restore_off_preview(void) {
    const app_shutdown_wallpaper_t* off = app_settings_shutdown_wallpaper();
    if (s_off_tab && !s_album && !s_offline && images_tab() && off->image_id && !s_off_thumb)
        off_request(*off, false);
}
static void leave_selection(void) {
    off_cancel();
    s_pending = -1;
    s_notice[0] = 0;
    s_album = s_rotation_open = false;
}
bool ui_lock_style_back(void) {
    if (s_preview >= 0) {
        s_preview = -1;
        s_notice[0] = 0;
    } else if (s_album || s_rotation_open) {
        leave_selection();
        restore_off_preview();
    } else
        return false;
    request_images();
    return true;
}
static bool select_purpose(int tab) {
    if (s_rotation_open || s_preview >= 0 || tab < 0 || tab > 1 || tab == (int)s_off_tab) return false;
    leave_selection();
    s_off_tab = tab == 1;
    restore_off_preview();
    request_images();
    return true;
}
bool ui_lock_style_step_tab(int delta) {
    return select_purpose((int)s_off_tab + delta);
}
app_horizontal_zone_t ui_lock_style_zone(int x, int y) {
    if (s_rotation_open || s_preview >= 0 || y >= UI_NAV_TOUCH_TOP) return APP_HORIZONTAL_BLOCK;
    if (s_album && ui_rect_hit(album_area, x, y)) return APP_HORIZONTAL_LOCAL;
    return APP_HORIZONTAL_TABS;
}
static void select_style(int i) {
    leave_selection();
    if (s_off_tab) {
        s_off_browse = off_values[i];
        if (!images_tab() && !is_ticket() && !is_calendar()) {
            app_shutdown_wallpaper_t value = *app_settings_shutdown_wallpaper();
            value.style = (uint8_t)s_off_browse;
            off_save(value);
        }
        restore_off_preview();
    } else {
        s_tab = i;
        if (is_ticket())
            save_choice(NULL, app_settings_ticket_background());
        else if (is_cover())
            save_choice(NULL, app_settings_lock_cover_crop());
        else if (is_clock())
            save_choice(NULL, app_settings_clock_landscape());
        else if (!images_tab() && !is_calendar())
            save_choice(NULL, 0);
    }
    request_images();
}
static bool change_framing(int i) {
    if (framing() == i && (!is_cover() || saved_style() == browsed_style())) return false;
    if (s_off_tab) {
        app_shutdown_wallpaper_t value = *app_settings_shutdown_wallpaper();
        if (is_cover()) {
            value.style = APP_OFF_BOOK_COVER;
            value.cover_crop = i == 0;
            off_save(value);
        } else {
            value.fit = (uint8_t)i;
            if (value.path[0])
                off_request(value, true);
            else
                off_save(value);
        }
    } else if (is_cover())
        save_choice(NULL, i == 0);
    else if (is_bookmark())
        save_bookmark_mode((unsigned)i);
    else
        save_wallpaper_mode((unsigned)i);
    if (images_tab()) {
        s_pending = -1;
        request_images();
    }
    return true;
}
static bool settings_tap(int x, int y) {
    setting_row_t rows[4];
    int count = setting_rows(rows);
    for (int j = 0; j < count; ++j) {
        EpdRect r = rows[j].area;
        if (!ui_rect_hit(r, x, y)) continue;
        if (rows[j].kind == ROW_ROTATION) {
            s_rotation_open = true;
            s_notice[0] = 0;
            request_images();
            return true;
        }
        if (rows[j].kind == ROW_IMAGE) {
            if (s_offline) return false;
            off_cancel();
            s_notice[0] = 0;
            s_album = true;
            request_images();
            return true;
        }
        // 保存时不允许取景或提示开关用旧路径覆盖新图。/ Do not overwrite an in-flight choice with the previous path.
        if (s_off_commit && (rows[j].kind == ROW_FIT || rows[j].kind == ROW_HINT)) return false;
        if (rows[j].kind == ROW_HINT) {
            app_shutdown_wallpaper_t value = *app_settings_shutdown_wallpaper();
            value.show_hint = !value.show_hint;
            off_save(value);
            restore_off_preview();
            return true;
        }
        int i = ui_rect_hit(segment(r, 0), x, y) ? 0 : ui_rect_hit(segment(r, 1), x, y) ? 1 : -1;
        if (i < 0) return false;
        if (rows[j].kind == ROW_FIT) return change_framing(i);
        if (rows[j].kind == ROW_REFRESH) {
            uint8_t style = browsed_style();
            bool fast = i == 0;
            if (app_settings_wallpaper_fast(s_off_tab, style) == fast) return false;
            bool ok = app_settings_set_wallpaper_fast(s_off_tab, style, fast);
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(ok ? "已保存" : "保存失败，请重试"));
            return true;
        }
        if (s_off_tab) {
            app_shutdown_wallpaper_t value = *app_settings_shutdown_wallpaper();
            value.style = (uint8_t)s_off_browse;
            if (is_ticket())
                value.ticket_background = (uint8_t)i;
            else
                value.calendar_style = (uint8_t)i;
            off_save(value);
        } else
            save_choice(NULL, i);
        return true;
    }
    return false;
}
static bool album_gesture(const ui_gesture_event_t* ev) {
    const int x = ev->x0, y = ev->y0;
    bool tap = ev->type == UI_GESTURE_TAP, hold = ev->type == UI_GESTURE_LONG_PRESS;
    if (tap && ui_rect_hit(gallery_exit, x, y)) return ui_lock_style_back();
    if (s_offline) return false;
    int* number = s_off_tab ? &s_off_page : &s_pages[is_bookmark()];
    if (tap && ui_rect_hit(scope_rect(), x, y)) {
        bool* all = s_off_tab       ? &s_show_all_off
                    : is_bookmark() ? &s_show_all_cover
                                    : &s_show_all_wall;
        *all = !*all;
        *number = locate_page(selected_path(), is_bookmark(), *all);
        off_cancel();
        s_pending = -1;
        s_notice[0] = 0;
        request_images();
        return true;
    }
    if (!ui_rect_hit(album_area, x, y)) return false;
    int delta = 0;
    if ((tap && ui_rect_hit(arrow_rect(1), x, y)) || ev->type == UI_GESTURE_SWIPE_L ||
        ev->type == UI_GESTURE_SWIPE_U)
        delta = 1;
    if ((tap && ui_rect_hit(arrow_rect(0), x, y)) || ev->type == UI_GESTURE_SWIPE_R ||
        ev->type == UI_GESTURE_SWIPE_D)
        delta = -1;
    if (delta) {
        int pages = album_page_count();
        if (pages < 2) return false;
        *number = (*number + delta + pages) % pages;
        off_cancel();
        s_pending = -1;
        s_notice[0] = 0;
        request_images();
        return true;
    }
    if (tap || hold)
        for (int i = 0; i < 3; ++i)
            if (ui_rect_hit(image_rect(i), x, y)) {
                int at = image_index(page() * 3 + i);
                if (at < 0) return false;
                s_pending = -1;
                if (hold) {
                    off_cancel();
                    s_preview = at;
                    s_notice[0] = 0;
                    request_images();
                    return true;
                }
                if (s_off_tab) {
                    off_select_image(s_items[at].path);
                    return true;
                }
                lock_image_state_t state;
                if (image_pixels(s_items[at].path, false, &state))
                    save_choice(s_items[at].path, 0);
                else if (state == LOCK_IMAGE_FAILED)
                    snprintf(s_notice, sizeof(s_notice), ui_tr("图片无法加载，请换一张"));
                else {
                    s_pending = at;
                    snprintf(s_notice, sizeof(s_notice), ui_tr("加载后应用，可继续挑选"));
                }
                return true;
            }
    return false;
}
bool ui_lock_style_gesture(const ui_gesture_event_t* ev) {
    bool tap = ev->type == UI_GESTURE_TAP;
    int x = ev->x0, y = ev->y0;
    if (s_rotation_open) return tap && rotation_tap(x, y);
    if (s_preview >= 0) return tap && y < 190 && ui_lock_style_back();
    if (tap)
        for (int i = 0; i < 2; ++i)
            if (ui_rect_hit(purpose_rect(i), x, y)) return select_purpose(i);
    if (s_album && y < 896) return album_gesture(ev);
    if (!tap) return false;
    if (!s_album)
        for (int slot = 0; slot < visible_style_count(); ++slot) {
            if (ui_rect_hit(style_rect(slot), x, y)) {
                select_style(visible_style_at(slot));
                return true;
            }
        }
    return settings_tap(x, y);
}
