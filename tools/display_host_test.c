/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 真实 display.c 欠载恢复回归；仅模拟硬件与高层 framebuffer 边界。
 * Regression for real display.c underrun recovery, mocking hardware and high-level framebuffer boundaries only.
 * 冻结：目标画面不得丢失；白色基准只作用于后缓冲。
 * Frozen: Preserve the requested picture; the white baseline affects only the back buffer.
 */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "display.h"
#include "display_list.h"
#include "display_reader_waveform.h"
#include "display_static_black.h"
#include "app_config.h"
#include "settings.h"
#include "e0470_epaper_waveform.h"
app_main_refresh_mode_t app_settings_main_refresh_mode(void) {return APP_MAIN_REFRESH_NORMAL;}
// 所有真实推屏和欠载恢复都必须持有 OTA 互斥锁，包括递归兜底。
// Every physical scan and underrun recovery must hold OTA exclusion, including recursive fallback.
static unsigned ota_display_depth;
bool pico_online_display_begin(void) { ++ota_display_depth; return true; }
void pico_online_display_end(bool held) { assert(held && ota_display_depth); --ota_display_depth; }
void e0470_page_turn_release(void) {}
static int turn_tick_us = 21000;
void e0470_page_turn_set_tick_us(int us) { turn_tick_us = us; }
int e0470_page_turn_tick_us(void) { return turn_tick_us; }
bool app_settings_main_fast_refresh(void) {return false;}
bool frontlight_on(void) {return false;}
int epd_width(void) {return 1216;}
int epd_height(void) {return 684;}
static enum EpdRotation rotation = EPD_ROT_INVERTED_PORTRAIT;
enum EpdRotation epd_get_rotation(void) {return rotation;}
void* heap_caps_aligned_alloc(size_t a,size_t b,unsigned c) {(void)a;(void)b;(void)c;assert(false);return NULL;}
void heap_caps_free(void* p) {assert(p);free(p);}
static bool ghost_oom, ghost_wave_unavailable;
static unsigned ghost_allocs;
void* heap_caps_malloc(size_t size, unsigned caps) {
    assert(caps == 3);
    ++ghost_allocs;
    return ghost_oom ? NULL : malloc(size);
}
static const EpdWaveform list_white_wave = {.num_modes=1};
const EpdWaveform *e0470_settings_scroll_white_waveform(void) {
    return ghost_wave_unavailable ? NULL : &list_white_wave;
}
const EpdWaveform* display_main_gray_waveform(void) {return &E0470_WAVEFORM;}
const EpdWaveform* display_main_shelf_exit_waveform(void) {return &E0470_WAVEFORM;}
// 本组不注册灰阶内容带；若误入分区呈现，立即失败。/ This suite registers no gray bands; fail on an unexpected regional presentation.
const EpdWaveform* display_main_shelf_waveform(enum EpdDrawMode mode) {
    (void)mode; assert(false); return NULL;
}
enum EpdDrawError e0470_update_regions(EpdiyHighlevelState* hl, EpdRect area,
    EpdRect strong_area, const EpdWaveform* soft_waveform,
    const EpdWaveform* strong_waveform, enum EpdDrawMode strong_mode) {
    (void)hl; (void)area; (void)strong_area; (void)soft_waveform;
    (void)strong_waveform; (void)strong_mode;
    assert(false); return EPD_DRAW_OTHER_ERROR;
}
static const EpdWaveform soft_gray = {.num_modes=4};
static const EpdWaveform test_gl16;
static bool use_join_wave, bg_join_wave;
const char* app_settings_book_background_path(void) { return bg_join_wave ? "test" : ""; }
const EpdWaveform* display_reader_bg_waveform(void) { return &test_gl16; }
static const EpdWaveform reader_soft = {.num_modes=5};
static const EpdWaveform reader_water = {.num_modes=6};
const EpdWaveform* display_reader_text_waveform(void) {return use_join_wave ? &test_gl16 : &reader_soft;}
const EpdWaveform* display_reader_water_waveform(void) {return &reader_water;}
const EpdWaveform* display_main_water_waveform(void) {return &soft_gray;}
const EpdWaveform* display_main_normal_waveform(void) { return display_main_water_waveform(); }
const EpdWaveform* display_main_bw_waveform(void) {return &E0470_WAVEFORM;}
const EpdWaveform* display_main_acrylic_waveform(void) {return &E0470_WAVEFORM;}
const EpdWaveform* display_main_acrylic_clean_waveform(void) {return &E0470_WAVEFORM;}
int epd_rotated_display_width(void) { return rotation & 1 ? 684 : 1216; }
int epd_rotated_display_height(void) { return rotation & 1 ? 1216 : 684; }

#define FB_BYTES 128
static const EpdWaveformPhases follow8 = {.phases = 8}, settings6 = {.phases = 6};
static const EpdWaveformPhases *follow8_ranges[] = {&follow8}, *settings6_ranges[] = {&settings6};
static const EpdWaveformMode follow8_du = {.type = MODE_DU, .temp_ranges = 1, .range_data = follow8_ranges};
static const EpdWaveformMode settings6_du = {.type = MODE_DU, .temp_ranges = 1, .range_data = settings6_ranges};
static const EpdWaveformMode *follow8_modes[] = {&follow8_du}, *settings6_modes[] = {&settings6_du};
const EpdWaveform E0470_WAVEFORM = {.num_modes=0}, E0470_GRAY8_WAVEFORM = {.num_modes=2}, E0470_FULL_WAVEFORM = {.num_modes=3},
    E0470_FOLLOW_WAVEFORM = {.num_modes=1, .mode_data=follow8_modes},
    E0470_SETTINGS_SCROLL_DU6_WAVEFORM = {.num_modes=1, .mode_data=settings6_modes},
    E0470_CAPSULE_DRAG_WAVEFORM = {.num_modes=4}, E0470_CAPSULE_WHITE_WAVEFORM = {.num_modes=5},
    E0470_CAPSULE_GRAY_WAVEFORM = {.num_modes=6}, E0470_APPLY_WAVEFORM = {.num_modes=7};
static const EpdWaveform *const list_du_wave = &E0470_SETTINGS_SCROLL_DU6_WAVEFORM;
static uint8_t target[FB_BYTES], presented[FB_BYTES];
static int clocks, powerons, clears, draws, full_draws, safe_clock, prefill, last_mode, last_scan;
static int clears_at_draw;
static bool white_baseline, correct_target_at_draw;
static int scan_at_draw, prefill_at_draw;
static bool cache_diag_active;
static uint32_t cache_ic_now, cache_dc_now, cache_ic_snap, cache_dc_snap;
static unsigned cache_repairs;
bool cache_wake_restore_diag(uint32_t *icache_now, uint32_t *dcache_now,
                             uint32_t *icache_snap, uint32_t *dcache_snap) {
    if (icache_now) *icache_now = cache_ic_now;
    if (dcache_now) *dcache_now = cache_dc_now;
    if (icache_snap) *icache_snap = cache_ic_snap;
    if (dcache_snap) *dcache_snap = cache_dc_snap;
    return cache_diag_active;
}
void cache_wake_restore_apply(void) {
    ++cache_repairs;
    cache_ic_now = cache_ic_snap;
    cache_dc_now = cache_dc_snap;
}
static enum EpdDrawError next_draw_error;
static unsigned draw_errors_remaining;
static unsigned clear_cycles;
static bool drive_active, no_change;
static bool power_failure;
static unsigned drive_releases, release_failures;
static int64_t now_us = 1000000;
static const EpdWaveform *waveform_at_draw;
static enum EpdDrawError water_result;
static int water_calls;
static EpdRect last_area;
static const EpdWaveform comic_wave = {.num_modes=1};
const EpdWaveform *display_reader_comic_waveform(void) { return &comic_wave; }
static const EpdRect *art_boxes;
static unsigned art_count;
static const uint8_t *comic_front, *comic_back;
static EpdRect comic_body;
static unsigned comic_scans;
static const EpdiyHighlevelState *list_hl;
static EpdRect list_view;
static bool list_preview;
static unsigned list_scans, list_generic_diff_calls;
static int list_expected_tags[8];
static unsigned list_tag_count, list_noted_pairs;
void epd_leading_skip_note_pair(const uint8_t *difference, uint8_t pair) {
    assert(list_hl && !list_preview && difference==list_hl->difference_fb && pair==E0470_SETTINGS_SCROLL_WHITE_PAIR);
    ++list_noted_pairs;
}
static int list_at(int x, int y);
static unsigned gray_at(const uint8_t *fb, int i) { return (fb[i/2] >> (4*(i&1))) & 15; }

// 模拟原生差分编码的列对齐外扩，确保护栏由实际显示出口施加。
// Model outward column alignment so the real display exit must enforce the boundary.
EpdRect epd_difference_image_cropped(const uint8_t *to, const uint8_t *from, EpdRect area,
                                    uint8_t *diff, bool *lines, uint8_t *columns) {
    if (list_hl) ++list_generic_diff_calls;
    const int w=epd_width(), h=epd_height();
    const int start=area.x&~31, stop=(area.x+area.width+31)&~31;
    assert(stop<=w && area.y+area.height<=h);
    memset(lines,0,h*sizeof(*lines));
    memset(columns,0,w/2);
    for (int y=area.y;y<area.y+area.height;++y) for (int x=start;x<stop;++x) {
        int i=y*w+x;
        unsigned old=gray_at(from,i), level=gray_at(to,i);
        diff[i]=(level<<4)|old;
        if (level!=old) { lines[y]=true; columns[x/2]|=15<<(4*(x&1)); }
    }
    return area;
}
static bool check_static_black, check_reader_black, check_reader_background, check_reader_bg_black_topup, check_joined, check_underrun_recovery, full_size_fb;
static unsigned static_black_scans, forgotten_waveforms;
static uint8_t test_gl16_lut[8][16][4];
static const EpdWaveformPhases test_gl16_phases = {8, (const uint8_t*)test_gl16_lut, NULL};
static const EpdWaveformPhases *test_gl16_ranges[] = {&test_gl16_phases};
static const EpdWaveformMode test_gl16_mode = {MODE_GL16, 1, test_gl16_ranges};
static const EpdWaveformMode *test_gl16_modes[] = {&test_gl16_mode};
static const EpdWaveformTempInterval test_temperatures[] = {{0, 50}};
static const EpdWaveform test_gl16 = {.num_modes=1, .num_temp_ranges=1,
    .mode_data=test_gl16_modes, .temp_intervals=test_temperatures};
static void physical_scan_power(void);

static unsigned phase_action(const EpdWaveformPhases *p, int f, unsigned transition) {
    return (p->luts[f * 64 + (transition >> 2)] >> (6 - 2 * (transition & 3))) & 3;
}

