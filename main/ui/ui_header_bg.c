/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：四个主页面共用的顶部二十四节气主题背景缓存与前景护边合成实现。
 * English: Shared 24-solar-term header background cache and foreground-halo compositor implementation.
 */
#include "ui_header_bg.h"
#include "ui_image_dither.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifndef UI_HEADER_BG_HOST_ONLY
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "image_decode.h"
#include "theme_bg_service.h"
#include "ui_kit.h"
#endif

#define PACKED_ROW_BYTES (UI_HEADER_BG_WIDTH / 2)
#define PACKED_BYTES (PACKED_ROW_BYTES * UI_HEADER_BG_HEIGHT)
#define WORK_PLANE_BYTES (UI_HEADER_BG_WIDTH * UI_HEADER_BG_ACTIVE_HEIGHT)
#define REGION_BIT_BYTES ((WORK_PLANE_BYTES + 7) / 8)

static inline uint8_t packed_get(const uint8_t *buf, int stride, int x, int y) {
    uint8_t b = buf[y * stride + (x >> 1)];
    return (x & 1) ? (uint8_t)(b & 0x0Fu) : (uint8_t)(b >> 4);
}

// 护圈的输入只有 0/255；逐行取相邻值的 OR 等价于半径 1 的二值膨胀。
// Halo inputs are 0/255; OR over neighbors is equivalent to radius-one binary dilation.
static void dilate_h(const uint8_t *src, uint8_t *dst, int w, int h) {
    for (int y = 0; y < h; ++y, src += w, dst += w) {
        if (w == 1) {
            dst[0] = src[0];
            continue;
        }
        dst[0] = src[0] | src[1];
        for (int x = 1; x < w - 1; ++x) dst[x] = src[x - 1] | src[x] | src[x + 1];
        dst[w - 1] = src[w - 2] | src[w - 1];
    }
}

static const uint8_t blank_mask_row[UI_HEADER_BG_WIDTH] = {0};

static void dilate_v(const uint8_t *src, uint8_t *dst, int w, int h) {
    for (int y = 0; y < h; ++y, src += w, dst += w) {
        const uint8_t *above = y > 0 ? src - w : blank_mask_row;
        const uint8_t *below = y + 1 < h ? src + w : blank_mask_row;
        for (int x = 0; x < w; ++x) dst[x] = above[x] | src[x] | below[x];
    }
}

static void box_blur_h(const uint8_t *src, uint8_t *dst, int w, int h) {
    for (int y = 0; y < h; ++y, src += w, dst += w) {
        int sum = src[0];
        if (w > 1) sum += src[1];
        if (w > 2) sum += src[2];
        for (int x = 0; x < w; ++x) {
            dst[x] = (uint8_t)((sum + 2) / 5);
            if (x >= 2) sum -= src[x - 2];
            if (x + 3 < w) sum += src[x + 3];
        }
    }
}

static void box_blur_v(const uint8_t *src, uint8_t *dst, int w, int h) {
    // 逐行访问 PSRAM，裁剪区域外仍按零样本参与原来的五点平均。
    // Walk PSRAM by row; samples outside the crop remain zero in the original five-tap average.
    for (int y = 0; y < h; ++y, src += w, dst += w) {
        const uint8_t *a = y >= 2 ? src - 2 * w : blank_mask_row;
        const uint8_t *b = y >= 1 ? src - w : blank_mask_row;
        const uint8_t *d = y + 1 < h ? src + w : blank_mask_row;
        const uint8_t *e = y + 2 < h ? src + 2 * w : blank_mask_row;
        for (int x = 0; x < w; ++x) dst[x] = (uint8_t)((a[x] + b[x] + src[x] + d[x] + e[x] + 2) / 5);
    }
}

static bool clip_area(EpdRect area, int max_w, int max_h, int *x0, int *y0, int *w, int *h) {
    int left = area.x < 0 ? 0 : area.x;
    int top = area.y < 0 ? 0 : area.y;
    int right = area.x + area.width;
    int bottom = area.y + area.height;
    if (right > max_w) right = max_w;
    if (bottom > max_h) bottom = max_h;
    if (right <= left || bottom <= top) return false;
    *x0 = left;
    *y0 = top;
    *w = right - left;
    *h = bottom - top;
    return true;
}

