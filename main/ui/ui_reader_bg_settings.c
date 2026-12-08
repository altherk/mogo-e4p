/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：重设计的阅读背景设置页。顶部实时展示样例正文与当前背景的融合效果，中部提供纯白、
 * 方格、点阵三项内置背景（无需 TF 卡），底部提供 3 列 9:16 自定义图片画廊，支持点选即用与
 * 长按/按钮进入带样例正文的全屏预览。
 *
 * English: Redesigned reading-background settings page. The top hero previews sample reading text
 * over the active background, the middle offers built-in Pure White, Grid and Dots (working without
 * an SD card), and the bottom provides a 3-column 9:16 custom gallery with tap-to-apply and
 * long-press/button full-screen sample preview.
 *
 * 冻结：render() 必须纯绘制，绝不在绘制中访问 TF 卡、解码或分配内存；缩略图每空闲 tick
 * 解码 1 张并在本页攒齐后一次刷新，不逐张局刷。
 * Frozen: render() must stay pure painting with zero SD I/O, decoding or allocation; thumbnails
 * decode one per idle tick and refresh once the visible page completes rather than flashing each slot.
 */

#include "ui_reader_bg_settings.h"
#include "ui_locale.h"
#include "ui_kit.h"
#include "ui_nav.h"
#include "ui_reader_background.h"
#include "ui_image_dither.h"
#include "image_decode.h"
#include "board_sd.h"
#include "settings.h"
#include "esp_heap_caps.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* ---- 布局与常量 / Layout and Constants ---- */

enum {
    RBG_BUILTIN_COUNT = 3,
    RBG_GALLERY_SLOTS = 3,
    RBG_THUMB_W = 160,
    RBG_THUMB_H = 284,
    RBG_THUMB_DECODE_W = 80,
    RBG_THUMB_DECODE_H = 142,
    RBG_HEADER_BOTTOM = 156,
    RBG_HERO_Y = 172,
    RBG_HERO_H = 236,
    RBG_BUILTIN_SEC_Y = 426,
    RBG_BUILTIN_CARD_Y = 464,
    RBG_BUILTIN_CARD_W = 192,
    RBG_BUILTIN_CARD_H = 122,
    RBG_COL_GAP = 18,
    RBG_CUSTOM_SEC_Y = 606,
    RBG_NOTICE_Y = 666,
    RBG_GALLERY_Y = 706,
    RBG_GALLERY_CARD_W = 192,
    RBG_GALLERY_CARD_H = 356,
    RBG_PREVIEW_X = 144,
    RBG_PREVIEW_Y = 174,
    RBG_PREVIEW_W = 396,
    RBG_PREVIEW_H = 704,
    // 阅读内半屏抽屉几何（y = 560..1216，上半屏露出真实书页实时预览）。
    // In-reader half-sheet geometry (y = 560..1216; upper half exposes live book text).
    RBG_SHEET_BUILTIN_Y = 664,
    RBG_SHEET_BUILTIN_H = 114,
    RBG_SHEET_CUSTOM_Y = 794,
    RBG_SHEET_NOTICE_Y = 850,
    RBG_SHEET_GALLERY_Y = 884,
    RBG_SHEET_GALLERY_H = 308,
    RBG_SHEET_THUMB_W = 136,
    RBG_SHEET_THUMB_H = 242,
};

typedef struct {
    char path[288];
    char name[96];
} rbg_item_t;

static const char *const s_builtin_paths[RBG_BUILTIN_COUNT] = {
    "",
    APP_BOOK_BACKGROUND_BUILTIN_GRID,
    APP_BOOK_BACKGROUND_BUILTIN_DOTS,
};

static const char *const s_builtin_titles[RBG_BUILTIN_COUNT] = {
    "纯白",
    "方格",
    "点阵",
};

static const char *const s_builtin_subs[RBG_BUILTIN_COUNT] = {
    "默认白底",
    "经典方格",
    "棋盘点阵",
};

static const char *const s_builtin_descs[RBG_BUILTIN_COUNT] = {
    "默认白底，纯净护眼",
    "原厂 24px 细点方格",
    "原厂 32px 棋盘点阵",
};

static rbg_item_t *s_items;
static size_t s_capacity;
static int s_count;
static int s_page;
static bool s_offline;
static bool s_scroll_pending;
static bool s_show_all;

static uint8_t *s_thumbs[RBG_GALLERY_SLOTS];
static uint8_t s_thumb_state[RBG_GALLERY_SLOTS]; // 0 待解码 / 1 就绪 / 2 失败
static int s_thumb_page = -1;

// 顶部实时预览与自定义点选应用状态。/ Hero live preview and custom tap-to-apply state.
static bool s_hero_ready;
static bool s_hero_pending;
static char s_hero_path[288];
static int s_apply_index = -1;

// 全屏预览状态（索引 0..2 为内置纯白/方格/点阵，3.. 为自定义图片）。
// Full-screen preview state (0..2 are built-in white/grid/dots, 3.. are custom photos).
static bool s_preview_open;
static int s_preview_index;
static bool s_preview_ready;
static bool s_preview_pending;

bool ui_reader_bg_settings_file_preview_ready(void) {
    return s_preview_open && s_preview_index >= RBG_BUILTIN_COUNT && s_preview_ready;
}
static char s_notice[96];

/* ---- 几何辅助 / Shared Geometry Helpers ---- */

static EpdRect rbg_hero_rect(void) { return (EpdRect){36, RBG_HERO_Y, 612, RBG_HERO_H}; }
static EpdRect rbg_hero_sample_rect(void) { return (EpdRect){52, RBG_HERO_Y + 16, 344, 204}; }
static EpdRect rbg_hero_preview_btn(void) { return (EpdRect){412, RBG_HERO_Y + 166, 220, 54}; }

static EpdRect rbg_builtin_card_rect(int slot) {
    if (slot < 0 || slot >= RBG_BUILTIN_COUNT) return (EpdRect){0};
    return (EpdRect){36 + slot * (RBG_BUILTIN_CARD_W + RBG_COL_GAP), RBG_BUILTIN_CARD_Y,
                     RBG_BUILTIN_CARD_W, RBG_BUILTIN_CARD_H};
}

static EpdRect rbg_scope_rect(void) { return (EpdRect){276, RBG_CUSTOM_SEC_Y + 4, 164, 46}; }
static EpdRect rbg_pager_prev_rect(void) { return (EpdRect){452, RBG_CUSTOM_SEC_Y + 2, 56, 50}; }
static EpdRect rbg_pager_next_rect(void) { return (EpdRect){592, RBG_CUSTOM_SEC_Y + 2, 56, 50}; }

static EpdRect rbg_gallery_card_rect(int slot) {
    if (slot < 0 || slot >= RBG_GALLERY_SLOTS) return (EpdRect){0};
    return (EpdRect){36 + slot * (RBG_GALLERY_CARD_W + RBG_COL_GAP), RBG_GALLERY_Y,
                     RBG_GALLERY_CARD_W, RBG_GALLERY_CARD_H};
}

static EpdRect rbg_gallery_thumb_rect(int slot) {
    EpdRect card = rbg_gallery_card_rect(slot);
    return (EpdRect){card.x + 16, card.y + 12, RBG_THUMB_W, RBG_THUMB_H};
}

static EpdRect rbg_preview_frame_rect(void) {
    return (EpdRect){RBG_PREVIEW_X, RBG_PREVIEW_Y, RBG_PREVIEW_W, RBG_PREVIEW_H};
}

static EpdRect rbg_preview_apply_btn(void) { return (EpdRect){94, 966, 496, 72}; }

static EpdRect rbg_sheet_builtin_rect(int slot) {
    if (slot < 0 || slot >= RBG_BUILTIN_COUNT) return (EpdRect){0};
    return (EpdRect){36 + slot * (RBG_BUILTIN_CARD_W + RBG_COL_GAP), RBG_SHEET_BUILTIN_Y,
                     RBG_BUILTIN_CARD_W, RBG_SHEET_BUILTIN_H};
}

static EpdRect rbg_sheet_scope_rect(void) { return (EpdRect){276, RBG_SHEET_CUSTOM_Y + 1, 164, 46}; }
static EpdRect rbg_sheet_prev_rect(void) { return (EpdRect){452, RBG_SHEET_CUSTOM_Y, 56, 48}; }
static EpdRect rbg_sheet_next_rect(void) { return (EpdRect){592, RBG_SHEET_CUSTOM_Y, 56, 48}; }