void epd_clear_phase_luts(void) {}
void epd_leading_skip_discard(void) {}
void epd_leading_skip_forget_waveform(void) { ++forgotten_waveforms; }
enum EpdDrawError epd_draw_base(EpdRect area, const uint8_t *data, EpdRect crop,
    enum EpdDrawMode mode, int temperature, const bool *lines,
    const uint8_t *columns, const EpdWaveform *waveform) {
    assert(ota_display_depth && temperature == 25);
    if (list_hl) {
        assert(lines==list_hl->dirty_lines && columns==list_hl->dirty_columns);
        const EpdWaveform *expected_wave = list_preview ? list_du_wave : &E0470_WAVEFORM;
        if (!list_preview && list_tag_count) expected_wave = &list_white_wave;
        assert(waveform==expected_wave);
        assert(mode==(MODE_PACKING_1PPB_DIFFERENCE|(list_preview?(MODE_DU|MODE_NO_LEADING_SKIP):MODE_GL16)));
        assert(last_scan==(list_preview?BOARD_EPD_SCAN_FAST:BOARD_EPD_SCAN_FULL));
        assert(area.width==epd_width()&&area.height==epd_height()&&!memcmp(&area,&crop,sizeof(area)));
        unsigned white_holds=0;
        bool ref_lines[684]={0}; uint8_t ref_cols[1216/2]={0};
        for (int y=0;y<epd_rotated_display_height();++y) for (int x=0;x<epd_rotated_display_width();++x) {
            const bool inside=x>=list_view.x&&x<list_view.x+list_view.width&&y>=list_view.y&&y<list_view.y+list_view.height;
            const int i=list_at(x,y), col=i%area.width;
            const bool enabled=lines[i/area.width] && (columns[col/2] & (15u<<(4*(col&1))));
            const unsigned old=gray_at(list_hl->back_fb,i), level=gray_at(list_hl->front_fb,i);
            if (!inside) assert(!enabled);
            else if (!list_preview || level!=old) assert(enabled);
            if (list_preview) {
                assert(data[i]==(inside && lines[i/area.width]?((level<<4)|old):0xa5));
                if (inside && level!=old) {
                    ref_lines[i/area.width]=true;
                    ref_cols[col/2]|=(level^old)<<(4*(col&1));
                }
            }
            if (enabled) {
                unsigned expected_pair = (level << 4) | old;
                if (!list_preview) for (unsigned j=0;j<list_tag_count;++j)
                    if (i==list_expected_tags[j]) {
                        assert(expected_pair==0xff);
                        expected_pair=E0470_SETTINGS_SCROLL_WHITE_PAIR;
                    }
                assert(data[i]==expected_pair);
                white_holds+=data[i]==0xff;
            }
        }
        if (list_preview) {
            assert(!memcmp(lines,ref_lines,sizeof(ref_lines)));
            assert(!memcmp(columns,ref_cols,sizeof(ref_cols)));
        } else assert(white_holds);
        physical_scan_power(); ++list_scans; now_us += 730;
        enum EpdDrawError err=next_draw_error; next_draw_error=EPD_DRAW_SUCCESS; return err;
    }
    assert(!lines && !columns);
    if (waveform == &comic_wave) {
        assert(mode == (MODE_PACKING_1PPB_DIFFERENCE | MODE_GC16) && last_scan == BOARD_EPD_SCAN_FULL);
        assert(area.width == 1216 && area.height == 684 && !memcmp(&area, &crop, sizeof(area)));
        physical_scan_power();
        ++comic_scans;
        for (int y = 0; y < area.height; ++y) for (int x = 0; x < area.width; ++x) {
            int logical_y = rotation == EPD_ROT_PORTRAIT ? area.width - 1 - x :
                rotation == EPD_ROT_INVERTED_PORTRAIT ? x :
                rotation == EPD_ROT_INVERTED_LANDSCAPE ? area.height - 1 - y : y;
            size_t i = (size_t)y * area.width + x;
            unsigned old = (comic_back[i / 2] >> (4 * (x & 1))) & 15;
            unsigned target_gray = (comic_front[i / 2] >> (4 * (x & 1))) & 15;
            unsigned pair = (target_gray << 4) | old;
            bool outside = logical_y < comic_body.y || logical_y >= comic_body.y + comic_body.height;
            if (art_count) {
                int logical_x = rotation==EPD_ROT_PORTRAIT ? y : rotation==EPD_ROT_INVERTED_PORTRAIT ? area.height-1-y :
                                rotation==EPD_ROT_INVERTED_LANDSCAPE ? area.width-1-x : x;
                outside=true;
                for (unsigned k=0;k<art_count;++k) {
                    EpdRect r=art_boxes[k];
                    if (logical_x>=r.x && logical_x<r.x+r.width && logical_y>=r.y && logical_y<r.y+r.height) outside=false;
                }
            }
            unsigned expected = outside && old == target_gray ? DISPLAY_COMIC_HOLD :
                pair == DISPLAY_COMIC_HOLD ? DISPLAY_COMIC_EQUIVALENT : pair;
            assert(data[i] == expected);
        }
        enum EpdDrawError err = next_draw_error;
        next_draw_error = EPD_DRAW_SUCCESS;
        return err;
    }
    assert(mode == (MODE_PACKING_1PPB_DIFFERENCE | MODE_GL16));
    if (check_static_black || check_reader_black || check_reader_background || check_joined) {
        physical_scan_power();
        assert(area.width == 1216 && area.height == 684 && !memcmp(&area, &crop, sizeof(area)));
        const EpdWaveformPhases *phase = e0470_waveform_phases(waveform, MODE_GL16);
        assert(phase && phase->phases == test_gl16_phases.phases);
        const bool reader = check_reader_black || check_reader_background || check_joined;
        for (int f = 0; f < phase->phases; ++f) {
            for (unsigned code = 0; code < 256; ++code) {
                const unsigned expected = code == 0xff && !(check_reader_background || bg_join_wave) ? 0 :
                    code == 0 ? (unsigned)(f >= 3 && f <= 6) : code == 0xdd && reader ? (f == 5 ? 2 : 0) :
                    phase_action(&test_gl16_phases, f, code);
                assert(phase_action(phase, f, code) == expected);
            }
        }
        const size_t row = 1216;
        if (reader) {
            const unsigned hold = check_reader_background || bg_join_wave ? 0xee : 0xff;
            assert(data[4] == hold && data[6] == hold && data[8] == (check_joined ? 0x0f : hold) && data[10] == hold);
            assert(data[11] == 0xdd && data[20] == hold && data[23] == 0xdd && data[28] == hold);
        }
        if (check_joined) {
            const unsigned hold = bg_join_wave ? 0xee : 0xff;
            assert(data[0] == 0 && data[1] == 0xf0 && data[2] == 0x06 && data[3] == 0x60);
            assert(data[80] == hold && data[81] == 0x5f && data[84] == 0xff);
            assert(data[1214] == 0 && data[1215] == hold);
            assert(data[row + 1214] == hold && data[row + 1215] == 0x0f);
        } else if (check_reader_background) {
            assert(data[0] == 0 && data[1] == 0xee && data[2] == 0xee && data[3] == 0xee);
            assert(data[80] == 0xee && data[81] == 0x65);
            assert(data[82] == (check_reader_bg_black_topup ? 0 : 0xee) && data[83] == 0x77 && data[84] == 0xff && data[86] == 0xee);
            assert(data[1214] == 0 && data[1215] == 0xee);
        } else if (check_reader_black) {
            assert(data[0] == 0 && data[1] == 0xff && data[2] == 0xff && data[3] == 0xff);
            assert(data[80] == 0xff && (data[81] == 0x5f || data[81] == 0x65));
            if (check_reader_bg_black_topup) assert(data[82] == 0 && data[83] == 0xff);
            assert(data[1214] == 0 && data[1215] == 0xff);
        } else {
            assert(data[0] == 0 && data[1] == 0xff && data[2] == 0xff);
            assert(data[row + 2] == 0 && data[row + 3] == 0x56 && data[row + 4] == 0);
            assert(data[row + 8] == 0xa9 && data[row + 9] == 0);
        }
        ++static_black_scans;
        enum EpdDrawError error = next_draw_error;
        next_draw_error = EPD_DRAW_SUCCESS;
        return error;
    }
    if (check_underrun_recovery) {
        physical_scan_power();
        assert(area.width == 1216 && area.height == 684 && !memcmp(&area, &crop, sizeof(area)));
        ++static_black_scans;
        enum EpdDrawError error = next_draw_error;
        next_draw_error = EPD_DRAW_SUCCESS;
        return error;
    }
    assert(false);
    return EPD_DRAW_OTHER_ERROR;
}

enum EpdDrawError e0470_page_turn(EpdiyHighlevelState* hl,EpdRect area,e0470_turn_dir_t dir) {
    (void)hl;(void)area;(void)dir;
    assert(false);return EPD_DRAW_OTHER_ERROR;
}
enum EpdDrawError e0470_page_turn_reader(EpdiyHighlevelState* hl,EpdRect area,
    e0470_turn_dir_t dir,const EpdWaveform* waveform,unsigned pushes) {
    assert(ota_display_depth);
    assert(hl&&area.width>0&&dir==E0470_TURN_RTL);
    assert(waveform==&reader_water&&pushes==4);
    ++water_calls;assert(last_scan==BOARD_EPD_SCAN_FAST);
    return water_result;
}

enum EpdDrawError e0470_page_turn_reader_joined(EpdiyHighlevelState* hl, EpdRect body,
    e0470_turn_dir_t dir, const EpdWaveform* wave, unsigned pushes, const EpdRect chrome[2], bool* scanned) {
    (void)hl; (void)body; (void)dir; (void)wave; (void)pushes; (void)chrome; (void)scanned;
    assert(false); return EPD_DRAW_OTHER_ERROR;
}

enum EpdDrawError e0470_page_turn_with_waveform_compact(EpdiyHighlevelState* hl, EpdRect area,
    e0470_turn_dir_t dir, const EpdWaveform* waveform, unsigned bands) {
    (void)hl; (void)area; (void)dir; (void)waveform; (void)bands;
    assert(false);
    return EPD_DRAW_OTHER_ERROR;
}

void board_epd_set_pclk(int mhz) { ++clocks; safe_clock = mhz; }
void board_epd_use_scan(board_epd_scan_t scan) { last_scan = scan; }
void epd_lcd_set_prefill_lines(int lines) { prefill = lines; }
void epd_poweron(void) { ++powerons; drive_active = false; }
bool board_rails_on(void) { return !power_failure; }
bool epd_power_scan_allowed(void) { return board_rails_on(); }
static unsigned power_session_depth;
static bool actual_power;
void epd_power_session_begin(void) { ++power_session_depth; }
void epd_power_session_end(void) { assert(power_session_depth); if (!--power_session_depth) actual_power = false; }
static void physical_scan_power(void) { assert(power_session_depth); if (!actual_power) { epd_poweron(); actual_power = true; } }

bool board_epd_release_drive(void) {
    assert(ota_display_depth);
    ++drive_releases;
    if (release_failures) { --release_failures; return false; }
    drive_active = false;
    return true;
}