static void mark_extra_protection(uint8_t *seed, int x0, int y0, int w, int h,
                                  const ui_header_bg_protect_t *protect) {
    if (!protect) return;
    if (protect->has_circle && protect->circle_r > 0) {
        int r2 = protect->circle_r * protect->circle_r;
        int min_y = protect->circle_cy - protect->circle_r;
        int max_y = protect->circle_cy + protect->circle_r;
        int min_x = protect->circle_cx - protect->circle_r;
        int max_x = protect->circle_cx + protect->circle_r;
        if (min_y < y0) min_y = y0;
        if (max_y >= y0 + h) max_y = y0 + h - 1;
        if (min_x < x0) min_x = x0;
        if (max_x >= x0 + w) max_x = x0 + w - 1;
        for (int y = min_y; y <= max_y; ++y) {
            int dy = y - protect->circle_cy;
            int dy2 = dy * dy;
            uint8_t *row = seed + (y - y0) * w;
            for (int x = min_x; x <= max_x; ++x) {
                int dx = x - protect->circle_cx;
                if (dx * dx + dy2 < r2) row[x - x0] = 255u;
            }
        }
    }
    unsigned nrects = protect->rect_count;
    if (nrects > UI_HEADER_BG_MAX_RECTS) nrects = UI_HEADER_BG_MAX_RECTS;
    for (unsigned i = 0; i < nrects; ++i) {
        int rx0, ry0, rw, rh;
        if (!clip_area(protect->rects[i], x0 + w, y0 + h, &rx0, &ry0, &rw, &rh)) continue;
        if (rx0 < x0) { rw -= (x0 - rx0); rx0 = x0; }
        if (ry0 < y0) { rh -= (y0 - ry0); ry0 = y0; }
        if (rw <= 0 || rh <= 0) continue;
        for (int y = ry0; y < ry0 + rh; ++y) {
            memset(seed + (y - y0) * w + (rx0 - x0), 255, (size_t)rw);
        }
    }
}

static void compute_halo(uint8_t *work_a, uint8_t *work_b, uint8_t *region_bits, int w, int h) {
    // 1. 3x3 膨胀得到贴边护圈 region 并记录到位图。/ 3x3 dilation for tight foreground guard region.
    dilate_h(work_a, work_b, w, h);
    dilate_v(work_b, work_a, w, h);

    size_t count = (size_t)w * (size_t)h;
    // 每组直接写一次，尾组不越过工作缓冲。/ Write each mask byte once without reading beyond the final group.
    size_t i = 0;
    for (; i + 8 <= count; i += 8) {
        const uint8_t *p = work_a + i;
        region_bits[i >> 3] = (uint8_t)((p[0] & 1u) | ((p[1] & 1u) << 1) |
            ((p[2] & 1u) << 2) | ((p[3] & 1u) << 3) | ((p[4] & 1u) << 4) |
            ((p[5] & 1u) << 5) | ((p[6] & 1u) << 6) | (p[7] & 128u));
    }
    if (i < count) {
        uint8_t tail = 0;
        for (size_t j = i; j < count; ++j) tail |= (uint8_t)((work_a[j] & 1u) << (j - i));
        region_bits[i >> 3] = tail;
    }

    // 2. 适度外扩 1px + 两次盒式模糊（r=2,2，总护边半径约 6px）：保证深色底图上前景字依然清晰，
    // 同时避免旧版 12px 宽白雾把文字旁边的细笔（如 100% 旁的蜻蜓、进度条旁的荷叶）冲淡抹白。
    // Modest 1px extra dilation + two separable box blurs (r=2,2; ~6px total radius): keeps foreground text
    // sharp over dark scenes without the old 12px white fog washing out nearby fine ink details.
    dilate_h(work_a, work_b, w, h);
    dilate_v(work_b, work_a, w, h);
    box_blur_h(work_a, work_b, w, h);
    box_blur_v(work_b, work_a, w, h);
    box_blur_h(work_a, work_b, w, h);
    box_blur_v(work_b, work_a, w, h);
}

void ui_header_bg_pack_gray8(const uint8_t *gray, int width, int height, uint8_t *packed) {
    if (!gray || !packed || width <= 0 || height <= 0) return;
    int stride = (width + 1) / 2;
    for (int y = 0; y < height; ++y) {
        uint8_t *dst = packed + (size_t)y * (size_t)stride;
        if (y >= UI_HEADER_BG_ACTIVE_HEIGHT) {
            memset(dst, 0xFF, (size_t)stride);
            continue;
        }
        const uint8_t *src = gray + (size_t)y * (size_t)width;
        for (int x = 0; x < width; x += 2) {
            // 与锁屏/关机壁纸一致：先经 E0470 浅灰层次补偿曲线再做 4x4 有序抖动，避免实屏浅灰发淡。
            // Match standby/shutdown wallpaper calibration: apply E0470 tone curve + 4x4 Bayer dither before 4-bit packing.
            uint8_t hi = (uint8_t)(ui_image_dither_gray(ui_image_wallpaper_tone(src[x]), x, y) >> 4);
            uint8_t lo = x + 1 < width
                             ? (uint8_t)(ui_image_dither_gray(ui_image_wallpaper_tone(src[x + 1]), x + 1, y) >> 4)
                             : 15u;
            dst[x >> 1] = (uint8_t)((hi << 4) | lo);
        }
    }
}

