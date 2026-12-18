/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 基于 MindReset Read Pico 官方 E0470 波形与刷新路径实现。
 * Built on the MindReset Read Pico E0470 waveform and refresh path.
 * 错相揭页引擎实现。阅读使用8带/GL16；主页可指定柔和序列和条带数。差分只算一次，每拍只换对应相位的1K LUT。
 * Staggered page-turn engine: reading uses 8 bands / GL16; main pages may supply a soft sequence and band count. Calculate differences once and select per-band 1 KiB phase LUTs on each tick.
 * 用户最新指定：阅读和主页均8带37相共44拍，每拍11090us；保留各自灰阶序列、完整相位与原错开启动接口。
 * Latest user request: reader and main use eight bands/37 phases over 44 ticks at 11090us, with independent gray sequences. Preserve every scan phase and the spaced-launch API.
 * 用户修订：普通书架分区在同一帧同步执行柔和/校准序列，不串行刷上下中三块；原阅读及主页水波纹入口保持。
 * User revision: ordinary shelf regions execute soft/calibrated sequences in each shared frame instead of three serial updates; retain reader/main ripple entry points.
 */

#include "e0470_page_turn.h"

#include <stdbool.h>
#include <string.h>

#include "e0470_epaper_waveform.h"
#include "e0470_white_field.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"

static const char* TAG = "e0470_turn";

#define TURN_DEFAULT_BANDS E0470_TURN_FAST_BANDS
#define TURN_BANDS_MAX 32
#define TURN_PHASE_CAP 40
#define TURN_LINE_MAX 2048

static uint8_t (*s_lut)[1024];
static const uint8_t* s_lut_ptr[TURN_PHASE_CAP];
static int s_band0[TURN_BANDS_MAX];
static int s_band1[TURN_BANDS_MAX];
static int8_t s_band_phase[TURN_BANDS_MAX];
static int8_t s_line_phase[TURN_LINE_MAX] DRAM_ATTR;
static const EpdWaveformPhases* s_lut_src;
static int s_lut_n;
static int s_tick_us = E0470_TURN_DEFAULT_TICK_US;

void e0470_page_turn_release(void) {
    heap_caps_free(s_lut);
    s_lut = NULL;
    s_lut_src = NULL;
    s_lut_n = 0;
}

const char* e0470_turn_dir_name(e0470_turn_dir_t dir) {
    switch (dir) {
        case E0470_TURN_LTR: return "ltr";
        case E0470_TURN_RTL: return "rtl";
        case E0470_TURN_TTB: return "ttb";
        case E0470_TURN_BTT: return "btt";
        case E0470_TURN_TL_BR: return "tl_br";
        case E0470_TURN_TR_BL: return "tr_bl";
        case E0470_TURN_BL_TR: return "bl_tr";
        case E0470_TURN_BR_TL: return "br_tl";
        default: return "?";
    }
}

void e0470_page_turn_set_tick_us(int us) {
    if (us < 0) us = 0;
    s_tick_us = us;
}

int e0470_page_turn_tick_us(void) {
    return s_tick_us;
}

static void clip_rect(EpdRect* r, int w, int h) {
    if (r->x < 0) {
        r->width += r->x;
        r->x = 0;
    }
    if (r->y < 0) {
        r->height += r->y;
        r->y = 0;
    }
    if (r->x + r->width > w) r->width = w - r->x;
    if (r->y + r->height > h) r->height = h - r->y;
}

static EpdRect rotate_to_fb(EpdRect rect) {
    const int pw = epd_width();
    const int ph = epd_height();
    const int lx0 = rect.x;
    const int ly0 = rect.y;
    const int lx1 = rect.x + rect.width - 1;
    const int ly1 = rect.y + rect.height - 1;
    int ax, ay, bx, by;

    switch (epd_get_rotation()) {
        case EPD_ROT_LANDSCAPE:
            ax = lx0;
            ay = ly0;
            bx = lx1;
            by = ly1;
            break;
        case EPD_ROT_PORTRAIT:
            ax = pw - ly0 - 1;
            ay = lx0;
            bx = pw - ly1 - 1;
            by = lx1;
            break;
        case EPD_ROT_INVERTED_LANDSCAPE:
            ax = pw - lx0 - 1;
            ay = ph - ly0 - 1;
            bx = pw - lx1 - 1;
            by = ph - ly1 - 1;
            break;
        default:
            ax = ly0;
            ay = ph - lx0 - 1;
            bx = ly1;
            by = ph - lx1 - 1;
            break;
    }

    const int x0 = ax < bx ? ax : bx;
    const int x1 = ax < bx ? bx : ax;
    const int y0 = ay < by ? ay : by;
    const int y1 = ay < by ? by : ay;
    return (EpdRect){ .x = x0, .y = y0, .width = x1 - x0 + 1, .height = y1 - y0 + 1 };
}

