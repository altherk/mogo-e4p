/*
 * SPDX-License-Identifier: Apache-2.0
 * 中文：验证真实水波纹组件的8/16/24带、37相、四向映射、裁剪边界和失败后旧帧基准。
 * English: Exercise the real water-turn engine's 8/16/24 bands, 37 phases, four directions, crop bounds and failure baseline.
 */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "e0470_page_turn.h"
#include "e0470_white_field.h"
#include "e0470_epaper_waveform.h"

#define WIDTH 1216
#define HEIGHT 684
#define FB_BYTES ((WIDTH * HEIGHT) / 2)
static uint8_t front[FB_BYTES], back[FB_BYTES], diff[WIDTH * HEIGHT];
static bool dirty_lines[HEIGHT];
static uint8_t dirty_columns[WIDTH / 2];
static uint8_t raw_gl[37 * 64];
static const EpdWaveformPhases gl = {.phases = 37, .luts = raw_gl};
static const EpdWaveformPhases soft_gl = {.phases = 37, .luts = (const uint8_t*)"s"};
const EpdWaveform E0470_WAVEFORM = {.id = 1};
const EpdWaveform E0470_APPLY_WAVEFORM = {.id = 2};
static const EpdWaveform soft_wave = {.id = 3};
static enum EpdRotation rotation;
static e0470_turn_dir_t direction;
static bool check_direction = true;
static const uint8_t* const* staged_luts;
static const int8_t* staged_lines;
static const int *staged_x0, *staged_x1;
static const int8_t* staged_bands;
static const uint8_t* staged_outer;
static int staged_inner0, staged_inner1, chrome_scans;
static int staged_step, staged_clip0, staged_clip1;
static bool staged_diag;
static bool check_chrome, check_joined, check_white;
static int staged_count;
static EpdRect difference_crop;
static int scans, fail_at, differences, powerons;
static bool reader_call, reader_prepared;
static const EpdRect* expected_chrome;
static int phase_hits[37];
static int test_bands=8, test_launch_step=1;
static int lut_builds;
static int64_t now_us;
static int scan_time_us=7000;
static uint64_t trace_hash;
int water_test_alloc_fail;

static void hash_byte(uint8_t b) { trace_hash=(trace_hash^b)*UINT64_C(1099511628211); }