static uint16_t row_fade_strength(int py, int fade_bottom_y, int fade_px) {
    if (fade_px <= 0 || fade_bottom_y <= 0) return 256u;
    int start_y = fade_bottom_y - fade_px;
    if (py < start_y) return 256u;
    if (py >= fade_bottom_y) return 0u;
    double t = (double)(py - start_y) / (double)fade_px;
    double c = 0.5 * (1.0 + cos(M_PI * t));
    if (fade_px >= 48) c = pow(c, 1.25);
    int s = (int)(c * 256.0 + 0.5);
    if (s < 0) s = 0;
    if (s > 256) s = 256;
    return (uint16_t)s;
}

static inline uint8_t apply_fade_nib(uint8_t bg_nib, uint16_t strength, int px, int py) {
    if (bg_nib >= 15u || strength == 0u) return 15u;
    if (strength >= 256u) return bg_nib;
    static const uint8_t bayer4[4][4] = {
        { 0,  8,  2, 10},
        {12,  4, 14,  6},
        { 3, 11,  1,  9},
        {15,  7, 13,  5},
    };
    unsigned ink = 15u - bg_nib;
    unsigned scaled = ink * (unsigned)strength;
    // 尾部极淡处锁白，避免底缘零星散点。/ Lock tail mist to paper white to prevent isolated bottom dots.
    if (scaled < 48u) return 15u;
    unsigned thr = (unsigned)bayer4[py & 3][px & 3] * 16u + 8u;
    unsigned faded_ink = (scaled + thr) >> 8;
    if (faded_ink > ink) faded_ink = ink;
    return (uint8_t)(15u - faded_ink);
}

typedef struct {
    int origin, dx, dy;
    unsigned nibble_xor;
} header_fb_layout_t;

static void composite_fade(uint8_t *fb, int width, int height, header_fb_layout_t layout,
                           const uint8_t *bg_packed, EpdRect area, const ui_header_bg_protect_t *protect,
                           int fade_bottom_y, int fade_px,
                           uint8_t *work_a, uint8_t *work_b, uint8_t *region_bits) {
    if (!fb || !bg_packed || !work_a || !work_b || !region_bits || width <= 0 || height <= 0) return;
    int limit_w = width < UI_HEADER_BG_WIDTH ? width : UI_HEADER_BG_WIDTH;
    int limit_h = height < UI_HEADER_BG_ACTIVE_HEIGHT ? height : UI_HEADER_BG_ACTIVE_HEIGHT;
    if (fade_bottom_y > 0 && fade_bottom_y < limit_h) limit_h = fade_bottom_y;
    int x0, y0, w, h;
    if (!clip_area(area, limit_w, limit_h, &x0, &y0, &w, &h)) return;

    const int origin = layout.origin + x0 * layout.dx + y0 * layout.dy;
    for (int y = 0; y < h; ++y) {
        uint8_t *row = work_a + y * w;
        int pixel = origin + y * layout.dy;
        for (int x = 0; x < w; ++x, pixel += layout.dx) {
            unsigned shift = (((unsigned)pixel & 1u) ^ layout.nibble_xor) * 4u;
            row[x] = ((fb[pixel >> 1] >> shift) & 15u) == 15u ? 0u : 255u;
        }
    }
    mark_extra_protection(work_a, x0, y0, w, h, protect);
    compute_halo(work_a, work_b, region_bits, w, h);

    for (int y = 0; y < h; ++y) {
        int py = y0 + y;
        uint16_t strength = row_fade_strength(py, fade_bottom_y, fade_px);
        if (strength == 0u) continue;
        const uint8_t *bg_row = bg_packed + py * PACKED_ROW_BYTES;
        uint8_t fade[4][16];
        if (strength < 256u) {
            for (int phase = 0; phase < 4; ++phase)
                for (unsigned nib = 0; nib < 16; ++nib)
                    fade[phase][nib] = apply_fade_nib((uint8_t)nib, strength, phase, py);
        }
        size_t idx = (size_t)y * (size_t)w;
        int pixel = origin + y * layout.dy;
        for (int px = x0; px < x0 + w; ++px, ++idx, pixel += layout.dx) {
            if (region_bits[idx >> 3] & (uint8_t)(1u << (idx & 7u))) continue;
            uint8_t bg = packed_get(bg_row, PACKED_ROW_BYTES, px, 0);
            if (strength < 256u) bg = fade[px & 3][bg];
            if (bg == 15u) continue;
            unsigned ink = ((15u - bg) * (255u - work_a[idx]) + 127u) / 255u;
            // 护圈包含全部非白前景，剩余像素原为 15，清位即得到 15 - ink。
            // All nonwhite foreground is guarded, so clearing bits on paper white yields 15 - ink.
            unsigned shift = (((unsigned)pixel & 1u) ^ layout.nibble_xor) * 4u;
            fb[pixel >> 1] &= (uint8_t)~(ink << shift);
        }
    }
}