static void phys_to_logical(int px, int py, int* lx, int* ly) {
    const int pw = epd_width();
    const int ph = epd_height();
    switch (epd_get_rotation()) {
        case EPD_ROT_LANDSCAPE:
            *lx = px;
            *ly = py;
            break;
        case EPD_ROT_PORTRAIT:
            *lx = py;
            *ly = pw - px - 1;
            break;
        case EPD_ROT_INVERTED_LANDSCAPE:
            *lx = pw - px - 1;
            *ly = ph - py - 1;
            break;
        default:
            *lx = ph - py - 1;
            *ly = px;
            break;
    }
}

static bool dir_is_lr(e0470_turn_dir_t dir) {
    return dir == E0470_TURN_LTR || dir == E0470_TURN_RTL;
}

static bool dir_is_diag(e0470_turn_dir_t dir) {
    return dir >= E0470_TURN_TL_BR && dir <= E0470_TURN_BR_TL;
}

static bool dir_is_reverse(e0470_turn_dir_t dir) {
    return dir == E0470_TURN_RTL || dir == E0470_TURN_BTT;
}

// 错相轴若落在物理 y 上，整行共用一个相位；落在物理 x 上或斜向时在行内分段。
// If the stagger axis is physical y, a whole line shares one phase; physical x or diagonals use column spans.
static bool uses_line_phase(e0470_turn_dir_t dir) {
    if (dir_is_diag(dir)) return false;
    const bool lr = dir_is_lr(dir);
    switch (epd_get_rotation()) {
        case EPD_ROT_LANDSCAPE:
        case EPD_ROT_INVERTED_LANDSCAPE:
            return !lr;
        default:
            return lr;
    }
}

static void diag_phys_axes(e0470_turn_dir_t dir, int* ax, int* ay) {
    const int sx = (dir == E0470_TURN_TL_BR || dir == E0470_TURN_BL_TR) ? 1 : -1;
    const int sy = (dir == E0470_TURN_TL_BR || dir == E0470_TURN_TR_BL) ? 1 : -1;
    switch (epd_get_rotation()) {
        case EPD_ROT_LANDSCAPE: *ax = sx; *ay = sy; break;
        case EPD_ROT_PORTRAIT: *ax = -sy; *ay = sx; break;
        case EPD_ROT_INVERTED_LANDSCAPE: *ax = -sx; *ay = -sy; break;
        default: *ax = sy; *ay = -sx; break;
    }
}

static void clear_bands(int* b0, int* b1, int n) {
    for (int i = 0; i < n; i++) {
        b0[i] = 0;
        b1[i] = 0;
    }
}

// 45° 斜向条带按物理投影 ax*px + ay*py 均分，返回每行相对 x 步进 (-ax*ay)。
// Split 45-degree diagonal bands along ax*px + ay*py and return the per-row x step (-ax*ay).
static int assign_diag_bands(int* b0, int* b1, int bands, EpdRect phys, e0470_turn_dir_t dir, int* line_step) {
    int ax, ay;
    diag_phys_axes(dir, &ax, &ay);
    const int x0 = phys.x, x1 = phys.x + phys.width - 1;
    const int y0 = phys.y, y1 = phys.y + phys.height - 1;
    const int q_min = (ax > 0 ? x0 : -x1) + (ay > 0 ? y0 : -y1);
    const int span = phys.width + phys.height - 1;
    clear_bands(b0, b1, bands);
    *line_step = -ax * ay;
    int assigned = 0;
    for (int b = 0; b < bands; ++b) {
        const int q_lo = q_min + (b * span + bands - 1) / bands;
        const int q_hi = q_min + ((b + 1) * span + bands - 1) / bands;
        if (q_lo >= q_hi) continue;
        if (ax > 0) {
            b0[b] = q_lo;
            b1[b] = q_hi;
        } else {
            b0[b] = 1 - q_hi;
            b1[b] = 1 - q_lo;
        }
        ++assigned;
    }
    return assigned;
}

static void mark_dirty_columns(uint8_t* cols, int x0, int x1) {
    if (x0 >= x1) return;
    if (x0 & 1) cols[x0++ / 2] |= 0xf0;
    if (x1 & 1) cols[--x1 / 2] |= 0x0f;
    if (x1 > x0) memset(cols + x0 / 2, 0xff, (size_t)(x1 - x0) / 2);
}