void epd_poweroff(void) { actual_power = false; drive_active = false; }
EpdRect epd_full_screen(void) { return (EpdRect){0,0,1216,684}; }
void epd_clear(void) { physical_scan_power(); assert(ota_display_depth); assert(powerons > 0); ++clears; }
void epd_clear_area_cycles(EpdRect area, int cycles, int cycle_time) {
    physical_scan_power();
    assert(ota_display_depth && area.x == 0 && area.y == 0 && area.width == 1216 && area.height == 684);
    assert((cycles == 1 || cycles == 3) && cycle_time == 15);
    ++clears;
    clear_cycles += (unsigned)cycles;
}
static enum EpdDrawError next_clear_error;
enum EpdDrawError epd_clear_area_cycles_checked(EpdRect area, int cycles, int cycle_time) {
    epd_clear_area_cycles(area, cycles, cycle_time);
    enum EpdDrawError result = next_clear_error;
    next_clear_error = EPD_DRAW_SUCCESS;
    return result;
}
int64_t esp_timer_get_time(void) { return now_us; }

// 与 highlevel.c:307 相同：该 API 清前缓冲，而不是参考后缓冲。
// Match highlevel.c:307: this API clears the front buffer, not the reference back buffer.
void epd_hl_set_all_white(EpdiyHighlevelState* hl) { memset(hl->front_fb, 255, FB_BYTES); }
void epd_hl_waveform(EpdiyHighlevelState* hl, const EpdWaveform* waveform) { hl->waveform = waveform; }
static enum EpdDrawError draw(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature, bool full) {
    assert(ota_display_depth);
    assert((mode == MODE_DU || mode == MODE_GL16 || mode == MODE_GC16) && temperature == 25);
    if (no_change && !full) {
        assert(!memcmp(hl->front_fb, hl->back_fb, FB_BYTES));
        return EPD_DRAW_SUCCESS;
    }
    physical_scan_power();
    ++draws;
    clears_at_draw = clears;
    full_draws += full;
    last_mode = mode;
    waveform_at_draw = hl->waveform;
    scan_at_draw = last_scan; prefill_at_draw = prefill;
    white_baseline = true;
    for (size_t i = 0; i < FB_BYTES; ++i) if (hl->back_fb[i] != 255) white_baseline = false;
    correct_target_at_draw = memcmp(hl->front_fb, target, FB_BYTES) == 0;
    memcpy(presented, hl->front_fb, FB_BYTES);
    enum EpdDrawError err = next_draw_error;
    if (draw_errors_remaining > 1) --draw_errors_remaining;
    else { draw_errors_remaining = 0; next_draw_error = EPD_DRAW_SUCCESS; }
    if (err == EPD_DRAW_SUCCESS) memcpy(hl->back_fb, hl->front_fb,
        full_size_fb ? (size_t)epd_width() * epd_height() / 2 : FB_BYTES);
    return err;
}
enum EpdDrawError epd_hl_update_screen(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature) {
    return draw(hl, mode, temperature, false);
}
enum EpdDrawError epd_hl_update_screen_full(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature) {
    return draw(hl, mode, temperature, true);
}
enum EpdDrawError epd_hl_update_area(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature, EpdRect area) {
    (void)area;
    return draw(hl, mode, temperature, false);
}
enum EpdDrawError epd_hl_update_area_full(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature, EpdRect area) {
    last_area = area;
    return draw(hl, mode, temperature, true);
}
// 测试桩不模拟脏区膨胀，按普通差分处理。
// The stub does not model dirty-mask dilation and treats both as ordinary differentials.
enum EpdDrawError epd_hl_update_area_padded(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature, EpdRect area, int pad_lines, int pad_col_bytes) {
    (void)pad_lines; (void)pad_col_bytes;
    if (hl->waveform == &test_gl16) {
        assert(ota_display_depth && mode == MODE_GL16 && temperature == 25);
        EpdRect native;
        if (display_static_black_changed(hl, area, &native)) {
            physical_scan_power(); ++draws;
            const size_t off = 1216 / 2 + 1;
            hl->back_fb[off] = (hl->back_fb[off] & 0x0f) | (hl->front_fb[off] & 0xf0);
        }
        return EPD_DRAW_SUCCESS;
    }
    return epd_hl_update_area(hl, mode, temperature, area);
}
enum EpdDrawError epd_hl_update_screen_padded(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature, int pad_lines, int pad_col_bytes) {
    (void)pad_lines; (void)pad_col_bytes;
    return draw(hl, mode, temperature, false);
}
// 与 highlevel.c:142 相同：白后缓冲后，强制整屏推目标前缓冲。
// Match highlevel.c:142: whiten the back buffer, then force a full update from the target front buffer.
enum EpdDrawError epd_hl_update_screen_from_white(EpdiyHighlevelState* hl, enum EpdDrawMode mode, int temperature) {
    memset(hl->back_fb, 255, full_size_fb ? (size_t)epd_width() * epd_height() / 2 : FB_BYTES);
    return epd_hl_update_screen_full(hl, mode, temperature);
}

static enum EpdDrawError power_fault_present(EpdiyHighlevelState *hl, unsigned path) {
    EpdRect area = {0, 160, 16, 16};
    switch (path) {
        case 0: return update_display_mode(hl, MODE_GL16);
        case 1: return update_display_mode_diff(hl, MODE_GL16);
        case 2: return update_display_mode_diff_with(hl, &E0470_WAVEFORM, MODE_GL16);
        case 3: return update_display_fast_page(hl);
        case 4: return update_display_from_white_with(hl, &E0470_WAVEFORM, MODE_GC16);
        case 5: return update_display_from_white(hl);
        case 6: return update_display_white(hl);
        case 7: return update_display_full(hl);
        case 8: return update_display_image_gray(hl);
        case 9: return update_display_with(hl, &E0470_WAVEFORM, MODE_GL16);
        case 10: return update_display_area_with(hl, &E0470_WAVEFORM, MODE_GL16, area);
        case 11: return update_display_area_diff_with(hl, &E0470_WAVEFORM, MODE_GL16, area);
        case 12: return update_display_area_diff_padded(hl, &E0470_WAVEFORM, MODE_DU, area, 1, 1);
        case 13: return update_display_area_full_with(hl, &E0470_WAVEFORM, MODE_GL16, area);
        case 14: return update_display_click_feedback(hl, area);
        case 15: return update_display_water_turn(hl, area, E0470_TURN_RTL);
        default: assert(false); return EPD_DRAW_INVALID_CROP;
    }
}