int epd_width(void) { return WIDTH; }
int epd_height(void) { return HEIGHT; }
enum EpdRotation epd_get_rotation(void) { return rotation; }
EpdRect epd_full_screen(void) { return (EpdRect){0, 0, WIDTH, HEIGHT}; }
void epd_leading_skip_discard(void) { assert(reader_call); reader_prepared = true; }
void epd_difference_column_range(EpdRect area, int* left, int* right) {
    *left = area.x & ~31;
    *right = (area.x + area.width + 31) & ~31;
    if (*right > WIDTH) *right = WIDTH;
    difference_crop = area;
}
static unsigned pixel(const uint8_t* frame, int x, int y) {
    return (frame[(WIDTH * y + x) / 2] >> ((x & 1) * 4)) & 15;
}
// 上电时逐像素对照标量基准，连同 5×5 补白邻域、奇数边界和已请求栏位。
// At power-on compare every prepared pixel with a scalar oracle including white neighborhoods, odd edges and requested bars.
void epd_poweron(void) {
    ++powerons;
    if (!reader_call) return;
    assert(reader_prepared && !scans);
    reader_prepared = false;
    for (int y = 0; y < HEIGHT; ++y) for (int x = 0; x < WIDTH; ++x) {
        const unsigned to = pixel(front,x,y), from = pixel(back,x,y);
        const bool body = x >= difference_crop.x && x < difference_crop.x + difference_crop.width;
        bool published = body;
        if (expected_chrome) for (int i=0; i<2; ++i) {
            EpdRect c=expected_chrome[i];
            published |= x>=c.x && x<c.x+c.width && y>=c.y && y<c.y+c.height;
        }
        unsigned expected = (to << 4) | from;
        if (!body && !(published && to != from)) {
            expected = (to | from) == 0 ? 0 : 0xee;
            if (to == 15 && from == 15) {
                bool white = true;
                for (int j=y-2; j<=y+2 && white; ++j) for (int k=x-2; k<=x+2 && white; ++k) {
                    if (j>=0 && j<HEIGHT && k>=0 && k<WIDTH)
                        white = pixel(front,k,j)==15 && pixel(back,k,j)==15;
                }
                if (white) expected=0xff;
            }
        }
        assert(diff[y*WIDTH+x] == expected);
    }
}
int64_t esp_timer_get_time(void) { return now_us; }
void esp_rom_delay_us(uint32_t us) { now_us += us; }
const EpdWaveformPhases* e0470_waveform_phases(const EpdWaveform* waveform, int mode) {
    assert(mode == MODE_GL16);
    if(!waveform)return NULL;
    assert(waveform == &E0470_WAVEFORM || waveform == &soft_wave);
    return waveform == &soft_wave ? &soft_gl : &gl;
}
void epd_build_1ppB_lut_1k(uint8_t* lut, const EpdWaveformPhases* phases, int frame) {
    assert((phases == &gl || phases == &soft_gl) && frame >= 0 && frame < 37);
    ++lut_builds;
    memset(lut, frame, 1024);
}
EpdRect epd_difference_image_cropped(const uint8_t* to, const uint8_t* from, EpdRect area,
                                      uint8_t* difference, bool* lines, uint8_t* columns) {
    assert(to == front && from == back && difference == diff && lines == dirty_lines && columns == dirty_columns);
    assert(area.x >= 0 && area.y >= 0 && area.x + area.width <= WIDTH &&
           area.y + area.height <= HEIGHT && area.width > 0 && area.height > 0);
    assert(!reader_call);
    ++differences;
    difference_crop = area;
    return area;
}
void epd_clear_phase_luts(void) {
    staged_luts = NULL;
    staged_outer = NULL;
    staged_lines = NULL;
    staged_x0 = staged_x1 = NULL;
    staged_bands = NULL;
    staged_count = 0;
    staged_step = 0;
    staged_clip0 = staged_clip1 = 0;
    staged_diag = false;
}
void epd_set_line_phase_luts(const uint8_t* const* luts, const int8_t* lines) {
    epd_clear_phase_luts();
    staged_luts = luts;
    staged_lines = lines;
}
void epd_set_line_phase_outer_lut(const uint8_t* lut, int x0, int x1) {
    assert((staged_lines || staged_bands) && lut && (check_chrome || check_joined || check_white));
    staged_outer = lut; staged_inner0 = x0; staged_inner1 = x1;
}
void epd_set_col_phase_luts(const uint8_t* const* luts, const int* x0, const int* x1,
                            const int8_t* phases, int count) {
    epd_clear_phase_luts();
    staged_luts = luts;
    staged_x0 = x0;
    staged_x1 = x1;
    staged_bands = phases;
    staged_count = count;
    staged_clip0 = 0;
    staged_clip1 = WIDTH;
}
void epd_set_diag_phase_luts(const uint8_t* const* luts, const int* x0, const int* x1,
                             const int8_t* phases, int count, int line_step,
                             int clip_x0, int clip_x1) {
    epd_clear_phase_luts();
    staged_luts = luts;
    staged_x0 = x0;
    staged_x1 = x1;
    staged_bands = phases;
    staged_count = count;
    staged_step = line_step;
    staged_clip0 = clip_x0;
    staged_clip1 = clip_x1;
    staged_diag = true;
}
static void physical_to_logical(int px, int py, int* lx, int* ly) {
    switch (rotation) {
        case EPD_ROT_LANDSCAPE: *lx = px; *ly = py; break;
        case EPD_ROT_PORTRAIT: *lx = py; *ly = WIDTH - px - 1; break;
        case EPD_ROT_INVERTED_LANDSCAPE: *lx = WIDTH - px - 1; *ly = HEIGHT - py - 1; break;
        case EPD_ROT_INVERTED_PORTRAIT: *lx = HEIGHT - py - 1; *ly = px; break;
    }
}
enum EpdDrawError epd_draw_base(EpdRect area, const uint8_t* data, EpdRect crop,
                                 enum EpdDrawMode mode, int temperature, const bool* lines,
                                 const uint8_t* columns, const EpdWaveform* waveform) {
    assert(area.width == WIDTH && crop.height == HEIGHT && data == diff);
    enum EpdDrawMode expected_mode = MODE_PACKING_1PPB_DIFFERENCE | MODE_DU;
    if (reader_call) expected_mode |= MODE_DIRECT_MODE_PINS;
    assert(mode == expected_mode && temperature == 25);
    assert(lines == dirty_lines && columns == dirty_columns && waveform == &E0470_APPLY_WAVEFORM);
    assert(staged_luts && (staged_lines != NULL) != (staged_bands != NULL));
    for(int y=0;y<HEIGHT;++y){hash_byte(lines[y]);if(staged_lines)hash_byte((uint8_t)staged_lines[y]);}
    for(int x=0;x<WIDTH/2;++x)hash_byte(columns[x]);
    if(staged_bands)for(int b=0;b<staged_count;++b)hash_byte((uint8_t)staged_bands[b]);
    const bool black_tick = (check_chrome || check_joined) && scans >= 30 && scans <= 33;
    const bool white_tick = check_white && scans == 29;
    const bool chrome_tick = black_tick || white_tick || (check_joined && scans < 37);
    assert((staged_outer != NULL) == chrome_tick);
    if (chrome_tick) {
        ++chrome_scans;
        assert(staged_inner0 == difference_crop.x && staged_inner1 == difference_crop.x + difference_crop.width);
        for (int x = 0; x < WIDTH / 2; ++x) assert(columns[x] == 255);
        for (int y = 0; y < HEIGHT; ++y) assert(lines[y] && (check_joined || !staged_lines || staged_lines[y] >= 0));
        for (int i = 0; i < 1024; ++i) {
            const int expected = i == 0 ? black_tick : i == 1020 ? (white_tick ? 2 : 0) :
                check_joined && i >= 4 && i < 1020 && i / 4 != 0xee ? scans : 0;
            assert(staged_outer[i] == expected);
        }
        assert(data[0] == (check_chrome || check_joined ? 0 : 0xff));
        assert(data[1] == (check_joined ? 0xf0 : check_chrome ? 0xee : 0xff));
        assert(data[2] == (check_joined ? 0x06 : check_chrome ? 0xee : 0xff));
        assert(data[3] == (check_joined ? 0x60 : check_chrome ? 0xee : 0xff));
        assert(data[4] == 0xee && data[6] == 0xee && data[12] == 0xff);
        assert(data[20] == 0xee && data[23] == 0xff && data[28] == 0xee);
        const bool foreground = check_chrome || check_joined;
        assert(data[WIDTH - 2] == (foreground ? 0 : 0xff) && data[WIDTH - 1] == (foreground ? 0xee : 0xff));
        if (check_joined) {
            assert(data[80] == 0xee && data[2 * WIDTH - 1] == 0x0f);
            if (scans == 0 && staged_lines) assert(staged_lines[0] < 0 || staged_lines[HEIGHT - 1] < 0);
        }
    }
    // 活跃行列不得跨过裁剪范围；列掩码允许边界字节内的邻接半字节。
    // Active masks stay within the crop, allowing the neighboring nibble in a boundary byte.
    for (int y = 0; y < HEIGHT; ++y)
        if (y < difference_crop.y || y >= difference_crop.y + difference_crop.height)
            assert(!lines[y]);
    for (int x = 0; x < WIDTH / 2; ++x)
        if (!chrome_tick && (x < difference_crop.x / 2 || x >= (difference_crop.x + difference_crop.width + 1) / 2))
            assert(!columns[x]);
    int tick = scans++;
    int active = 0;
    bool phase_seen[37] = {0};
    int px = -1, py = -1;
    if (staged_lines) {
        for (int y = 0; y < HEIGHT; ++y) {
            int p = staged_lines[y];
            if (p < 0) continue;
            assert(p < 37 && staged_luts[p][0] == p);
            if (!phase_seen[p]) { phase_seen[p] = true; ++active; }
            if (px < 0) { px = WIDTH / 2; py = y; }
        }
    } else {
        assert(staged_count == test_bands);
        for (int b = 0; b < staged_count; ++b) {
            int p = staged_bands[b];
            if (p < 0) continue;
            assert(p < 37 && staged_luts[p][0] == p);
            if (!staged_diag) {
                assert(staged_x0[b] >= 0 && staged_x1[b] <= WIDTH && staged_x1[b] > staged_x0[b]);
                if (px < 0) { px = (staged_x0[b] + staged_x1[b]) / 2; py = HEIGHT / 2; }
            } else {
                assert(staged_step == 1 || staged_step == -1);
                assert(staged_clip0 == difference_crop.x && staged_clip1 == difference_crop.x + difference_crop.width);
                if (px < 0) {
                    for (int y = difference_crop.y; y < difference_crop.y + difference_crop.height && px < 0; ++y) {
                        int x0 = staged_x0[b] + staged_step * y;
                        int x1 = staged_x1[b] + staged_step * y;
                        if (x0 < staged_clip0) x0 = staged_clip0;
                        if (x1 > staged_clip1) x1 = staged_clip1;
                        if (x0 < x1) { px = (x0 + x1) / 2; py = y; }
                    }
                    assert(px >= 0);
                }
            }
            if (!phase_seen[p]) { phase_seen[p] = true; ++active; }
        }
        if (staged_diag && active == staged_count && tick == (test_bands - 1) * test_launch_step) {
            // 每行所有斜带必须无缝、无重叠地精确拼满裁剪宽度。
            // On every row, all diagonal bands must partition the crop width with zero gaps or overlaps.
            for (int y = difference_crop.y; y < difference_crop.y + difference_crop.height; ++y) {
                int covered = 0;
                for (int b = 0; b < staged_count; ++b) {
                    int a0 = staged_x0[b] + staged_step * y;
                    int a1 = staged_x1[b] + staged_step * y;
                    if (a0 < staged_clip0) a0 = staged_clip0;
                    if (a1 > staged_clip1) a1 = staged_clip1;
                    if (a0 >= a1) continue;
                    covered += a1 - a0;
                    for (int c = b + 1; c < staged_count; ++c) {
                        int c0 = staged_x0[c] + staged_step * y;
                        int c1 = staged_x1[c] + staged_step * y;
                        if (c0 < staged_clip0) c0 = staged_clip0;
                        if (c1 > staged_clip1) c1 = staged_clip1;
                        if (c0 < c1) assert(a1 <= c0 || c1 <= a0);
                    }
                }
                assert(covered == difference_crop.width);
            }
        }
    }
    int expected = 0;
    for (int b = 0; b < test_bands; ++b)
        if (tick - b*test_launch_step >= 0 && tick - b*test_launch_step < 37) ++expected;
    assert(active == expected);
    for(int p=0;p<37;++p)phase_hits[p]+=phase_seen[p];
    if(tick==(test_bands-1)*test_launch_step) {
        assert(phase_seen[0]);
        if(test_launch_step==1)assert(expected==test_bands && tick<37);
        else assert(tick>=37 && expected<test_bands);
    }
    if (tick == 0 && check_direction) {
        int lx, ly;
        physical_to_logical(px, py, &lx, &ly);
        const int lw = (rotation & 1) ? HEIGHT : WIDTH;
        const int lh = (rotation & 1) ? WIDTH : HEIGHT;
        if (direction <= E0470_TURN_BTT) {
            int coord = direction <= E0470_TURN_RTL ? lx : ly;
            int span = direction <= E0470_TURN_RTL ? lw : lh;
            if (direction == E0470_TURN_LTR || direction == E0470_TURN_TTB) assert(coord < span / 4);
            else assert(coord > span * 3 / 4);
        } else {
            // 斜向第 0 带必须在起手对应角落内。/ Band 0 of a diagonal turn must lie in its origin corner.
            const bool from_left = direction == E0470_TURN_TL_BR || direction == E0470_TURN_BL_TR;
            const bool from_top = direction == E0470_TURN_TL_BR || direction == E0470_TURN_TR_BL;
            assert(from_left ? lx < lw / 2 : lx > lw / 2);
            assert(from_top ? ly < lh / 2 : ly > lh / 2);
        }
    }
    now_us += scan_time_us;
    return fail_at == scans ? EPD_DRAW_OTHER_ERROR : EPD_DRAW_SUCCESS;
}