static int band_of(int coord, int origin, int span, int bands, bool reverse) {
    int band = (coord - origin) * bands / span;
    if (band < 0) band = 0;
    if (band >= bands) band = bands - 1;
    return reverse ? bands - 1 - band : band;
}

static void assign_bands(
    int* b0,
    int* b1,
    int bands,
    int from,
    int to,
    int step,
    bool along_x,
    int origin,
    int span,
    bool lr,
    bool reverse
) {
    clear_bands(b0, b1, bands);
    int cur = -1;
    int run = from;
    for (int p = from; p < to; p += step) {
        int lx, ly;
        if (along_x) phys_to_logical(p, 0, &lx, &ly);
        else phys_to_logical(0, p, &lx, &ly);
        const int coord = lr ? lx : ly;
        const int band = band_of(coord, origin, span, bands, reverse);
        if (band != cur) {
            if (cur >= 0) {
                b0[cur] = run;
                b1[cur] = p;
            }
            cur = band;
            run = p;
        }
    }
    if (cur >= 0) {
        b0[cur] = run;
        b1[cur] = to;
    }
}

static bool build_luts(const EpdWaveformPhases* gl) {
    // 37 KiB 相位表按需放入 PSRAM；避免长期占用 WiFi 和 USB 需要的内部内存。
    // Allocate the 37 KiB phase table in PSRAM on demand, preserving internal RAM for WiFi and USB.
    if (!s_lut) {
        s_lut = heap_caps_aligned_alloc(16, sizeof(uint8_t[TURN_PHASE_CAP][1024]),
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_lut) return false;
    }
    if (s_lut_src == gl && s_lut_n == gl->phases) return true;
    const int n = gl->phases < TURN_PHASE_CAP ? gl->phases : TURN_PHASE_CAP;
    for (int phase = 0; phase < n; phase++) {
        epd_build_1ppB_lut_1k(s_lut[phase], gl, phase);
        s_lut_ptr[phase] = s_lut[phase];
    }
    s_lut_src = gl;
    s_lut_n = gl->phases;
    return true;
}

static void copy_front_to_back(EpdiyHighlevelState* hl, EpdRect phys) {
    const int w = epd_width();
    const int h = epd_height();
    clip_rect(&phys, w, h);
    if (phys.width <= 0 || phys.height <= 0) return;

    for (int y = phys.y; y < phys.y + phys.height; y++) {
        uint8_t* src = hl->front_fb + y * w / 2;
        uint8_t* dst = hl->back_fb + y * w / 2;
        int x = phys.x;
        int x_last = phys.x + phys.width - 1;
        if (x & 1) {
            dst[x / 2] = (uint8_t)((src[x / 2] & 0xF0) | (dst[x / 2] & 0x0F));
            x++;
        }
        if ((x_last & 1) == 0) {
            dst[x_last / 2] = (uint8_t)((src[x_last / 2] & 0x0F) | (dst[x_last / 2] & 0xF0));
            x_last--;
        }
        if (x_last >= x) memcpy(dst + x / 2, src + x / 2, (size_t)((x_last - x + 1) / 2));
    }
}

// 单相扫描每拍重建遮罩且不跳前导相位；只交织像素，不统计脏列或迁移种类。
// Each single-phase scan rebuilds its masks and never skips leading phases; only interlace the pixels.
static void pack_reader_body(EpdiyHighlevelState* hl, EpdRect body, int width) {
    int x0, x1;
    epd_difference_column_range(body, &x0, &x1);
    const int bytes = (x1 - x0) / 2;
    epd_leading_skip_discard();
    for (int y = body.y; y < body.y + body.height; ++y) {
        const int start = (y * width + x0) / 2;
        const uint8_t* to = hl->front_fb + start;
        const uint8_t* from = hl->back_fb + start;
        uint8_t* out = hl->difference_fb + 2 * start;
        for (int p = 0; p < bytes; p += 4) {
            // 四个源字节含八个像素；白对白仍写真实 FF，不能跳过或写成保持码。
            // Four source bytes hold eight pixels; white-to-white must still emit real FF transitions.
            uint32_t t, f;
            memcpy(&t, to + p, sizeof(t));
            memcpy(&f, from + p, sizeof(f));
            if ((t & f) == UINT32_MAX) {
                memset(out + 2 * p, 0xff, 8);
            } else {
                for (int k = 0; k < 4; ++k) {
                    const uint8_t target = to[p + k], old = from[p + k];
                    out[2 * (p + k)] = (uint8_t)((target << 4) | (old & 15));
                    out[2 * (p + k) + 1] = (uint8_t)((target & 0xf0) | (old >> 4));
                }
            }
        }
    }
}