static void test_static_black(void) {
    const int width = 1216, height = 684;
    const size_t pixels = (size_t)width * height, stride = width / 2;
    uint8_t *front = malloc(pixels / 2), *back = malloc(pixels / 2), *diff = malloc(pixels);
    assert(front && back && diff);
    full_size_fb = true;
    EpdiyHighlevelState hl = {.front_fb=front, .back_fb=back, .difference_fb=diff};
    memset(back, 0xff, pixels / 2);
    back[0] = 0x80;
    back[stride + 1] = 0x60;
    back[stride + 2] = 0xf0;
    back[stride + 4] = 0x09;
    memcpy(front, back, pixels / 2);
    assert(update_display_full(&hl) == EPD_DRAW_SUCCESS);
    const EpdRect area = {680, 3, 3, 6};
    EpdRect native;
    assert(!display_static_black_changed(&hl, area, &native));
    assert(native.x == 3 && native.y == 1 && native.width == 6 && native.height == 3);
    memset(test_gl16_lut, 0x55, sizeof(test_gl16_lut));
    test_gl16_lut[0][0][0] = 0x95;
    test_gl16_lut[0][15][3] = 0x56;
    test_gl16_lut[0][0][3] = 0x54;
    test_gl16_lut[7][0][3] = 0x54;
    test_gl16_lut[5][15][0] = 0x95;
    for (int i = 0; i < 3; ++i) {
        front[stride + 1] ^= 0x10;
        assert(update_display_area_stable_diff(&hl, &test_gl16, MODE_GL16, area) == EPD_DRAW_SUCCESS);
    }
    // 未变化或其他出口不消费补偿；区外尚未提交的目标也不算变化。
    // No-ops and unrelated routes do not consume the pending correction; outside pending targets do not count as changes.
    assert(update_display_area_stable_diff(&hl, &test_gl16, MODE_GL16, area) == EPD_DRAW_SUCCESS);
    front[0] = 0xff; front[1] = 0;
    front[stride + 1] = 0x5f; front[stride + 4] = 0xfa;
    back[stride + 1] = 0x60;
    check_static_black = true;
    const int normal_draws = draws;
    assert(update_display_area_stable_diff(&hl, &test_gl16, MODE_GL16, area) == EPD_DRAW_SUCCESS);
    assert(static_black_scans == 1 && draws == normal_draws);
    assert(back[0] == 0x80 && back[1] == 0xff);
    assert(back[stride + 1] == 0x50 && back[stride + 4] == 0x0a);
    // 复位后需要再来四次；让失败经过公共出口，并验证下一次请求转为整屏恢复。
    // Reset requires four more changes; fail through the public exit and require full recovery on the next request.
    check_static_black = false;
    for (int i = 0; i < 3; ++i) {
        front[stride + 1] ^= 0x10;
        assert(update_display_area_stable_diff(&hl, &test_gl16, MODE_GL16, area) == EPD_DRAW_SUCCESS);
    }
    assert(static_black_scans == 1);
    back[stride + 1] = 0x60; back[stride + 4] = 0x09;
    front[stride + 1] = 0x5f;
    next_draw_error = EPD_DRAW_OTHER_ERROR;
    check_static_black = true;
    assert(update_display_area_stable_diff(&hl, &test_gl16, MODE_GL16, area) == EPD_DRAW_OTHER_ERROR);
    assert(static_black_scans == 2 && forgotten_waveforms == 2);
    assert(back[0] == 0x80 && back[1] == 0xff && back[stride + 1] == 0x60 && back[stride + 4] == 0x09);
    check_static_black = false;
    const int before_recovery = full_draws;
    assert(update_display_area_stable_diff(&hl, &test_gl16, MODE_GL16, area) == EPD_DRAW_SUCCESS);
    assert(full_draws == before_recovery + 1 && !memcmp(front, back, pixels / 2));
    // 连续正文翻页立即补偿；区外新黑与待擦黑都保持，且不消耗通用局刷计数。
    // Consecutive body turns reinforce immediately; hold newly staged and soon-erased outside targets.
    memset(back, 0xff, pixels / 2); memset(front, 0xff, pixels / 2);
    const EpdRect body = {0, 81, height, width - 156};
    back[0] = 0x00; front[0] = 0xf0;
    back[1] = 0x06; front[1] = 0x60;
    front[3] = back[3] = 0xfd; front[4] = 0xf0;
    back[2 * stride + 10] = 0xfd; front[2 * stride + 14] = 0xfd;
    front[stride - 1] = back[stride - 1] = 0xf0;
    check_reader_black = true;
    front[40] = 0x5f;
    assert(update_display_area_reader_turn(&hl, &test_gl16, MODE_GL16, body, false) == EPD_DRAW_SUCCESS);
    check_reader_black = false;
    check_reader_background = true;
    for (int f = 0; f < test_gl16_phases.phases; ++f) {
        test_gl16_lut[f][0][0] &= 0x3f;
        test_gl16_lut[f][14][3] &= 0xf3;
        test_gl16_lut[f][13][3] &= 0xcf;
    }
    // 无背景阅读且源表 (0,0) 与末尾 4 拍补黑逐相一致时，正文内未变纯黑同帧编成 00 补黑，其余等灰仍保持 FF。
    // On plain reader turns whose waveform (0,0) matches the 4 trailing pushes, encode body (0,0) as 00 while holding other equals.
    check_reader_background = false;
    for (int f = 3; f <= 6; ++f) test_gl16_lut[f][0][0] |= 0x40;
    front[40] = 0x6f;
    front[41] = back[41] = 0x70;
    check_reader_black = check_reader_bg_black_topup = true;
    assert(update_display_area_reader_turn(&hl, &test_gl16, MODE_GL16, body, false) == EPD_DRAW_SUCCESS);
    check_reader_black = check_reader_bg_black_topup = false;
    for (int f = 3; f <= 6; ++f) test_gl16_lut[f][0][0] &= 0x3f;
    back[40] = 0x5f;
    check_reader_background = true;
    // 有背景仍按原表驱动正文 FF、77 等色；正文黑不借用专门给栏位补黑的 00。
    // Keep equal body pairs such as FF and 77 on the original background table; black body pixels must not use chrome 00.
    front[40] = 0x6f;
    front[41] = back[41] = 0x70;
    front[43] = back[43] = 0xfd;
    assert(update_display_area_reader_turn(&hl, &test_gl16, MODE_GL16, body, true) == EPD_DRAW_SUCCESS);
    assert(static_black_scans == 5 && back[0] == 0x00 && back[1] == 0x06 && back[40] == 0x6f);
    check_reader_background = false;
    // 有背景且源表 (0,0) 与末尾 4 拍补黑逐相一致时，单次扫描不回退，正文 (0,0) 一并编成 00 补黑。
    // When the background waveform's (0,0) matches the 4 trailing black pushes phase-for-phase,
    // keep the single scan without fallback and encode body (0,0) as 00 too.
    for (int f = 3; f <= 6; ++f) test_gl16_lut[f][0][0] |= 0x40;
    check_reader_background = check_reader_bg_black_topup = true;
    back[40] = 0x5f; front[40] = 0x6f;
    assert(update_display_area_reader_turn(&hl, &test_gl16, MODE_GL16, body, true) == EPD_DRAW_SUCCESS);
    assert(static_black_scans == 6 && back[40] == 0x6f);
    check_reader_background = check_reader_bg_black_topup = false;
    for (int f = 3; f <= 6; ++f) test_gl16_lut[f][0][0] &= 0x3f;
    test_gl16_lut[0][0][0] |= 0x40;
    const int prior_full = full_draws;
    front[40] = 0x5f;
    assert(update_display_area_reader_turn(&hl, &test_gl16, MODE_GL16, body, true) == EPD_DRAW_SUCCESS);
    assert(static_black_scans == 6 && full_draws == prior_full + 1);
    // 一次普通 GL16 提交正文和请求的栏位；无关目标和失败帧均不回写。
    // One GL16 scan commits body and requested bars; ignore unrelated targets and preserve the failed baseline.
    check_joined = use_join_wave = true;
    test_gl16_lut[0][0][0] &= 0x3f;
    const EpdRect top = {0, 0, height, 80}, footer = {1, 1141, height - 2, 75};
    for (int i = 0; i < 3; ++i) {
        memset(back, 0xff, pixels / 2); memset(front, 0xff, pixels / 2);
        bg_join_wave = i > 0;
        back[0] = 0x00; front[0] = 0xf0;
        back[1] = 0x06; front[1] = 0x60;
        front[3] = back[3] = 0xfd; front[4] = 0xf0;
        back[2 * stride + 10] = 0xfd; front[2 * stride + 14] = 0xfd;
        front[40] = 0x50;
        back[stride - 1] = 0xf0; front[stride - 1] = 0x60;
        front[2 * stride - 1] = 0x0f;
        if (i == 2) next_draw_error = EPD_DRAW_OTHER_ERROR;
        const unsigned before = static_black_scans;
        enum EpdDrawError result = EPD_DRAW_INVALID_CROP;
        assert(update_display_reader_joined(&hl, body, top, footer, false, E0470_TURN_RTL, &result));
        assert(static_black_scans == before + 1);
        assert(result == (i == 2 ? EPD_DRAW_OTHER_ERROR : EPD_DRAW_SUCCESS));
        assert(back[0] == (i == 2 ? 0 : 0xf0) && back[1] == (i == 2 ? 0x06 : 0x60));
        assert(back[40] == (i == 2 ? 0xff : 0x5f) && back[stride - 1] == 0xf0);
        assert(back[2 * stride - 1] == (i == 2 ? 0xff : 0x0f));
    }
    check_joined = bg_join_wave = use_join_wave = false;
    assert(update_display_full(&hl) == EPD_DRAW_SUCCESS);
    // 阅读背景合并扫描欠载后，guard_draw_result 完成白底 GC16 恢复时须清掉残留的全刷标记，下一翻不得再连刷一次全刷。
    // After a reader-background joined scan underruns, guard_draw_result's white-baseline GC16 recovery must clear the pending full-refresh flag so the next turn does not flash GC16 again.
    {
        check_underrun_recovery = use_join_wave = bg_join_wave = true;
        memset(back, 0xff, pixels / 2); memset(front, 0xff, pixels / 2);
        front[40] = 0x50;
        const int before_full = full_draws, before_clears = clears;
        const uint32_t before_seq = display_full_refresh_count();
        next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
        enum EpdDrawError result = EPD_DRAW_INVALID_CROP;
        assert(update_display_reader_joined(&hl, body, top, footer, false, E0470_TURN_RTL, &result));
        assert(result == EPD_DRAW_EMPTY_LINE_QUEUE);
        guard_draw_result(&hl, result);
        assert(full_draws == before_full + 1 && clears == before_clears + 1);
        assert(display_full_refresh_count() == before_seq + 1);
        front[40] = 0x60;
        const unsigned before_scans = static_black_scans;
        assert(update_display_reader_joined(&hl, body, top, footer, false, E0470_TURN_RTL, &result));
        assert(result == EPD_DRAW_SUCCESS && static_black_scans == before_scans + 1);
        assert(full_draws == before_full + 1 && clears == before_clears + 1);
        assert(display_full_refresh_count() == before_seq + 1);
        use_join_wave = bg_join_wave = false;

        // 同样验证分步阅读正文静态黑补偿欠载恢复后，下一次正文翻页不触发多余全刷。
        // Verify the split STATIC_BLACK_READER path also clears the pending full-refresh flag after underrun recovery.
        front[40] = 0x70;
        next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
        assert(update_display_area_reader_turn(&hl, &test_gl16, MODE_GL16, body, true) == EPD_DRAW_EMPTY_LINE_QUEUE);
        guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
        assert(full_draws == before_full + 2 && clears == before_clears + 2);
        assert(display_full_refresh_count() == before_seq + 2);
        front[40] = 0x80;
        const unsigned scans_after = static_black_scans;
        assert(update_display_area_reader_turn(&hl, &test_gl16, MODE_GL16, body, true) == EPD_DRAW_SUCCESS);
        assert(static_black_scans == scans_after + 1 && full_draws == before_full + 2);
        assert(display_full_refresh_count() == before_seq + 2);
        check_underrun_recovery = false;
        // 恢复默认时钟以免影响后续用例。/ Restore default pclk for subsequent cases.
        display_notify_sleep_wake();
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_DEFAULT_MHZ);
    }
    full_size_fb = false;
    free(diff); free(back); free(front);
}

// 独立构造四个方向的预览和定稿目标，核对视口边界和灰阶。
// Construct preview and settle targets independently in all rotations and check viewport bounds and grays.
static int list_at(int x, int y) {
    int w = epd_width(), h = epd_height();
    switch (rotation) {
        case EPD_ROT_PORTRAIT: return x*w + w-1-y;
        case EPD_ROT_INVERTED_PORTRAIT: return (h-1-x)*w+y;
        case EPD_ROT_INVERTED_LANDSCAPE: return (h-1-y)*w+w-1-x;
        default: return y*w+x;
    }
}
static void list_ink(uint8_t *fb, int x, int y, int level) {
    int i = list_at(x,y), shift = 4*(i&1);
    fb[i/2] = (fb[i/2] & ~(15u<<shift)) | (level<<shift);
}
static void list_overhang(uint8_t *fb, EpdRect keep, const void *arg) {
    assert(!keep.height && !arg);
    for (int y=18;y<35;++y) for (int x=30;x<62;++x) list_ink(fb,x,y,(x-30)%16);
}
static void test_list_paint(void) {
    const size_t n = (size_t)epd_width()*epd_height();
    uint8_t *front=malloc(n/2), *back=malloc(n/2), *diff=malloc(n), *expected=malloc(n/2), *binary=malloc(n/2);
    assert(front && back && diff && expected && binary);
    bool lines[684]; uint8_t cols[1216/2];
    EpdiyHighlevelState hl={.front_fb=front,.back_fb=back,.difference_fb=diff,.dirty_lines=lines,.dirty_columns=cols};
    const EpdRect view={26,20,98,12};
    list_hl=&hl;list_view=view;
    for (int rot=0;rot<4;++rot) {
        rotation=rot;
        const unsigned before=list_scans, generic_before=list_generic_diff_calls;
        // 视口外 front 与 back 故意不一致，包含对齐后新增的列。
        // Leave pending differences outside the viewport, including the extra aligned columns.
        memset(back,0x77,n/2); memset(front,0x22,n/2); memset(binary,0x77,n/2);
        for (int y=20;y<32;++y) for (int x=26;x<124;++x) {
            int level=x>=30&&x<62?(x-30)%16:15;
            list_ink(binary,x,y,level<8?0:15);
        }
        assert(display_list_paint(&hl,view,list_overhang,NULL,true,0,0,0));
        memcpy(expected,binary,n/2);
        for (size_t i=0;i<n/2;++i) {
            if ((expected[i]&15)==7) expected[i]=(expected[i]&0xf0)|2;
            if ((expected[i]>>4)==7) expected[i]=(expected[i]&15)|0x20;
        }
        assert(!memcmp(expected,front,n/2));
        bool preview_scanned;
        list_preview=true;
        memset(diff,0xa5,n);
        assert(display_list_refresh(&hl,view,true,&preview_scanned)==EPD_DRAW_SUCCESS&&list_scans==before+1);
        assert(preview_scanned);
        assert(!memcmp(back,binary,n/2));
        assert(display_list_refresh(&hl,view,true,&preview_scanned)==EPD_DRAW_SUCCESS&&list_scans==before+1);
        assert(!preview_scanned);
        assert(list_generic_diff_calls==generic_before);
        for (int y=20;y<32;++y) for (int x=26;x<124;++x)
            list_ink(expected,x,y,x>=30&&x<62?(x-30)%16:15);
        assert(display_list_paint(&hl,view,list_overhang,NULL,false,0,0,0));
        assert(!memcmp(expected,front,n/2));
        assert(!display_list_paint(&hl,(EpdRect){-4,20,100,12},list_overhang,NULL,true,0,0,0));
        assert(!memcmp(expected,front,n/2));
        display_list_ghost_reset();
        list_preview=false;
        next_draw_error=EPD_DRAW_OTHER_ERROR;
        assert(display_list_refresh(&hl,view,false,NULL)==EPD_DRAW_OTHER_ERROR&&list_scans==before+2);
        assert(!memcmp(back,binary,n/2));
        assert(display_list_refresh(&hl,view,false,&preview_scanned)==EPD_DRAW_SUCCESS&&list_scans==before+3);
        assert(!preview_scanned);
        assert(list_generic_diff_calls==generic_before+2);
        memset(expected,0x77,n/2);
        for (int y=20;y<32;++y) for (int x=26;x<124;++x)
            list_ink(expected,x,y,x>=30&&x<62?(x-30)%16:15);
        assert(!memcmp(back,expected,n/2));
    }
    list_hl=NULL;
    free(binary);free(expected);free(diff);free(back);free(front);
}

