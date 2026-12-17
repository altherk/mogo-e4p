#!/usr/bin/env python3
"""中文：二十四节气主题背景的离线节气日历、配置/清单解析、PNG校验与前景护边合成宿主回归。
English: Host regression for 24-solar-term calendar lookup, theme-bg model/manifest/PNG validation, and header halo compositing.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

UNIT = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "calendar.h"
#include "theme_bg_model.h"
#include "ui_header_bg.h"

static uint8_t packed_get(const uint8_t *buf, int stride, int x, int y) {
    uint8_t b = buf[y * stride + (x >> 1)];
    return (x & 1) ? (uint8_t)(b & 0x0Fu) : (uint8_t)(b >> 4);
}
static void packed_set(uint8_t *buf, int stride, int x, int y, uint8_t nib) {
    uint8_t *p = &buf[y * stride + (x >> 1)];
    if (x & 1) *p = (uint8_t)((*p & 0xF0u) | (nib & 0x0Fu));
    else *p = (uint8_t)((*p & 0x0Fu) | ((nib & 0x0Fu) << 4));
}

static void test_solar_term_calendar(void) {
    // 2026 关键边界验证：元旦=冬至(21)，2月3日=大寒(23)，2月4日=立春(0)，11月28日=小雪(19)
    assert(calendar_solar_term_for_date(2026, 1, 1) == 21);
    assert(calendar_solar_term_for_date(2026, 1, 4) == 21);
    assert(calendar_solar_term_for_date(2026, 1, 5) == 22); // 小寒
    assert(calendar_solar_term_for_date(2026, 1, 20) == 23); // 大寒
    assert(calendar_solar_term_for_date(2026, 2, 3) == 23);
    assert(calendar_solar_term_for_date(2026, 2, 4) == 0);  // 立春
    assert(calendar_solar_term_for_date(2026, 2, 18) == 1); // 雨水
    assert(calendar_solar_term_for_date(2026, 3, 20) == 3); // 春分
    assert(calendar_solar_term_for_date(2026, 6, 21) == 9); // 夏至
    assert(calendar_solar_term_for_date(2026, 9, 23) == 15); // 秋分
    assert(calendar_solar_term_for_date(2026, 11, 28) == 19); // 小雪
    assert(calendar_solar_term_for_date(2026, 12, 22) == 21); // 冬至

    // 确认整年遍历准确命中全部 24 个节气
    uint32_t seen = 0;
    static const int mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    for (int m = 1; m <= 12; ++m) {
        for (int d = 1; d <= mdays[m - 1]; ++d) {
            int t = calendar_solar_term_for_date(2026, m, d);
            assert(t >= 0 && t < 24);
            seen |= (1u << t);
        }
    }
    assert(seen == ((1u << 24) - 1u));

    // 非法日期和未校准时间返回 -1
    assert(calendar_solar_term_for_date(1999, 12, 31) == -1);
    assert(calendar_solar_term_for_date(2100, 1, 1) == -1);
    assert(calendar_solar_term_for_date(2026, 2, 29) == -1);
    assert(calendar_solar_term_from_utc(0) == -1);
    assert(calendar_solar_term_from_utc(INT64_C(1704067199000)) == -1);
    // 2026-02-04 00:00:00 +08:00 = 2026-02-03 16:00:00 UTC = 1770134400s
    assert(calendar_solar_term_from_utc(INT64_C(1770134400000)) == 0);
}

static void test_model_and_manifest(void) {
    for (uint8_t i = 0; i < THEME_BG_TERM_COUNT; ++i) {
        const theme_bg_term_info_t *info = theme_bg_term_at(i);
        assert(info && info->index == i && info->key[0] && info->name[0]);
        assert(theme_bg_term_find_key(info->key) == (int)i);
    }
    assert(theme_bg_term_at(24) == NULL);
    assert(theme_bg_term_find_key("unknown") == -1);

    // 配置编解码与边界
    for (int m = 0; m <= 2; ++m) {
        for (uint8_t t = 0; t < 24; ++t) {
            uint8_t raw = theme_bg_config_encode((theme_bg_mode_t)m, t);
            assert(theme_bg_config_valid(raw));
            theme_bg_mode_t dm; uint8_t dt;
            theme_bg_config_decode(raw, &dm, &dt);
            assert(dm == (theme_bg_mode_t)m && dt == t);
        }
    }
    assert(!theme_bg_config_valid((3u << 5) | 0u));
    assert(!theme_bg_config_valid((0u << 5) | 24u));

    // 自动轮转（含部分安装回溯）与固定自定义模式
    uint32_t four = (1u << 0) | (1u << 13) | (1u << 15) | (1u << 20); // 立春/处暑/秋分/大雪
    assert(theme_bg_resolve_term(THEME_BG_MODE_OFF, 0, 0, four) == -1);
    assert(theme_bg_resolve_term(THEME_BG_MODE_AUTO, 0, 0, four) == 0);
    assert(theme_bg_resolve_term(THEME_BG_MODE_AUTO, 0, 5, four) == 0);   // 谷雨回溯至立春
    assert(theme_bg_resolve_term(THEME_BG_MODE_AUTO, 0, 14, four) == 13); // 白露回溯至处暑
    assert(theme_bg_resolve_term(THEME_BG_MODE_AUTO, 0, 23, four) == 20); // 大寒回溯至大雪
    // 跨年回溯：仅安装大雪(20)，在立春(0)时回溯至大雪(20)
    assert(theme_bg_resolve_term(THEME_BG_MODE_AUTO, 0, 0, (1u << 20)) == 20);
    assert(theme_bg_resolve_term(THEME_BG_MODE_AUTO, 0, -1, four) == -1);
    assert(theme_bg_resolve_term(THEME_BG_MODE_AUTO, 0, 0, 0) == -1);
    // 固定模式不受当前节气影响
    assert(theme_bg_resolve_term(THEME_BG_MODE_FIXED, 15, -1, four) == 15);
    assert(theme_bg_resolve_term(THEME_BG_MODE_FIXED, 15, 0, four) == 15);
    assert(theme_bg_resolve_term(THEME_BG_MODE_FIXED, 1, 0, four) == -1);

    // 清单解析与安全拒绝
    const char *good_json =
        "{\"code\":\"solar_terms\",\"name\":\"二十四节气\",\"enabled\":true,\"revision\":7,"
        "\"width\":684,\"height\":200,\"totalCount\":24,\"uploadedCount\":2,\"items\":["
        "{\"key\":\"lichun\",\"order\":1,\"name\":\"立春\","
        "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\","
        "\"sizeBytes\":24512,"
        "\"url\":\"/api/v2/components/theme-backgrounds/solar_terms/items/lichun/image?v=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"},"
        "{\"key\":\"daxue\",\"order\":21,\"name\":\"大雪\","
        "\"sha256\":\"fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210\","
        "\"sizeBytes\":26100,"
        "\"url\":\"/api/v2/components/theme-backgrounds/solar_terms/items/daxue/image?v=fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210\"}"
        "]}";
    theme_bg_manifest_t m;
    assert(theme_bg_manifest_parse(good_json, strlen(good_json), &m));
    assert(m.enabled && m.revision == 7 && m.item_count == 2);
    assert(m.items[0].term_index == 0 && m.items[0].size_bytes == 24512);
    assert(m.items[1].term_index == 20 && m.items[1].size_bytes == 26100);

    const char *bad_url =
        "{\"code\":\"solar_terms\",\"enabled\":true,\"revision\":1,\"width\":684,\"height\":200,\"items\":["
        "{\"key\":\"lichun\",\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\","
        "\"sizeBytes\":24512,\"url\":\"https://evil.example/lichun.png\"}]}";
    assert(!theme_bg_manifest_parse(bad_url, strlen(bad_url), &m));

    const char *bad_traverse =
        "{\"code\":\"solar_terms\",\"enabled\":true,\"revision\":1,\"width\":684,\"height\":200,\"items\":["
        "{\"key\":\"lichun\",\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\","
        "\"sizeBytes\":24512,\"url\":\"/api/v2/components/theme-backgrounds/../secret\"}]}";
    assert(!theme_bg_manifest_parse(bad_traverse, strlen(bad_traverse), &m));

    // PNG 文件头校验
    uint8_t png[33] = {
        0x89,'P','N','G',0x0D,0x0A,0x1A,0x0A,
        0,0,0,13,'I','H','D','R',
        0,0,2,0xAC, // 684
        0,0,0,0xC8, // 200
        4, 0, 0, 0, 0,
        0,0,0,0
    };
    assert(theme_bg_png_header_valid(png, sizeof(png)));
    png[24] = 8; assert(theme_bg_png_header_valid(png, sizeof(png)));
    png[25] = 2; assert(!theme_bg_png_header_valid(png, sizeof(png))); // RGB 拒绝
    png[25] = 0; png[23] = 240; assert(!theme_bg_png_header_valid(png, sizeof(png))); // 旧高度 240 拒绝
    png[23] = 168; assert(!theme_bg_png_header_valid(png, sizeof(png))); // 旧高度 168 拒绝

    uint8_t digest[32];
    for (unsigned i = 0; i < 32; ++i) digest[i] = (uint8_t)i;
    char hex[65];
    theme_bg_sha256_hex(digest, hex);
    assert(strncmp(hex, "0001020304050607", 16) == 0 && strlen(hex) == 64);

    // 多主题目录解析与通用每日轮换解析
    assert(theme_bg_identifier_valid("city_architecture"));
    assert(!theme_bg_identifier_valid("../evil"));
    assert(!theme_bg_identifier_valid("UPPER"));
    const char *cat_json =
        "{\"packs\":["
        "{\"code\":\"solar_terms\",\"name\":\"二十四节气\",\"description\":\"传统水墨\","
        "\"rotationMode\":\"solar_term\",\"sortOrder\":10,\"enabled\":true,\"revision\":98,"
        "\"width\":684,\"height\":200,\"totalCount\":24,\"uploadedCount\":24},"
        "{\"code\":\"cities\",\"name\":\"城市建筑\",\"description\":\"天际线剪影\","
        "\"rotationMode\":\"daily\",\"sortOrder\":20,\"enabled\":true,\"revision\":3,"
        "\"width\":684,\"height\":200,\"totalCount\":12,\"uploadedCount\":4}"
        "]}";
    theme_bg_catalog_t cat;
    assert(theme_bg_catalog_parse(cat_json, strlen(cat_json), &cat));
    assert(cat.pack_count == 2);
    assert(strcmp(cat.packs[0].code, "solar_terms") == 0 && cat.packs[0].rotation == THEME_BG_ROTATION_SOLAR_TERM);
    assert(strcmp(cat.packs[1].code, "cities") == 0 && cat.packs[1].rotation == THEME_BG_ROTATION_DAILY);
    assert(cat.packs[1].total_count == 12 && cat.packs[1].uploaded_count == 4);

    const char *city_man_json =
        "{\"code\":\"cities\",\"name\":\"城市建筑\",\"description\":\"天际线\",\"rotationMode\":\"daily\","
        "\"enabled\":true,\"revision\":3,\"width\":684,\"height\":200,\"totalCount\":2,\"uploadedCount\":2,\"items\":["
        "{\"key\":\"shanghai_bund\",\"order\":1,\"name\":\"上海 · 外滩\",\"subtitle\":\"黄浦江天际线\","
        "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\","
        "\"sizeBytes\":31200,\"url\":\"/api/v2/components/theme-backgrounds/cities/items/shanghai_bund/image?v=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"},"
        "{\"key\":\"beijing_cbd\",\"order\":2,\"name\":\"北京 · 国贸\",\"subtitle\":\"CBD 群楼\","
        "\"sha256\":\"fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210\","
        "\"sizeBytes\":29800,\"url\":\"/api/v2/components/theme-backgrounds/cities/items/beijing_cbd/image?v=fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210\"}"
        "]}";
    theme_bg_pack_manifest_t cman;
    assert(theme_bg_pack_manifest_parse(city_man_json, strlen(city_man_json), "cities", &cman));
    assert(cman.rotation == THEME_BG_ROTATION_DAILY && cman.item_count == 2);
    assert(strcmp(cman.items[0].subtitle, "黄浦江天际线") == 0);
    assert(!theme_bg_pack_manifest_parse(city_man_json, strlen(city_man_json), "other_pack", &cman));

    theme_bg_item_view_t city_views[3] = {
        { .key = "shanghai_bund", .name = "上海 · 外滩", .installed = false },
        { .key = "beijing_cbd",   .name = "北京 · 国贸", .installed = true },
        { .key = "hk_victoria",   .name = "香港 · 维港", .installed = true },
    };
    assert(theme_bg_resolve_pack_item(THEME_BG_MODE_OFF, THEME_BG_ROTATION_DAILY, "", 0, 100, city_views, 3) == -1);
    assert(theme_bg_resolve_pack_item(THEME_BG_MODE_AUTO, THEME_BG_ROTATION_DAILY, "", 0, -1, city_views, 3) == 1);
    assert(theme_bg_resolve_pack_item(THEME_BG_MODE_AUTO, THEME_BG_ROTATION_DAILY, "", 0, 100, city_views, 3) == 1);
    assert(theme_bg_resolve_pack_item(THEME_BG_MODE_AUTO, THEME_BG_ROTATION_DAILY, "", 0, 101, city_views, 3) == 2);
    assert(theme_bg_resolve_pack_item(THEME_BG_MODE_FIXED, THEME_BG_ROTATION_DAILY, "hk_victoria", 0, 100, city_views, 3) == 2);
    assert(theme_bg_resolve_pack_item(THEME_BG_MODE_FIXED, THEME_BG_ROTATION_DAILY, "shanghai_bund", 0, 100, city_views, 3) == -1);
}

static void test_header_compositor(void) {
    const int W = UI_HEADER_BG_WIDTH, H = UI_HEADER_BG_HEIGHT, stride = W / 2;
    uint8_t *fg = malloc((size_t)stride * H);
    uint8_t *bg = malloc((size_t)stride * H);
    uint8_t *work_a = malloc((size_t)W * UI_HEADER_BG_ACTIVE_HEIGHT);
    uint8_t *work_b = malloc((size_t)W * UI_HEADER_BG_ACTIVE_HEIGHT);
    uint8_t *bits = malloc(((size_t)W * UI_HEADER_BG_ACTIVE_HEIGHT + 7u) / 8u);
    assert(fg && bg && work_a && work_b && bits);

    memset(fg, 0xFF, (size_t)stride * H);
    // 背景设为均匀中灰 nibble=6，底缘 8 行（232..239）仍设成暗灰以验证合成器永不触碰 232..239
    memset(bg, 0x66, (size_t)stride * H);

    // 放一小块前景文字（100..110, 40..50）为黑色 0
    for (int y = 40; y < 50; ++y)
        for (int x = 100; x < 110; ++x)
            packed_set(fg, stride, x, y, 0);

    ui_header_bg_protect_t protect = {
        .has_circle = true, .circle_cx = 618, .circle_cy = 118, .circle_r = 30,
        .rect_count = 1,
        .rects = { {200, 90, 20, 54} },
    };

    ui_header_bg_composite_packed(fg, W, H, bg, (EpdRect){0, 0, W, H}, &protect, work_a, work_b, bits);

    // 1. 前景文字像素完全不变
    for (int y = 40; y < 50; ++y)
        for (int x = 100; x < 110; ++x)
            assert(packed_get(fg, stride, x, y) == 0);
    // 2. 紧贴前景 1px 保护环保持纯白，紧缩柔边在 2..5px 平滑淡出，7px 外恢复完整背景不抹白细笔
    assert(packed_get(fg, stride, 99, 45) == 15);
    assert(packed_get(fg, stride, 110, 45) == 15);
    assert(packed_get(fg, stride, 112, 45) > 6);
    assert(packed_get(fg, stride, 117, 45) == 6);
    // 3. 圆形头像内部和书脊矩形内部保持纯白
    assert(packed_get(fg, stride, 618, 118) == 15);
    assert(packed_get(fg, stride, 210, 115) == 15);
    // 4. 远离前景的空白区域（含底部 y=190）在无缓出时显现完整背景灰阶 6
    assert(packed_get(fg, stride, 400, 80) == 6);
    assert(packed_get(fg, stride, 20, 190) == 6);

    // 5. 首页 80px 实时余弦缓出（y=120..200）及局部重绘完全一致
    memset(fg, 0xFF, (size_t)stride * H);
    ui_header_bg_composite_packed_fade(fg, W, H, bg, (EpdRect){0, 0, W, H}, NULL, 200, UI_HEADER_BG_FADE_HOME_PX,
                                       work_a, work_b, bits);
    assert(packed_get(fg, stride, 400, 115) == 6);  // 缓出起点 y=120 之前保持原墨
    assert(packed_get(fg, stride, 400, 160) > 6);   // 中段明显淡化
    assert(packed_get(fg, stride, 400, 199) == 15); // 底缘完全收白

    // 局部重绘 y=168..200 与整帧结果逐像素一致
    uint8_t *fg_partial = malloc((size_t)stride * H);
    assert(fg_partial);
    memset(fg_partial, 0xFF, (size_t)stride * H);
    ui_header_bg_composite_packed_fade(fg_partial, W, H, bg, (EpdRect){0, 168, W, 32}, NULL, 200,
                                       UI_HEADER_BG_FADE_HOME_PX, work_a, work_b, bits);
    assert(memcmp(fg_partial + 168 * stride, fg + 168 * stride, (size_t)32 * stride) == 0);
    free(fg_partial);

    // 6. 书架、文件、设置的末 40px 淡出，不改各自下方的列表区域。
    // Fade the final 40px on Shelf, Files and Settings without painting below their cutoffs.
    const int cutoffs[] = {176, 200, 160};
    for (unsigned i = 0; i < sizeof(cutoffs) / sizeof(*cutoffs); ++i) {
        const int cutoff = cutoffs[i];
        memset(fg, 0xFF, (size_t)stride * H);
        ui_header_bg_composite_packed_fade(fg, W, H, bg, (EpdRect){0, 0, W, cutoff}, NULL,
                                           cutoff, UI_HEADER_BG_FADE_OTHER_PX, work_a, work_b, bits);
        assert(packed_get(fg, stride, 400, cutoff - 41) == 6);
        assert(packed_get(fg, stride, 400, cutoff - 24) > 6);
        assert(packed_get(fg, stride, 400, cutoff - 1) == 15);
        for (int y = cutoff; y < H; ++y)
            for (int x = 0; x < W; ++x)
                assert(packed_get(fg, stride, x, y) == 15);
    }

    free(fg); free(bg); free(work_a); free(work_b); free(bits);
}

static size_t physical_pixel(int x, int y, int pw, int ph, enum EpdRotation rotation) {
    switch (rotation) {
        case EPD_ROT_PORTRAIT: return (size_t)x * pw + pw - 1 - y;
        case EPD_ROT_INVERTED_LANDSCAPE: return (size_t)(ph - 1 - y) * pw + pw - 1 - x;
        case EPD_ROT_INVERTED_PORTRAIT: return (size_t)(ph - 1 - x) * pw + y;
        default: return (size_t)y * pw + x;
    }
}

static uint64_t raster_hash(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}

static void test_header_pixel_equivalence(void) {
    enum { W = UI_HEADER_BG_WIDTH, H = UI_HEADER_BG_HEIGHT, STRIDE = W / 2 };
    // 样本覆盖整页、首页局刷、非对齐裁剪和极小护圈；参考摘要取自优化前的逐像素合成器。
    // Cover full pages, Home partial redraws, unaligned clipping and tiny halos; hashes come from the old pixel compositor.
    static const struct {
        EpdRect area;
        int bottom, fade;
        bool protect;
        uint64_t reference;
    } cases[] = {
        {{0, 0, W, H},    200, 80, true,  UINT64_C(0xbd1dc55f45a778cd)},
        {{0, 0, W, 168},  168, 80, true,  UINT64_C(0xf68dbf8430bd0e9c)},
        {{0, 0, W, 176},  176, 40, false, UINT64_C(0x600438adecb3c010)},
        {{0, 0, W, H},    200, 40, false, UINT64_C(0x38e6e407517e1e51)},
        {{0, 0, W, 160},  160, 40, false, UINT64_C(0x086ad930c734c501)},
        {{401, 37, 201, 110}, 200, 80, true, UINT64_C(0x64421e3c535595de)},
        {{-3, -4, 154, 51}, 0, 0, false, UINT64_C(0xef1323f3ac205152)},
        {{W - 5, 158, 11, 53}, 176, 40, false, UINT64_C(0xff5eb060e421c16e)},
        {{21, 22, 1, 1}, 0, 0, false, UINT64_C(0x5115ab8c995352a0)},
        {{42, 9, 1, 101}, 0, 0, false, UINT64_C(0xc71cb7efe6df4802)},
        {{15, 4, 203, 1}, 0, 0, false, UINT64_C(0x1562f95eee06557a)},
        {{W, 0, 1, 10}, 0, 0, false, UINT64_C(0xd451488db207a7d2)},
    };
    const size_t bytes = (size_t)STRIDE * H;
    const size_t work = (size_t)W * UI_HEADER_BG_ACTIVE_HEIGHT;
    uint8_t *original = malloc(bytes), *expected = malloc(bytes), *physical = malloc(bytes);
    uint8_t *bg = malloc(bytes), *a = malloc(work), *b = malloc(work), *bits = malloc((work + 7) / 8);
    assert(original && expected && physical && bg && a && b && bits);
    memset(original, 0xff, bytes);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            packed_set(bg, STRIDE, x, y, (x * 13 + y * 7 + ((x ^ (y * 3)) >> 3)) & 15);
            if ((x % 73 < 6 && y % 31 < 11) || (x * 17 + y * 5) % 317 == 0)
                packed_set(original, STRIDE, x, y, (x + y) % 15);
        }
    }
    const ui_header_bg_protect_t protect = {
        .has_circle = true, .circle_cx = 616, .circle_cy = 100, .circle_r = 30,
        .rect_count = 3, .rects = {{-7, 11, 24, 33}, {379, 99, 61, 52}, {492, 139, 23, 28}},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const ui_header_bg_protect_t *extra = cases[i].protect ? &protect : NULL;
        memcpy(expected, original, bytes);
        ui_header_bg_composite_packed_fade(expected, W, H, bg, cases[i].area, extra,
                                           cases[i].bottom, cases[i].fade, a, b, bits);
        assert(raster_hash(expected, bytes) == cases[i].reference);
        for (int r = EPD_ROT_LANDSCAPE; r <= EPD_ROT_INVERTED_PORTRAIT; ++r) {
            enum EpdRotation rotation = (enum EpdRotation)r;
            int pw = (r & 1) ? H : W, ph = (r & 1) ? W : H;
            memset(physical, 0xff, bytes);
            for (int y = 0; y < H; ++y) {
                for (int x = 0; x < W; ++x) {
                    size_t px = physical_pixel(x, y, pw, ph, rotation);
                    unsigned ink = 15u - packed_get(original, STRIDE, x, y);
                    physical[px / 2] &= (uint8_t)~(ink << ((px & 1u) * 4));
                }
            }
            ui_header_bg_composite_epd_fade(physical, pw, ph, rotation, bg, cases[i].area, extra,
                                            cases[i].bottom, cases[i].fade, a, b, bits);
            for (int y = 0; y < H; ++y) {
                for (int x = 0; x < W; ++x) {
                    size_t px = physical_pixel(x, y, pw, ph, rotation);
                    unsigned nib = (physical[px / 2] >> ((px & 1u) * 4)) & 15u;
                    assert(nib == packed_get(expected, STRIDE, x, y));
                }
            }
        }
    }
    free(original); free(expected); free(physical); free(bg); free(a); free(b); free(bits);
}

static void test_header_tone_packing(void) {
    const int W = 8, H = 8, stride = W / 2;
    uint8_t gray[64];
    uint8_t packed[32];

    // 1. 纯黑/纯白端点不变
    memset(gray, 0, sizeof(gray));
    ui_header_bg_pack_gray8(gray, W, H, packed);
    for (int i = 0; i < 32; ++i) assert(packed[i] == 0x00);

    memset(gray, 255, sizeof(gray));
    ui_header_bg_pack_gray8(gray, W, H, packed);
    for (int i = 0; i < 32; ++i) assert(packed[i] == 0xFF);

    // 2. 浅灰/中浅灰（187=11*17, 204=12*17, 221=13*17）应明显压深并保留 4x4 有序抖动
    const uint8_t samples[3] = {187, 204, 221};
    for (int s = 0; s < 3; ++s) {
        memset(gray, samples[s], sizeof(gray));
        ui_header_bg_pack_gray8(gray, W, H, packed);
        unsigned sum = 0;
        uint8_t lo = 15, hi = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                uint8_t nib = packed_get(packed, stride, x, y);
                sum += nib;
                if (nib < lo) lo = nib;
                if (nib > hi) hi = nib;
            }
        }
        unsigned linear_sum = (unsigned)(samples[s] / 17u) * 64u;
        assert(sum + 64u <= linear_sum); // 平均压深至少 1 个物理灰阶
        assert(hi - lo <= 1u);           // 有序抖动只跨越相邻两个物理灰阶
    }

    // 3. 暗部（17=1*17）不糊成纯黑
    memset(gray, 17, sizeof(gray));
    ui_header_bg_pack_gray8(gray, W, H, packed);
    unsigned dark_sum = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            dark_sum += packed_get(packed, stride, x, y);
    assert(dark_sum >= 56u);
}

int main(void) {
    test_solar_term_calendar();
    test_model_and_manifest();
    test_header_compositor();
    test_header_tone_packing();
    test_header_pixel_equivalence();
    puts("theme_bg: PASS (24 solar terms calendar, model/manifest/PNG validation, tone packing, bit-exact halo and EPD rotations)");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="theme-bg-test-") as directory:
    tmp = Path(directory)
    src = tmp / "test.c"
    bin_path = tmp / "test"
    src.write_text(UNIT)
    # 复用实际旋转枚举，宿主只替换几何类型。/ Reuse the real rotation enum; only stub the geometry type.
    epdiy = (ROOT / "components/epdiy/src/epdiy.h").read_text()
    rotation = epdiy[epdiy.index("enum EpdRotation {"):].split("};", 1)[0] + "};"
    (tmp / "epdiy.h").write_text("#pragma once\ntypedef struct { int x, y, width, height; } EpdRect;\n" + rotation + "\n")
    cjson_obj = tmp / "cJSON.o"
    subprocess.run([
        "cc", "-std=c11", "-Wno-deprecated-declarations", "-fsanitize=address,undefined",
        "-c", str(ROOT / "managed_components/espressif__cjson/cJSON/cJSON.c"), "-o", str(cjson_obj),
    ], cwd=ROOT, check=True)
    subprocess.run([
        "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
        "-DUI_HEADER_BG_HOST_ONLY=1",
        f"-I{tmp}", "-Imain", "-Imain/time", "-Imain/services", "-Imain/ui",
        "-Imanaged_components/espressif__cjson/cJSON",
        str(src),
        str(ROOT / "main/time/device_zone.c"), str(ROOT / "main/time/calendar.c"),
        str(ROOT / "main/services/theme_bg_model.c"),
        str(ROOT / "main/ui/ui_image_dither.c"),
        str(ROOT / "main/ui/ui_header_bg.c"),
        str(cjson_obj),
        "-lm",
        "-o", str(bin_path),
    ], cwd=ROOT, check=True)
    subprocess.run([str(bin_path)], cwd=ROOT, check=True)