// 仅打包明确请求的栏位差分；00/FF 表示静态纯黑/纯白，EE 表示保持。
// Pack differences only in requested bars; 00/FF denote static black/white and EE means hold.
static unsigned pack_reader_chrome(EpdiyHighlevelState* hl, EpdRect body, int w, int h,
                                   const EpdRect* chrome, bool reinforce_black, bool reinforce_white) {
    unsigned found = 0;
    const int starts[] = {0, body.x + body.width}, ends[] = {body.x, w}, stride = w / 2;
    for (int y = 0; y < h; ++y) {
        const size_t row = (size_t)y * w;
        E0470WhiteField paper = e0470_white_field_row(hl->back_fb, hl->front_fb, stride, h, y);
        int left[2] = {0}, right[2] = {0};
        if (chrome) for (int i = 0; i < 2; ++i) {
            if (y >= chrome[i].y && y < chrome[i].y + chrome[i].height) {
                left[i] = chrome[i].x;
                right[i] = chrome[i].x + chrome[i].width;
            }
        }
        for (int side = 0; side < 2; ++side) {
            for (int x = starts[side]; x < ends[side]; ++x) {
                // 一组八个白点的 5×5 邻域合并为五行十二像素；混合区和面板边缘仍逐点判断。
                // Eight adjacent white targets share a 12-pixel, five-row neighborhood; use scalar checks at edges or for mixed groups.
                if (reinforce_white && !(x & 7) && x >= 2 && x + 8 <= ends[side] && x + 10 <= w) {
                    bool blank = true;
                    for (int yy = 0; yy < paper.rows && blank; ++yy) {
                        const int i = yy * stride + x / 2;
                        uint32_t a, b;
                        memcpy(&a, paper.back + i, sizeof(a));
                        memcpy(&b, paper.front + i, sizeof(b));
                        blank = (a & b) == UINT32_MAX &&
                            (paper.back[i - 1] & paper.front[i - 1] & paper.back[i + 4] & paper.front[i + 4]) == 0xff;
                    }
                    if (blank) {
                        memset(hl->difference_fb + row + x, 0xff, 8);
                        found |= 4;
                        x += 7;
                        continue;
                    }
                }
                const size_t p = (row + x) / 2;
                const int shift = (x & 1) * 4;
                const unsigned old = (hl->back_fb[p] >> shift) & 15;
                const unsigned target = (hl->front_fb[p] >> shift) & 15;
                const bool black = reinforce_black && (old | target) == 0;
                const bool white = reinforce_white && (old & target) == 15 &&
                    e0470_white_field_contains(&paper, x);
                const bool changed = old != target &&
                    ((x >= left[0] && x < right[0]) || (x >= left[1] && x < right[1]));
                hl->difference_fb[row + x] = changed ? (target << 4) | old : black ? 0 : white ? 0xff : 0xee;
                found |= (unsigned)black | ((unsigned)changed << 1) | ((unsigned)white << 2);
            }
        }
    }
    return found;
}

static uint64_t reader_chrome_ticks(const EpdWaveformPhases* gl, int all_active, unsigned pushes) {
    uint64_t mask = 0;
    // 只用全部条带都活跃的拍，并沿用当前表的末段推黑；不补相，不改变正文节拍。
    // Use only all-bands-active ticks and the effective table's final black pushes; never add ticks or change the body cadence.
    for (int f = gl->phases - 1; f >= all_active && pushes; --f) {
        if ((gl->luts[f * 64 + 3] & 3) == 1) {
            mask |= UINT64_C(1) << f;
            --pushes;
        }
    }
    return pushes ? 0 : mask;
}

typedef enum {
    TURN_SPACED,  ///< 错开多拍启动 / Spaced band launches
    TURN_COMPACT, ///< 每拍启动一带 / One band per tick
    TURN_READER,  ///< 阅读专用差分与延后上电 / Reader-only packing and deferred power
} turn_path_t;