typedef struct { EpdRect view; int offset; bool expect_crop; } list_shift_fixture_t;
static void list_shift_painter(uint8_t *fb, EpdRect keep, const void *arg) {
    const list_shift_fixture_t *f=arg;
    const EpdRect a=f->view;
    assert((keep.height>0)==f->expect_crop);
    if (keep.height) {
        assert(keep.x==a.x && keep.width==a.width && keep.y>a.y && keep.y+keep.height<a.y+a.height);
    }
    for (int y=a.y;y<a.y+a.height;++y) {
        if (keep.height && y>=keep.y && y<keep.y+keep.height) continue;
        for (int x=a.x;x<a.x+a.width;++x) {
            unsigned ink=(unsigned)(x*213+(y+f->offset)*103) >> 4;
            if (ink%5) list_ink(fb,x,y,ink&15);
        }
    }
    // 绘图允许越过视口；这两条不能发布。/ The painter may overhang; never publish these two lines.
    list_ink(fb,a.x,a.y-1,3);
    list_ink(fb,a.x,a.y+a.height,3);
}

static void test_list_overlap(void) {
    const size_t n=(size_t)epd_width()*epd_height();
    uint8_t *front=malloc(n/2), *back=malloc(n/2), *diff=malloc(n), *expected=malloc(n/2);
    assert(front && back && diff && expected);
    EpdiyHighlevelState hl={.front_fb=front,.back_fb=back,.difference_fb=diff};
    const EpdRect view={26,20,98,120};
    for (int rot=0;rot<4;++rot) {
        rotation=rot;
        list_shift_fixture_t fixture={.view=view,.offset=230};
        memset(front,0x25,n/2);
        assert(display_list_paint(&hl,view,list_shift_painter,&fixture,true,0,10,10));
        memcpy(back,front,n/2);
        const int moves[]={1,-1,17,-17,18,-18,38,-38,61,-61,0,INT_MIN,INT_MAX};
        const int guards[][2]={{10,10},{40,10},{10,40},{100,10},{10,100}};
        for (unsigned g=0;g<sizeof(guards)/sizeof(guards[0]);++g)
        for (unsigned i=0;i<sizeof(moves)/sizeof(moves[0]);++i) {
            const int edge_top=guards[g][0], edge_bottom=guards[g][1];
            const int delta=moves[i];
            fixture.offset=230+(delta==INT_MIN || delta==INT_MAX ? 45 : delta);
            fixture.expect_crop=false;
            assert(display_list_paint(&hl,view,list_shift_painter,&fixture,true,0,10,10));
            memcpy(expected,front,n/2);
            memset(front,0x25,n/2); memset(diff,0x88,n);
            fixture.expect_crop=delta && delta>=-40 && delta<=40 &&
                edge_top+edge_bottom+abs(delta)+(delta%2!=0)<=view.height-view.height/6;
            assert(display_list_paint(&hl,view,list_shift_painter,&fixture,true,delta,edge_top,edge_bottom));
            assert(!memcmp(expected,front,n/2));
        }
        fixture.expect_crop=false;
        assert(display_list_paint(&hl,view,list_shift_painter,&fixture,false,17,10,10));
    }
    rotation=EPD_ROT_LANDSCAPE;
    free(expected);free(diff);free(back);free(front);
}

static void test_list_pack_mixed(void) {
    const size_t n=(size_t)epd_width()*epd_height();
    uint8_t *front=malloc(n/2+1), *back=malloc(n/2+1), *diff=malloc(n+1), *expected=malloc(n/2);
    assert(front && back && diff && expected);
    bool lines[684]; _Alignas(uint32_t) uint8_t cols[1216/2];
    const EpdRect view={6,12,76,20};
    list_view=view;
    list_preview=true;
    rotation=EPD_ROT_LANDSCAPE;
    for (int misalign=0;misalign<=1;++misalign) {
        EpdiyHighlevelState hl={.front_fb=front+misalign,.back_fb=back+misalign,
            .difference_fb=diff+misalign,.dirty_lines=lines,.dirty_columns=cols};
        list_hl=&hl;
        memset(hl.front_fb,0x99,n/2); memset(hl.back_fb,0x3e,n/2); memset(hl.difference_fb,0xa5,n);
        memcpy(expected,hl.back_fb,n/2);
        // 遍历 256 种转换，并混入整行干净与纯黑/白长段。
        // Cover all 256 transitions plus wholly clean rows and long black/white runs.
        for (int y=0;y<view.height;++y) for (int x=0;x<view.width;++x) {
            const unsigned pair=(y*view.width+x)%256u;
            unsigned old=pair&15, level=pair>>4;
            if (y>=8) {
                old=level=x<24?0:(x<48?15:pair&15);
                if (y%2 && x>=54 && x%3==0) level=15-level;
            }
            list_ink(hl.front_fb,view.x+x,view.y+y,level);
            list_ink(hl.back_fb,view.x+x,view.y+y,old);
            list_ink(expected,view.x+x,view.y+y,level);
        }
        const unsigned before=list_scans, generic_before=list_generic_diff_calls;
        assert(display_list_refresh(&hl,view,true,NULL)==EPD_DRAW_SUCCESS && list_scans==before+1);
        assert(list_generic_diff_calls==generic_before && !memcmp(expected,hl.back_fb,n/2));
    }
    display_list_ghost_reset();
    list_hl=NULL;
    free(expected); free(diff); free(back); free(front);
}

static void test_list_ghost_cleanup(void) {
    const size_t n=(size_t)epd_width()*epd_height();
    uint8_t *front=malloc(n/2+1), *back=malloc(n/2+1), *diff=malloc(n+1);
    assert(front && back && diff);
    bool lines[684]; _Alignas(uint32_t) uint8_t cols[1216/2];
    const EpdRect view={6,12,76,20};
    list_view=view;
    for (int rot=0;rot<4;++rot) for (int odd=0;odd<=1;++odd) {
        rotation=rot;
        EpdiyHighlevelState hl={.front_fb=front+odd,.back_fb=back+odd,.difference_fb=diff+odd,
                               .dirty_lines=lines,.dirty_columns=cols};
        list_hl=&hl;
        // 同一轮记住数帧成功擦除；排除边界、浅灰、当前灰边和当前非白。
        // Keep successful erases across previews; exclude borders, pale source ink and final ink or its halo.
        const int points[][3]={{9,16,0},{23,19,7},{34,22,3},{44,22,0},{53,22,8},{6,22,2},{66,26,5}};
        memset(hl.front_fb,0xff,n/2); memset(hl.back_fb,0xff,n/2); memset(hl.difference_fb,0xa5,n);
        for (unsigned i=0;i<6;++i) list_ink(hl.back_fb,points[i][0],points[i][1],points[i][2]);
        list_ink(hl.front_fb,points[6][0],points[6][1],points[6][2]);
        list_preview=true;
        const unsigned before=list_scans, notings=list_noted_pairs;
        bool preview_scanned;
        assert(display_list_refresh(&hl,view,true,&preview_scanned)==EPD_DRAW_SUCCESS&&preview_scanned);
        list_ink(hl.front_fb,points[6][0],points[6][1],15);
        memset(hl.difference_fb,0xa5,n);
        assert(display_list_refresh(&hl,view,true,NULL)==EPD_DRAW_SUCCESS);
        assert(display_list_refresh(&hl,view,true,&preview_scanned)==EPD_DRAW_SUCCESS&&!preview_scanned);
        list_ink(hl.front_fb,35,23,14);
        list_ink(hl.front_fb,44,22,4);
        list_expected_tags[0]=list_at(9,16); list_expected_tags[1]=list_at(23,19); list_expected_tags[2]=list_at(66,26);
        list_preview=false; list_tag_count=3;
        assert(display_list_refresh(&hl,view,false,&preview_scanned)==EPD_DRAW_SUCCESS&&!preview_scanned);
        assert(list_noted_pairs==notings+1&&list_scans==before+3&&!memcmp(hl.front_fb,hl.back_fb,n/2));
        list_tag_count=0;
        assert(display_list_refresh(&hl,view,false,&preview_scanned)==EPD_DRAW_SUCCESS&&!preview_scanned);

        // 真实 FE、内存不足、失败、换视口、离页或缺少试验表均回到原 GL16，不污染后续历史。
        // True FE, OOM, failed output, changed viewport, exit and unavailable wave all fall back without stale history.
        for (int fail_case=0;fail_case<6;++fail_case) {
            memset(hl.front_fb,0xff,n/2); memset(hl.back_fb,0xff,n/2); memset(hl.difference_fb,0xa5,n);
            const unsigned allocs=ghost_allocs;
            ghost_oom=fail_case==1;
            list_ink(hl.back_fb,9,16,0);
            list_preview=true;
            if (fail_case==2) next_draw_error=EPD_DRAW_OTHER_ERROR;
            const enum EpdDrawError err=fail_case==2 ? EPD_DRAW_OTHER_ERROR : EPD_DRAW_SUCCESS;
            assert(display_list_refresh(&hl,view,true,NULL)==err);
            if (ghost_oom) {
                assert(display_list_refresh(&hl,view,true,NULL)==EPD_DRAW_SUCCESS&&ghost_allocs==allocs+1);
                ghost_oom=false;
            }
            if (fail_case==0) list_ink(hl.back_fb,10,16,14);
            if (fail_case==3) { list_view.x+=2; list_view.y+=2; }
            if (fail_case==4) display_list_ghost_reset();
            ghost_wave_unavailable=fail_case==5;
            list_preview=false;
            assert(display_list_refresh(&hl,list_view,false,&preview_scanned)==EPD_DRAW_SUCCESS&&!preview_scanned);
            list_view=view;
            assert(list_noted_pairs==notings+1);
        }
        ghost_wave_unavailable=false;
    }
    list_hl=NULL;
    free(diff);free(back);free(front);
}