static void check_crop_baseline(EpdRect logical) {
    for(int py=0;py<HEIGHT;++py)for(int px=0;px<WIDTH;++px) {
        int lx,ly;
        physical_to_logical(px,py,&lx,&ly);
        bool inside=lx>=logical.x && lx<logical.x+logical.width &&
                    ly>=logical.y && ly<logical.y+logical.height;
        int shift=(px&1)*4;
        size_t i=(size_t)py*WIDTH/2+px/2;
        assert(((back[i]>>shift)&15)==(inside?((front[i]>>shift)&15):15));
    }
}

static void test_white_field(void) {
    enum { W = 12, H = 6, STRIDE = W / 2 };
    uint8_t a[STRIDE * H], b[STRIDE * H];
    for (int f = 0; f < 2; ++f) for (int gy = 0; gy < H; ++gy) for (int gx = 0; gx < W; ++gx) {
        memset(a, 0xff, sizeof(a)); memset(b, 0xff, sizeof(b));
        (f ? a : b)[gy * STRIDE + gx / 2] ^= 1u << (4 * (gx & 1));
        for (int y = 0; y < H; ++y) {
            E0470WhiteField paper = e0470_white_field_row(a, b, STRIDE, H, y);
            for (int x = 0; x < W; ++x)
                assert(e0470_white_field_contains(&paper, x) == (abs(x - gx) > 2 || abs(y - gy) > 2));
            for (int x = 0; x < W; x += 5)
                assert(e0470_white_field_contains(&paper, x) == (abs(x - gx) > 2 || abs(y - gy) > 2));
        }
    }
}