void ui_header_bg_composite_packed_fade(
    uint8_t *fg_packed, int width, int height, const uint8_t *bg_packed,
    EpdRect area, const ui_header_bg_protect_t *protect, int fade_bottom_y, int fade_px,
    uint8_t *work_a, uint8_t *work_b, uint8_t *region_bits
) {
    header_fb_layout_t layout = {.dx = 1, .dy = width + (width & 1), .nibble_xor = 1};
    composite_fade(fg_packed, width, height, layout, bg_packed, area, protect,
                   fade_bottom_y, fade_px, work_a, work_b, region_bits);
}

void ui_header_bg_composite_epd_fade(
    uint8_t *fb, int pw, int ph, enum EpdRotation rotation, const uint8_t *bg_packed,
    EpdRect area, const ui_header_bg_protect_t *protect, int fade_bottom_y, int fade_px,
    uint8_t *work_a, uint8_t *work_b, uint8_t *region_bits
) {
    if (pw <= 0 || ph <= 0 || (pw & 1)) return;
    // 面板每字节先低后高；只在区域入口解析旋转，不逐像素查询面板。
    // EPD packs even pixels in the low nibble; resolve rotation once for the whole region.
    header_fb_layout_t layout = {.dx = 1, .dy = pw};
    int width = pw, height = ph;
    switch (rotation) {
        case EPD_ROT_PORTRAIT:
            layout = (header_fb_layout_t){.origin = pw - 1, .dx = pw, .dy = -1};
            width = ph; height = pw;
            break;
        case EPD_ROT_INVERTED_LANDSCAPE:
            layout = (header_fb_layout_t){.origin = pw * ph - 1, .dx = -1, .dy = -pw};
            break;
        case EPD_ROT_INVERTED_PORTRAIT:
            layout = (header_fb_layout_t){.origin = pw * (ph - 1), .dx = -pw, .dy = 1};
            width = ph; height = pw;
            break;
        case EPD_ROT_LANDSCAPE:
        default:
            break;
    }
    composite_fade(fb, width, height, layout, bg_packed, area, protect,
                   fade_bottom_y, fade_px, work_a, work_b, region_bits);
}

void ui_header_bg_composite_packed(
    uint8_t *fg_packed,
    int width,
    int height,
    const uint8_t *bg_packed,
    EpdRect area,
    const ui_header_bg_protect_t *protect,
    uint8_t *work_a,
    uint8_t *work_b,
    uint8_t *region_bits
) {
    ui_header_bg_composite_packed_fade(fg_packed, width, height, bg_packed, area, protect, 0, 0,
                                       work_a, work_b, region_bits);
}

#ifndef UI_HEADER_BG_HOST_ONLY

static uint8_t *s_pixels;
static uint8_t *s_work_a;
static uint8_t *s_work_b;
static uint8_t *s_region_bits;
static int s_loaded_term = -1;
static char s_loaded_path[160];
static uint32_t s_loaded_gen;
static int s_last_calendar_term = -2;
static int32_t s_last_local_day = -2;
static uint32_t s_last_poll_gen;

static void free_buffers(void) {
    free(s_pixels);
    free(s_work_a);
    free(s_work_b);
    free(s_region_bits);
    s_pixels = NULL;
    s_work_a = NULL;
    s_work_b = NULL;
    s_region_bits = NULL;
    s_loaded_term = -1;
    s_loaded_path[0] = '\0';
}

void ui_header_bg_release(void) {
    free_buffers();
    s_loaded_gen = 0;
}