static EpdRect rbg_sheet_gallery_rect(int slot) {
    if (slot < 0 || slot >= RBG_GALLERY_SLOTS) return (EpdRect){0};
    return (EpdRect){36 + slot * (RBG_GALLERY_CARD_W + RBG_COL_GAP), RBG_SHEET_GALLERY_Y,
                     RBG_GALLERY_CARD_W, RBG_SHEET_GALLERY_H};
}

static EpdRect rbg_sheet_thumb_rect(int slot) {
    EpdRect card = rbg_sheet_gallery_rect(slot);
    return (EpdRect){card.x + (card.width - RBG_SHEET_THUMB_W) / 2, card.y + 8,
                     RBG_SHEET_THUMB_W, RBG_SHEET_THUMB_H};
}

/* ---- 文本与绘制工具 / Typography and Drawing Helpers ---- */

static int rbg_px(int base_px, int max_px) {
    int scaled = ui_text_effective_px(base_px);
    return scaled > max_px ? max_px : scaled;
}

static void rbg_fit_text(char *text, int px, int max_w) {
    if (!text || !text[0] || max_w <= 0) return;
    if (ui_text_fixed_width_px(px, text) <= max_w) return;
    const int ellipsis_w = ui_text_fixed_width_px(px, "…");
    size_t len = strlen(text);
    while (len > 0) {
        size_t next = len - 1;
        while (next > 0 && ((unsigned char)text[next] & 0xC0u) == 0x80u) --next;
        text[next] = 0;
        len = next;
        if (ui_text_fixed_width_px(px, text) + ellipsis_w <= max_w) break;
    }
    if (len + 4 <= 96) memcpy(text + len, "…", 4);
}

static void rbg_text_fit(uint8_t *fb, EpdRect box, int base_px, int max_px, const char *text,
                         enum EpdFontFlags align, bool inverted) {
    char shown[96];
    snprintf(shown, sizeof(shown), "%s", ui_tr(text ? text : ""));
    int px = rbg_px(base_px, max_px);
    rbg_fit_text(shown, px, box.width);
    int x = align == EPD_DRAW_ALIGN_CENTER ? box.x + box.width / 2 :
            align == EPD_DRAW_ALIGN_RIGHT ? box.x + box.width : box.x;
    ui_text_fixed_vc(fb, x, box.y + box.height / 2, px, shown, align, inverted);
}

static void rbg_stroke_rect(uint8_t *fb, EpdRect rect, int radius, int thickness, uint8_t color) {
    for (int i = 0; i < thickness; ++i) {
        EpdRect r = ui_inset_rect(rect, i);
        if (r.width <= 2 || r.height <= 2) break;
        int rad = radius - i;
        if (rad < 0) rad = 0;
        ui_draw_round_rect_raw(fb, r, rad, color);
    }
}

static void rbg_draw_checkmark(uint8_t *fb, int cx, int cy) {
    epd_fill_circle(cx, cy, 13, UI_GRAY_WHITE, fb);
    epd_fill_circle(cx, cy, 11, UI_GRAY_BLACK, fb);
    ui_draw_icon(fb, cx, cy, 16, UI_ICON_CHECK, UI_GRAY_WHITE);
}