static void test_comic_regions(void) {
    size_t bytes = (size_t)epd_width() * epd_height() / 2;
    uint8_t *front = malloc(bytes), *back = malloc(bytes), *original = malloc(bytes), *diff = malloc(2 * bytes);
    assert(front && back && original && diff);
    for (size_t i = 0; i < 2 * bytes; i += 2) {
        unsigned a = i & 255, b = (i + 1) & 255;
        original[i / 2] = (a & 15) | (b << 4);
        front[i / 2] = (a >> 4) | (b & 0xf0);
    }
    EpdiyHighlevelState hl = {.front_fb=front, .back_fb=back, .difference_fb=diff};
    comic_front = front; comic_back = original; full_size_fb = true;
    for (int rot = 0; rot < 4; ++rot) for (int bars = 0; bars < 4; ++bars) {
        rotation = (enum EpdRotation)rot;
        int width = epd_rotated_display_width(), height = epd_rotated_display_height();
        int top = bars & 1 ? 83 : 0, footer = bars & 2 ? 71 : 0;
        comic_body = (EpdRect){0, top, width, height - top - footer};
        for (int fail = 0; fail < 2; ++fail) {
            memcpy(back, original, bytes);
            enum EpdDrawError expected = fail ? EPD_DRAW_OTHER_ERROR : EPD_DRAW_SUCCESS;
            next_draw_error = expected;
            unsigned scans = comic_scans;
            int full = full_draws;
            assert(update_display_reader_comic(&hl, &comic_wave, comic_body) == expected);
            assert(comic_scans == scans + (bars != 0) && full_draws == full + (bars == 0));
            if (!bars) assert(waveform_at_draw == &E0470_FULL_WAVEFORM && last_mode == MODE_GC16);
            assert(!memcmp(back, fail ? original : front, bytes));
        }
    }
    // 图框可重叠或分离，奇数边界不能误推相邻像素。/ Boxes may overlap or leave gaps; odd edges must not drive neighbors.
    const EpdRect boxes[]={{17,83,401,231},{221,113,391,177},{37,387,537,253}};
    art_boxes=boxes; art_count=3;
    for (int rot=0;rot<4;++rot) for (int fail=0;fail<2;++fail) {
        rotation=(enum EpdRotation)rot;
        memcpy(back,original,bytes);
        unsigned scans=comic_scans;
        next_draw_error=fail?EPD_DRAW_OTHER_ERROR:EPD_DRAW_SUCCESS;
        assert(update_display_reader_art(&hl,boxes,3)==(fail?EPD_DRAW_OTHER_ERROR:EPD_DRAW_SUCCESS));
        assert(comic_scans==scans+1 && !memcmp(back,fail?original:front,bytes));
    }
    art_count=0;art_boxes=NULL;
    assert(update_display_reader_art(&hl,boxes,0)==EPD_DRAW_INVALID_CROP);
    assert(update_display_reader_art(&hl,boxes,13)==EPD_DRAW_INVALID_CROP);
    const EpdRect invalid[]={boxes[0],{0,0,0,12}};
    assert(update_display_reader_art(&hl,invalid,2)==EPD_DRAW_INVALID_CROP);
    memcpy(back, original, bytes);
    int full = full_draws;
    assert(update_display_reader_comic(&hl, &E0470_FULL_WAVEFORM, comic_body) == EPD_DRAW_SUCCESS);
    assert(full_draws == full + 1 && !memcmp(back, front, bytes));
    full_size_fb = false;
    free(diff); free(original); free(back); free(front);
    puts("comic: one GC16 scan, all rotation and bar combinations, exact odd edges, error baseline and original-table fallback");
}