bool ui_header_bg_active(void) {
    return s_pixels != NULL && s_work_a != NULL && s_work_b != NULL &&
           s_region_bits != NULL && s_loaded_path[0] != '\0';
}

int ui_header_bg_loaded_term(void) {
    return ui_header_bg_active() ? s_loaded_term : -1;
}

void ui_header_bg_sync(void) {
    // 顶栏自定义图片功能已退役：始终释放缓冲，保持顶栏空白。
    // Custom header artwork is retired: always release buffers so the header stays blank.
    free_buffers();
    s_last_poll_gen = theme_bg_asset_generation();
    s_last_calendar_term = theme_bg_current_calendar_term();
    s_last_local_day = theme_bg_current_local_day();
}

bool ui_header_bg_poll(void) {
    uint32_t gen = theme_bg_asset_generation();
    int cal_term = theme_bg_current_calendar_term();
    int32_t local_day = theme_bg_current_local_day();
    if (gen == s_last_poll_gen && cal_term == s_last_calendar_term && local_day == s_last_local_day) return false;
    char prev_path[160];
    memcpy(prev_path, s_loaded_path, sizeof(prev_path));
    bool prev_active = ui_header_bg_active();
    uint32_t prev_gen = s_loaded_gen;
    ui_header_bg_sync();
    return prev_active != ui_header_bg_active() ||
           strcmp(prev_path, s_loaded_path) != 0 ||
           (ui_header_bg_active() && prev_gen != s_loaded_gen);
}

void ui_header_bg_apply_fade(uint8_t *fb, EpdRect area, const ui_header_bg_protect_t *protect,
                             int fade_bottom_y, int fade_px) {
    if (!fb || !ui_header_bg_active()) return;
    ui_header_bg_composite_epd_fade(fb, epd_width(), epd_height(), epd_get_rotation(), s_pixels, area, protect,
                                    fade_bottom_y, fade_px, s_work_a, s_work_b, s_region_bits);
}

void ui_header_bg_apply(uint8_t *fb, EpdRect area, const ui_header_bg_protect_t *protect) {
    ui_header_bg_apply_fade(fb, area, protect, 0, 0);
}

static bool point_in_rounded_rect(int dx, int dy, int w, int h, int r) {
    if (r <= 0) return true;
    int cx = -1, cy = -1;
    if (dx < r) cx = r;
    else if (dx >= w - r) cx = w - 1 - r;
    if (dy < r) cy = r;
    else if (dy >= h - r) cy = h - 1 - r;
    if (cx < 0 || cy < 0) return true;
    int ox = dx - cx, oy = dy - cy;
    return ox * ox + oy * oy <= r * r;
}

bool ui_header_bg_draw_preview(uint8_t *fb, EpdRect dest, int radius, int fade_px) {
    if (!fb || !ui_header_bg_active() || dest.width <= 0 || dest.height <= 0) return false;
    if (radius * 2 > dest.width) radius = dest.width / 2;
    if (radius * 2 > dest.height) radius = dest.height / 2;
    for (int dy = 0; dy < dest.height; ++dy) {
        int py = dest.y + dy;
        if (py < 0 || py >= UI_LOCK_HEIGHT) continue;
        int sy0 = (dy * UI_HEADER_BG_HEIGHT) / dest.height;
        int sy1 = sy0 + 1 < UI_HEADER_BG_HEIGHT ? sy0 + 1 : sy0;
        uint16_t strength = row_fade_strength(dy, dest.height, fade_px);
        for (int dx = 0; dx < dest.width; ++dx) {
            if (!point_in_rounded_rect(dx, dy, dest.width, dest.height, radius)) continue;
            int px = dest.x + dx;
            if (px < 0 || px >= UI_LOCK_WIDTH) continue;
            int sx0 = (dx * UI_HEADER_BG_WIDTH) / dest.width;
            int sx1 = sx0 + 1 < UI_HEADER_BG_WIDTH ? sx0 + 1 : sx0;
            unsigned avg = (unsigned)packed_get(s_pixels, PACKED_ROW_BYTES, sx0, sy0) +
                           (unsigned)packed_get(s_pixels, PACKED_ROW_BYTES, sx1, sy0) +
                           (unsigned)packed_get(s_pixels, PACKED_ROW_BYTES, sx0, sy1) +
                           (unsigned)packed_get(s_pixels, PACKED_ROW_BYTES, sx1, sy1);
            uint8_t nib = apply_fade_nib((uint8_t)((avg + 2u) >> 2), strength, px, py);
            epd_draw_pixel(px, py, (uint8_t)(nib * 17u), fb);
        }
    }
    return true;
}

#endif