static const char *rbg_base_name(const char *path) {
    if (!path || !path[0]) return "";
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static int rbg_builtin_index_of(const char *path) {
    if (!path || !path[0]) return 0;
    if (!strcmp(path, APP_BOOK_BACKGROUND_BUILTIN_GRID)) return 1;
    if (!strcmp(path, APP_BOOK_BACKGROUND_BUILTIN_DOTS)) return 2;
    return -1;
}

static int rbg_total_preview_count(void) { return RBG_BUILTIN_COUNT + s_count; }

static const char *rbg_preview_path_at(int idx) {
    if (idx >= 0 && idx < RBG_BUILTIN_COUNT) return s_builtin_paths[idx];
    int custom = idx - RBG_BUILTIN_COUNT;
    if (custom >= 0 && custom < s_count) return s_items[custom].path;
    return "";
}

static const char *rbg_preview_title_at(int idx) {
    if (idx >= 0 && idx < RBG_BUILTIN_COUNT) return s_builtin_titles[idx];
    int custom = idx - RBG_BUILTIN_COUNT;
    if (custom >= 0 && custom < s_count) return s_items[custom].name;
    return "";
}

/* ---- 目录扫描与缩略图缓存 / Directory Scan and Thumbnail Cache ---- */

static void rbg_thumbs_release(void) {
    for (int i = 0; i < RBG_GALLERY_SLOTS; ++i) {
        free(s_thumbs[i]);
        s_thumbs[i] = NULL;
        s_thumb_state[i] = 0;
    }
    s_thumb_page = -1;
}

static void rbg_thumbs_reset(int page) {
    rbg_thumbs_release();
    s_thumb_page = page;
}

static bool rbg_items_reserve(size_t need) {
    if (need <= s_capacity) return true;
    size_t cap = s_capacity ? s_capacity : 16;
    while (cap < need) cap *= 2;
    rbg_item_t *grown = heap_caps_realloc(s_items, cap * sizeof(*grown), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!grown) return false;
    s_items = grown;
    s_capacity = cap;
    return true;
}

static int rbg_item_compare(const void *a, const void *b) {
    const rbg_item_t *x = (const rbg_item_t *)a, *y = (const rbg_item_t *)b;
    int cmp = strcasecmp(x->name, y->name);
    return cmp ? cmp : strcmp(x->path, y->path);
}

static bool rbg_is_png(const char *path) {
    const char *ext = strrchr(path ? path : "", '.');
    return ext && !strcasecmp(ext, ".png");
}

static bool rbg_scan_append(const char *root) {
    DIR *dir = opendir(root);
    if (!dir) return errno == ENOENT;
    bool complete = true;
    struct dirent *entry;
    for (;;) {
        errno = 0;
        entry = readdir(dir);
        if (!entry) { complete = errno == 0; break; }
        if (entry->d_name[0] == '.' || !strncmp(entry->d_name, "._", 2)) continue;
        const char *ext = strrchr(entry->d_name, '.');
        if (!ext || (strcasecmp(ext, ".jpg") && strcasecmp(ext, ".jpeg") && strcasecmp(ext, ".png"))) continue;
        if (!rbg_items_reserve((size_t)s_count + 1u)) { complete = false; break; }
        rbg_item_t *item = &s_items[s_count];
        int written = snprintf(item->path, sizeof(item->path), "%s/%s", root, entry->d_name);
        if (written < 0 || (size_t)written >= sizeof(item->path)) continue;
        struct stat st;
        if (stat(item->path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
            (uint64_t)st.st_size > BOOK_IMAGE_FILE_MAX) continue;
        size_t n = strnlen(entry->d_name, sizeof(item->name) - 1);
        memcpy(item->name, entry->d_name, n);
        item->name[n] = 0;
        ++s_count;
    }
    if (closedir(dir) != 0) complete = false;
    return complete;
}

static bool rbg_scan_active(void) {
    s_count = 0;
    s_offline = !board_sd_is_mounted();
    if (s_offline) return false;
    bool complete = true;
    if (!s_show_all) {
        complete = rbg_scan_append("/sdcard/pictures/backgrounds");
    } else {
        static const char *const roots[] = {
            "/sdcard/pictures/backgrounds",
            "/sdcard/pictures/wallpapers",
            "/sdcard/pictures/covers",
            "/sdcard/pictures",
        };
        for (unsigned i = 0; i < sizeof(roots) / sizeof(roots[0]); ++i) {
            if (!rbg_scan_append(roots[i])) complete = false;
        }
    }
    s_offline = !board_sd_is_mounted();
    if (s_offline) {
        s_count = 0;
        return false;
    }
    if (s_count > 1) qsort(s_items, (size_t)s_count, sizeof(*s_items), rbg_item_compare);
    return complete;
}

static void rbg_locate_active_page(void) {
    s_page = 0;
    const char *active = app_settings_book_background_path();
    for (int i = 0; i < s_count; ++i) {
        if (board_sd_path_equal(s_items[i].path, active)) {
            s_page = i / RBG_GALLERY_SLOTS;
            break;
        }
    }
}

static int rbg_gallery_pages(void) {
    return s_count > 0 ? (s_count + RBG_GALLERY_SLOTS - 1) / RBG_GALLERY_SLOTS : 1;
}

static bool rbg_thumb_prepare(int slot) {
    if (slot < 0 || slot >= RBG_GALLERY_SLOTS) return false;
    int index = s_page * RBG_GALLERY_SLOTS + slot;
    if (index < 0 || index >= s_count) return false;
    uint8_t *gray = malloc((size_t)RBG_THUMB_DECODE_W * RBG_THUMB_DECODE_H);
    if (!gray) return false;
    bool ok = book_image_file_grayscale(s_items[index].path, rbg_is_png(s_items[index].path),
                                        RBG_THUMB_DECODE_W, RBG_THUMB_DECODE_H, gray);
    if (!ok) { free(gray); return false; }
    free(s_thumbs[slot]);
    s_thumbs[slot] = gray;
    return true;
}

static const uint8_t *rbg_thumb_at(int slot) {
    return s_thumb_page == s_page && s_thumb_state[slot] == 1 ? s_thumbs[slot] : NULL;
}

static bool rbg_thumb_tick(bool touched) {
    if (s_offline || s_count <= 0) return false;
    if (s_thumb_page != s_page) rbg_thumbs_reset(s_page);
    if (touched) return false;
    int visible = s_count - s_page * RBG_GALLERY_SLOTS;
    if (visible > RBG_GALLERY_SLOTS) visible = RBG_GALLERY_SLOTS;
    for (int slot = 0; slot < visible; ++slot) {
        if (s_thumb_state[slot]) continue;
        s_thumb_state[slot] = rbg_thumb_prepare(slot) ? 1 : 2;
        if (slot + 1 == visible) return true;
        break;
    }
    return false;
}

static void rbg_sync_hero_request(void) {
    const char *active = app_settings_book_background_path();
    if (!active[0] || app_settings_book_background_is_builtin(active)) {
        ui_reader_background_release();
        s_hero_ready = true;
        s_hero_pending = false;
        s_hero_path[0] = 0;
        return;
    }
    if (s_hero_ready && !strcmp(s_hero_path, active)) {
        s_hero_pending = false;
        return;
    }
    s_hero_ready = false;
    s_hero_pending = true;
    snprintf(s_hero_path, sizeof(s_hero_path), "%s", active);
}

/* ---- 缩略图与样例页绘制 / Swatch and Sample Reading Page Painting ---- */

static bool rbg_inside_round_rect(int x, int y, int w, int h, int radius) {
    if (radius <= 0) return true;
    int dx = 0, dy = 0;
    if (x < radius) dx = radius - x;
    else if (x >= w - radius) dx = x - (w - 1 - radius);
    if (y < radius) dy = radius - y;
    else if (y >= h - radius) dy = y - (h - 1 - radius);
    return !dx || !dy || dx * dx + dy * dy <= radius * radius;
}

static void rbg_paint_pattern_1to1(uint8_t *fb, EpdRect area, int radius, ui_reader_bg_pattern_t pattern) {
    // 按 1:1 真实物理像素绘制方格或点阵，并按圆角裁剪，所见即阅读时真实格距且绝不因缩放断线。
    // Paint grid/dots at 1:1 native pixels clipped to the rounded corner radius without aliasing.
    for (int y = 0; y < area.height; ++y) {
        for (int x = 0; x < area.width; ++x) {
            if (!rbg_inside_round_rect(x, y, area.width, area.height, radius)) continue;
            if (!ui_reader_background_pattern_pixel(pattern, x, y, UI_LOCK_WIDTH, UI_LOCK_HEIGHT)) {
                epd_draw_pixel(area.x + x, area.y + y, UI_GRAY_BLACK, fb);
            }
        }
    }
}

static void rbg_paint_sample_text(uint8_t *fb, EpdRect box, bool full, bool header_rule) {
    // 样例正文保持固定阅读字号，不受系统界面大字号影响，真实反映阅读对比度。
    // Keep sample body at fixed reading sizes so it reflects true reading legibility.
    if (!full) {
        const int x = box.x + 16;
        const int w = box.width - 32;
        ui_text_fixed_vc(fb, x, box.y + 18, 14, "第一章  夜读", EPD_DRAW_ALIGN_LEFT, false);
        if (header_rule) ui_fill_rect_fast((EpdRect){x, box.y + 32, w, 1}, 0x90, fb);
        ui_text_fixed_vc(fb, x, box.y + 56, 22, "纸墨留香", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_fixed_vc(fb, x, box.y + 94, 19, "窗外微风拂过书案，", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_fixed_vc(fb, x, box.y + 126, 19, "墨迹在素纸上静静舒展。", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_fixed_vc(fb, x, box.y + 158, 19, "一页一世界，静心品读。", EPD_DRAW_ALIGN_LEFT, false);
        ui_text_fixed_vc(fb, box.x + box.width - 16, box.y + box.height - 14, 13, "12%", EPD_DRAW_ALIGN_RIGHT, false);
        return;
    }
    const int x = box.x + 28;
    const int w = box.width - 56;
    ui_text_fixed_vc(fb, x, box.y + 24, 16, "第一章  夜读", EPD_DRAW_ALIGN_LEFT, false);
    if (header_rule) ui_fill_rect_fast((EpdRect){x, box.y + 42, w, 1}, 0x90, fb);
    ui_text_fixed_vc(fb, x, box.y + 84, 30, "纸墨留香", EPD_DRAW_ALIGN_LEFT, false);
    static const char *const lines[] = {
        "窗外微风拂过书案，",
        "墨迹在素纸上静静舒展。",
        "翻开新的一页，",
        "文字与纸纹恰到好处地融为一体。",
        "无论清晨微光，还是深夜灯下，",
        "柔和的底色让长久阅读更显从容。",
        "一页一世界，静心品读。",
    };
    for (unsigned i = 0; i < sizeof(lines) / sizeof(lines[0]); ++i) {
        ui_text_fixed_vc(fb, x, box.y + 146 + (int)i * 58, 24, lines[i], EPD_DRAW_ALIGN_LEFT, false);
    }
    if (header_rule) ui_fill_rect_fast((EpdRect){x, box.y + box.height - 46, w, 1}, 0xb0, fb);
    ui_text_fixed_vc(fb, x, box.y + box.height - 24, 16, "纸墨留香", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, box.x + box.width - 28, box.y + box.height - 24, 16, "12%", EPD_DRAW_ALIGN_RIGHT, false);
}

static void rbg_draw_builtin_swatch(uint8_t *fb, EpdRect rect, int builtin_idx) {
    ui_fill_rect_fast(rect, UI_GRAY_WHITE, fb);
    if (builtin_idx == 1) {
        // 微缩方格（11px 格距、1/2 点虚线），在小卡片上保持清晰不断线。
        // Miniature 11px dotted grid (1-in-2 dots) tuned for crisp small-swatch rendering.
        for (int y = 2; y < rect.height - 2; ++y) {
            bool h = ((y - 2) % 11) == 0;
            for (int x = 2; x < rect.width - 2; ++x) {
                bool v = ((x - 2) % 11) == 0;
                if ((v && (y & 1) == 0) || (h && (x & 1) == 0)) {
                    epd_draw_pixel(rect.x + x, rect.y + y, UI_GRAY_BLACK, fb);
                }
            }
        }
    } else if (builtin_idx == 2) {
        // 微缩棋盘点阵（14px 间距、3×3 棋盘五点），小卡片上清晰可辨。
        // Miniature 14px dot matrix (3x3 checkered 5-pixel dots) for crisp small-swatch legibility.
        for (int y = 9; y < rect.height - 7; y += 14) {
            for (int x = 9; x < rect.width - 7; x += 14) {
                epd_draw_pixel(rect.x + x - 1, rect.y + y - 1, UI_GRAY_BLACK, fb);
                epd_draw_pixel(rect.x + x + 1, rect.y + y - 1, UI_GRAY_BLACK, fb);
                epd_draw_pixel(rect.x + x, rect.y + y, UI_GRAY_BLACK, fb);
                epd_draw_pixel(rect.x + x - 1, rect.y + y + 1, UI_GRAY_BLACK, fb);
                epd_draw_pixel(rect.x + x + 1, rect.y + y + 1, UI_GRAY_BLACK, fb);
            }
        }
    }
    // 叠加微缩书页文字行，让三种内置卡片一眼可辨是阅读纸面。
    // Overlay miniature text bars so all three presets read immediately as book pages.
    static const int widths[4] = {24, 42, 42, 32};
    for (int i = 0; i < 4; ++i) {
        int bar_h = i == 0 ? 4 : 3;
        int y = rect.y + 18 + i * 16;
        uint8_t col = i == 0 ? UI_GRAY_BLACK : 0x40;
        ui_fill_rect_fast((EpdRect){rect.x + 10, y, widths[i], bar_h}, col, fb);
    }
    rbg_stroke_rect(fb, rect, 6, 1, 0x80);
}

static void rbg_draw_thumb(uint8_t *fb, EpdRect rect, int slot) {
    ui_fill_rect_fast(rect, UI_GRAY_WHITE, fb);
    const uint8_t *gray = rbg_thumb_at(slot);
    if (!gray) {
        const char *msg = s_thumb_state[slot] == 2 ? "无法预览" : "加载中…";
        rbg_text_fit(fb, rect, 18, 22, msg, EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    for (int y = 0; y < rect.height; ++y) {
        const unsigned sy = (unsigned)y * RBG_THUMB_DECODE_H / (unsigned)rect.height;
        for (int x = 0; x < rect.width; ++x) {
            const unsigned sx = (unsigned)x * RBG_THUMB_DECODE_W / (unsigned)rect.width;
            epd_draw_pixel(rect.x + x, rect.y + y,
                           ui_image_dither_gray(gray[(size_t)sy * RBG_THUMB_DECODE_W + sx],
                                                rect.x + x, rect.y + y), fb);
        }
    }
}

/* ---- 视图绘制 / View Rendering ---- */

static void rbg_render_preview(uint8_t *fb) {
    ui_nav_back(fb, 36, 79);
    rbg_text_fit(fb, (EpdRect){96, 80, 410, 64}, 36, 42, "预览阅读背景", EPD_DRAW_ALIGN_LEFT, false);

    int total = rbg_total_preview_count();
    char pos[32];
    snprintf(pos, sizeof(pos), "%d / %d", s_preview_index + 1, total > 0 ? total : 1);
    EpdRect pill = {534, 92, 114, 40};
    rbg_stroke_rect(fb, pill, 20, 1, 0x90);
    rbg_text_fit(fb, pill, 19, 22, pos, EPD_DRAW_ALIGN_CENTER, false);
    ui_fill_rect_fast((EpdRect){36, RBG_HEADER_BOTTOM, 612, 1}, 0xb0, fb);

    EpdRect frame = rbg_preview_frame_rect();
    ui_fill_round_rect_raw(fb, frame, 10, UI_GRAY_WHITE);
    EpdRect inner = ui_inset_rect(frame, 2);
    const char *path = rbg_preview_path_at(s_preview_index);
    const ui_reader_bg_pattern_t pattern = ui_reader_background_pattern(path);
    const bool is_builtin = s_preview_index < RBG_BUILTIN_COUNT;

    if (is_builtin) {
        rbg_paint_sample_text(fb, inner, true, pattern == UI_READER_BG_PATTERN_NONE);
        if (pattern != UI_READER_BG_PATTERN_NONE) rbg_paint_pattern_1to1(fb, inner, 8, pattern);
    } else if (s_preview_ready) {
        rbg_paint_sample_text(fb, inner, true, false);
        ui_reader_background_paint_preview(fb, inner, true);
    } else {
        const char *msg = s_preview_pending ? "正在加载预览…" :
                          (s_notice[0] ? s_notice : "正在加载预览…");
        rbg_text_fit(fb, (EpdRect){frame.x + 20, frame.y + frame.height / 2 - 28, frame.width - 40, 56},
                     22, 26, msg, EPD_DRAW_ALIGN_CENTER, false);
    }
    rbg_stroke_rect(fb, frame, 10, 2, 0x60);

    // 底部名称、滑动提示与一键应用按钮。/ Footer title, swipe hint and one-tap apply button.
    rbg_text_fit(fb, (EpdRect){48, 886, 588, 38}, 24, 28, rbg_preview_title_at(s_preview_index),
                 EPD_DRAW_ALIGN_CENTER, false);
    const char *hint = s_notice[0] ? s_notice : "左右或上下滑动切换";
    rbg_text_fit(fb, (EpdRect){48, 924, 588, 32}, 18, 22, hint, EPD_DRAW_ALIGN_CENTER, false);

    const bool active = board_sd_path_equal(app_settings_book_background_path(), path);
    EpdRect btn = rbg_preview_apply_btn();
    if (active) {
        ui_fill_round_rect_raw(fb, btn, 20, 0xe8);
        rbg_stroke_rect(fb, btn, 20, 2, 0x70);
        rbg_text_fit(fb, btn, 24, 28, "当前使用中", EPD_DRAW_ALIGN_CENTER, false);
    } else if (is_builtin || s_preview_ready) {
        ui_fill_round_rect_raw(fb, btn, 20, UI_GRAY_BLACK);
        rbg_text_fit(fb, btn, 24, 28, "设为阅读背景", EPD_DRAW_ALIGN_CENTER, true);
    }
    ui_nav_draw(fb, 3);
}

static void rbg_render_main(uint8_t *fb) {
    const char *active_path = app_settings_book_background_path();
    const int active_builtin = rbg_builtin_index_of(active_path);
    const ui_reader_bg_pattern_t active_pattern = ui_reader_background_pattern(active_path);

    // 顶部题头与当前状态摘要。/ Header bar and active status badge.
    ui_nav_back(fb, 36, 79);
    rbg_text_fit(fb, (EpdRect){96, 80, 280, 64}, 38, 44, "阅读背景", EPD_DRAW_ALIGN_LEFT, false);
    char badge[96];
    char active_summary[64];
    ui_reader_bg_settings_summary(active_summary, sizeof(active_summary));
    snprintf(badge, sizeof(badge), ui_tr("当前：%s"), active_summary);
    rbg_text_fit(fb, (EpdRect){390, 90, 258, 44}, 19, 23, badge, EPD_DRAW_ALIGN_RIGHT, false);
    ui_fill_rect_fast((EpdRect){36, RBG_HEADER_BOTTOM, 612, 1}, 0xb0, fb);

    // 顶部实时效果预览卡。/ Hero live reading preview card.
    EpdRect hero = rbg_hero_rect();
    ui_fill_round_rect_raw(fb, hero, 20, UI_GRAY_WHITE);
    rbg_stroke_rect(fb, hero, 20, 2, 0x70);

    EpdRect sample = rbg_hero_sample_rect();
    ui_fill_round_rect_raw(fb, sample, 10, UI_GRAY_WHITE);
    EpdRect sample_in = ui_inset_rect(sample, 2);
    if (active_builtin >= 0) {
        rbg_paint_sample_text(fb, sample_in, false, active_pattern == UI_READER_BG_PATTERN_NONE);
        if (active_pattern != UI_READER_BG_PATTERN_NONE) rbg_paint_pattern_1to1(fb, sample_in, 8, active_pattern);
    } else if (s_hero_ready) {
        rbg_paint_sample_text(fb, sample_in, false, false);
        ui_reader_background_paint_preview(fb, sample_in, true);
    } else {
        rbg_text_fit(fb, sample_in, 19, 23, s_hero_pending ? "正在准备预览…" : "预览不可用",
                     EPD_DRAW_ALIGN_CENTER, false);
    }
    rbg_stroke_rect(fb, sample, 10, 1, 0x70);

    // 预览卡右侧元数据与全屏预览按钮。/ Hero metadata and full-screen preview action.
    const char *tag_text = active_builtin >= 0 ? "内置背景" : "自定义图片";
    const int tag_px = rbg_px(16, 20);
    int tag_w = ui_text_fixed_width_px(tag_px, ui_tr(tag_text)) + 24;
    if (tag_w > 220) tag_w = 220;
    EpdRect tag_rect = {412, RBG_HERO_Y + 18, tag_w, 34};
    ui_fill_round_rect_raw(fb, tag_rect, 17, 0xe0);
    rbg_text_fit(fb, tag_rect, 16, 20, tag_text, EPD_DRAW_ALIGN_CENTER, false);

    const char *hero_name = active_builtin >= 0 ? s_builtin_titles[active_builtin] : rbg_base_name(active_path);
    const char *hero_desc = active_builtin >= 0 ? s_builtin_descs[active_builtin] : "TF 卡自定义底图";
    rbg_text_fit(fb, (EpdRect){412, RBG_HERO_Y + 62, 220, 44}, 26, 30, hero_name, EPD_DRAW_ALIGN_LEFT, false);
    rbg_text_fit(fb, (EpdRect){412, RBG_HERO_Y + 112, 220, 36}, 17, 21, hero_desc, EPD_DRAW_ALIGN_LEFT, false);

    EpdRect preview_btn = rbg_hero_preview_btn();
    rbg_stroke_rect(fb, preview_btn, 14, 2, UI_GRAY_BLACK);
    rbg_text_fit(fb, preview_btn, 21, 25, "全屏预览", EPD_DRAW_ALIGN_CENTER, false);

    // 中部：内置背景（纯白 / 方格 / 点阵）。/ Middle section: built-in presets (White / Grid / Dots).
    rbg_text_fit(fb, (EpdRect){36, RBG_BUILTIN_SEC_Y, 320, 30}, 22, 26, "内置背景", EPD_DRAW_ALIGN_LEFT, false);
    rbg_text_fit(fb, (EpdRect){360, RBG_BUILTIN_SEC_Y, 288, 30}, 17, 20, "无需 TF 卡", EPD_DRAW_ALIGN_RIGHT, false);
    for (int i = 0; i < RBG_BUILTIN_COUNT; ++i) {
        EpdRect card = rbg_builtin_card_rect(i);
        bool active = active_builtin == i;
        ui_fill_round_rect_raw(fb, card, 14, UI_GRAY_WHITE);
        rbg_stroke_rect(fb, card, 14, active ? 3 : 1, active ? UI_GRAY_BLACK : 0x90);
        rbg_draw_builtin_swatch(fb, (EpdRect){card.x + 14, card.y + 15, 62, 92}, i);
        rbg_text_fit(fb, (EpdRect){card.x + 86, card.y + 26, 94, 34}, 22, 26, s_builtin_titles[i],
                     EPD_DRAW_ALIGN_LEFT, false);
        rbg_text_fit(fb, (EpdRect){card.x + 86, card.y + 66, 94, 28}, 16, 19, s_builtin_subs[i],
                     EPD_DRAW_ALIGN_LEFT, false);
        if (active) rbg_draw_checkmark(fb, card.x + card.width - 18, card.y + 18);
    }

    // 底部：自定义图片画廊。/ Bottom section: custom picture gallery.
    char custom_hdr[64];
    if (!s_offline && s_count > 0) snprintf(custom_hdr, sizeof(custom_hdr), ui_tr("自定义图片 · %d 张"), s_count);
    else snprintf(custom_hdr, sizeof(custom_hdr), "%s", ui_tr("自定义图片"));
    rbg_text_fit(fb, (EpdRect){36, RBG_CUSTOM_SEC_Y + 8, 232, 38}, 22, 26, custom_hdr, EPD_DRAW_ALIGN_LEFT, false);

    if (!s_offline) {
        EpdRect scope = rbg_scope_rect();
        rbg_stroke_rect(fb, scope, 10, s_show_all ? 2 : 1, s_show_all ? UI_GRAY_BLACK : 0x70);
        rbg_text_fit(fb, (EpdRect){scope.x + 8, scope.y + 4, scope.width - 16, scope.height - 8},
                     19, 22, s_show_all ? "全部图片" : "背景目录", EPD_DRAW_ALIGN_CENTER, false);
    }

    if (!s_offline && s_count > 0) {
        int pages = rbg_gallery_pages();
        EpdRect prev = rbg_pager_prev_rect(), next = rbg_pager_next_rect();
        rbg_stroke_rect(fb, prev, 10, 1, 0xa0);
        rbg_stroke_rect(fb, next, 10, 1, 0xa0);
        ui_draw_icon(fb, prev.x + prev.width / 2, prev.y + prev.height / 2, 28,
                     UI_ICON_CHEVRON_LEFT, s_page > 0 ? UI_GRAY_BLACK : 0xb0);
        ui_draw_icon(fb, next.x + next.width / 2, next.y + next.height / 2, 28,
                     UI_ICON_CHEVRON_RIGHT, s_page + 1 < pages ? UI_GRAY_BLACK : 0xb0);
        char pager[32];
        snprintf(pager, sizeof(pager), "%d/%d", s_page + 1, pages);
        rbg_text_fit(fb, (EpdRect){510, RBG_CUSTOM_SEC_Y + 2, 80, 50}, 20, 23, pager, EPD_DRAW_ALIGN_CENTER, false);
    }

    // 提示/反馈行。/ Hint or status notice line.
    if (s_notice[0]) {
        epd_fill_circle(44, RBG_NOTICE_Y + 14, 4, UI_GRAY_BLACK, fb);
        rbg_text_fit(fb, (EpdRect){56, RBG_NOTICE_Y, 592, 28}, 18, 22, s_notice, EPD_DRAW_ALIGN_LEFT, false);
    } else {
        const char *hint = s_offline ? "请插入 TF 卡以使用自定义图片" :
                           s_count > 0 ? "点选即用 · 长按全屏预览" :
                           s_show_all ? "可将 JPG / PNG 放入 TF 卡 pictures 文件夹" :
                                        "将图片放入 pictures/backgrounds，或切全部图片";
        rbg_text_fit(fb, (EpdRect){36, RBG_NOTICE_Y, 612, 28}, 18, 22, hint, EPD_DRAW_ALIGN_LEFT, false);
    }

    if (s_offline || s_count <= 0) {
        EpdRect empty = {36, RBG_GALLERY_Y + 10, 612, 232};
        ui_fill_round_rect_raw(fb, empty, 18, 0xf0);
        rbg_stroke_rect(fb, empty, 18, 1, 0x90);
        rbg_text_fit(fb, (EpdRect){60, empty.y + 66, 564, 40}, 24, 28,
                     s_offline ? "TF 卡未插入" : "暂无自定义图片", EPD_DRAW_ALIGN_CENTER, false);
        rbg_text_fit(fb, (EpdRect){60, empty.y + 122, 564, 38}, 18, 22,
                     s_offline ? "内置纯白、方格与点阵背景仍可正常使用" :
                     s_show_all ? "请将 JPG / PNG 放入 TF 卡 pictures 文件夹" :
                                  "请放入 pictures/backgrounds，或点击上方切全部图片",
                     EPD_DRAW_ALIGN_CENTER, false);
    } else {
        for (int slot = 0; slot < RBG_GALLERY_SLOTS; ++slot) {
            int index = s_page * RBG_GALLERY_SLOTS + slot;
            if (index >= s_count) break;
            EpdRect card = rbg_gallery_card_rect(slot);
            EpdRect thumb = rbg_gallery_thumb_rect(slot);
            bool active = board_sd_path_equal(s_items[index].path, active_path);
            rbg_draw_thumb(fb, thumb, slot);
            rbg_stroke_rect(fb, (EpdRect){card.x + 12, card.y + 8, RBG_THUMB_W + 8, RBG_THUMB_H + 8},
                            6, active ? 3 : 1, active ? UI_GRAY_BLACK : 0x90);
            if (active) rbg_draw_checkmark(fb, card.x + RBG_THUMB_W + 2, card.y + 26);
            rbg_text_fit(fb, (EpdRect){card.x + 4, card.y + 306, card.width - 8, 40}, 20, 24,
                         s_items[index].name, EPD_DRAW_ALIGN_CENTER, false);
        }
    }
    ui_nav_draw(fb, 3);
}

/* ---- 预览与切换辅助 / Preview and Selection Helpers ---- */

static void rbg_open_preview(int index) {
    int total = rbg_total_preview_count();
    if (index < 0 || index >= total) index = 0;
    s_preview_open = true;
    s_preview_index = index;
    s_apply_index = -1;
    s_notice[0] = 0;
    rbg_thumbs_release();
    if (index < RBG_BUILTIN_COUNT) {
        s_preview_ready = true;
        s_preview_pending = false;
    } else {
        s_preview_ready = false;
        s_preview_pending = true;
    }
}

static int rbg_active_preview_index(void) {
    const char *active = app_settings_book_background_path();
    int b = rbg_builtin_index_of(active);
    if (b >= 0) return b;
    for (int i = 0; i < s_count; ++i) {
        if (board_sd_path_equal(s_items[i].path, active)) return RBG_BUILTIN_COUNT + i;
    }
    return 0;
}

static bool rbg_select_builtin(int builtin_idx) {
    if (builtin_idx < 0 || builtin_idx >= RBG_BUILTIN_COUNT) return false;
    s_apply_index = -1;
    if (!app_settings_set_book_background_path(s_builtin_paths[builtin_idx])) {
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("保存失败，请重试"));
        return true;
    }
    rbg_sync_hero_request();
    static const char *const notices[RBG_BUILTIN_COUNT] = {
        "已切换为纯白", "已切换为方格", "已切换为点阵",
    };
    snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(notices[builtin_idx]));
    return true;
}

/* ---- 公开接口 / Public Entry Points ---- */

void ui_reader_bg_settings_open(void) {
    rbg_thumbs_release();
    s_preview_open = false;
    s_preview_ready = false;
    s_preview_pending = false;
    s_apply_index = -1;
    s_scroll_pending = false;
    s_show_all = false;
    s_notice[0] = 0;
    s_page = 0;
    if (!rbg_scan_active() && !s_offline) {
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片列表未完整读取"));
    }
    rbg_locate_active_page();
    rbg_sync_hero_request();
}

void ui_reader_bg_settings_close(void) {
    rbg_thumbs_release();
    ui_reader_background_release();
    free(s_items);
    s_items = NULL;
    s_capacity = 0;
    s_count = 0;
    s_page = 0;
    s_offline = false;
    s_scroll_pending = false;
    s_show_all = false;
    s_hero_ready = false;
    s_hero_pending = false;
    s_hero_path[0] = 0;
    s_apply_index = -1;
    s_preview_open = false;
    s_preview_ready = false;
    s_preview_pending = false;
    s_notice[0] = 0;
}

void ui_reader_bg_settings_render(uint8_t *fb) {
    if (s_preview_open) rbg_render_preview(fb);
    else rbg_render_main(fb);
}

app_redraw_t ui_reader_bg_settings_tick(bool touched) {
    if (s_preview_open) {
        if (!s_preview_pending) return APP_REDRAW_NONE;
        s_preview_pending = false;
        int custom = s_preview_index - RBG_BUILTIN_COUNT;
        s_preview_ready = custom >= 0 && custom < s_count &&
                          ui_reader_background_prepare(s_items[custom].path);
        if (!s_preview_ready) {
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片无法解码或内存不足，请换一张"));
        }
        return APP_REDRAW_PAGE;
    }

    // 点选自定义图片：先验证解码与建缓存，成功后再保存，避免把坏图写入 NVS。
    // Tap-to-apply custom image: verify decode/cache before committing NVS so bad files never stick.
    if (s_apply_index >= 0) {
        int idx = s_apply_index;
        s_apply_index = -1;
        if (idx < s_count && ui_reader_background_prepare(s_items[idx].path)) {
            if (app_settings_set_book_background_path(s_items[idx].path)) {
                s_hero_ready = true;
                s_hero_pending = false;
                snprintf(s_hero_path, sizeof(s_hero_path), "%s", s_items[idx].path);
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已设为阅读背景"));
            } else {
                rbg_sync_hero_request();
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("保存失败，请重试"));
            }
        } else {
            // 解码失败时保留原背景，并恢复原背景的顶部预览。
            // On decode failure keep the previous setting and restore its hero preview.
            s_hero_ready = false;
            rbg_sync_hero_request();
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片无法解码或内存不足，请换一张"));
        }
        return APP_REDRAW_PAGE;
    }

    if (s_hero_pending && !touched) {
        s_hero_pending = false;
        const char *active = app_settings_book_background_path();
        if (active[0] && !app_settings_book_background_is_builtin(active)) {
            s_hero_ready = ui_reader_background_prepare(active);
            snprintf(s_hero_path, sizeof(s_hero_path), "%s", s_hero_ready ? active : "");
        } else {
            s_hero_ready = true;
            s_hero_path[0] = 0;
        }
        return APP_REDRAW_PAGE;
    }

    if (rbg_thumb_tick(touched)) return APP_REDRAW_PAGE;
    return APP_REDRAW_NONE;
}

app_redraw_t ui_reader_bg_settings_gesture(const ui_gesture_event_t *ev) {
    if (!ev) return APP_REDRAW_NONE;
    if (s_preview_open) {
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_U ||
            ev->type == UI_GESTURE_SWIPE_R || ev->type == UI_GESTURE_SWIPE_D) {
            int delta = (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_U) ? 1 : -1;
            int next = s_preview_index + delta;
            if (next < 0 || next >= rbg_total_preview_count()) return APP_REDRAW_NONE;
            rbg_open_preview(next);
            if (next >= RBG_BUILTIN_COUNT) s_page = (next - RBG_BUILTIN_COUNT) / RBG_GALLERY_SLOTS;
            return APP_REDRAW_PAGE;
        }
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        if (ev->y0 < RBG_HEADER_BOTTOM) {
            (void)ui_reader_bg_settings_back();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(rbg_preview_apply_btn(), ev->x0, ev->y0)) {
            const char *path = rbg_preview_path_at(s_preview_index);
            if (board_sd_path_equal(app_settings_book_background_path(), path)) return APP_REDRAW_NONE;
            if (s_preview_index < RBG_BUILTIN_COUNT) {
                rbg_select_builtin(s_preview_index);
                return APP_REDRAW_PAGE;
            }
            if (!s_preview_ready) return APP_REDRAW_NONE;
            if (app_settings_set_book_background_path(path)) {
                s_hero_ready = true;
                s_hero_pending = false;
                snprintf(s_hero_path, sizeof(s_hero_path), "%s", path);
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已设为阅读背景"));
            } else {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("保存失败，请重试"));
            }
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }

    // 自定义图片区支持左右滑或上下滑翻页。/ Support horizontal or vertical swipe paging in the custom gallery.
    if (!s_offline && s_count > RBG_GALLERY_SLOTS &&
        (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R ||
         ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D) &&
        ev->y0 >= RBG_CUSTOM_SEC_Y) {
        int delta = (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_U) ? 1 : -1;
        int next = s_page + delta;
        if (next < 0 || next >= rbg_gallery_pages()) return APP_REDRAW_NONE;
        s_page = next;
        s_notice[0] = 0;
        s_scroll_pending = true;
        return APP_REDRAW_AREA;
    }

    const bool tap = ev->type == UI_GESTURE_TAP;
    const bool hold = ev->type == UI_GESTURE_LONG_PRESS;
    if (!tap && !hold) return APP_REDRAW_NONE;

    if (tap && (ui_rect_hit(rbg_hero_preview_btn(), ev->x0, ev->y0) ||
                ui_rect_hit(rbg_hero_sample_rect(), ev->x0, ev->y0))) {
        rbg_open_preview(rbg_active_preview_index());
        return APP_REDRAW_PAGE;
    }

    for (int i = 0; i < RBG_BUILTIN_COUNT; ++i) {
        if (!ui_rect_hit(rbg_builtin_card_rect(i), ev->x0, ev->y0)) continue;
        if (hold) {
            rbg_open_preview(i);
            return APP_REDRAW_PAGE;
        }
        rbg_select_builtin(i);
        return APP_REDRAW_PAGE;
    }

    if (tap && !s_offline && ui_rect_hit(rbg_scope_rect(), ev->x0, ev->y0)) {
        s_show_all = !s_show_all;
        rbg_thumbs_release();
        s_apply_index = -1;
        s_notice[0] = 0;
        if (!rbg_scan_active() && !s_offline) {
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片列表未完整读取"));
        }
        rbg_locate_active_page();
        return APP_REDRAW_PAGE;
    }

    if (tap && !s_offline && s_count > 0) {
        if (ui_rect_hit(rbg_pager_prev_rect(), ev->x0, ev->y0) && s_page > 0) {
            --s_page;
            s_notice[0] = 0;
            s_scroll_pending = true;
            return APP_REDRAW_AREA;
        }
        if (ui_rect_hit(rbg_pager_next_rect(), ev->x0, ev->y0) && s_page + 1 < rbg_gallery_pages()) {
            ++s_page;
            s_notice[0] = 0;
            s_scroll_pending = true;
            return APP_REDRAW_AREA;
        }
    }

    if (!s_offline && s_count > 0) {
        for (int slot = 0; slot < RBG_GALLERY_SLOTS; ++slot) {
            if (!ui_rect_hit(rbg_gallery_card_rect(slot), ev->x0, ev->y0)) continue;
            int index = s_page * RBG_GALLERY_SLOTS + slot;
            if (index < 0 || index >= s_count) return APP_REDRAW_NONE;
            if (hold) {
                rbg_open_preview(RBG_BUILTIN_COUNT + index);
                return APP_REDRAW_PAGE;
            }
            if (board_sd_path_equal(app_settings_book_background_path(), s_items[index].path)) {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("当前已使用此背景"));
                return APP_REDRAW_PAGE;
            }
            s_apply_index = index;
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("正在应用…"));
            return APP_REDRAW_PAGE;
        }
    }
    return APP_REDRAW_NONE;
}

bool ui_reader_bg_settings_back(void) {
    if (!s_preview_open) return false;
    s_preview_open = false;
    s_preview_ready = false;
    s_preview_pending = false;
    s_notice[0] = 0;
    // 离开全屏预览时确保顶部 Hero 与实际生效背景一致（内置背景释放预览 RAM）。
    // Leaving preview realigns the hero with the active background and releases RAM for built-in modes.
    const char *active = app_settings_book_background_path();
    if (!active[0] || app_settings_book_background_is_builtin(active)) {
        rbg_sync_hero_request();
    } else if (strcmp(s_hero_path, active) || !s_hero_ready) {
        s_hero_ready = false;
        rbg_sync_hero_request();
    }
    return true;
}

app_horizontal_zone_t ui_reader_bg_settings_zone(int x, int y) {
    (void)x;
    if (y >= UI_NAV_TOUCH_TOP) return APP_HORIZONTAL_BLOCK;
    if (s_preview_open) return APP_HORIZONTAL_LOCAL;
    if (!s_offline && s_count > RBG_GALLERY_SLOTS && y >= RBG_CUSTOM_SEC_Y) return APP_HORIZONTAL_LOCAL;
    return APP_HORIZONTAL_DEFAULT;
}

void ui_reader_bg_settings_media_lost(void) {
    rbg_thumbs_release();
    ui_reader_background_release();
    s_count = 0;
    s_page = 0;
    s_offline = true;
    s_apply_index = -1;
    s_hero_ready = false;
    s_hero_pending = false;
    s_hero_path[0] = 0;
    if (s_preview_open && s_preview_index >= RBG_BUILTIN_COUNT) {
        s_preview_open = false;
        s_preview_ready = false;
        s_preview_pending = false;
    }
    s_notice[0] = 0;
}

void ui_reader_bg_settings_media_ready(void) {
    rbg_thumbs_release();
    s_offline = false;
    s_page = 0;
    if (!rbg_scan_active() && !s_offline) {
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片列表未完整读取"));
    }
    rbg_locate_active_page();
    rbg_sync_hero_request();
}

bool ui_reader_bg_settings_take_scroll_pending(void) {
    bool pending = s_scroll_pending;
    s_scroll_pending = false;
    return pending;
}

const char *ui_reader_bg_settings_summary(char *buf, size_t cap) {
    if (!buf || !cap) return "";
    const char *path = app_settings_book_background_path();
    int builtin = rbg_builtin_index_of(path);
    if (builtin >= 0) {
        snprintf(buf, cap, "%s", ui_tr(s_builtin_titles[builtin]));
        return buf;
    }
    const char *base = rbg_base_name(path);
    snprintf(buf, cap, "%s", base[0] ? base : path);
    return buf;
}

/* ---- 阅读内半屏抽屉 / In-Reader Half-Sheet ---- */

void ui_reader_bg_sheet_open(void) {
    rbg_thumbs_release();
    s_preview_open = false;
    s_preview_ready = false;
    s_preview_pending = false;
    s_apply_index = -1;
    s_scroll_pending = false;
    s_show_all = false;
    s_notice[0] = 0;
    s_page = 0;
    if (!rbg_scan_active() && !s_offline) {
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片列表未完整读取"));
    }
    rbg_locate_active_page();
}

void ui_reader_bg_sheet_close(void) {
    // 仅释放抽屉的缩略图与目录，保留阅读正文正在使用的 ui_reader_background 缓存。
    // Release only sheet thumbnails and catalogue; keep the reader's active background cache intact.
    rbg_thumbs_release();
    free(s_items);
    s_items = NULL;
    s_capacity = 0;
    s_count = 0;
    s_page = 0;
    s_offline = false;
    s_scroll_pending = false;
    s_show_all = false;
    s_apply_index = -1;
    s_preview_open = false;
    s_preview_ready = false;
    s_preview_pending = false;
    s_notice[0] = 0;
}

void ui_reader_bg_sheet_render(uint8_t *fb) {
    const char *active_path = app_settings_book_background_path();
    const int active_builtin = rbg_builtin_index_of(active_path);

    // 抽屉题头右侧显示当前生效背景摘要。/ Show active background summary on the right of the sheet header.
    char summary[64];
    ui_reader_bg_settings_summary(summary, sizeof(summary));
    rbg_text_fit(fb, (EpdRect){494, UI_READER_BG_SHEET_TOP + 35, 154, 46}, 18, 21, summary,
                 EPD_DRAW_ALIGN_RIGHT, false);

    // 三项内置背景卡片（纯白 / 方格 / 点阵）。/ Built-in preset cards (White / Grid / Dots).
    for (int i = 0; i < RBG_BUILTIN_COUNT; ++i) {
        EpdRect card = rbg_sheet_builtin_rect(i);
        bool active = active_builtin == i;
        ui_fill_round_rect_raw(fb, card, 14, UI_GRAY_WHITE);
        rbg_stroke_rect(fb, card, 14, active ? 3 : 1, active ? UI_GRAY_BLACK : 0x90);
        rbg_draw_builtin_swatch(fb, (EpdRect){card.x + 14, card.y + 13, 60, 88}, i);
        rbg_text_fit(fb, (EpdRect){card.x + 84, card.y + 22, 96, 34}, 22, 25, s_builtin_titles[i],
                     EPD_DRAW_ALIGN_LEFT, false);
        rbg_text_fit(fb, (EpdRect){card.x + 84, card.y + 62, 96, 28}, 16, 18, s_builtin_subs[i],
                     EPD_DRAW_ALIGN_LEFT, false);
        if (active) rbg_draw_checkmark(fb, card.x + card.width - 18, card.y + 18);
    }

    // 自定义图片标题与翻页器。/ Custom images header and pager.
    char custom_hdr[64];
    if (!s_offline && s_count > 0) snprintf(custom_hdr, sizeof(custom_hdr), ui_tr("自定义图片 · %d 张"), s_count);
    else snprintf(custom_hdr, sizeof(custom_hdr), "%s", ui_tr("自定义图片"));
    rbg_text_fit(fb, (EpdRect){36, RBG_SHEET_CUSTOM_Y + 6, 232, 36}, 21, 25, custom_hdr,
                 EPD_DRAW_ALIGN_LEFT, false);

    if (!s_offline) {
        EpdRect scope = rbg_sheet_scope_rect();
        rbg_stroke_rect(fb, scope, 10, s_show_all ? 2 : 1, s_show_all ? UI_GRAY_BLACK : 0x70);
        rbg_text_fit(fb, (EpdRect){scope.x + 8, scope.y + 4, scope.width - 16, scope.height - 8},
                     18, 21, s_show_all ? "全部图片" : "背景目录", EPD_DRAW_ALIGN_CENTER, false);
    }

    if (!s_offline && s_count > 0) {
        int pages = rbg_gallery_pages();
        EpdRect prev = rbg_sheet_prev_rect(), next = rbg_sheet_next_rect();
        rbg_stroke_rect(fb, prev, 10, 1, 0xa0);
        rbg_stroke_rect(fb, next, 10, 1, 0xa0);
        ui_draw_icon(fb, prev.x + prev.width / 2, prev.y + prev.height / 2, 26,
                     UI_ICON_CHEVRON_LEFT, s_page > 0 ? UI_GRAY_BLACK : 0xb0);
        ui_draw_icon(fb, next.x + next.width / 2, next.y + next.height / 2, 26,
                     UI_ICON_CHEVRON_RIGHT, s_page + 1 < pages ? UI_GRAY_BLACK : 0xb0);
        char pager[32];
        snprintf(pager, sizeof(pager), "%d/%d", s_page + 1, pages);
        rbg_text_fit(fb, (EpdRect){510, RBG_SHEET_CUSTOM_Y, 80, 48}, 19, 22, pager,
                     EPD_DRAW_ALIGN_CENTER, false);
    }

    // 提示或操作反馈行。/ Hint or status feedback line.
    if (s_notice[0]) {
        epd_fill_circle(44, RBG_SHEET_NOTICE_Y + 13, 4, UI_GRAY_BLACK, fb);
        rbg_text_fit(fb, (EpdRect){56, RBG_SHEET_NOTICE_Y, 592, 26}, 17, 20, s_notice,
                     EPD_DRAW_ALIGN_LEFT, false);
    } else {
        const char *hint = s_offline ? "请插入 TF 卡以使用自定义图片" :
                           s_count > 0 ? "点选即用 · 轻点上方正文收起" :
                           s_show_all ? "可将 JPG / PNG 放入 TF 卡 pictures 文件夹" :
                                        "将图片放入 pictures/backgrounds，或切全部图片";
        rbg_text_fit(fb, (EpdRect){36, RBG_SHEET_NOTICE_Y, 612, 26}, 17, 20, hint,
                     EPD_DRAW_ALIGN_LEFT, false);
    }

    if (s_offline || s_count <= 0) {
        EpdRect empty = {36, RBG_SHEET_GALLERY_Y + 8, 612, 224};
        ui_fill_round_rect_raw(fb, empty, 18, 0xf0);
        rbg_stroke_rect(fb, empty, 18, 1, 0x90);
        rbg_text_fit(fb, (EpdRect){60, empty.y + 62, 564, 40}, 23, 27,
                     s_offline ? "TF 卡未插入" : "暂无自定义图片", EPD_DRAW_ALIGN_CENTER, false);
        rbg_text_fit(fb, (EpdRect){60, empty.y + 118, 564, 38}, 17, 21,
                     s_offline ? "内置纯白、方格与点阵背景仍可正常使用" :
                     s_show_all ? "请将 JPG / PNG 放入 TF 卡 pictures 文件夹" :
                                  "请放入 pictures/backgrounds，或点击上方切全部图片",
                     EPD_DRAW_ALIGN_CENTER, false);
    } else {
        for (int slot = 0; slot < RBG_GALLERY_SLOTS; ++slot) {
            int index = s_page * RBG_GALLERY_SLOTS + slot;
            if (index >= s_count) break;
            EpdRect card = rbg_sheet_gallery_rect(slot);
            EpdRect thumb = rbg_sheet_thumb_rect(slot);
            bool active = board_sd_path_equal(s_items[index].path, active_path);
            rbg_draw_thumb(fb, thumb, slot);
            rbg_stroke_rect(fb, (EpdRect){thumb.x - 4, thumb.y - 4, thumb.width + 8, thumb.height + 8},
                            6, active ? 3 : 1, active ? UI_GRAY_BLACK : 0x90);
            if (active) rbg_draw_checkmark(fb, thumb.x + thumb.width - 14, thumb.y + 14);
            rbg_text_fit(fb, (EpdRect){card.x + 4, card.y + 260, card.width - 8, 38}, 19, 22,
                         s_items[index].name, EPD_DRAW_ALIGN_CENTER, false);
        }
    }
}

app_redraw_t ui_reader_bg_sheet_tick(bool touched, bool *background_changed) {
    if (background_changed) *background_changed = false;
    if (s_apply_index >= 0) {
        int idx = s_apply_index;
        s_apply_index = -1;
        if (idx < s_count && ui_reader_background_prepare(s_items[idx].path)) {
            if (app_settings_set_book_background_path(s_items[idx].path)) {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("已设为阅读背景"));
                if (background_changed) *background_changed = true;
            } else {
                (void)ui_reader_background_prepare(app_settings_book_background_path());
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("保存失败，请重试"));
            }
        } else {
            // 解码失败恢复原背景缓存，保证上半屏实时书页仍显示原底图。
            // On decode failure restore the previous background cache so the live page stays intact.
            (void)ui_reader_background_prepare(app_settings_book_background_path());
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片无法解码或内存不足，请换一张"));
        }
        return APP_REDRAW_PAGE;
    }
    if (rbg_thumb_tick(touched)) return APP_REDRAW_PAGE;
    return APP_REDRAW_NONE;
}