static enum EpdDrawError page_turn_run(EpdiyHighlevelState* hl, EpdRect area,
    e0470_turn_dir_t dir, const EpdWaveform* waveform, unsigned band_count, turn_path_t path,
    unsigned chrome_pushes, const EpdRect* chrome, bool* scanned) {
    const bool compact = path != TURN_SPACED;
    if (hl == NULL) return EPD_DRAW_NO_PHASES_AVAILABLE;
    if (band_count < 2 || band_count > TURN_BANDS_MAX) return EPD_DRAW_INVALID_CROP;
    if (dir > E0470_TURN_BR_TL) dir = E0470_TURN_RTL;

    const EpdWaveformPhases* gl = e0470_waveform_phases(waveform, MODE_GL16);
    if (gl == NULL || gl->luts == NULL || gl->phases <= 0 || gl->phases > TURN_PHASE_CAP || gl->phase_times) {
        return EPD_DRAW_NO_PHASES_AVAILABLE;
    }

    const int bands = (int)band_count;
    const int nphase = gl->phases;
    // 紧凑模式供阅读和快速主页共用；仅提前后续条带的启动，不跳过每个像素的任何相位。
    // Reading and fast main pages share compact launches; start later bands sooner without skipping any pixel phase.
    const int launch_step = compact ? 1 : (nphase + bands - 2) / (bands - 1);
    const int ticks = (bands - 1) * launch_step + nphase;
    const int fb_w = epd_width();
    const int fb_h = epd_height();
    if (fb_h > TURN_LINE_MAX) return EPD_DRAW_INVALID_CROP;

    EpdRect phys = rotate_to_fb(area);
    clip_rect(&phys, fb_w, fb_h);
    if (phys.width <= 0 || phys.height <= 0) return EPD_DRAW_SUCCESS;

    const int y0 = phys.y;
    const int y1 = phys.y + phys.height;
    const bool diag = dir_is_diag(dir);
    const bool lr = dir_is_lr(dir);
    const bool reverse = dir_is_reverse(dir);
    const bool line_ph = uses_line_phase(dir);
    const int origin = lr ? area.x : area.y;
    const int span = lr ? (area.width > 0 ? area.width : 1) : (area.height > 0 ? area.height : 1);
    int diag_step = 0;

    int assigned = 0;
    if (diag) {
        assigned = assign_diag_bands(s_band0, s_band1, bands, phys, dir, &diag_step);
    } else if (line_ph) {
        assign_bands(
            s_band0, s_band1, bands, y0, y1, 1, false, origin, span, lr, reverse
        );
        for (int band = 0; band < bands; ++band) assigned += s_band0[band] < s_band1[band];
    } else {
        assign_bands(
            s_band0, s_band1, bands, phys.x, phys.x + phys.width, 1, true, origin, span, lr, reverse
        );
        for (int band = 0; band < bands; ++band) assigned += s_band0[band] < s_band1[band];
    }
    if (assigned != bands) return EPD_DRAW_INVALID_CROP;

    // 合并面向竖屏整宽正文（所有八方向）；外侧栏位使用同一张波形的独立时序，不占用正文相位。
    // Join full-width portrait text across all 8 directions; outside bars use an independent timeline of the same waveform.
    const bool chrome_crop = (chrome || chrome_pushes) && compact && y0 == 0 && y1 == fb_h &&
        (fb_w & 15) == 0 && (phys.x > 0 || phys.width < fb_w) && nphase < TURN_PHASE_CAP;
    if (chrome && !chrome_crop) return EPD_DRAW_INVALID_CROP;
    if (chrome) for (int i = 0; i < 2; ++i) {
        EpdRect r = chrome[i];
        if (!r.width && !r.height) continue;
        if (r.x < 0 || r.y < 0 || r.width <= 0 || r.height <= 0 || r.width > fb_w - r.x ||
            r.height > fb_h - r.y || (r.x + r.width > phys.x && r.x < phys.x + phys.width))
            return EPD_DRAW_INVALID_CROP;
    }
    if (!build_luts(gl)) return EPD_DRAW_NO_PHASES_AVAILABLE;
    if (path != TURN_READER) epd_poweron();
    const int64_t t_gen = esp_timer_get_time();
    if (path == TURN_READER) pack_reader_body(hl, phys, fb_w);
    else epd_difference_image_cropped(
        hl->front_fb, hl->back_fb, phys, hl->difference_fb, hl->dirty_lines, hl->dirty_columns
    );
    uint64_t chrome_ticks = chrome_crop ? reader_chrome_ticks(gl, bands - 1, chrome_pushes) : 0;
    int white_tick = -1;
    if (chrome_crop && chrome_pushes) {
        // 仅借用一拍已有的擦白，不移动正文条带或追加扫描。
        // Borrow one existing whitening tick without moving the body bands or adding a scan.
        for (int f = nphase - 1; f >= bands - 1; --f) {
            if ((gl->luts[f * 64 + 60] >> 6) == 2) {
                white_tick = f;
                break;
            }
        }
    }
    uint8_t* chrome_lut = s_lut[TURN_PHASE_CAP - 1];
    bool chrome_changes = false;
    if (chrome_ticks || white_tick >= 0 || chrome) {
        const unsigned packed = pack_reader_chrome(hl, phys, fb_w, fb_h, chrome, chrome_ticks != 0, white_tick >= 0);
        if (!(packed & 1)) chrome_ticks = 0;
        if (!(packed & 4)) white_tick = -1;
        chrome_changes = (packed & 2) != 0;
    }
    const int64_t gen_us = esp_timer_get_time() - t_gen;

    // 仅阅读：差分和栏位均已就绪再上电，不延长空闲期限，也不将升压计入扫描节拍。
    // Reader only: power up after body and chrome preparation, without extending idle HV or counting ramp time as a scan tick.
    if (path == TURN_READER) epd_poweron();
    const int64_t t_scan = esp_timer_get_time();
    enum EpdDrawMode tick_mode = MODE_PACKING_1PPB_DIFFERENCE | MODE_DU;
    if (path == TURN_READER) tick_mode |= MODE_DIRECT_MODE_PINS;
    int64_t draw_us = 0;
    int attempts = 0, failed_tick = -1;
    enum EpdDrawError err = EPD_DRAW_SUCCESS;
    for (int tick = 0; tick < ticks; tick++) {
        const int64_t t_tick = esp_timer_get_time();
        memset(hl->dirty_lines, 0, sizeof(bool) * (size_t)fb_h);
        memset(hl->dirty_columns, 0, (size_t)fb_w / 2);
        memset(s_band_phase, -1, (size_t)bands);
        if (line_ph) memset(s_line_phase, -1, (size_t)fb_h);

        bool any = false;
        const int px0 = phys.x;
        const int px1 = phys.x + phys.width;
        for (int band = 0; band < bands; band++) {
            const int phase = tick - band * launch_step;
            if (phase < 0 || phase >= nphase) continue;
            const int a = s_band0[band];
            const int b = s_band1[band];
            if (a >= b) continue;
            s_band_phase[band] = (int8_t)phase;
            if (line_ph) {
                memset(hl->dirty_lines + a, 1, (size_t)(b - a));
                memset(s_line_phase + a, (int)(int8_t)phase, (size_t)(b - a));
            } else if (diag) {
                int ry0 = diag_step > 0 ? px0 - b + 1 : a - px1 + 1;
                int ry1 = diag_step > 0 ? px1 - a : b - px0;
                if (ry0 < y0) ry0 = y0;
                if (ry1 > y1) ry1 = y1;
                if (ry0 < ry1) {
                    memset(hl->dirty_lines + ry0, 1, (size_t)(ry1 - ry0));
                    int rx0 = diag_step > 0 ? a + ry0 : a - (ry1 - 1);
                    int rx1 = diag_step > 0 ? b + (ry1 - 1) : b - ry0;
                    if (rx0 < px0) rx0 = px0;
                    if (rx1 > px1) rx1 = px1;
                    mark_dirty_columns(hl->dirty_columns, rx0, rx1);
                }
            } else {
                mark_dirty_columns(hl->dirty_columns, a, b);
            }
            any = true;
        }
        if (!any) continue;

        if (line_ph) {
            int xs = phys.x & ~1;
            int xe = (phys.x + phys.width + 1) & ~1;
            if (xe > xs) {
                memset(hl->dirty_columns + xs / 2, 0xFF, (size_t)((xe - xs) / 2));
            }
            epd_set_line_phase_luts(s_lut_ptr, s_line_phase);
            if (chrome_crop && (phys.x & 1)) hl->dirty_columns[phys.x / 2] = 0xf0;
            if (chrome_crop && ((phys.x + phys.width) & 1)) hl->dirty_columns[(phys.x + phys.width) / 2] = 0x0f;
        } else if (diag) {
            epd_set_diag_phase_luts(s_lut_ptr, s_band0, s_band1, s_band_phase, bands, diag_step, px0, px1);
        } else {
            memset(hl->dirty_lines + y0, 1, (size_t)(y1 - y0));
            epd_set_col_phase_luts(s_lut_ptr, s_band0, s_band1, s_band_phase, bands);
        }

        if (chrome_crop) {
            const bool bar_phase = chrome_changes && tick < nphase;
            const bool black_phase = tick < nphase && (chrome_ticks & (UINT64_C(1) << tick)) != 0;
            const bool white_phase = tick == white_tick;
            if (bar_phase || black_phase || white_phase) {
                if (bar_phase) {
                    memcpy(chrome_lut, s_lut_ptr[tick], 1024);
                    // 栏位从第一拍起覆盖所有原生行；正文未启动的行或列仍保持。
                    // Start bars on all native rows with tick zero; unstarted body pixels hold.
                    memset(hl->dirty_lines, 1, (size_t)fb_h);
                } else memset(chrome_lut, 0, 1024);
                memset(chrome_lut, 0, 4);
                memset(chrome_lut + 0xee * 4, 0, 4);
                memset(chrome_lut + 0xff * 4, 0, 4);
                chrome_lut[0] = black_phase;
                chrome_lut[0xff * 4] = white_phase ? 2 : 0;
                memset(hl->dirty_lines, 1, (size_t)fb_h);
                memset(hl->dirty_columns, 0xff, (size_t)fb_w / 2);
                epd_set_line_phase_outer_lut(chrome_lut, phys.x, phys.x + phys.width);
            }
        }

        const int64_t t_draw = esp_timer_get_time();
        if (scanned) *scanned = true;
        err = epd_draw_base(
            epd_full_screen(),
            hl->difference_fb,
            epd_full_screen(),
            tick_mode,
            25,
            hl->dirty_lines,
            hl->dirty_columns,
            &E0470_APPLY_WAVEFORM
        );
        epd_clear_phase_luts();
        draw_us += esp_timer_get_time() - t_draw;
        ++attempts;
        if (err != EPD_DRAW_SUCCESS) {
            failed_tick = tick;
            break;
        }
        const int64_t used = esp_timer_get_time() - t_tick;
        if (s_tick_us > 0 && used < s_tick_us) {
            esp_rom_delay_us((uint32_t)(s_tick_us - used));
        }
    }

    // 扫描失败时屏幕可能停在中间相位，保留旧帧基准给调用方恢复。
    // A failed scan may leave intermediate pixels; keep the old baseline for caller recovery.
    if (err == EPD_DRAW_SUCCESS) {
        copy_front_to_back(hl, phys);
        if (chrome_changes) for (int i = 0; i < 2; ++i)
            if (chrome[i].width && chrome[i].height) copy_front_to_back(hl, chrome[i]);
    }
    // 正常翻页由阅读层合并计时；水波纹失败保留实际失败拍和已尝试帧的均值。
    // Reader timing covers success. Keep the failed tick and mean over attempted scans on error.
#if !CONFIG_TOUCH_DIAG && CONFIG_LOG_MAXIMUM_LEVEL < 4
    if (err == EPD_DRAW_SUCCESS) return err;
#endif
    ESP_LOGI(
        TAG,
        "dir=%s ticks=%d gen=%d ms draw=%d ms scan_avg=%d us wall=%d ms err=%d failed_tick=%d",
        e0470_turn_dir_name(dir),
        ticks,
        (int)(gen_us / 1000),
        (int)(draw_us / 1000),
        attempts ? (int)(draw_us / attempts) : 0,
        (int)((gen_us + esp_timer_get_time() - t_scan) / 1000),
        (int)err, failed_tick
    );
    return err;
}