int main(void) {
    test_white_field();
    EpdiyHighlevelState hl = {front, back, diff, dirty_lines, dirty_columns};
    for (int rot = 0; rot < 4; ++rot) for (int dir = 0; dir < 8; ++dir) {
      uint64_t normal_trace=0;
      // PR17的21ms/11.09ms只改变等待；相位、驱动区域与最终帧必须逐拍相同。
      // PR17's 21ms/11.09ms pacing changes only padding; every phase, driven region and final frame must match.
      for(int fast=0;fast<2;++fast){
        e0470_page_turn_set_tick_us(fast?E0470_TURN_FAST_TICK_US:21000);
        rotation = (enum EpdRotation)rot;
        direction = (e0470_turn_dir_t)dir;
        memset(front, 0x24, sizeof(front));
        memset(back, 0xFF, sizeof(back));
        scans = differences = powerons = fail_at = 0;
        now_us = 0; trace_hash=UINT64_C(14695981039346656037); memset(phase_hits,0,sizeof(phase_hits));
        EpdRect logical = (rot & 1) ? (EpdRect){0, 0, HEIGHT, WIDTH} :
                                      (EpdRect){0, 0, WIDTH, HEIGHT};
        assert(e0470_page_turn(&hl, logical, direction) == EPD_DRAW_SUCCESS);
        assert(scans == 44 && differences == 1 && powerons == 1);
        assert(!memcmp(back, front, sizeof(back)) && now_us == (fast?487960:924000));
        if(fast)assert(trace_hash==normal_trace);else normal_trace=trace_hash;
        assert(!staged_luts);
        for(int p=0;p<37;++p)assert(phase_hits[p]==8);
        // 真实阅读页保留页眉和底栏；裁剪区同样必须覆盖全部 8 带。
        // The actual reader leaves header and footer outside the crop; all 8 bands must still run.
        EpdRect reader = {0, 160, logical.width, logical.height - 288};
        memset(back, 0xFF, sizeof(back));
        scans = differences = 0;
        check_direction = false;
        assert(e0470_page_turn(&hl, reader, direction) == EPD_DRAW_SUCCESS);
        assert(scans == 44 && differences == 1);
        check_crop_baseline(reader);
        // 全屏阅读保留状态栏时从第 80 行开始，水波纹仍要覆盖整个正文。
        // Full-screen reading keeps the status row at y=80 while animating the remaining body.
        EpdRect fullscreen_reader = {0, 80, logical.width, logical.height - 80};
        memset(back, 0xFF, sizeof(back));
        scans = differences = 0;
        assert(e0470_page_turn(&hl, fullscreen_reader, direction) == EPD_DRAW_SUCCESS);
        assert(scans == 44 && differences == 1);
        check_crop_baseline(fullscreen_reader);
        check_direction = true;
        memset(back, 0xFF, sizeof(back));
        scans = differences = 0;
        fail_at = 13;
        assert(e0470_page_turn(&hl, logical, direction) == EPD_DRAW_OTHER_ERROR);
        assert(scans == 13 && differences == 1);
        assert(!staged_luts);
        for (size_t i = 0; i < sizeof(back); ++i) assert(back[i] == 0xFF);
      }
    }
    // 扫描慢于节拍也不能截相；每一个失败位置都不提交半成品基准或保留LUT指针。
    // Never truncate phases when scanning is slower than pacing; no failure position may commit partial history or retain LUT pointers.
    rotation=EPD_ROT_PORTRAIT;direction=E0470_TURN_LTR;
    e0470_page_turn_set_tick_us(E0470_TURN_FAST_TICK_US);
    EpdRect full={0,0,HEIGHT,WIDTH};
    scans=differences=fail_at=0;now_us=0;scan_time_us=18000;
    memset(back,0xFF,sizeof(back));memset(phase_hits,0,sizeof(phase_hits));
    assert(e0470_page_turn(&hl,full,direction)==EPD_DRAW_SUCCESS);
    assert(scans==44 && now_us==792000 && !memcmp(back,front,sizeof(back)));
    for(int p=0;p<37;++p)assert(phase_hits[p]==8);
    scan_time_us=7000;
    for(int failure=1;failure<=44;++failure){
        scans=differences=0;fail_at=failure;
        memset(back,0xFF,sizeof(back));
        assert(e0470_page_turn(&hl,full,direction)==EPD_DRAW_OTHER_ERROR);
        assert(scans==failure && !staged_luts);
        for(size_t i=0;i<sizeof(back);++i)assert(back[i]==0xFF);
    }
    // 对比主页原24带、紧凑24带和紧凑16带；37相完整且只回写正文，保留底栏与邻接半字节。
    // Compare original 24, compact 24 and compact 16 main bands; keep all 37 phases and commit only the body, preserving navigation and adjacent nibbles.
    e0470_page_turn_set_tick_us(E0470_TURN_DEFAULT_TICK_US);
    const int expected_ticks[]={83,60,52,44};
    const int expected_us[]={996000,720000,624000,487960};
    for(int profile=0;profile<4;++profile)for(int rot=0;rot<4;++rot)for(int dir=0;dir<4;++dir) {
        e0470_page_turn_set_tick_us(profile==3?E0470_TURN_FAST_TICK_US:E0470_TURN_DEFAULT_TICK_US);
        const bool compact=profile!=0;
        test_bands=profile==3?8:profile==2?16:24;
        test_launch_step=compact?1:2;
        rotation=(enum EpdRotation)rot; direction=(e0470_turn_dir_t)dir;
        EpdRect logical=(rot&1)?(EpdRect){0,0,HEIGHT,WIDTH}:(EpdRect){0,0,WIDTH,HEIGHT};
        EpdRect body={0,0,logical.width,logical.height-128};
        // 整屏验证首带方向，再以裁剪区验证固定底栏边界。
        // Check first-band direction on full screen, then preserve the fixed navigation boundary in a crop.
        memset(front,0x24,sizeof(front)); memset(back,0xFF,sizeof(back));
        scans=differences=powerons=fail_at=0; now_us=0; check_direction=true;
        assert((compact?e0470_page_turn_with_waveform_compact:e0470_page_turn_with_waveform)
               (&hl,logical,direction,&soft_wave,(unsigned)test_bands)==EPD_DRAW_SUCCESS);
        assert(scans==expected_ticks[profile] && now_us==expected_us[profile]);
        assert(!memcmp(front,back,sizeof(back)));
        memset(front,0x24,sizeof(front)); memset(back,0xFF,sizeof(back));
        scans=differences=powerons=fail_at=0; now_us=0;
        memset(phase_hits,0,sizeof(phase_hits)); check_direction=false;
        assert((compact?e0470_page_turn_with_waveform_compact:e0470_page_turn_with_waveform)
               (&hl,body,direction,&soft_wave,(unsigned)test_bands)==EPD_DRAW_SUCCESS);
        assert(scans==expected_ticks[profile] && differences==1 && powerons==1 && now_us==expected_us[profile]);
        assert(e0470_page_turn_tick_us()==(profile==3?E0470_TURN_FAST_TICK_US:E0470_TURN_DEFAULT_TICK_US));
        for(int p=0;p<37;++p)assert(phase_hits[p]==test_bands);
        check_crop_baseline(body);
        // 奇数边界的未覆盖半字节也必须保留原参考帧。
        // Odd crop boundaries must preserve each neighboring baseline nibble.
        EpdRect inset={3,17,logical.width-8,logical.height-150};
        memset(back,0xFF,sizeof(back)); scans=differences=0;
        assert((compact?e0470_page_turn_with_waveform_compact:e0470_page_turn_with_waveform)
               (&hl,inset,direction,&soft_wave,(unsigned)test_bands)==EPD_DRAW_SUCCESS);
        assert(scans==expected_ticks[profile] && differences==1);
        check_crop_baseline(inset);
        memset(back,0xFF,sizeof(back)); scans=differences=0; fail_at=13;
        assert((compact?e0470_page_turn_with_waveform_compact:e0470_page_turn_with_waveform)
               (&hl,body,direction,&soft_wave,(unsigned)test_bands)==EPD_DRAW_OTHER_ERROR);
        assert(scans==13 && differences==1);
        for(size_t i=0;i<sizeof(back);++i)assert(back[i]==0xFF);
    }
    // 两档主页提速均保留慢扫描和每拍失败的安全恢复基准。/ Both compact main profiles retain slow scans and safe history at every failure tick.
    rotation=EPD_ROT_INVERTED_PORTRAIT;direction=E0470_TURN_RTL;test_launch_step=1;
    EpdRect main_body={0,0,HEIGHT,1088};
    for(int profile=1;profile<4;++profile){
        test_bands=profile==3?8:profile==2?16:24;
        e0470_page_turn_set_tick_us(profile==3?E0470_TURN_FAST_TICK_US:E0470_TURN_DEFAULT_TICK_US);
        scan_time_us=18000;scans=differences=fail_at=0;now_us=0;
        memset(back,0xFF,sizeof(back));memset(phase_hits,0,sizeof(phase_hits));
        assert(e0470_page_turn_with_waveform_compact(&hl,main_body,direction,&soft_wave,(unsigned)test_bands)==EPD_DRAW_SUCCESS);
        assert(scans==expected_ticks[profile] && now_us==(int64_t)expected_ticks[profile]*18000);check_crop_baseline(main_body);
        for(int p=0;p<37;++p)assert(phase_hits[p]==test_bands);
        scan_time_us=7000;
        for(int failure=1;failure<=expected_ticks[profile];++failure){
            scans=differences=0;fail_at=failure;memset(back,0xFF,sizeof(back));
            assert(e0470_page_turn_with_waveform_compact(&hl,main_body,direction,&soft_wave,(unsigned)test_bands)==EPD_DRAW_OTHER_ERROR);
            assert(scans==failure && differences==1 && !staged_luts);
            for(size_t i=0;i<sizeof(back);++i)assert(back[i]==0xFF);
        }
    }
    // 交错调用主页两个入口与阅读入口，缓存不能串用条带调度或修改调用方节拍。
    // Alternate both main APIs with reading: cached LUTs cannot leak band scheduling or alter caller pacing.
    const int mixed_profiles[]={3,2,0,3,1,0,1,3};
    for(unsigned i=0;i<sizeof(mixed_profiles)/sizeof(mixed_profiles[0]);++i) {
        int profile=mixed_profiles[i];
        bool reader=profile==1;
        test_bands=profile==0?24:reader||profile==3?8:16; test_launch_step=profile==0?2:1;
        int tick_us=reader||profile==3?E0470_TURN_FAST_TICK_US:E0470_TURN_DEFAULT_TICK_US;
        e0470_page_turn_set_tick_us(tick_us);
        scans=differences=fail_at=0;now_us=0;memset(back,0xFF,sizeof(back));
        enum EpdDrawError result=reader?e0470_page_turn(&hl,main_body,direction):
            (profile>=2?e0470_page_turn_with_waveform_compact:e0470_page_turn_with_waveform)
            (&hl,main_body,direction,&soft_wave,(unsigned)test_bands);
        assert(result==EPD_DRAW_SUCCESS && scans==(profile==0?83:reader||profile==3?44:52));
        assert(now_us==(int64_t)scans*tick_us && e0470_page_turn_tick_us()==tick_us);
        check_crop_baseline(main_body);
    }
    test_bands=16;test_launch_step=1;scans=differences=fail_at=0;
    assert(e0470_page_turn_with_waveform_compact(&hl,main_body,direction,&soft_wave,16)==EPD_DRAW_SUCCESS);
    // 不同序列切换必须重建LUT，非法条带/缺波形在输出前拒绝。
    // Rebuild LUTs when changing sequences; reject invalid bands or missing waveforms before output.
    int before_luts=lut_builds;
    test_bands=8; test_launch_step=1;
    e0470_page_turn_set_tick_us(E0470_TURN_FAST_TICK_US);
    scans=differences=fail_at=0;
    assert(e0470_page_turn(&hl,(EpdRect){0,0,HEIGHT,WIDTH},E0470_TURN_LTR)==EPD_DRAW_SUCCESS);
    assert(lut_builds==before_luts+37 && scans==44);
    scans=differences=0;
    const unsigned invalid_bands[]={0,1,33};
    for(unsigned i=0;i<sizeof(invalid_bands)/sizeof(invalid_bands[0]);++i)
        assert(e0470_page_turn_with_waveform(&hl,(EpdRect){0,0,HEIGHT,WIDTH},E0470_TURN_LTR,
                                             &soft_wave,invalid_bands[i])==EPD_DRAW_INVALID_CROP);
    assert(e0470_page_turn_with_waveform(&hl,(EpdRect){0,0,HEIGHT,WIDTH},E0470_TURN_LTR,NULL,24)==EPD_DRAW_NO_PHASES_AVAILABLE);
    assert(scans==0 && differences==0);
    e0470_page_turn_release();
    memset(back, 0xFF, sizeof(back));
    scans = differences = 0;
    fail_at = 0;
    water_test_alloc_fail = 1;
    assert(e0470_page_turn(&hl, (EpdRect){0, 0, HEIGHT, WIDTH}, E0470_TURN_LTR) ==
           EPD_DRAW_NO_PHASES_AVAILABLE);
    assert(scans == 0 && differences == 0);
    for (size_t i = 0; i < sizeof(back); ++i) assert(back[i] == 0xFF);
    assert(e0470_page_turn_with_waveform_compact(&hl,main_body,direction,&soft_wave,16)==EPD_DRAW_NO_PHASES_AVAILABLE);
    assert(scans==0 && differences==0);
    for(unsigned i=0;i<sizeof(invalid_bands)/sizeof(invalid_bands[0]);++i)
        assert(e0470_page_turn_with_waveform_compact(&hl,main_body,direction,&soft_wave,invalid_bands[i])==EPD_DRAW_INVALID_CROP);
    assert(e0470_page_turn_with_waveform_compact(&hl,main_body,direction,NULL,16)==EPD_DRAW_NO_PHASES_AVAILABLE);
    // 两个不对齐边界、待更改邻点以及每次失败都不得提前提交外侧。
    // Neither unaligned edge nor queued outside changes may leak, including on failed scans.
    water_test_alloc_fail = 0;
    const EpdRect reader_body = {0, 81, HEIGHT, WIDTH - 156};
    rotation = EPD_ROT_INVERTED_PORTRAIT;
    direction = E0470_TURN_RTL;
    test_bands = 8; test_launch_step = 1; check_direction = false;
    for (int p = 20; p <= 33; ++p) raw_gl[p * 64 + 3] = 1;
    raw_gl[25 * 64 + 60] = raw_gl[29 * 64 + 60] = 0x80;
    reader_call = true;
    check_white = true;
    for (int trial = 0; trial < 3; ++trial) {
        check_chrome = trial != 2; chrome_scans = 0; scans = 0; fail_at = trial == 1 ? 32 : 0;
        memset(back, 0xff, sizeof(back)); memset(front, 0xff, sizeof(front));
        if (check_chrome) {
            back[0] = 0x00; front[0] = 0xf0;
            back[1] = 0x06; front[1] = 0x60;
            back[WIDTH / 2 - 1] = front[WIDTH / 2 - 1] = 0xf0;
        }
        back[3] = front[3] = 0xfd;
        back[WIDTH + 10] = 0xfd; front[WIDTH + 14] = 0xfd;
        const int x = 81;
        front[x / 2] = 0x1f;
        assert(e0470_page_turn_reader(&hl, reader_body, direction, &E0470_WAVEFORM, 4) ==
                (fail_at ? EPD_DRAW_OTHER_ERROR : EPD_DRAW_SUCCESS));
        assert(scans == (fail_at ? fail_at : 44) && chrome_scans == (trial == 0 ? 5 : trial == 1 ? 3 : 1));
        assert(back[0] == (check_chrome ? 0x00 : 0xff) && back[1] == (check_chrome ? 0x06 : 0xff));
        assert(back[x / 2] == (fail_at ? 0xff : 0x1f) && !staged_outer);
    }
    // 一轮并行更新顶底栏三种变化，包括揭页尚未启动的原生行；无新增拍，失败不提交任何区。
    // Join three chrome transitions even on lines awaiting their body band; preserve tick count and commit no region on failure.
    const EpdRect chrome[] = {{0, 0, 80, HEIGHT}, {1141, 1, 75, HEIGHT - 2}};
    e0470_page_turn_set_tick_us(E0470_TURN_FAST_TICK_US);
    expected_chrome = chrome;
    check_joined = true;
    for (int trial = 0; trial < 3; ++trial) {
        fail_at = trial == 1 ? 32 : trial == 2 ? 2 : 0;
        scans = chrome_scans = 0;
        memset(back, 0xff, sizeof(back)); memset(front, 0xff, sizeof(front));
        back[0] = 0; front[0] = 0xf0;
        back[1] = 0x06; front[1] = 0x60;
        back[3] = front[3] = 0xfd;
        back[WIDTH + 10] = 0xfd; front[WIDTH + 14] = 0xfd;
        back[WIDTH / 2 - 1] = front[WIDTH / 2 - 1] = 0xf0;
        front[WIDTH - 1] = 0x0f;
        front[40] = 0x10;
        // 覆盖所有 256 种灰阶迁移、混合栏位、整组纯白和靠近栏位的正文。
        // Mix all 256 gray transitions, nonwhite chrome, blank runs and body pixels bordering chrome.
        for (int y=12; y<HEIGHT-2; ++y) for (int x=32; x<WIDTH-16; x+=2) {
            if ((y % 17) < 6) continue;
            const int i=(y*WIDTH+x)/2;
            back[i]=(uint8_t)(x/2+y); front[i]=(uint8_t)((x/2>>4)+y*17);
        }
        const int64_t start = now_us;
        bool scanned = false;
        assert(e0470_page_turn_reader_joined(&hl, reader_body, direction, &E0470_WAVEFORM, 4, chrome, &scanned) ==
            (fail_at ? EPD_DRAW_OTHER_ERROR : EPD_DRAW_SUCCESS));
        assert(scanned && scans == (fail_at ? fail_at : 44) && chrome_scans == (fail_at ? fail_at : 37));
        if (!fail_at) assert(now_us - start == 44 * E0470_TURN_FAST_TICK_US);
        assert(!staged_outer && back[0] == (fail_at ? 0 : 0xf0) && back[1] == (fail_at ? 0x06 : 0x60));
        assert(back[WIDTH / 2 - 1] == 0xf0 && back[WIDTH - 1] == (fail_at ? 0xff : 0x0f));
        assert(back[40] == (fail_at ? 0xff : 0x1f));
    }
    // 同步验证上下与四个斜向在合并顶底栏时同样 44 拍完成且不重复提交。
    // Verify vertical and all 4 diagonal directions also join top/bottom chrome in 44 ticks.
    const e0470_turn_dir_t extra_joined_dirs[] = {
        E0470_TURN_TTB, E0470_TURN_BTT,
        E0470_TURN_TL_BR, E0470_TURN_TR_BL, E0470_TURN_BL_TR, E0470_TURN_BR_TL,
    };
    for (unsigned di = 0; di < sizeof(extra_joined_dirs) / sizeof(extra_joined_dirs[0]); ++di) {
        direction = extra_joined_dirs[di];
        fail_at = 0; scans = chrome_scans = 0;
        memset(back, 0xff, sizeof(back)); memset(front, 0xff, sizeof(front));
        back[0] = 0; front[0] = 0xf0;
        back[1] = 0x06; front[1] = 0x60;
        back[3] = front[3] = 0xfd;
        back[WIDTH + 10] = 0xfd; front[WIDTH + 14] = 0xfd;
        back[WIDTH / 2 - 1] = front[WIDTH / 2 - 1] = 0xf0;
        front[WIDTH - 1] = 0x0f;
        front[40] = 0x10;
        const int64_t start = now_us;
        bool scanned = false;
        assert(e0470_page_turn_reader_joined(&hl, reader_body, direction, &E0470_WAVEFORM, 4, chrome, &scanned) == EPD_DRAW_SUCCESS);
        assert(scanned && scans == 44 && chrome_scans == 37);
        assert(now_us - start == 44 * E0470_TURN_FAST_TICK_US);
        assert(!staged_outer && back[0] == 0xf0 && back[1] == 0x60 && back[40] == 0x1f && back[WIDTH - 1] == 0x0f);
    }
    direction = E0470_TURN_RTL;
    // 无栏整页同样只在准备后上电；不合规的合并栏必须在准备/上电前拒绝。
    // Full-body turns also defer power; invalid overlapping bars must fail before packing or power-on.
    const EpdRect overlap[2] = {{100,0,32,HEIGHT},{0}};
    bool rejected_scan = true;
    const int before_power = powerons;
    assert(e0470_page_turn_reader_joined(&hl, reader_body, direction, &E0470_WAVEFORM, 4, overlap,
        &rejected_scan) == EPD_DRAW_INVALID_CROP);
    assert(!rejected_scan && !reader_prepared && powerons == before_power);
    check_white = check_chrome = check_joined = false;
    expected_chrome = NULL; rotation = EPD_ROT_PORTRAIT;
    scans = fail_at = 0;
    assert(e0470_page_turn_reader(&hl, full, direction, &E0470_WAVEFORM, 0) == EPD_DRAW_SUCCESS);
    assert(scans == 44 && powerons == before_power + 1 && !memcmp(front,back,sizeof(back)));
    puts("water turn: 4 rotations x 4 directions; reader 8 bands at 44 ticks, simulated 487.96ms; main original 24/compact 24/16/8 bands: 83/60/52/44 ticks, simulated 996/720/624/487.96ms; slow scans complete all 37 phases; every failure tick preserves history and clears LUTs; crop bounds, invalid inputs and OOM passed");
}
