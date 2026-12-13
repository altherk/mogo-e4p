/*
 * 中文：记录真实呈现路由的显示调用，检查区域、波形、错误传播和水波纹节拍恢复。
 * English: Record real presentation calls to check regions, waveforms, error propagation and restored ripple pacing.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "reader_present.h"
#include "display_refresh_policy.h"
#include "display.h"
#include "display_reader_waveform.h"
#include "display_normalize.h"
#include "e0470_epaper_waveform.h"

const EpdWaveform E0470_WAVEFORM = {.num_modes=1}, E0470_FULL_WAVEFORM = {.num_modes=2},
    E0470_FOLLOW_WAVEFORM = {.num_modes=3};
static unsigned present_depth, completed_presentations;
bool display_present_begin(void) { ++present_depth; return true; }
void display_present_end(bool held) { assert(held && present_depth == 1); --present_depth; ++completed_presentations; }

static const EpdWaveform text = {.num_modes=4}, page = {.num_modes=5}, image = {.num_modes=6},
    normalize = {.num_modes=7}, normalize_gray = {.num_modes=8}, background = {.num_modes=9}, comic = {.num_modes=10};
#if MOGO_READER_NIGHT_27
static const EpdWaveform night = {.num_modes=11}, night_clean = {.num_modes=12};
static bool night_missing, night_clean_missing;
#endif
static bool use_background;
const EpdWaveform* display_reader_text_waveform(void) { return &text; }
const EpdWaveform* display_reader_page_waveform(void) { return &page; }
const EpdWaveform* display_reader_image_waveform(void) { return &image; }
const EpdWaveform* display_normalize_waveform(bool gray) {
    return gray ? &normalize_gray : &normalize;
}
const EpdWaveform *display_waveform_get(display_waveform_id_t id) {
    switch(id) {
        case DISPLAY_WAVE_DEFAULT: return &E0470_WAVEFORM;
        case DISPLAY_WAVE_FULL: return &E0470_FULL_WAVEFORM;
        case DISPLAY_WAVE_FOLLOW: return &E0470_FOLLOW_WAVEFORM;
        case DISPLAY_WAVE_READER_TEXT: return &text;
        case DISPLAY_WAVE_READER_INK: return &page;
        case DISPLAY_WAVE_READER_BACKGROUND: return &background;
#if MOGO_READER_NIGHT_27
        case DISPLAY_WAVE_READER_NIGHT: return night_missing ? NULL : &night;
        case DISPLAY_WAVE_READER_NIGHT_CLEAN: return night_clean_missing ? NULL : &night_clean;
#endif
        case DISPLAY_WAVE_READER_COMIC: return &comic;
        case DISPLAY_WAVE_READER_IMAGE: return &image;
        case DISPLAY_WAVE_NORMALIZE: return &normalize;
        case DISPLAY_WAVE_NORMALIZE_GRAY: return &normalize_gray;
        default: assert(!"unexpected waveform"); return NULL;
    }
}
display_refresh_context_t display_refresh_context(void) {
    return (display_refresh_context_t){.reader_background = use_background};
}
enum EpdDrawError update_display_area_diff_padded(EpdiyHighlevelState *s, const EpdWaveform *w,
                                                 enum EpdDrawMode m, EpdRect a, int x, int y) {
    (void)s;(void)w;(void)m;(void)a;(void)x;(void)y;assert(!"unexpected padded output");return EPD_DRAW_INVALID_CROP;
}
enum call_kind { AREA, DIFF, FULL_AREA, WHOLE, WHOLE_DIFF, FULL, IMAGE_GRAY, FAST, WATER, TICK, JOINED, COMIC, ART, NIGHT_DIFF, NIGHT_CLEAN };
typedef struct {
    enum call_kind kind;
    const EpdWaveform *wave;
    int mode;
    EpdRect area;
    int value;
} call_t;
static call_t calls[16];
static size_t count;
static enum EpdDrawError errors[16];
static size_t outputs;
static bool complete_refresh_pending;
static int tick;
static bool join_admitted;
static EpdRect join_top, join_footer;
static uint8_t front[4] = {1, 2, 3, 4}, back[4] = {4, 3, 2, 1};
static EpdiyHighlevelState hl = {.front_fb = front, .back_fb = back};
static const EpdRect none = {0};
static enum EpdDrawError record(EpdiyHighlevelState *state, enum call_kind kind,
                                const EpdWaveform *wave, int mode, EpdRect area) {
    assert(state == &hl && state->front_fb == front && state->back_fb == back);
    assert(present_depth == 1);
    assert(count < 16 && outputs < 16);
    calls[count++] = (call_t){kind, wave, mode, area, tick};
    return errors[outputs++];
}
#define AREA_OUTPUT(name, kind) \
enum EpdDrawError name(EpdiyHighlevelState *state, const EpdWaveform *wave, \
                      enum EpdDrawMode mode, EpdRect area) { \
    return record(state, kind, wave, mode, area); \
}
AREA_OUTPUT(update_display_area_with, AREA)
AREA_OUTPUT(update_display_area_diff_with, DIFF)
AREA_OUTPUT(update_display_area_stable_diff, DIFF)
enum EpdDrawError update_display_area_reader_turn(EpdiyHighlevelState *s, const EpdWaveform *w,
    enum EpdDrawMode m, EpdRect a, bool full_body) {
    return record(s, full_body ? AREA : DIFF, w, m, a);
}
AREA_OUTPUT(update_display_area_full_with, FULL_AREA)
enum EpdDrawError update_display_reader_art(EpdiyHighlevelState *s, const EpdRect *areas, unsigned n) {
    assert(n==2 && areas[1].y==555);
    return record(s, ART, &comic, MODE_GC16, areas[0]);
}
enum EpdDrawError update_display_reader_comic(EpdiyHighlevelState *s, const EpdWaveform *w, EpdRect body) {
    return record(s, COMIC, w, MODE_GC16, body);
}
enum EpdDrawError update_display_with(EpdiyHighlevelState *s, const EpdWaveform *w, enum EpdDrawMode m) {
    return record(s, WHOLE, w, m, none);
}
enum EpdDrawError update_display_mode_diff_with(EpdiyHighlevelState *s, const EpdWaveform *w, enum EpdDrawMode m) {
    return record(s, WHOLE_DIFF, w, m, none);
}
#if MOGO_READER_NIGHT_27
enum EpdDrawError update_display_night_differential(EpdiyHighlevelState *s, const EpdWaveform *w) {
    return record(s, NIGHT_DIFF, w, MODE_GL16, none);
}
#endif
void display_request_full_refresh(void) { complete_refresh_pending = true; }
#if MOGO_READER_NIGHT_27
enum EpdDrawError update_display_night_clean(EpdiyHighlevelState *s, const EpdWaveform *w) {
    return record(s, NIGHT_CLEAN, w, MODE_GL16, none);
}
#endif
enum EpdDrawError update_display_full(EpdiyHighlevelState *s) {
    enum EpdDrawError result = record(s, FULL, complete_refresh_pending ? &E0470_FULL_WAVEFORM : NULL,
                                     complete_refresh_pending ? MODE_GC16 : 0, none);
    if (result == EPD_DRAW_SUCCESS) complete_refresh_pending = false;
    return result;
}
enum EpdDrawError update_display_image_gray(EpdiyHighlevelState *s) {
    return record(s, IMAGE_GRAY, &E0470_FULL_WAVEFORM, MODE_GC16, none);
}
enum EpdDrawError update_display_reader_image_gray(EpdiyHighlevelState *s) {
    return record(s, IMAGE_GRAY, &E0470_FULL_WAVEFORM, MODE_GC16, none);
}
enum EpdDrawError update_display_fast_page(EpdiyHighlevelState *s) { return record(s, FAST, NULL, 0, none); }
bool update_display_reader_joined(EpdiyHighlevelState* state, EpdRect body, EpdRect top, EpdRect footer,
                                    bool ripple, e0470_turn_dir_t dir, enum EpdDrawError* result) {
    if (!join_admitted) return false;
    if (ripple) assert(tick == E0470_TURN_FAST_TICK_US);
    join_top = top; join_footer = footer;
    *result = record(state, JOINED, NULL, ripple ? dir : MODE_GL16, body);
    return true;
}
enum EpdDrawError update_display_water_turn(EpdiyHighlevelState *s, EpdRect a, e0470_turn_dir_t d) {
    return record(s, WATER, NULL, d, a);
}
int e0470_page_turn_tick_us(void) { return tick; }
void e0470_page_turn_set_tick_us(int value) {
    assert(count < 16);
    calls[count++] = (call_t){.kind = TICK, .value = value};
    tick = value;
}
static reader_present_request_t reset(void) {
    count = outputs = 0;
    memset(errors, 0, sizeof(errors));
    tick = 13579;
    use_background = false;
    join_admitted = false;
    return (reader_present_request_t){
        .refresh = READER_PRESENT_AREA, .mode = MODE_GL16, .page_mode = MODE_DU,
        .status_area = {0, 0, 684, 160}, .area = {1, 2, 3, 4}, .body_area = {5, 6, 7, 8}, .footer_area = {9, 10, 11, 12},
        .tools_area = {17, 18, 19, 20},
        .screen_area = {0, 0, 684, 1216}, .water_dir = E0470_TURN_BTT,
        .reading = true, .reader_body = true, .prior_reader = true, .turn_pending = true,
    };
}
static void expect(size_t i, enum call_kind kind, const EpdWaveform *wave, int mode, EpdRect area) {
    assert(i < count);
    assert(calls[i].kind == kind && calls[i].wave == wave && calls[i].mode == mode);
    assert(memcmp(&calls[i].area, &area, sizeof(area)) == 0);
}
int main(void) {
    // 正文必须先输出，再用旧短 DU 更新普通页脚。/ Present the body before the legacy short-DU footer.
#if MOGO_READER_NIGHT_27
    assert(display_refresh_night_text_available());
    reader_present_request_t local = reset();
    local.night_turn = local.footer_pending = local.status_pending = local.water_turn_pending = true;
    reader_present_result_t local_result = reader_present_output(&hl, &local);
    assert(local_result.error == EPD_DRAW_SUCCESS && local_result.footer_updated && local_result.status_updated);
    assert(count == 1 && !local_result.defer_error_recovery);
    expect(0, NIGHT_DIFF, &night, MODE_GL16, none);
    reset();
    local.cleanup = true;
    assert(reader_present_output(&hl, &local).error == EPD_DRAW_SUCCESS);
    expect(0, FULL_AREA, &E0470_FULL_WAVEFORM, MODE_GC16, local.screen_area);
    assert(count == 1);
    // 跳章重绘整页，但不请求全刷，横竖屏均走一次夜间差分。
    // Chapter jumps repaint a page without requesting a full refresh; both orientations use one night differential.
    for (int landscape = 0; landscape < 2; ++landscape) {
        local = reset();
        local.refresh = READER_PRESENT_PAGE;
        local.night_turn = true;
        if (landscape) local.screen_area = (EpdRect){0, 0, 1216, 684};
        assert(reader_present_output(&hl, &local).error == EPD_DRAW_SUCCESS && count == 1);
        expect(0, NIGHT_DIFF, &night, MODE_GL16, none);
    }
    local = reset();
    local.night_manual_clean = true;
    local.refresh = READER_PRESENT_FULL;
    local_result = reader_present_output(&hl, &local);
    assert(local_result.error == EPD_DRAW_SUCCESS && local_result.defer_error_recovery && count == 1);
    expect(0, NIGHT_CLEAN, &night_clean, MODE_GL16, none);
    reset();
    errors[0] = EPD_DRAW_EMPTY_LINE_QUEUE;
    local_result = reader_present_output(&hl, &local);
    assert(local_result.error == EPD_DRAW_EMPTY_LINE_QUEUE && local_result.defer_error_recovery && count == 1);
    expect(0, NIGHT_CLEAN, &night_clean, MODE_GL16, none);
    reset();
    errors[0] = EPD_DRAW_INCOMPLETE_FRAME;
    local_result = reader_present_output(&hl, &local);
    assert(local_result.error == EPD_DRAW_INCOMPLETE_FRAME && local_result.defer_error_recovery && count == 1);
    expect(0, NIGHT_CLEAN, &night_clean, MODE_GL16, none);
    reset();
    local.screen_area = (EpdRect){0, 0, 1216, 684};
    local_result = reader_present_output(&hl, &local);
    assert(local_result.error == EPD_DRAW_SUCCESS && local_result.defer_error_recovery && count == 1);
    expect(0, NIGHT_CLEAN, &night_clean, MODE_GL16, none);
    local = reset();
    local.screen_area = (EpdRect){0, 0, 1216, 684};
    local.night_turn = local.water_turn_pending = local.footer_pending = true;
    local_result = reader_present_output(&hl, &local);
    assert(local_result.error == EPD_DRAW_SUCCESS && local_result.footer_updated && count == 1);
    expect(0, NIGHT_DIFF, &night, MODE_GL16, none);
    reset();
    local.cleanup = true;
    assert(reader_present_output(&hl, &local).error == EPD_DRAW_SUCCESS && count == 1);
    expect(0, FULL_AREA, &E0470_FULL_WAVEFORM, MODE_GC16, local.screen_area);
    local = reset();
    local.night_manual_clean = true;
    local.refresh = READER_PRESENT_FULL;
    night_clean_missing = true;
    local_result = reader_present_output(&hl, &local);
    assert(local_result.error == EPD_DRAW_NO_PHASES_AVAILABLE && local_result.defer_error_recovery && count == 0);
    night_clean_missing = false;
    assert(display_refresh_screen(&hl, DISPLAY_REFRESH_READER_NIGHT_CLEAN, DISPLAY_REFRESH_IMAGE) == EPD_DRAW_INVALID_CROP);
    assert(display_refresh_area(&hl, DISPLAY_REFRESH_READER_NIGHT_CLEAN, none, DISPLAY_REFRESH_DEFAULT) == EPD_DRAW_INVALID_CROP);
    assert(count == 0);
    local = reset();
    local.refresh = READER_PRESENT_FULL;
    assert(reader_present_output(&hl, &local).error == EPD_DRAW_SUCCESS && count == 1);
    assert(calls[0].kind == FULL);
    local = reset();
    local.night_turn = true;
    reset();
    assert(display_refresh_screen(&hl, DISPLAY_REFRESH_READER_NIGHT, DISPLAY_REFRESH_IMAGE) == EPD_DRAW_INVALID_CROP);
    assert(display_refresh_area(&hl, DISPLAY_REFRESH_READER_NIGHT, none, DISPLAY_REFRESH_DEFAULT) == EPD_DRAW_INVALID_CROP);
    assert(count == 0);
    local.cleanup = false;
    night_missing = true;
    assert(!display_refresh_night_text_available());
    assert(reader_present_output(&hl, &local).error == EPD_DRAW_NO_PHASES_AVAILABLE);
    assert(complete_refresh_pending && count == 0);
    night_missing = false;
#endif
    reader_present_request_t probe = reset(); probe.footer_pending = true;
    reader_present_result_t probe_out = reader_present_output(&hl, &probe);
    assert(probe_out.error == EPD_DRAW_SUCCESS && probe_out.footer_updated && count == 2);
    expect(0, DIFF, &text, MODE_GL16, probe.area);
    expect(1, AREA, &E0470_FOLLOW_WAVEFORM, MODE_DU, probe.footer_area);
    probe = reset(); probe.footer_pending = probe.footer_strong = probe.status_pending = true;
    probe_out = reader_present_output(&hl, &probe);
    assert(probe_out.error == EPD_DRAW_SUCCESS && probe_out.footer_updated && probe_out.status_updated && count == 3);
    expect(0, DIFF, &text, MODE_GL16, probe.area);
    expect(1, DIFF, &E0470_WAVEFORM, MODE_GL16, probe.footer_area);
    expect(2, DIFF, &E0470_WAVEFORM, MODE_GL16, probe.status_area);
    for (int water = 0; water < 2; ++water) for (int scenario = 0; scenario < 4; ++scenario) {
        probe = reset();
        join_admitted = true;
        probe.area = probe.body_area;
        probe.water_turn_pending = water;
        probe.status_pending = scenario != 1;
        probe.footer_pending = scenario != 2;
        probe.footer_strong = scenario == 0;
        if (scenario == 3) errors[0] = EPD_DRAW_OTHER_ERROR;
        probe_out = reader_present_output(&hl, &probe);
        assert(outputs == 1 && count == (water ? 3u : 1u) && tick == 13579);
        expect(water, JOINED, NULL, water ? E0470_TURN_BTT : MODE_GL16, probe.body_area);
        const EpdRect top = probe.status_pending ? probe.status_area : none;
        const EpdRect footer = probe.footer_pending ? probe.footer_area : none;
        assert(!memcmp(&join_top, &top, sizeof(top)) && !memcmp(&join_footer, &footer, sizeof(footer)));
        assert(probe_out.error == errors[0]);
        assert(probe_out.status_updated == (scenario != 3 && probe.status_pending));
        assert(probe_out.footer_updated == (scenario != 3 && probe.footer_pending));
    }
    probe = reset(); probe.area = probe.body_area;
    probe.footer_pending = probe.status_pending = true;
    probe_out = reader_present_output(&hl, &probe);
    assert(probe_out.error == EPD_DRAW_SUCCESS && outputs == 3);
    reader_present_request_t r = reset();
    reader_present_result_t out = reader_present_output(&hl, &r);
    assert(out.error == 0 && !out.tools_band && !out.footer_updated && count == 1);
    expect(0, DIFF, &text, MODE_GL16, r.area);
    // 隐藏后进度带已回收给正文，不得再次用进度波形驱动这些文字。
    // A hidden strip belongs to the body and must not be driven again with the progress waveform.
    for (int water = 0; water < 2; ++water) {
        r = reset(); r.footer_pending = false;
        r.area = (EpdRect){0,80,684,1136}; r.water_turn_pending = water;
        r.status_pending = true;
        out = reader_present_output(&hl, &r);
        assert(out.error == EPD_DRAW_SUCCESS && out.status_updated && count == (water ? 4u : 2u));
        if (water) {
            expect(1, WATER, NULL, E0470_TURN_BTT, r.area);
            assert(calls[0].kind == TICK && calls[2].kind == TICK && tick == 13579);
        } else expect(0, DIFF, &text, MODE_GL16, r.area);
        expect(count-1, DIFF, &E0470_WAVEFORM, MODE_GL16, r.status_area);
    }
    r = reset(); r.turn_pending = false;
    reader_present_output(&hl, &r); expect(0, AREA, &page, MODE_GL16, r.area);
    r = reset(); r.mode = MODE_DU;
    reader_present_output(&hl, &r); expect(0, AREA, &page, MODE_DU, r.area);

    // 正文先输出，随后页脚或进度，顶部最后；背景、状态、全屏及两种效果共用顺序。
    // Body precedes footer or progress, with status last, across backgrounds, status changes, full screen and both effects.
    for (int bg = 0; bg < 2; ++bg) for (int full = 0; full < 2; ++full)
    for (int water = 0; water < 2; ++water) for (int status = 0; status < 2; ++status)
    for (int strong = 0; strong < 2; ++strong) {
        r = reset(); use_background = bg;
        r.water_turn_pending = water;
        r.status_pending = status; r.footer_pending = !full;
        r.footer_strong = strong;
        out = reader_present_output(&hl, &r);
        assert(out.error == 0 && out.status_updated == !!status && out.footer_updated == !full);
        size_t i = 0;
        if (water) {
            assert(calls[i++].kind == TICK);
            expect(i++, WATER, NULL, E0470_TURN_BTT, r.area);
            assert(calls[i++].kind == TICK && tick == 13579);
        } else expect(i++, bg ? AREA : DIFF, bg ? &background : &text, MODE_GL16, r.area);
        if (!full && strong) expect(i++, DIFF, &E0470_WAVEFORM, MODE_GL16, r.footer_area);
        else if (!full) expect(i++, AREA, &E0470_FOLLOW_WAVEFORM, MODE_DU, r.footer_area);
        if (status) expect(i++, DIFF, &E0470_WAVEFORM, MODE_GL16, r.status_area);
        assert(i == count);
    }
    // 正文失败不刷顶底栏；所有失败都短路并保留错误，水波纹始终恢复节拍。
    // Body errors skip chrome; all failures stop later output and propagate, and ripple always restores pacing.
    for (int water = 0; water < 2; ++water) for (int failure = 0; failure < 3; ++failure) {
        r = reset(); r.status_pending = r.footer_pending = true;
        r.water_turn_pending = water;
        errors[failure] = EPD_DRAW_OTHER_ERROR;
        out = reader_present_output(&hl, &r);
        assert(out.error == EPD_DRAW_OTHER_ERROR && outputs == (size_t)failure + 1);
        assert(!out.status_updated && out.footer_updated == (failure > 1));
        assert(tick == 13579 && count == outputs + (water ? 2u : 0u));
    }
    // 横屏忽略残留的动画，普通正文与插图均保留原路径和扫描节拍。
    // Landscape ignores a stale animation and keeps ordinary text/image paths and pacing.
    for (int dir = E0470_TURN_LTR; dir <= E0470_TURN_RTL; ++dir) {
        r = reset(); r.screen_area = (EpdRect){0, 0, 1216, 684};
        r.water_dir = (e0470_turn_dir_t)dir;
        r.water_turn_pending = r.water_effect = true;
        out = reader_present_output(&hl, &r);
        assert(out.error == EPD_DRAW_SUCCESS && count == 1 && tick == 13579);
        expect(0, DIFF, &text, MODE_GL16, r.area);
        r.image_gray_refresh = r.image_page = true;
        count = outputs = 0;
        out = reader_present_output(&hl, &r);
        assert(out.error == EPD_DRAW_SUCCESS && count == 1 && tick == 13579);
        expect(0, AREA, &E0470_FULL_WAVEFORM, MODE_GC16, r.body_area);
        r.refresh = READER_PRESENT_PAGE;
        count = outputs = 0;
        out = reader_present_output(&hl, &r);
        assert(out.error == EPD_DRAW_SUCCESS && count == 1 && tick == 13579);
        expect(0, WHOLE, &E0470_FULL_WAVEFORM, MODE_GC16, none);
    }
    // 大图进出独立于文字翻页资格、动画和换章；失败不确认栏位。
    // Enter/leave art regardless of text eligibility, animation and chapter cuts. Never acknowledge failed output.
    const EpdRect art[]={{17,117,610,326},{85,555,511,411}};
    for (int enter=0;enter<2;++enter) for (int page_change=0;page_change<2;++page_change)
    for (int water=0;water<2;++water) for (int cleanup=0;cleanup<2;++cleanup) for (int fail=0;fail<2;++fail) {
        r=reset(); r.art_regions=art; r.art_count=2; r.image_gray_refresh=r.image_page=enter;
        r.turn_pending=false; r.footer_pending=r.status_pending=true; r.water_effect=water; r.cleanup=cleanup;
        if (page_change) r.refresh=READER_PRESENT_PAGE;
        complete_refresh_pending=false;
        if (fail) errors[0]=EPD_DRAW_OTHER_ERROR;
        out=reader_present_output(&hl,&r);
        assert(count==1 && out.error==errors[0] && out.status_updated==!fail && out.footer_updated==!fail);
        assert(complete_refresh_pending==!!fail);
        if (cleanup) expect(0,FULL_AREA,&E0470_FULL_WAVEFORM,MODE_GC16,r.screen_area);
        else expect(0,ART,&comic,MODE_GC16,art[0]);
    }
    complete_refresh_pending=false;
    r=reset(); r.art_regions=art; r.art_count=2; r.image_gray_refresh=r.image_page=true; r.refresh=READER_PRESENT_FULL;
    reader_present_output(&hl,&r); assert(count==1); expect(0,IMAGE_GRAY,&E0470_FULL_WAVEFORM,MODE_GC16,none);
    // 漫画正反向翻页都用同一整屏定稿；失败不确认栏位，也不追加补刷。
    // Comic turns settle the whole frame once; a failed scan acknowledges no bars and never replays them.
    for (int water = 0; water < 2; ++water) for (int cleanup = 0; cleanup < 2; ++cleanup)
    for (int footer = 0; footer < 2; ++footer) for (int failure = 0; failure < 2; ++failure) {
        r = reset(); r.comic_page = r.image_gray_refresh = r.image_page = r.status_pending = true;
        r.footer_pending = footer; r.water_effect = water; r.cleanup = cleanup;
        complete_refresh_pending = false;
        if (failure) errors[0] = EPD_DRAW_OTHER_ERROR;
        out = reader_present_output(&hl, &r);
        assert(count == 1 && out.error == errors[0]);
        assert(out.status_updated == !failure && out.footer_updated == (footer && !failure));
        if (cleanup) expect(0, FULL_AREA, &E0470_FULL_WAVEFORM, MODE_GC16, r.screen_area);
        else expect(0, COMIC, &comic, MODE_GC16, r.body_area);
        assert(complete_refresh_pending == !!failure);
    }
    complete_refresh_pending = false;
    r = reset(); r.comic_page = r.image_gray_refresh = r.image_page = true;
    r.turn_pending = false;
    reader_present_output(&hl, &r); assert(count == 1);
    expect(0, FULL_AREA, &E0470_FULL_WAVEFORM, MODE_GC16, r.screen_area);
    r.refresh = READER_PRESENT_FULL; r.turn_pending = true; count = outputs = 0;
    reader_present_output(&hl, &r); assert(count == 1);
    expect(0, IMAGE_GRAY, &E0470_FULL_WAVEFORM, MODE_GC16, none);
    // 插图正文也优先输出，保留原完整灰阶或插图差分出口。
    // Illustration bodies also present first while retaining full-gray or image-differential output.
    for (int bg = 0; bg < 2; ++bg) for (int water = 0; water < 2; ++water)
    for (int failure = -1; failure < 3; ++failure) {
        r = reset(); use_background = bg;
        r.image_gray_refresh = r.image_page = r.footer_pending = r.status_pending = true;
        r.water_effect = water;
        if (failure >= 0) errors[failure] = EPD_DRAW_OTHER_ERROR;
        out = reader_present_output(&hl, &r);
        assert(count == (failure < 0 ? 3u : (size_t)failure + 1));
        assert(out.error == (failure < 0 ? 0 : EPD_DRAW_OTHER_ERROR));
        assert(out.status_updated == (failure < 0));
        assert(out.footer_updated == (failure < 0 || failure > 1));
        expect(0, water ? DIFF : AREA, water ? &image : &E0470_FULL_WAVEFORM,
               water ? MODE_GL16 : MODE_GC16, r.body_area);
        if (count > 1) expect(1, DIFF, &E0470_WAVEFORM, MODE_GL16, r.footer_area);
        if (count > 2) expect(2, DIFF, &E0470_WAVEFORM, MODE_GL16, r.status_area);
    }
    r = reset(); r.image_gray_refresh = r.image_page = r.water_effect = true; r.prior_reader = false;
    reader_present_output(&hl, &r); assert(count == 1); expect(0, WHOLE_DIFF, &image, MODE_GL16, none);
    r.cleanup = true; count = outputs = 0;
    reader_present_output(&hl, &r); expect(0, WHOLE, &E0470_FULL_WAVEFORM, MODE_GC16, none);
    r.cleanup = false; r.refresh = READER_PRESENT_FULL; count = outputs = 0;
    reader_present_output(&hl, &r); expect(0, IMAGE_GRAY, &E0470_FULL_WAVEFORM, MODE_GC16, none);
    r = reset(); r.status_pending = r.footer_pending = r.cleanup = r.tools_toggle = true; r.refresh = READER_PRESENT_PAGE;
    reader_present_output(&hl, &r); assert(count == 1); expect(0, FULL_AREA, &E0470_FULL_WAVEFORM, MODE_GC16, r.screen_area);
    r.refresh = READER_PRESENT_FULL; count = outputs = 0;
    reader_present_output(&hl, &r); expect(0, FULL, NULL, 0, none);

    r = reset(); r.status_pending = r.footer_pending = r.tools_toggle = true; r.refresh = READER_PRESENT_PAGE;
    out = reader_present_output(&hl, &r);
    assert(count == 1 && out.tools_band); expect(0, DIFF, &page, MODE_GL16, r.tools_area);
    for (int gray = 0; gray < 2; ++gray) {
        r = reset(); r.refresh = READER_PRESENT_PAGE; r.hold_gray = gray;
        r.tools_toggle = r.closing_tools_to_text = r.closing_panel_to_text = true;
        out = reader_present_output(&hl, &r);
        assert(count == 1 && !out.tools_band);
        expect(0, FULL_AREA, gray ? &normalize_gray : &normalize, MODE_GL16, r.screen_area);
    }
    r = reset(); r.refresh = READER_PRESENT_PAGE; r.image_page = true;
    reader_present_output(&hl, &r); expect(0, WHOLE_DIFF, &image, MODE_DU, none);
    // 提示收起一次驱动整屏，窗口/全屏/插图和背景都不追加页脚、状态或水波纹。
    // Notice dismissal drives the whole screen once without extra chrome/ripple across visible/hidden-footer/image/background frames.
    for (int area = 0; area < 2; ++area) for (int full = 0; full < 2; ++full)
    for (int gray = 0; gray < 2; ++gray) for (int picture = 0; picture < 2; ++picture)
    for (int image_pending = 0; image_pending < 2; ++image_pending) {
        r = reset(); r.refresh = area ? READER_PRESENT_AREA : READER_PRESENT_PAGE;
        r.closing_notice = true; r.hold_gray = gray; r.image_page = picture; r.footer_pending = !full;
        r.image_gray_refresh = image_pending;
        r.tools_toggle = r.water_turn_pending = r.status_pending = r.footer_pending = true;
        out = reader_present_output(&hl, &r);
        assert(out.error == EPD_DRAW_SUCCESS && count == 1 && tick == 13579 && !out.tools_band);
        expect(0, FULL_AREA, gray || picture ? &normalize_gray : &normalize, MODE_GL16, r.screen_area);
        count = outputs = 0; errors[0] = EPD_DRAW_OTHER_ERROR;
        assert(reader_present_output(&hl, &r).error == EPD_DRAW_OTHER_ERROR && count == 1);
    }
    r = reset(); r.refresh = READER_PRESENT_PAGE;
    reader_present_output(&hl, &r); expect(0, WHOLE_DIFF, &page, MODE_DU, none);
    r.reading = false; count = outputs = 0;
    reader_present_output(&hl, &r); assert(count == 1);
    expect(0, FULL, &E0470_FULL_WAVEFORM, MODE_GC16, none);
    count = outputs = 0; errors[0] = EPD_DRAW_OTHER_ERROR;
    assert(reader_present_output(&hl, &r).error == EPD_DRAW_OTHER_ERROR);
    assert(count == 1 && complete_refresh_pending);
    count = outputs = 0; errors[0] = EPD_DRAW_SUCCESS;
    assert(reader_present_output(&hl, &r).error == EPD_DRAW_SUCCESS && !complete_refresh_pending);
    r.refresh = READER_PRESENT_FULL; count = outputs = 0;
    reader_present_output(&hl, &r); assert(count == 1);
    expect(0, FULL, &E0470_FULL_WAVEFORM, MODE_GC16, none);
    r.refresh = READER_PRESENT_PAGE;
    count = outputs = 0; errors[0] = EPD_DRAW_SUCCESS; r.prior_reader = false;
    reader_present_output(&hl, &r); expect(0, FAST, NULL, 0, none);
    for (int du = 0; du < 2; ++du) {
        r = reset(); r.reading = false; r.feedback = true; r.mode = du ? MODE_DU : MODE_GL16;
        r.status_pending = r.water_turn_pending = r.footer_pending = true;
        reader_present_output(&hl, &r);
        assert(count == 1 && tick == 13579);
        expect(0, DIFF, du ? &E0470_FOLLOW_WAVEFORM : &E0470_WAVEFORM, r.mode, r.area);
    }
    assert(front[0] == 1 && back[0] == 4);
    assert(!present_depth && completed_presentations);
    puts("reader present routing: PASS");
    return 0;
}