enum EpdDrawError e0470_page_turn(EpdiyHighlevelState* hl, EpdRect area, e0470_turn_dir_t dir) {
    return page_turn_run(hl, area, dir, &E0470_WAVEFORM, TURN_DEFAULT_BANDS, TURN_COMPACT, 0, NULL, NULL);
}

enum EpdDrawError e0470_page_turn_with_waveform(EpdiyHighlevelState* hl, EpdRect area,
    e0470_turn_dir_t dir, const EpdWaveform* waveform, unsigned band_count) {
    return page_turn_run(hl, area, dir, waveform, band_count, TURN_SPACED, 0, NULL, NULL);
}

enum EpdDrawError e0470_page_turn_with_waveform_compact(EpdiyHighlevelState* hl, EpdRect area,
    e0470_turn_dir_t dir, const EpdWaveform* waveform, unsigned band_count) {
    return page_turn_run(hl, area, dir, waveform, band_count, TURN_COMPACT, 0, NULL, NULL);
}

enum EpdDrawError e0470_page_turn_reader(EpdiyHighlevelState* hl, EpdRect body,
    e0470_turn_dir_t dir, const EpdWaveform* waveform, unsigned chrome_pushes) {
    return page_turn_run(hl, body, dir, waveform, TURN_DEFAULT_BANDS, TURN_READER, chrome_pushes, NULL, NULL);
}