app_redraw_t ui_reader_bg_sheet_gesture(const ui_gesture_event_t *ev, bool *background_changed) {
    if (background_changed) *background_changed = false;
    if (!ev) return APP_REDRAW_NONE;
    if (!s_offline && s_count > RBG_GALLERY_SLOTS &&
        (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R ||
         ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D) &&
        ev->y0 >= RBG_SHEET_CUSTOM_Y) {
        int delta = (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_U) ? 1 : -1;
        int next = s_page + delta;
        if (next < 0 || next >= rbg_gallery_pages()) return APP_REDRAW_NONE;
        s_page = next;
        s_notice[0] = 0;
        return APP_REDRAW_PAGE;
    }
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;

    for (int i = 0; i < RBG_BUILTIN_COUNT; ++i) {
        if (!ui_rect_hit(rbg_sheet_builtin_rect(i), ev->x0, ev->y0)) continue;
        s_apply_index = -1;
        if (!app_settings_set_book_background_path(s_builtin_paths[i])) {
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("保存失败，请重试"));
            return APP_REDRAW_PAGE;
        }
        static const char *const notices[RBG_BUILTIN_COUNT] = {
            "已切换为纯白", "已切换为方格", "已切换为点阵",
        };
        snprintf(s_notice, sizeof(s_notice), "%s", ui_tr(notices[i]));
        if (background_changed) *background_changed = true;
        return APP_REDRAW_PAGE;
    }

    if (!s_offline && ui_rect_hit(rbg_sheet_scope_rect(), ev->x0, ev->y0)) {
        s_show_all = !s_show_all;
        rbg_thumbs_release();
        s_apply_index = -1;
        s_notice[0] = 0;
        if (!rbg_scan_active() && !s_offline) {
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("图片列表未完整读取"));
        }
        rbg_locate_active_page();
        return APP_REDRAW_PAGE;
    }

    if (!s_offline && s_count > 0) {
        if (ui_rect_hit(rbg_sheet_prev_rect(), ev->x0, ev->y0) && s_page > 0) {
            --s_page;
            s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(rbg_sheet_next_rect(), ev->x0, ev->y0) && s_page + 1 < rbg_gallery_pages()) {
            ++s_page;
            s_notice[0] = 0;
            return APP_REDRAW_PAGE;
        }
        for (int slot = 0; slot < RBG_GALLERY_SLOTS; ++slot) {
            if (!ui_rect_hit(rbg_sheet_gallery_rect(slot), ev->x0, ev->y0)) continue;
            int index = s_page * RBG_GALLERY_SLOTS + slot;
            if (index < 0 || index >= s_count) return APP_REDRAW_NONE;
            if (board_sd_path_equal(app_settings_book_background_path(), s_items[index].path)) {
                snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("当前已使用此背景"));
                return APP_REDRAW_PAGE;
            }
            s_apply_index = index;
            snprintf(s_notice, sizeof(s_notice), "%s", ui_tr("正在应用…"));
            return APP_REDRAW_PAGE;
        }
    }
    return APP_REDRAW_NONE;
}

app_horizontal_zone_t ui_reader_bg_sheet_zone(int x, int y) {
    (void)x;
    if (!s_offline && s_count > RBG_GALLERY_SLOTS && y >= RBG_SHEET_CUSTOM_Y) return APP_HORIZONTAL_LOCAL;
    return APP_HORIZONTAL_BLOCK;
}