int main(void) {
    uint8_t front[FB_BYTES], back[FB_BYTES];
    for (size_t i = 0; i < FB_BYTES; ++i) target[i] = (uint8_t)(i * 37U + 3U);
    memcpy(front, target, FB_BYTES);
    memset(back, 0x55, FB_BYTES);
    EpdiyHighlevelState hl = {.front_fb = front, .back_fb = back, .waveform = &E0470_WAVEFORM};
    // 局部控件刷新不推进整页清残影计数；第 40 次整页差分才升级为 GC16。
    // Local control updates do not advance cleanup; only the 40th whole-page differential promotes to GC16.
    clears = draws = full_draws = last_mode = 0;
    for (int i = 0; i < 80; ++i)
        assert(update_display_area_with(&hl, &E0470_WAVEFORM, MODE_GL16, (EpdRect){0, 0, 16, 16}) == EPD_DRAW_SUCCESS);
    assert(last_mode == MODE_GL16);
    // 反复局部差分不强驱动未变像素，也不累积整页 GC16 计数。
    // Repeated local differentials neither force unchanged pixels nor advance whole-page GC16 cleanup.
    int locals_full = full_draws;
    for (int i = 0; i < 200; ++i)
        assert(update_display_area_diff_with(&hl, &E0470_WAVEFORM, MODE_GL16,
                                            (EpdRect){0, 160, 684, 936}) == EPD_DRAW_SUCCESS);
    assert(full_draws == locals_full && last_mode == MODE_GL16);
    // 词栏停顿整理必须驱动未变化的白底；局部 GL16 不清整屏、不升级 GC16。
    // Idle word-strip settling drives unchanged white pixels without screen clears or GC16 promotion.
    for (int i = 0; i < 80; ++i) {
        int before_full = full_draws, before_draws = draws;
        assert(update_display_area_full_with(&hl, &E0470_WAVEFORM, MODE_GL16,
                                            (EpdRect){24, 612, 636, 114}) == EPD_DRAW_SUCCESS);
        assert(full_draws == before_full + 1 && draws == before_draws + 1 && !clears);
        assert(last_area.x == 24 && last_area.y == 612 && last_area.width == 636 && last_area.height == 114);
        assert(last_mode == MODE_GL16 && waveform_at_draw == &E0470_WAVEFORM && correct_target_at_draw);
    }
    for (int i = 0; i < APP_UI_GC16_EVERY - 1; ++i) {
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(last_mode == MODE_GL16);
    }
    assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
    assert(last_mode == MODE_GC16);

    // 普通子页面一次输出柔和灰阶，第三次不驱动整页，达到原阈值仍用原表GC16。
    // Ordinary subpages use one soft-gray difference without third-page full output, retaining original-table GC16 at the threshold.
    for (int i = 0; i < APP_UI_FAST_GC16_EVERY - 1; ++i) {
        int prior_full = full_draws;
        assert(update_display_fast_page(&hl) == EPD_DRAW_SUCCESS);
        assert(last_mode == MODE_GL16 && last_scan == BOARD_EPD_SCAN_FULL);
        assert(waveform_at_draw == &soft_gray && hl.waveform == &E0470_WAVEFORM);
        assert(full_draws == prior_full);
    }
    assert(update_display_fast_page(&hl) == EPD_DRAW_SUCCESS);
    assert(last_mode == MODE_GC16 && waveform_at_draw == &E0470_WAVEFORM && last_scan == BOARD_EPD_SCAN_FULL && full_draws > 0);

    // Standalone image pages retain three optical cleanup cycles and the full grayscale waveform.
    memcpy(front, target, FB_BYTES);
    memset(back, 0x55, FB_BYTES);
    clears = draws = clear_cycles = 0;
    assert(update_display_image_gray(&hl) == EPD_DRAW_SUCCESS);
    assert(clears == 1 && clear_cycles == 3 && draws == 1 && white_baseline && correct_target_at_draw);
    assert(last_mode == MODE_GC16 && waveform_at_draw == &E0470_FULL_WAVEFORM &&
           hl.waveform == &E0470_WAVEFORM);

    // Reader entry image frames use one cleanup cycle, while the standalone image page retains three.
    memcpy(front, target, FB_BYTES);
    memset(back, 0x55, FB_BYTES);
    clears = draws = clear_cycles = 0;
    assert(update_display_reader_image_gray(&hl) == EPD_DRAW_SUCCESS);
    assert(clears == 1 && clear_cycles == 1 && draws == 1 && white_baseline && correct_target_at_draw);
    assert(last_mode == MODE_GC16 && waveform_at_draw == &E0470_FULL_WAVEFORM &&
           hl.waveform == &E0470_WAVEFORM);

    // 标准三轮清白先于48相出图，失败仍保留完整重建请求。
    // Three Standard clears precede full GC16; an interruption defers recovery.
    for (unsigned fail = 0; fail < 3; ++fail) {
        memcpy(front, target, FB_BYTES);
        memset(back, 0x55, FB_BYTES);
        clears = draws = clear_cycles = 0;
        const int prior_full = full_draws;
        const enum EpdDrawError expected = fail == 2 ? EPD_DRAW_INCOMPLETE_FRAME :
            fail ? EPD_DRAW_OTHER_ERROR : EPD_DRAW_SUCCESS;
        if (fail == 2) next_clear_error = expected;
        else next_draw_error = expected;
        assert(update_display_full_clean(&hl) == expected);
        assert(clears == 1 && clear_cycles == 3 && draws == (fail != 2));
        assert(!memcmp(front, target, FB_BYTES));
        if (fail != 2) {
            assert(clears_at_draw == 1 && full_draws == prior_full + 1);
            assert(white_baseline && correct_target_at_draw);
            assert(last_mode == MODE_GC16 && waveform_at_draw == &E0470_FULL_WAVEFORM);
        } else assert(full_draws == prior_full && back[0] == 0x55);
        assert(hl.waveform == &E0470_WAVEFORM && !ota_display_depth);
        assert(update_display_full(&hl) == EPD_DRAW_SUCCESS);
        assert(clears == (fail ? 2 : 1) && !memcmp(back, target, FB_BYTES));
        assert(waveform_at_draw == (fail ? &E0470_FULL_WAVEFORM : &E0470_WAVEFORM));
    }

    // 壁纸清白至多一轮；清白中断不得伪造白底，重画失败不得在本次重复清白。
    // Wallpapers clear at most once; an interrupted clear must not supply a white baseline, and a failed draw must not retry inline.
    for (unsigned failure = 0; failure < 4; ++failure) {
        memcpy(front, target, FB_BYTES);
        memset(back, 0x55, FB_BYTES);
        clears = draws = clear_cycles = 0;
        if (failure == 1) next_clear_error = EPD_DRAW_INCOMPLETE_FRAME;
        if (failure == 2) next_draw_error = EPD_DRAW_OTHER_ERROR;
        power_failure = failure == 3;
        const enum EpdDrawError errors[] = {EPD_DRAW_SUCCESS, EPD_DRAW_INCOMPLETE_FRAME,
                                           EPD_DRAW_OTHER_ERROR, DISPLAY_DRAW_POWER_NOT_READY};
        assert(update_display_full_clean_once(&hl) == errors[failure]);
        assert(clears == (failure != 3) && clear_cycles == (unsigned)(failure != 3));
        assert(draws == (failure == 0 || failure == 2));
        assert(hl.waveform == &E0470_WAVEFORM && !ota_display_depth && !memcmp(front, target, FB_BYTES));
        if (failure == 1 || failure == 3) {
            for (size_t i = 0; i < FB_BYTES; ++i) assert(back[i] == 0x55);
        } else {
            assert(clears_at_draw == 1 && white_baseline && correct_target_at_draw);
            assert(last_mode == MODE_GL16 && waveform_at_draw == &E0470_FULL_WAVEFORM);
            if (!failure) assert(!memcmp(back, target, FB_BYTES));
        }
        power_failure = false;
        if (failure == 3) now_us += 1001000;
        assert(update_display_full(&hl) == EPD_DRAW_SUCCESS);
        assert(clears == (failure == 1 || failure == 2 ? 2 : 1) && !memcmp(back, target, FB_BYTES));
        assert(waveform_at_draw == (failure ? &E0470_FULL_WAVEFORM : &E0470_WAVEFORM));
    }

    // 可靠历史不清白；直刷失败后，下一次最多受检清白一轮，且中断时不输出目标画面。
    // Reuse valid history; after a failed direct draw, the next commit uses at most one checked clear and does not draw if interrupted.
    memcpy(front, target, FB_BYTES);
    memset(back, 0x55, FB_BYTES);
    clears = draws = clear_cycles = 0;
    assert(update_display_full_clean_once_if_needed(&hl) == EPD_DRAW_SUCCESS);
    assert(!clears && !clear_cycles && draws == 1 && last_mode == MODE_GC16);
    assert(waveform_at_draw == &E0470_WAVEFORM && !memcmp(back, target, FB_BYTES));
    // 透明书封请求完整 48 相 GC16：历史可靠时不清白且直接用完整表，成功后恢复默认波形。
    // Transparent covers request complete 48-phase GC16: skip clearing on valid history, use the full table, and restore the default waveform on success.
    memset(back, 0x55, FB_BYTES);
    clears = draws = clear_cycles = 0;
    display_request_full_refresh();
    assert(update_display_full_clean_once_if_needed(&hl) == EPD_DRAW_SUCCESS);
    assert(!clears && !clear_cycles && draws == 1 && last_mode == MODE_GC16);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && hl.waveform == &E0470_WAVEFORM && !memcmp(back, target, FB_BYTES));
    memset(back, 0x55, FB_BYTES);
    next_draw_error = EPD_DRAW_OTHER_ERROR;
    assert(update_display_full_clean_once_if_needed(&hl) == EPD_DRAW_OTHER_ERROR);
    assert(!clears && !clear_cycles && draws == 2 && back[0] == 0x55);
    next_clear_error = EPD_DRAW_INCOMPLETE_FRAME;
    assert(update_display_full_clean_once_if_needed(&hl) == EPD_DRAW_INCOMPLETE_FRAME);
    assert(clears == 1 && clear_cycles == 1 && draws == 2 && back[0] == 0x55);
    assert(update_display_full_clean_once_if_needed(&hl) == EPD_DRAW_SUCCESS);
    assert(clears == 2 && clear_cycles == 2 && draws == 3 && last_mode == MODE_GL16);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && white_baseline && correct_target_at_draw);
    assert(!memcmp(back, target, FB_BYTES) && hl.waveform == &E0470_WAVEFORM && !ota_display_depth);

    // 撤回跟手滚动后，解锁的下一帧仍须全刷一次，随后恢复局部差分。
    // Removing follow scrolling must retain exactly one full update on the next wake frame, then resume local differences.
    int before_wake_full = full_draws;
    display_request_full_refresh();
    assert(update_display_area_diff_with(&hl, &E0470_WAVEFORM, MODE_GL16,
                                        (EpdRect){0,160,684,928}) == EPD_DRAW_SUCCESS);
    assert(full_draws == before_wake_full + 1 && last_mode == MODE_GC16);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && hl.waveform == &E0470_WAVEFORM);
    assert(update_display_area_diff_with(&hl, &E0470_WAVEFORM, MODE_GL16,
                                        (EpdRect){0,160,684,928}) == EPD_DRAW_SUCCESS);
    assert(full_draws == before_wake_full + 1 && last_mode == MODE_GL16);
    display_request_full_refresh();
    assert(update_display_fast_page(&hl) == EPD_DRAW_SUCCESS);
    assert(full_draws == before_wake_full + 2 && last_mode == MODE_GC16);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && hl.waveform == &E0470_WAVEFORM);
    // 扫描失败保留48相请求，供电恢复重建也不能降回36相。
    // Failed scans retain 48-phase requests, including full reconstruction after power recovery.
    display_request_full_refresh();
    next_draw_error = EPD_DRAW_OTHER_ERROR;
    assert(update_display_full(&hl) == EPD_DRAW_OTHER_ERROR);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && hl.waveform == &E0470_WAVEFORM);
    int before_retry_clears = clears;
    assert(update_display_fast_page(&hl) == EPD_DRAW_SUCCESS);
    assert(clears == before_retry_clears + 1 && white_baseline);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && hl.waveform == &E0470_WAVEFORM);
    display_request_full_refresh(); power_failure = true;
    assert(update_display_fast_page(&hl) == DISPLAY_DRAW_POWER_NOT_READY);
    now_us += 1001000; power_failure = false;
    assert(update_display_fast_page(&hl) == EPD_DRAW_SUCCESS);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && hl.waveform == &E0470_WAVEFORM);
    assert(update_display_full(&hl) == EPD_DRAW_SUCCESS);
    assert(waveform_at_draw == &E0470_WAVEFORM);
    display_request_full_refresh();
    next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
    assert(update_display_full(&hl) == EPD_DRAW_EMPTY_LINE_QUEUE);
    guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
    assert(waveform_at_draw == &E0470_FULL_WAVEFORM && hl.waveform == &E0470_WAVEFORM);
    assert(update_display_full(&hl) == EPD_DRAW_SUCCESS && waveform_at_draw == &E0470_WAVEFORM);
    // 页面自定义出口同样服从一次48相请求；成功时无预清白，失败时保持重试。
    // Custom page exits also honor one 48-phase request, without pre-clearing on success and retaining failed retries.
    for (unsigned path = 0; path < 16; ++path) {
        memcpy(front, target, FB_BYTES); memset(back, 0x55, FB_BYTES);
        int before_draws = draws, before_clears = clears, before_full = full_draws;
        display_request_full_refresh();
        assert(power_fault_present(&hl, path) == EPD_DRAW_SUCCESS);
        assert(draws == before_draws + 1 && full_draws == before_full + 1 && clears == before_clears);
        assert(last_mode == MODE_GC16 && waveform_at_draw == &E0470_FULL_WAVEFORM);
        assert(hl.waveform == &E0470_WAVEFORM && !memcmp(front, back, FB_BYTES));
        assert(update_display_full(&hl) == EPD_DRAW_SUCCESS && waveform_at_draw == &E0470_WAVEFORM);
    }

    clocks = powerons = clears = draws = full_draws = last_mode = 0;
    guard_draw_result(&hl, EPD_DRAW_SUCCESS);
    guard_draw_result(&hl, EPD_DRAW_OTHER_ERROR);
    assert(!clocks && !clears && !draws && !memcmp(front, target, FB_BYTES));
    for (int bulk = 0; bulk < 2; ++bulk) {
        memcpy(front, target, FB_BYTES);
        memset(back, 0x55, FB_BYTES);
        clocks = powerons = clears = draws = full_draws = last_mode = 0;
        display_set_bulk_io(bulk != 0);
        guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE | EPD_DRAW_OTHER_ERROR);
        if (memcmp(front, target, FB_BYTES)) {
            fputs("FAIL: underrun recovery erased target front_fb (white screen regression)\n", stderr);
            return 1;
        }
        assert(correct_target_at_draw && !memcmp(presented, target, FB_BYTES));
        assert(white_baseline && full_draws == 1 && draws == 1);
        assert(!memcmp(back, target, FB_BYTES));
        assert(clocks == 1 && safe_clock == DISPLAY_PCLK_SAFE_MHZ && display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
        assert(powerons == 1 && clears == 1 && prefill == (bulk ? DISPLAY_PREFILL_BULK_IO_LINES : DISPLAY_PREFILL_NORMAL_LINES));
    }
    // 缺波形直接沿用 GL16；扫描中断则从白底重建整屏目标，不把半途像素当作已完成。
    // Missing phases use GL16; an interrupted scan rebuilds the target from white.
    display_set_bulk_io(false);
    memcpy(front, target, FB_BYTES);
    memset(back, 0x55, FB_BYTES);
    water_calls = draws = clears = 0;
    water_result = EPD_DRAW_SUCCESS;
    assert(update_display_water_turn(&hl,(EpdRect){0,0,16,16},E0470_TURN_RTL)==EPD_DRAW_SUCCESS);
    assert(water_calls==1&&!draws&&!clears&&last_scan==BOARD_EPD_SCAN_FULL);
    assert(turn_tick_us==21000&&!ota_display_depth);
    water_calls=0;
    water_result = EPD_DRAW_NO_PHASES_AVAILABLE;
    assert(update_display_water_turn(&hl, (EpdRect){0, 0, 16, 16}, E0470_TURN_RTL) == EPD_DRAW_SUCCESS);
    assert(water_calls == 1 && draws == 1 && !clears && last_mode == MODE_GL16);
    memset(back, 0x55, FB_BYTES);
    water_result = EPD_DRAW_OTHER_ERROR;
    assert(update_display_water_turn(&hl, (EpdRect){0, 0, 16, 16}, E0470_TURN_RTL) == EPD_DRAW_SUCCESS);
    assert(water_calls == 2 && clears == 1 && white_baseline && correct_target_at_draw);
    assert(last_mode == MODE_GC16 && !memcmp(back, target, FB_BYTES));
    memcpy(front,target,FB_BYTES);memset(back,0x55,FB_BYTES);draws=clears=full_draws=0;
    // 阅读全刷与 rc90 一致：一轮原表 GC16，不先 epd_clear，也不追加白底文字输出。
    // Reader full refresh matches rc90: one original-table GC16 output, without epd_clear or a white-baseline text pass.
    assert(update_display_full(&hl)==EPD_DRAW_SUCCESS);
    assert(clears==0&&draws==1&&full_draws==1&&last_mode==MODE_GC16&&!white_baseline&&correct_target_at_draw);
    assert(waveform_at_draw==&E0470_WAVEFORM);
    assert(!memcmp(front,target,FB_BYTES)&&!memcmp(back,target,FB_BYTES));
    // 每个输出出口都必须拒绝未就绪的供电；连续输入不重复等待，恢复失败继续要求整屏重建。
    // Every output must reject unready power; queued input cannot repeat the wait, and failed recovery retains the full-screen rebuild request.
    no_change = false;
    for (unsigned path = 0; path < 16; ++path) {
        now_us += 2000000;
        for (unsigned i = 0; i < FB_BYTES; ++i) target[i] = (uint8_t)(i + path * 13);
        memcpy(front, target, FB_BYTES); memset(back, 0x5a, FB_BYTES);
        power_failure = true;
        int before_draws = draws, before_clears = clears, before_water = water_calls;
        assert(power_fault_present(&hl, path) == DISPLAY_DRAW_POWER_NOT_READY);
        assert(draws == before_draws && clears == before_clears && water_calls == before_water);
        assert(!drive_active && !ota_display_depth);
        for (unsigned i = 0; i < FB_BYTES; ++i) assert(back[i] == 0x5a);
        // white 出口的目标本来就是白；其他出口必须保留调用方的完整目标。
        // White output intentionally requests white; every other output preserves the caller's complete target.
        if (path == 6) memset(target, 0xff, FB_BYTES);
        assert(!memcmp(front, target, FB_BYTES));
        int attempts = powerons;
        for (unsigned n = 0; n < 20; ++n)
            assert(update_display_mode_diff(&hl, MODE_GL16) == DISPLAY_DRAW_POWER_NOT_READY);
        guard_draw_result(&hl, DISPLAY_DRAW_POWER_NOT_READY);
        guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
        assert(powerons == attempts && draws == before_draws && clears == before_clears);
        now_us += 1001000; power_failure = false;
        next_draw_error = EPD_DRAW_OTHER_ERROR;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_OTHER_ERROR);
        assert(clears == before_clears + 1 && draws == before_draws + 1 && white_baseline);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(clears == before_clears + 2 && draws == before_draws + 2 && correct_target_at_draw);
        assert(!memcmp(front, target, FB_BYTES) && !memcmp(back, target, FB_BYTES) && !ota_display_depth);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(clears == before_clears + 2);
    }
    puts("power recovery: all 17 outputs reject missing rails without committing back; queued retries are bounded and recovery preserves the target until full output succeeds");
    {
        int before = clears, before_draws = draws;
        assert(update_display_boot_frame(&hl) == EPD_DRAW_SUCCESS);
        assert(clears == before + 1 && draws == before_draws + 1 && white_baseline);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS && clears == before + 1);
    }
    int before = clears, before_draws = draws;
    power_failure = true;
    assert(update_display_boot_frame(&hl) == DISPLAY_DRAW_POWER_NOT_READY);
    assert(clears == before && draws == before_draws);
    now_us += 1001000;
    power_failure = false;
    assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS && clears == before + 1);
    puts("boot: one clear for a centered start; power rejection defers the baseline rebuild");
    test_static_black();
    test_comic_regions();
    test_list_paint();
    test_list_overlap();
    test_list_pack_mixed();
    test_list_ghost_cleanup();
    // 自动恢复回归：冷却+稳定计数、静默恢复、大文件 I/O 抑制、试探失败指数退避、熔断、浅睡唤醒重置、试探确认稳定与 CACHE_L1 补救。
    // Auto-recovery regression: cooldown+ok count, quiet recovery, bulk I/O hold, probe backoff, circuit break, wake reset, probe confirmation, and CACHE_L1 repair.
    {
        display_set_bulk_io(false);
        display_notify_sleep_wake();
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_DEFAULT_MHZ);
        // 稳定满速态：先走满 5 次确认退出试探期，恢复常规 64 行预填。
        for (int i = 0; i < 5; ++i) assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(prefill_at_draw == DISPLAY_PREFILL_NORMAL_LINES);

        // 1. 欠载降到 12 MHz，未满 15s 冷却不恢复。
        next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_EMPTY_LINE_QUEUE);
        guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
        now_us += 14000000;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);

        // 2. 满 15s 且已有 >=2 次成功刷新，但处于 bulk_io 时暂缓恢复；关闭 bulk_io 后立即恢复且进入试探高预填。
        now_us += 2000000;
        display_set_bulk_io(true);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ && prefill_at_draw == DISPLAY_PREFILL_BULK_IO_LINES);
        display_set_bulk_io(false);
        cache_diag_active = true;
        cache_ic_snap = 0x30; cache_dc_snap = 0x10;
        cache_ic_now = 0x10; cache_dc_now = 0x10;
        cache_repairs = 0;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_DEFAULT_MHZ);
        assert(cache_repairs == 1 && cache_ic_now == cache_ic_snap);
        assert(prefill_at_draw == DISPLAY_PREFILL_BULK_IO_LINES);
        cache_diag_active = false;

        // 3. 试探期立即再次欠载：退避升到第 1 档（60s），15s/30s 后不恢复，满 60s 后恢复。
        next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_EMPTY_LINE_QUEUE);
        guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
        now_us += 35000000;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
        now_us += 26000000;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_DEFAULT_MHZ);

        // 4. 继续在试探期连续欠载直到达到退避上限（60s -> 300s -> 900s -> 熔断）。
        const int64_t next_waits[] = {300000000LL, 900000000LL};
        for (size_t i = 0; i < 2; ++i) {
            next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
            assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_EMPTY_LINE_QUEUE);
            guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
            assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
            now_us += next_waits[i] - 1000000LL;
            assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
            assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
            now_us += 2000000LL;
            assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
            assert(display_pclk_mhz() == DISPLAY_PCLK_DEFAULT_MHZ);
        }
        // 第 4 次试探失败触发本轮清醒期熔断：即使经过 1 小时也不自动升频。
        next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_EMPTY_LINE_QUEUE);
        guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
        now_us += 3600LL * 1000000LL;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);

        // 5. 浅睡唤醒后重置退避，下一次非 bulk_io 刷新立即恢复 20 MHz。
        display_notify_sleep_wake();
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_DEFAULT_MHZ);

        // 6. 试探期连续稳定 5 次刷新后确认稳定（退避清零，预填回到 64）；再欠载重新从 15s 起步。
        for (int i = 0; i < 4; ++i) assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(prefill_at_draw == DISPLAY_PREFILL_NORMAL_LINES);
        next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_EMPTY_LINE_QUEUE);
        guard_draw_result(&hl, EPD_DRAW_EMPTY_LINE_QUEUE);
        assert(display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);
        // 30s 静默无需凑满 2 次 12 MHz 刷新即可直接恢复。
        now_us += 30000000LL;
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(display_pclk_mhz() == DISPLAY_PCLK_DEFAULT_MHZ);
        // 验证外部 display_present_begin() 嵌套组内仍能正常推进恢复与试探确认。
        bool outer = display_present_begin();
        for (int i = 0; i < 4; ++i) assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        display_present_end(outer);
        assert(update_display_mode_diff(&hl, MODE_GL16) == EPD_DRAW_SUCCESS);
        assert(prefill_at_draw == DISPLAY_PREFILL_NORMAL_LINES);
        puts("pclk auto-recovery: cooldown, quiet recovery, bulk-IO hold, exponential backoff, circuit break, sleep-wake reset, probe confirmation and CACHE_L1 repair passed");
    }