enum EpdDrawError e0470_page_turn_reader_joined(EpdiyHighlevelState* hl, EpdRect body,
    e0470_turn_dir_t dir, const EpdWaveform* waveform, unsigned chrome_pushes, const EpdRect chrome[2], bool* scanned) {
    *scanned = false;
    return page_turn_run(hl, body, dir, waveform, TURN_DEFAULT_BANDS, TURN_READER, chrome_pushes, chrome, scanned);
}

enum EpdDrawError e0470_update_regions(EpdiyHighlevelState* hl, EpdRect area,
    EpdRect strong_area, const EpdWaveform* soft_waveform,
    const EpdWaveform* strong_waveform, enum EpdDrawMode strong_mode) {
    const int w = epd_width(), h = epd_height();
    if (!hl || !hl->front_fb || !hl->back_fb || !hl->difference_fb ||
        !hl->dirty_lines || !hl->dirty_columns) return EPD_DRAW_NO_PHASES_AVAILABLE;
    if (epd_get_rotation() != EPD_ROT_INVERTED_PORTRAIT || area.x || area.width != h ||
        area.y < 0 || area.height <= 0 || area.y > w || area.height > w - area.y ||
        (area.y & 31) || (area.height & 31) || strong_area.x || strong_area.width != h ||
        strong_area.y < area.y || strong_area.height <= 0 || strong_area.y > area.y + area.height ||
        strong_area.height > area.y + area.height - strong_area.y ||
        (strong_area.y & 31) || (strong_area.height & 31)) return EPD_DRAW_INVALID_CROP;
    if (strong_mode != MODE_GL16 && strong_mode != MODE_GC16) return EPD_DRAW_NO_PHASES_AVAILABLE;
    const EpdWaveformPhases* soft = e0470_waveform_phases(soft_waveform, MODE_GL16);
    const EpdWaveformPhases* strong = e0470_waveform_phases(strong_waveform, strong_mode);
    if (!soft || !strong || !soft->luts || !strong->luts ||
        soft->phases <= 0 || strong->phases <= 0 || soft->phases > TURN_PHASE_CAP ||
        strong->phases > TURN_PHASE_CAP || soft->phase_times || strong->phase_times)
        return EPD_DRAW_NO_PHASES_AVAILABLE;
    // 只保留当前相位的两张1K表，下一相开始前上一帧的生产者/扫描均已结束。
    // Keep only two current 1 KiB LUTs; producers/scanning finish before the next phase overwrites them.
    uint8_t (*luts)[1024] = heap_caps_aligned_alloc(16, 2048, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!luts) return EPD_DRAW_NO_PHASES_AVAILABLE;
    const uint8_t* lut_ptrs[] = {luts[0], luts[1]};
    const int starts[] = {area.y, strong_area.y, strong_area.y + strong_area.height};
    const int ends[] = {strong_area.y, strong_area.y + strong_area.height, area.y + area.height};
    const EpdRect phys = rotate_to_fb(area);
    epd_difference_image_cropped(hl->front_fb, hl->back_fb, phys, hl->difference_fb,
                                  hl->dirty_lines, hl->dirty_columns);
    // 校准区包含等灰像素；外侧等灰是否保持由原柔和表决定，不伪造前一帧。
    // Include equal grays for art calibration; the original soft table holds equal chrome without falsifying the prior frame.
    memset(hl->dirty_lines, 1, (size_t)h * sizeof(bool));
    memset(hl->dirty_columns, 0, (size_t)w / 2);
    memset(hl->dirty_columns + area.y / 2, 0xff, (size_t)area.height / 2);
    const int phases = soft->phases > strong->phases ? soft->phases : strong->phases;
    epd_poweron();
    enum EpdDrawError error = EPD_DRAW_SUCCESS;
    for (int phase = 0; phase < phases; ++phase) {
        if (phase < soft->phases) epd_build_1ppB_lut_1k(luts[0], soft, phase);
        else memset(luts[0], 0, 1024);
        if (phase < strong->phases) epd_build_1ppB_lut_1k(luts[1], strong, phase);
        else memset(luts[1], 0, 1024);
        const int8_t selected[] = {0, 1, 0};
        epd_set_col_phase_luts(lut_ptrs, starts, ends, selected, 3);
        error = epd_draw_base(epd_full_screen(), hl->difference_fb, epd_full_screen(),
            MODE_PACKING_1PPB_DIFFERENCE | MODE_DU, 25,
            hl->dirty_lines, hl->dirty_columns, &E0470_APPLY_WAVEFORM);
        epd_clear_phase_luts();
        if (error != EPD_DRAW_SUCCESS) break;
    }
    heap_caps_free(luts);
    if (error == EPD_DRAW_SUCCESS) copy_front_to_back(hl, phys);
    return error;
}