#if MOGO_READER_NIGHT_27
    {
        // 一次手刷最多清白一轮；重画失败不提交目标，也不在同一次手刷重试。
        // One manual refresh clears once at most; a failed redraw neither commits the target nor retries in the same request.
        static const EpdWaveform night_clean = {.num_modes = 1}, night_turn = {.num_modes = 1};
        const int before_draws = draws, before_clears = clears;
        const unsigned before_cycles = clear_cycles;
        memcpy(front, target, FB_BYTES);
        memset(back, 0x55, FB_BYTES);
        next_clear_error = EPD_DRAW_INCOMPLETE_FRAME;
        assert(update_display_night_clean(&hl, &night_clean) == EPD_DRAW_INCOMPLETE_FRAME);
        assert(draws == before_draws && clears == before_clears + 1 && clear_cycles == before_cycles + 1);
        assert(hl.waveform == &E0470_WAVEFORM && !memcmp(front, target, FB_BYTES));
        for (size_t i = 0; i < FB_BYTES; ++i) assert(back[i] == 0x55);
        assert(update_display_night_differential(&hl, &night_turn) == EPD_DRAW_SUCCESS);
        assert(draws == before_draws + 1 && clears == before_clears + 2 && last_mode == MODE_GC16);
        assert(waveform_at_draw == &E0470_FULL_WAVEFORM && !memcmp(back, target, FB_BYTES));

        const int prior_draws = draws, prior_full = full_draws, prior_clears = clears;
        const unsigned prior_cycles = clear_cycles;
        memcpy(front, target, FB_BYTES);
        memset(back, 0x55, FB_BYTES);
        next_draw_error = EPD_DRAW_EMPTY_LINE_QUEUE;
        assert(update_display_night_clean(&hl, &night_clean) == EPD_DRAW_EMPTY_LINE_QUEUE);
        assert(draws == prior_draws + 1 && full_draws == prior_full + 1 && clears == prior_clears + 1);
        assert(clear_cycles == prior_cycles + 1 && clears_at_draw == clears);
        assert(waveform_at_draw == &night_clean && hl.waveform == &E0470_WAVEFORM);
        assert(last_mode == MODE_GL16 && white_baseline && correct_target_at_draw);
        for (size_t i = 0; i < FB_BYTES; ++i) assert(back[i] == 0xff);
        assert(!memcmp(front, target, FB_BYTES) && display_pclk_mhz() == DISPLAY_PCLK_SAFE_MHZ);

        assert(update_display_night_clean(&hl, &night_clean) == EPD_DRAW_SUCCESS);
        assert(draws == prior_draws + 2 && full_draws == prior_full + 2 && clears == prior_clears + 2);
        assert(clear_cycles == prior_cycles + 2 && clears_at_draw == clears);
        assert(waveform_at_draw == &night_clean && hl.waveform == &E0470_WAVEFORM);
        assert(last_mode == MODE_GL16 && white_baseline && !memcmp(back, target, FB_BYTES));

        target[0] ^= 0xff;
        memcpy(front, target, FB_BYTES);
        assert(update_display_night_differential(&hl, &night_turn) == EPD_DRAW_SUCCESS);
        assert(waveform_at_draw == &night_turn && last_mode == MODE_GL16 && !white_baseline);
        assert(draws == prior_draws + 3 && clears == prior_clears + 2 && !memcmp(back, target, FB_BYTES));
        puts("night manual cleanup: exactly one clear cycle per request; first subsequent turn uses the committed frame");
    }
#endif
}

// Continuous state is exercised separately with native-size buffers.

void epd_fill_rect(EpdRect area, uint8_t color, uint8_t *fb) {
    (void)area; (void)color; (void)fb; assert(false);
}
