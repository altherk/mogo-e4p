/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 刷屏出口：按模式推屏、HV 轨空闲下电、pclk 欠载回退。
 *
 * Present path: push by mode, drop HV rails on idle, fall back pclk on
 * underrun.
 * 用户继续优化快刷响应：无灰阶条带时按32位并行归一八像素，已为黑白的字不重复写PSRAM；不删相位、不增加缓存或改变清残影和底栏边界。
 * User continues fast responsiveness tuning: normalize eight pixels per 32-bit word when no gray bands exist and avoid rewriting binary PSRAM words; retain phases, cleanup and navigation bounds without extra caches.
 * 用户修订：三种主页模式均固定底栏，仅局部移动横条；普通切页复用柔和灰阶表，黑白端点单向驱动、等灰保持，中灰保留校准相位。取消每三次全像素整理，仍每十二次完整清残影。快刷棋盘格输出、首次进入、解锁及手动全刷不变，不得伪造back。
 * User revision: all main modes retain navigation with local markers; ordinary transitions reuse soft grays with directional BW endpoints, held equal grays and calibrated changed midgrays. Remove third-page full-pixel settling but retain twelfth-page cleanup. Fast checkerboards, initial entry, unlock and manual full output remain; never fabricate back.
 * 用户继续优化设置跟手：只缩短预览的差分准备，保持短 DU 脉冲、抬手 GL16 和故障恢复不变。
 * User continues Settings drag tuning: shorten preview preparation only; retain short DU pulses, release GL16 and recovery.
 * 冻结（用户修订）：设置列表用 6 相 DU，成功的预览沿用既有空闲关电期限；仅在空闲 GL16 定稿内定向补白，不改其他页面与全刷策略。
 * Frozen (user revision): Settings uses six-phase DU and keeps the existing idle power cutoff after successful previews. Reinforce white only in the idle settle; other pages and full recovery stay unchanged.
 * 夜间阅读：夜间手刷最多单次清白，确认清白完整才用 27 号重画；清白或重画失败均延后恢复，其他场景不变。
 * Night reading: manual night refresh attempts one clear, redraws with recipe 27 only after a complete clear, and defers recovery on either failure. Other paths are unchanged.
 * 用户继续优化跟手：连续 DU 预览可复用可信基准的重叠区；首次预览、抬手定稿与故障继续完整绘制。
 * Reuse trusted overlap for sustained DU previews; keep full viewport painting for first preview, settle and recovery.
 * 用户修订：所有推屏及欠载恢复与 OTA 擦写共用递归锁；无升级任务时保持原波形、范围和节奏。
 * User revision: serialize all display output and underrun recovery with OTA flash operations; keep existing waveforms, bounds and cadence outside updates.
 * 用户要求加快主页水波纹：复用阅读的一拍一带调度，以8带37相共44拍、11090us完成；保留主页原灰阶序列、底栏边界、OTA锁及失败恢复。
 * User requests faster main-page ripple: reuse reader-style compact launches for eight bands/37 phases over 44 ticks at 11090us; retain main gray sequences, navigation bounds, OTA locking and recovery.
 * 用户修订：书架顶部文字、框线与封面/亚克力一起使用水波纹，不再拆分顶部差分刷新；底栏仍固定。
 * User revision: shelf headers, frames, covers and acrylic share one ripple instead of a separate header differential; navigation remains fixed.

 * 用户修订：普通书架上下文字区和中间书架区同一轮逐相输出，外侧柔和、封面/材质保留校准灰阶，留白仅向白擦除；不串行呈现分区。仅横条可变，底栏图标固定，保留统一故障恢复。
 * User revision: ordinary shelf chrome and art share each scan phase, with soft outer text, calibrated covers/furniture and directional whitespace erasure; never reveal regions serially. Only the marker may change within frozen navigation; retain common fault recovery.
 * 用户2026-11-03修订：固定区缩到实际导航顶部，所有页面内容差分直接覆盖原先多保留的24行；仅全像素整理向内对齐，避免驱动固定导航。
 * User revision 2026-11-03: shrink the fixed region to the actual navigation top, including the formerly protected 24 rows in every page's content differences; only full-pixel cleanup aligns inward to avoid driving fixed navigation.
 * 同帧保墨只给已显示的纯黑像素补黑，可以覆盖固定导航；导航内容仍不回写，白底与灰分隔线不驱动。
 * Same-scan reinforcement can reach already-visible black navigation pixels; it does not publish navigation content or drive the white background and gray divider.
 * 用户修订：纯文字水波纹改回面板原厂GL16表，保留每种灰阶转换的前导擦除；文字表只用于普通纯文字翻页，8带/11090us、目标灰阶和故障恢复保持。
 * User revision: pure-text ripple returns to the vendor GL16 table with each transition's leading erase; the text table serves ordinary text turns only, retaining eight bands/11090us, target grays and recovery.
 * 用户修订：高压轨不再保留8秒，前后光场景统一在每次刷新后只保留100ms，空闲即断VCOM/VSH。
 * User revision: drop the eight-second rail hold; with the light on or off, keep VCOM/VSH only 100 ms after each output and release them on idle.
 * 用户修订：100ms空闲关断由底层独立任务执行，扫描结束计时，不依赖主循环或开书特判。
 * User revision: a low-level independent task owns the 100 ms idle shutdown from scan completion, without app-loop polling or book-open special cases.
 * 用户修订：完整显示组结束主动关电，100ms保留为空闲兜底；只在真实扫描前上电。
 * User revision: shut down at the end of complete display groups; retain 100 ms idle fallback and power on only for physical scans.
 * 用户2026-11-08修订：解锁与阅读返回残影较重，转场请求使用完整48相GC16整屏全像素输出；成功后恢复原刷新策略。
 * User revision 2026-11-08: use complete 48-phase full-pixel GC16 for requested unlock/reader-return transitions after heavy ghosting reports, then resume the existing policy on success.

 */

#include "display.h"
#include "display_memory.h"
#include "board_hardware.h"
#include "cache_wake_restore.h"
#include "ota_online.h"
#include "system_log.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include "app_config.h"
#include "e0470_epaper_waveform.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "settings.h"

#include <string.h>
#include "esp_heap_caps.h"
#include "display_main_waveform.h"
#include "display_reader_waveform.h"
#include "display_static_black.h"
#include "display_list.h"
#include "ui/ui_nav_layout.h"

static const char* TAG = "read_pico";
void display_visit_allocations(const display_state_t *state,
    void (*visit)(void *context, const void *allocation), void *context) {
    if (!state || !visit) return;
    visit(context, state->front_fb);
    visit(context, state->back_fb);
    visit(context, state->difference_fb);
    visit(context, state->dirty_lines);
    visit(context, state->dirty_columns);
}

static bool s_bulk_io;
static bool s_full_refresh_requested;
static bool s_complete_refresh_requested;
static uint32_t s_full_refresh_count;
void display_request_full_refresh(void) {
    s_full_refresh_requested = s_complete_refresh_requested = true;
}
uint32_t display_full_refresh_count(void) {
    return s_full_refresh_count;
}
// 欠载降频自动恢复：冷却 + 指数退避 + 试探验证 + 浅睡唤醒重置。
// Auto-recovery after underrun pclk fallback: cooldown + exponential backoff + probe verification + sleep-wake reset.
#define DISPLAY_PCLK_RECOVERY_MIN_OK 2u
#define DISPLAY_PCLK_RECOVERY_QUIET_US (30LL * 1000000LL)
#define DISPLAY_PCLK_PROBE_CONFIRM_OK 5u
#define DISPLAY_PCLK_PROBE_CONFIRM_US (30LL * 1000000LL)
#define DISPLAY_PCLK_BACKOFF_MAX 4u

static const int64_t s_pclk_cooldown_us[DISPLAY_PCLK_BACKOFF_MAX] = {
    15LL * 1000000LL,
    60LL * 1000000LL,
    300LL * 1000000LL,
    900LL * 1000000LL,
};

static int s_pclk_mhz = DISPLAY_PCLK_DEFAULT_MHZ;
static int64_t s_pclk_fallback_us;
static int64_t s_pclk_probe_us;
static unsigned s_pclk_safe_ok;
static unsigned s_pclk_probe_ok;
static unsigned s_pclk_backoff;
static bool s_pclk_probing;
static bool s_pclk_fallback_in_present;
static atomic_bool s_pclk_wake_reset;
static unsigned s_update_depth;

static bool s_power_fault;
static bool s_main_fault;

void display_set_bulk_io(bool active) {
    s_bulk_io = active;
    ESP_LOGI(TAG, "bulk I/O scan margin %s", active ? "on" : "off");
}

void display_notify_sleep_wake(void) {
    // 仅在处于降频或曾发生试探退避时置位，避免清醒满速态残留陈旧唤醒标志。
    // Arm only when throttled or backed off so steady default-clock wakes never leave a stale flag.
    if (s_pclk_mhz < DISPLAY_PCLK_DEFAULT_MHZ || s_pclk_backoff > 0) {
        atomic_store_explicit(&s_pclk_wake_reset, true, memory_order_release);
    }
}

static void pclk_fallback_on_underrun_unlocked(void) {
    const int64_t now = esp_timer_get_time();
    if (s_pclk_probing) {
        // 试探期再次欠载：退避升级，避免 20->12->20 乒乓震荡。
        // Underrun during probe: step up backoff to avoid 20->12->20 thrashing.
        if (s_pclk_backoff < DISPLAY_PCLK_BACKOFF_MAX) ++s_pclk_backoff;
        s_pclk_probing = false;
        s_pclk_probe_ok = 0;
    } else if (s_pclk_mhz > DISPLAY_PCLK_SAFE_MHZ) {
        // 稳定满速态突发欠载：从第 0 档冷却（15 s）起步。
        // Sporadic underrun from steady default clock: start at backoff level 0 (15 s).
        s_pclk_backoff = 0;
    }
    s_pclk_fallback_us = now;
    s_pclk_safe_ok = 0;
    s_pclk_fallback_in_present = true;
    atomic_store_explicit(&s_pclk_wake_reset, false, memory_order_release);
    s_pclk_mhz = DISPLAY_PCLK_SAFE_MHZ;
    board_epd_set_pclk(DISPLAY_PCLK_SAFE_MHZ);
}

static void pclk_maybe_recover_unlocked(void) {
    const bool wake_reset = atomic_load_explicit(&s_pclk_wake_reset, memory_order_acquire);
    if (s_pclk_mhz >= DISPLAY_PCLK_DEFAULT_MHZ) {
        if (wake_reset) {
            s_pclk_backoff = 0;
            atomic_store_explicit(&s_pclk_wake_reset, false, memory_order_release);
        }
        return;
    }
    if (s_bulk_io || s_power_fault || s_main_fault) return;

    const int64_t now = esp_timer_get_time();
    const char *reason = NULL;
    if (wake_reset) {
        atomic_store_explicit(&s_pclk_wake_reset, false, memory_order_release);
        s_pclk_backoff = 0;
        reason = "sleep_wake";
    } else {
        if (s_pclk_backoff >= DISPLAY_PCLK_BACKOFF_MAX) return;
        const int64_t elapsed = now >= s_pclk_fallback_us ? now - s_pclk_fallback_us : 0;
        if (elapsed < s_pclk_cooldown_us[s_pclk_backoff]) return;
        if (s_pclk_safe_ok < DISPLAY_PCLK_RECOVERY_MIN_OK && elapsed < DISPLAY_PCLK_RECOVERY_QUIET_US) return;
        reason = s_pclk_safe_ok >= DISPLAY_PCLK_RECOVERY_MIN_OK ? "cooldown_ok" : "cooldown_quiet";
    }

    // 升频前自检 CACHE_L1 仲裁寄存器：若偏离清醒快照则先写回，防止恢复后立即二次欠载。
    // Verify CACHE_L1 arbitration words against the awake snapshot before stepping back up.
    uint32_t ic_now = 0, dc_now = 0, ic_snap = 0, dc_snap = 0;
    bool cache_repaired = false;
    if (cache_wake_restore_diag(&ic_now, &dc_now, &ic_snap, &dc_snap) &&
        (ic_now != ic_snap || dc_now != dc_snap)) {
        cache_wake_restore_apply();
        cache_repaired = true;
    }

    const int pclk_before = s_pclk_mhz;
    s_pclk_mhz = DISPLAY_PCLK_DEFAULT_MHZ;
    board_epd_set_pclk(DISPLAY_PCLK_DEFAULT_MHZ);
    s_pclk_probing = true;
    s_pclk_probe_us = now;
    s_pclk_probe_ok = 0;
    s_pclk_safe_ok = 0;
    ESP_LOGI(TAG, "pclk auto-recover %d->%d MHz (%s, backoff=%u%s)", pclk_before, s_pclk_mhz,
             reason, s_pclk_backoff, cache_repaired ? ", cache_repaired" : "");
    system_log_display_event("EPD_PCLK_RECOVER", reason, 0, pclk_before, s_pclk_mhz,
                             (int)s_pclk_backoff, 0, s_bulk_io, s_power_fault, s_main_fault,
                             cache_repaired ? "cache_repaired" : "probe");
}

static void pclk_note_scan_result_unlocked(enum EpdDrawError result) {
    if (result != EPD_DRAW_SUCCESS || s_pclk_fallback_in_present) return;
    if (s_pclk_mhz < DISPLAY_PCLK_DEFAULT_MHZ) {
        if (!s_bulk_io && !s_power_fault && !s_main_fault) ++s_pclk_safe_ok;
        return;
    }
    if (!s_pclk_probing) return;
    ++s_pclk_probe_ok;
    const int64_t now = esp_timer_get_time();
    const int64_t elapsed = now >= s_pclk_probe_us ? now - s_pclk_probe_us : 0;
    if (s_pclk_probe_ok >= DISPLAY_PCLK_PROBE_CONFIRM_OK || elapsed >= DISPLAY_PCLK_PROBE_CONFIRM_US) {
        s_pclk_probing = false;
        s_pclk_probe_ok = 0;
        s_pclk_backoff = 0;
        ESP_LOGI(TAG, "pclk %d MHz probe confirmed stable", s_pclk_mhz);
        system_log_display_event("EPD_PCLK_RECOVER", "probe_stable", 0, s_pclk_mhz, s_pclk_mhz,
                                 0, elapsed / 1000, s_bulk_io, s_power_fault, s_main_fault, "stable");
    }
}

static int scan_prefill_lines(void) {
    return (s_bulk_io || s_pclk_probing) ? DISPLAY_PREFILL_BULK_IO_LINES : DISPLAY_PREFILL_NORMAL_LINES;
}

// 完整 DU 与胶囊定稿保留 FULL；FOLLOW、设置 DU6 及胶囊拖动用 FAST。
// 扫描档是时序配置选择，实际相周期由板级总线、像素时钟和行消隐共同求解，不能按档名推断耗时。
// Full DU and capsule settling retain FULL; FOLLOW, Settings DU6 and capsule drag use FAST.
// Scan profiles select timing parameters; bus width, pclk and blanking determine phase duration, not the profile name.
static void use_scan_for(const EpdWaveform* waveform, enum EpdDrawMode mode) {
    const bool short_du = waveform == &E0470_FOLLOW_WAVEFORM || waveform == &E0470_CAPSULE_DRAG_WAVEFORM ||
                          waveform == &E0470_SETTINGS_SCROLL_DU6_WAVEFORM;
    const bool fast = (mode & 0xF) == MODE_DU && short_du;
    board_epd_use_scan(fast ? BOARD_EPD_SCAN_FAST : BOARD_EPD_SCAN_FULL);
    // 高层刷新保持整屏扫描；常规档统一使用 64 行（8-bit 底层自动夹到双队列满容 62 行），
    // 把抗抖动窗口从约 0.5 ms 提到约 1 ms；大文件 I/O 或升频试探期进一步取 127。
    // High-level updates scan the full panel; use 64 lines normally (clamped to the full 62-slot
    // capacity on 8-bit queues, raising jitter slack from ~0.5 ms to ~1 ms) and 127 during bulk I/O or probing.
    epd_lcd_set_prefill_lines(scan_prefill_lines());
}

// 自上次整屏 GC16 以来的整页差分次数。局部反馈不计数，否则菜单按压几次就会触发黑白全刷。
// Whole-page differentials since the last full GC16. Local feedback is excluded so a few taps cannot trigger flashing.
static int s_page_refreshes;
static unsigned s_static_black_updates;

static void retain_failed_frame(enum EpdDrawError result);

typedef enum { STATIC_BLACK_OFF, STATIC_BLACK_PERIODIC, STATIC_BLACK_READER } static_black_policy_t;

static const void* s_main_armed;
static bool s_main_shelf_page;
static EpdRect s_main_bands[3];
static unsigned s_main_band_count;
static bool s_main_shelf_exit;
static bool s_main_changing_page;
_Static_assert((UI_NAV_CLEAN_END & 31) == 0, "full-pixel cleanup ends on an aligned framebuffer column");
_Static_assert(UI_NAV_REFRESH_END == UI_NAV_TOP, "content and fixed navigation share one boundary");
_Static_assert(UI_NAV_MARKER_SCAN_END <= UI_NAV_TOP + 27, "marker crop must stop before navigation icons");
_Static_assert((UI_NAV_MARKER_TOP & 1) && !(UI_NAV_MARKER_BOTTOM & 1), "marker nibble guards match current geometry");
_Static_assert((UI_NAV_TOP & 7) == 0, "content tail ends on an eight-pixel normalization word");

static bool main_nav_geometry(void) {
    // 当前板为倒置竖屏：逻辑 y 对应物理 x。其他屏型保持原刷新路径。
    // On this inverted-portrait board logical y maps to physical x; other layouts keep the existing presenter.
    return epd_get_rotation() == EPD_ROT_INVERTED_PORTRAIT &&
           epd_width() == 1216 && epd_height() == 684;
}

static EpdRect main_body_area(void) {
    // 内容直接到实际导航顶部；扩列中的固定像素来自真实back，仅驱动差异。
    // Content reaches the actual navigation top; expanded fixed pixels retain real back and only differences are driven.
    return (EpdRect){0, 0, epd_rotated_display_width(), UI_NAV_REFRESH_END};
}

static uint8_t main_bw_byte(uint8_t value) {
    return (value & 0x0f) >= 8 ? ((value & 0xf0) >= 0x80 ? 0xff : 0x0f)
                             : ((value & 0xf0) >= 0x80 ? 0xf0 : 0x00);
}

static bool main_gray_column(int x) {
    for (unsigned i = 0; i < s_main_band_count; ++i)
        if (x >= s_main_bands[i].y && x < s_main_bands[i].y + s_main_bands[i].height) return true;
    return false;
}

static void main_normalize_body(EpdiyHighlevelState* hl) {
    const size_t stride = (size_t)epd_width() / 2;
    for (int y = 0; y < epd_height(); ++y) {
        uint8_t* row = hl->front_fb + y * stride;
        if (!s_main_band_count) {
            for (int x = 0; x < UI_NAV_TOP / 2; x += 4) {
                uint32_t value;
                memcpy(&value, row + x, sizeof(value));
                const uint32_t binary = ((value & UINT32_C(0x88888888)) >> 3) * 15u;
                if (value != binary) memcpy(row + x, &binary, sizeof(binary));
            }
            continue;
        }
        for (int x = 0; x < UI_NAV_TOP / 2; ++x)
            if (!main_gray_column(x * 2)) row[x] = main_bw_byte(row[x]);
    }
}

static bool main_body_changed(EpdiyHighlevelState* hl) {
    const size_t stride = (size_t)epd_width() / 2;
    for (int y = 0; y < epd_height(); ++y)
        if (memcmp(hl->front_fb + y * stride, hl->back_fb + y * stride, UI_NAV_REFRESH_END / 2)) return true;
    // 普通/水波纹由底栏整幅目标驱动，底栏选中框与图标灰度也算变化；已退役的快刷仍只冻结底栏。
    // Ordinary/ripple modes drive the complete footer target, so active-frame and icon tone changes count; retired fast mode still freezes it.
    if (app_settings_main_fast_refresh()) return false;
    for (int y = 0; y < epd_height(); ++y)
        if (memcmp(hl->front_fb + y * stride + UI_NAV_REFRESH_END / 2,
                   hl->back_fb + y * stride + UI_NAV_REFRESH_END / 2,
                   stride - UI_NAV_REFRESH_END / 2)) return true;
    return false;
}

static bool main_edge_changed(EpdiyHighlevelState* hl) {
    const size_t stride = (size_t)epd_width() / 2;
    for (int y = 0; y < epd_height(); ++y)
        if (memcmp(hl->front_fb + y * stride + UI_NAV_CLEAN_END / 2,
                   hl->back_fb + y * stride + UI_NAV_CLEAN_END / 2,
                   (UI_NAV_TOP - UI_NAV_CLEAN_END) / 2)) return true;
    return false;
}

// 三条最终灰阶最多约90KiB；首帧跳过它们，实际输出成功才提交back。
// Three final gray bands cost at most about 90 KiB; skip them in the first pass and commit back only after successful output.
static size_t main_band_bytes(void) {
    size_t bytes = 0;
    for (unsigned i = 0; i < s_main_band_count; ++i) bytes += (size_t)s_main_bands[i].height * epd_height() / 2;
    return bytes;
}
static void main_band_copy(EpdiyHighlevelState *hl, uint8_t *cache, bool restore) {
    const size_t stride = (size_t)epd_width() / 2;
    for (unsigned i = 0; i < s_main_band_count; ++i) {
        const size_t bytes = (size_t)s_main_bands[i].height / 2;
        for (int y = 0; y < epd_height(); ++y) {
            uint8_t *row = hl->front_fb + y * stride + s_main_bands[i].y / 2;
            if (restore) memcpy(row, cache, bytes);
            else { memcpy(cache, row, bytes); memcpy(row, hl->back_fb + y * stride + s_main_bands[i].y / 2, bytes); }
            cache += bytes;
        }
    }
}

static void main_freeze_navigation(EpdiyHighlevelState* hl, bool update_marker) {
    const size_t stride = (size_t)epd_width() / 2;
    // 普通/水波纹的底栏整体由页面目标决定（圆角选中框与图标灰度随当前页变化），切页时不再从旧帧冻结。
    // Ordinary/ripple modes take the whole footer from the page target (rounded active frame and icon tones change per tab), so transitions keep it.
    if (update_marker && !app_settings_main_fast_refresh()) return;
    for (int y = 0; y < epd_height(); ++y) {
        uint8_t* front = hl->front_fb + y * stride;
        const uint8_t* back = hl->back_fb + y * stride;
        if (!update_marker) {
            memcpy(front + UI_NAV_TOP / 2, back + UI_NAV_TOP / 2,
                   stride - UI_NAV_TOP / 2);
            continue;
        }
        // 已退役快刷路径：只保留目标横条的五行；起点为奇数像素，同行字节的分隔线半字节仍取真实 back。
        // Retired fast path: keep only the five target marker rows; at the odd first pixel retain the neighboring divider nibble from actual back.
        memcpy(front + UI_NAV_TOP / 2, back + UI_NAV_TOP / 2,
               (UI_NAV_MARKER_TOP - UI_NAV_TOP) / 2);
        const int first = UI_NAV_MARKER_TOP / 2;
        front[first] = (front[first] & 0xf0) | (back[first] & 0x0f);
        memcpy(front + UI_NAV_MARKER_BOTTOM / 2, back + UI_NAV_MARKER_BOTTOM / 2,
               stride - UI_NAV_MARKER_BOTTOM / 2);
    }
}

void display_main_transition_disarm(void) {
    s_main_armed = NULL;
    s_main_shelf_page = false;
    s_main_band_count = 0;
    s_main_shelf_exit = false;
    s_main_changing_page = false;
}

void display_main_transition_cancel(void) {
    display_main_transition_disarm();
}

void display_main_transition_arm(const void* owner, bool leaving_shelf, bool changing_page) {
    s_main_armed = owner;
    s_main_shelf_page = false;
    s_main_band_count = 0;
    s_main_shelf_exit = s_main_armed && leaving_shelf;
    s_main_changing_page = s_main_armed && changing_page;
}

void display_main_transition_gray_bands(const EpdRect *bands, unsigned count) {
    if (!s_main_armed) return;
    s_main_band_count = 0;
    if (!bands || count > 3) return;
    int last = 0;
    for (unsigned i = 0; i < count; ++i) {
        EpdRect b = bands[i];
        if (b.x || b.width != epd_rotated_display_width() || b.y < last || b.height <= 0 ||
            (b.y & 1) || (b.height & 1) || b.y > UI_NAV_REFRESH_END || b.height > UI_NAV_REFRESH_END - b.y) return;
        s_main_bands[i] = b; last = b.y + b.height;
    }
    s_main_band_count = count;
}

void display_main_transition_shelf_page(void) {
    s_main_shelf_page = s_main_armed != NULL;
}

// 供电失败后先撤掉请求，至少静置一秒；积压输入不能反复进入板级就绪等待。
// Drop power requests after failure and wait at least one second; queued input must not repeatedly enter the board's ready wait.
#define POWER_RETRY_INTERVAL_MS 1000
static int64_t s_power_retry_ms;

static bool display_power_ready(void) {
    if (s_power_retry_ms && esp_timer_get_time() / 1000 < s_power_retry_ms) return false;
    if (epd_power_scan_allowed()) {
        s_power_retry_ms = 0;
        return true;
    }
    epd_poweroff();
    s_power_retry_ms = esp_timer_get_time() / 1000 + POWER_RETRY_INTERVAL_MS;
    s_power_fault = s_main_fault = s_full_refresh_requested = true;
    system_log_display_event("EPD_FAULT", "power_not_ready", DISPLAY_DRAW_POWER_NOT_READY,
                             s_pclk_mhz, s_pclk_mhz, 0, 0, s_bulk_io,
                             s_power_fault, s_main_fault, "cooldown_1s");
    return false;
}

// 只在整屏目标确实落屏后解除供电故障；失败时继续保留重建要求。
// Clear a power fault only after the full target reaches the screen; failed recovery retains the rebuild request.
static void display_power_recovered(enum EpdDrawError result) {
    if (s_power_fault && result == EPD_DRAW_SUCCESS) {
        s_power_fault = s_main_fault = s_full_refresh_requested = false;
        system_log_display_event("EPD_FAULT", "power_recovered", 0,
                                 s_pclk_mhz, s_pclk_mhz, 0, 0, s_bulk_io,
                                 s_power_fault, s_main_fault, "ok");
    }
}

static enum EpdDrawError main_recover(EpdiyHighlevelState* hl, enum EpdDrawError error) {
    // 扫描失败后光学状态未知，必须从白底重建，不能复用半途图的 back。
    // A failed scan leaves unknown optical state; rebuild from white instead of reusing an intermediate back.
    const int pclk_before = s_pclk_mhz;
    const int64_t rec_t0 = esp_timer_get_time();
    display_main_transition_cancel();
    if (error & EPD_DRAW_EMPTY_LINE_QUEUE) {
        pclk_fallback_on_underrun_unlocked();
    }
    use_scan_for(&E0470_WAVEFORM, MODE_GC16);
    if (!display_power_ready()) {
        system_log_display_event((error & EPD_DRAW_EMPTY_LINE_QUEUE) ? "EPD_UNDERRUN" : "EPD_FAULT",
                                 "main_recover", error, pclk_before, s_pclk_mhz,
                                 DISPLAY_DRAW_POWER_NOT_READY,
                                 (esp_timer_get_time() - rec_t0) / 1000,
                                 s_bulk_io, s_power_fault, s_main_fault, "power_not_ready");
        return DISPLAY_DRAW_POWER_NOT_READY;
    }
    epd_clear();
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    enum EpdDrawError result = epd_hl_update_screen_from_white(hl, MODE_GC16, 25);
    s_main_fault = result != EPD_DRAW_SUCCESS;
    if (result == EPD_DRAW_SUCCESS) {
        display_power_recovered(result);
        if (!s_complete_refresh_requested) s_full_refresh_requested = false;
        s_static_black_updates = 0;
        ++s_full_refresh_count;
    }
    s_page_refreshes = 0;
    ESP_LOGW(TAG, "main transition recovery error=%d result=%d", error, result);
    system_log_display_event((error & EPD_DRAW_EMPTY_LINE_QUEUE) ? "EPD_UNDERRUN" : "EPD_FAULT",
                             "main_recover", error, pclk_before, s_pclk_mhz, result,
                             (esp_timer_get_time() - rec_t0) / 1000,
                             s_bulk_io, s_power_fault, s_main_fault, NULL);
    return result;
}

static enum EpdDrawError main_update_edge(EpdiyHighlevelState* hl) {
    // 末24行与横条共用32列裁剪，保留灰阶差分；固定导航已从真实back恢复，不做全像素整理。
    // Share the marker's aligned crop for the final 24 content rows using grayscale differences; fixed navigation is restored from real back, without full-pixel cleanup.
    const EpdWaveform* wave = app_settings_main_refresh_mode() == APP_MAIN_REFRESH_NORMAL
        ? display_main_normal_waveform() : display_main_gray_waveform();
    use_scan_for(wave, MODE_GL16);
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, wave);
    return epd_hl_update_area_padded(hl, MODE_GL16, 25,
        (EpdRect){0, UI_NAV_CLEAN_END, epd_rotated_display_width(),
                  UI_NAV_MARKER_SCAN_END - UI_NAV_CLEAN_END}, 1, 1);
}

static bool main_begin(EpdiyHighlevelState* hl, enum EpdDrawError* result) {
    const void* owner = s_main_armed;
    const bool shelf_exit = s_main_shelf_exit || s_main_shelf_page;
    s_main_shelf_page = false;
    const bool changing_page = s_main_changing_page;
    s_main_changing_page = false;
    const int refresh_mode = app_settings_main_refresh_mode();
    const bool water = refresh_mode == APP_MAIN_REFRESH_WATER;
    const bool normal = refresh_mode == APP_MAIN_REFRESH_NORMAL;
    const bool fast = refresh_mode == APP_MAIN_REFRESH_FAST;
    s_main_shelf_exit = false;
    s_main_armed = NULL;
    if (!owner || !hl || !hl->front_fb || !hl->back_fb) return false;
    if (s_main_fault) { *result = main_recover(hl, EPD_DRAW_SUCCESS); return true; }
    if (!main_nav_geometry()) return false;
    // 8帧整页方案被实机否定；用户接受主页面黑白、亚克力灰阶。黑白端点原用完整20相DU，
    // 2026-10-24 起水波纹变黑端点改走原厂擦除序列并补回18次推黑，修复灰起点文字欠饱和。
    // Hardware rejected whole-page 8-frame output; the user accepted black/white main
    // pages with gray acrylic. Black endpoints used the full 20-phase DU; since
    // 2026-10-24 the water black endpoint takes the vendor erase sequence with 18
    // restored pushes, fixing undersaturated gray-start text.
    main_freeze_navigation(hl, true);
    if (fast) main_normalize_body(hl);
    const bool changed = main_body_changed(hl);
    uint8_t *cache = fast && changed && s_main_band_count
        ? heap_caps_aligned_alloc(16, main_band_bytes(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : NULL;
    const bool gray_fallback = water || (fast && changed && s_main_band_count && !cache);
    // 黑白表的等灰迁移均不驱动；仅把有变化的横条并入同次扫描，固定图标保持原样。
    // The BW/exit tables hold every equal pair. Include only the changing marker
    // in this scan; frozen divider/labels/icons receive no drive. This removes
    // an additional comparison and eight-frame serial marker update.
    bool marker_with_body=fast&&changed&&!cache&&!gray_fallback;
    EpdRect body_area=main_body_area();
    if(marker_with_body)body_area.height=UI_NAV_MARKER_SCAN_END;
    if (cache) main_band_copy(hl, cache, false);
    const EpdWaveform* body_wave = normal ? display_main_normal_waveform() : gray_fallback ? display_main_gray_waveform()
        : shelf_exit ? display_main_shelf_exit_waveform() : display_main_bw_waveform();
    enum EpdDrawMode body_mode = normal || gray_fallback ? MODE_GL16 : MODE_DU;
    bool body_full = false;
    // 普通切页只驱动变化像素，完整中灰相位不缩短；每十二次仍用原表清理内容区。
    // Ordinary changes drive differing pixels without shortening midgray phases; the original table still cleans the body every twelfth change.
    if (normal && changed) {
        ++s_page_refreshes;
        if (APP_UI_FAST_GC16_EVERY > 0 && s_page_refreshes >= APP_UI_FAST_GC16_EVERY) {
            s_page_refreshes = 0;
            body_wave = &E0470_WAVEFORM;
            body_mode = MODE_GC16;
            body_full = true;
        }
    }
    const bool shelf_regions=normal&&changed&&s_main_band_count&&(changing_page||body_full);
    if(body_full)body_area.height=fast?UI_NAV_CLEAN_END:epd_rotated_display_height();
    // 书架/设置页的灰阶分区只覆盖正文，但底栏选中框与图标灰度必须随切页同帧输出，
    // 否则目标页在 1120 行以下的底栏不会被驱动，表现为第 2、4 个图标点击后仍灰。
    // Shelf/settings gray bands cover content only, yet the footer must be included in the
    // same output so the active frame and icon tones change with the page.
    if(shelf_regions){marker_with_body=true;body_area.height=epd_rotated_display_height();}
    // 普通/水波纹把变化的底栏与正文合并在同一次输出。
    // Ordinary/ripple modes include a changed footer in the same body output.
    if (!fast && changed && !shelf_regions) body_area.height = epd_rotated_display_height();
    use_scan_for(body_wave, body_mode);
    if (!display_power_ready()) {
        if (cache) {
            main_band_copy(hl, cache, true);
            heap_caps_free(cache);
        }
        display_main_transition_cancel();
        *result = DISPLAY_DRAW_POWER_NOT_READY;
        return true;
    }
    epd_hl_waveform(hl, body_wave);
    int64_t start = esp_timer_get_time();
    // 快刷/水波纹不攒强刷次数；普通的周期整理也不能进入底栏。
    // Fast/water accrue no forced-cleanup debt; ordinary periodic settling also excludes navigation.
    if(shelf_regions){
        // 同一帧逐列选择柔和/校准表，上下和中间一起开始，不显示串行的三段旧图。
        // Select soft/calibrated LUTs by columns in the same frame so chrome and art start together without three serial old-image regions.
        EpdRect last=s_main_bands[s_main_band_count-1];
        int top=s_main_bands[0].y&~31,bottom=(last.y+last.height+31)&~31;
        if(bottom>UI_NAV_CLEAN_END)bottom=UI_NAV_CLEAN_END;
        *result=e0470_update_regions(hl,body_area,(EpdRect){0,top,body_area.width,bottom-top},
            display_main_normal_waveform(),display_main_shelf_waveform(body_full?MODE_GC16:MODE_GL16),
            body_full?MODE_GC16:MODE_GL16);
        if(*result==EPD_DRAW_NO_PHASES_AVAILABLE){
            // 低内存仍一次输出整张目标；不退回分段等待或更改真实back。
            // Low memory still presents the whole target once, without serial waiting or a fabricated baseline.
            system_log_display_event("EPD_FALLBACK", "shelf_regions", *result,
                                     s_pclk_mhz, s_pclk_mhz, 0, 0, s_bulk_io,
                                     s_power_fault, s_main_fault, "no_phases");
            epd_hl_waveform(hl,display_main_normal_waveform());
            *result=epd_hl_update_area_padded(hl,MODE_GL16,25,body_area,1,1);
        }
    } else if (water && changing_page && changed) {
        // 水波纹直接输出最终灰阶图，不先刷黑白、不追加整页灰阶；横条并入同一次扫描，
        // 旧横条随正文一起用强白推动擦除。失败由统一恢复处理。
        // Water outputs the final gray target directly, without a BW prepass or a second
        // whole-page gray update; the marker joins the same scan so the old bar is erased
        // with the body's stronger whitening. Common recovery handles failure.
        board_epd_use_scan(BOARD_EPD_SCAN_FAST);
        epd_lcd_set_prefill_lines(DISPLAY_PREFILL_BULK_IO_LINES);
        EpdRect ripple = main_body_area();
        ripple.height = fast ? UI_NAV_MARKER_SCAN_END : epd_rotated_display_height();
        marker_with_body = true;
        const int prior_tick=e0470_page_turn_tick_us();
        e0470_page_turn_set_tick_us(E0470_TURN_FAST_TICK_US);
        *result = e0470_page_turn_with_waveform_compact(hl, ripple, E0470_TURN_RTL,
                                                       display_main_water_waveform(), E0470_TURN_FAST_BANDS);
        e0470_page_turn_set_tick_us(prior_tick);
        if (*result == EPD_DRAW_NO_PHASES_AVAILABLE) {
            system_log_display_event("EPD_FALLBACK", "main_water", *result,
                                     s_pclk_mhz, s_pclk_mhz, 0, 0, s_bulk_io,
                                     s_power_fault, s_main_fault, "no_phases");
            use_scan_for(body_wave, MODE_GL16);
            epd_hl_waveform(hl, body_wave);
            *result = epd_hl_update_area_padded(hl, MODE_GL16, 25, ripple, 1, 1);
        }
        // 主页面动画不长期保留相位缓存，避免与联网和阅读资源争用。
        // Release main-animation LUTs instead of competing with networking and reader resources.
        e0470_page_turn_release();
    } else if (!changed) *result = EPD_DRAW_SUCCESS;
    else *result = body_full ? epd_hl_update_area_full(hl, body_mode, 25, body_area)
                            : body_mode == MODE_GL16
                            ? epd_hl_update_area_padded(hl, body_mode, 25, body_area, 1, 1)
                            : epd_hl_update_area(hl, body_mode, 25, body_area);
    if (cache) {
        main_band_copy(hl, cache, true);
        heap_caps_free(cache);
        if (*result == EPD_DRAW_SUCCESS) {
            const EpdRect last = s_main_bands[s_main_band_count - 1];
            EpdRect gray = {0, s_main_bands[0].y, epd_rotated_display_width(), last.y + last.height - s_main_bands[0].y};
            // 采用原校准迁移，不自行按灰度比例截帧；等灰无需反复推动。
            // Retain calibrated transitions without scaling pulses by gray distance; equal grays need no repeated drive.
            epd_hl_waveform(hl, display_main_gray_waveform());
            use_scan_for(display_main_gray_waveform(), MODE_GL16);
            *result = epd_hl_update_area_padded(hl, MODE_GL16, 25, gray, 1, 1);
        }
    }
    s_main_band_count = 0;
    if (*result == EPD_DRAW_SUCCESS && !marker_with_body && fast) {
        if (main_edge_changed(hl)) *result = main_update_edge(hl);
        else {
            const EpdRect marker = {0, UI_NAV_MARKER_TOP, epd_rotated_display_width(),
                                   UI_NAV_MARKER_BOTTOM - UI_NAV_MARKER_TOP};
            // 同页重绘横条无变化时 highlevel 自动跳过；32列扩展范围中其余像素来自 back，保持不驱动。
            // Highlevel skips an unchanged marker; all other pixels in its expanded 32-column crop come from back and remain undriven.
            epd_hl_waveform(hl, &E0470_FOLLOW_WAVEFORM);
            use_scan_for(&E0470_FOLLOW_WAVEFORM, MODE_DU);
            *result = epd_hl_update_area(hl, MODE_DU, 25, marker);
        }
    }
    if (*result != EPD_DRAW_SUCCESS) *result = main_recover(hl, *result);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    use_scan_for(&E0470_WAVEFORM, MODE_GL16);
    ESP_LOGI(TAG, "main refresh mode=%d shelf_exit=%d draw=%lldms result=%d", app_settings_main_refresh_mode(), shelf_exit, (esp_timer_get_time() - start) / 1000, *result);
    (void)start;
    return true;
}

// 其他显示出口只取消未用入口；主页面失败时先重建完整目标，绝不回放旧缓存。
// Other outputs disarm unused entry permission; a main-page failure first rebuilds the full current target, never replaying old cache.
static bool main_before_update(EpdiyHighlevelState* hl, enum EpdDrawError* result) {
    display_main_transition_cancel();
    if (s_main_fault) { *result = main_recover(hl, EPD_DRAW_SUCCESS); return true; }
    return false;
}

// 所有按 fb 刷屏的出口都经这里。GL16 必须全像素（白底补 1 帧靠它打到）。
// 整页差分刷攒够 APP_UI_GC16_EVERY 次就把这一次升为全像素 GC16：区域、fb 都不变，只换模式，
// 屏上内容仍由 fb 决定，不会丢；全像素是为了让未变化像素也过一遍 LUT，否则压不掉灰底。
// 跟随 DU 波形只有 DU 一张表，不计数也不升级。
// Every fb present goes through here. GL16 must be full-pixel (the extra white
// frame depends on that). After APP_UI_GC16_EVERY whole-page updates, this one is
// promoted to full-pixel GC16: area and fb stay the same, only the mode
// changes, so content is not lost. Full-pixel is so unchanged pixels also run
// the LUT; otherwise the gray floor will not clear. FOLLOW DU has only a DU
// table and does not count or promote.
static enum EpdDrawError hl_update_padded(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode, bool full,
    const EpdRect* area, bool allow_gl16_diff, int pad_lines, int pad_col_bytes, static_black_policy_t static_black
) {
    // 局部差分到实际导航顶边；只有全像素更新向内对齐，再补余下内容差分。
    // Partial differences reach the actual navigation top; only full-pixel updates align inward and finish the remaining content with differences.
    if (area && s_main_shelf_page && app_settings_main_fast_refresh()) {
        enum EpdDrawError result;
        if (main_begin(hl, &result)) return result;
    }
    EpdRect clipped;
    const bool protected_area = area && s_main_armed && !s_main_fault && main_nav_geometry();
    bool update_edge = false, skip_body = false;
    if (protected_area) {
        main_freeze_navigation(hl, false);
        if (app_settings_main_fast_refresh()) main_normalize_body(hl);
        const bool full_pixels = full || (mode & 0x0f) == MODE_GC16 ||
            ((mode & 0x0f) == MODE_GL16 && !allow_gl16_diff);
        const int content_end = full_pixels ? UI_NAV_CLEAN_END : UI_NAV_REFRESH_END;
        update_edge = full_pixels && area->y < UI_NAV_TOP && (int64_t)area->y + area->height > UI_NAV_CLEAN_END &&
                      main_edge_changed(hl);
        clipped = *area;
        if ((int64_t)clipped.y + clipped.height > content_end)
            clipped.height = content_end - clipped.y;
        if (clipped.height <= 0) {
            if (!update_edge) { display_main_transition_disarm(); return EPD_DRAW_SUCCESS; }
            skip_body = true;
        }
        area = &clipped;
        // 显式短局刷不被主页模式改写，猫眼/秒针在普通与水波纹中采用同一动效。
        // Preserve explicit short partial updates so cat eyes and seconds share ordinary-mode motion in ripple mode.
        if (!skip_body && !full && waveform != &E0470_FOLLOW_WAVEFORM && (mode & 0x0f) != MODE_GC16 &&
            (app_settings_main_refresh_mode()!=APP_MAIN_REFRESH_NORMAL || (mode & 0x0f)==MODE_GL16)) {
            bool has_gray = !app_settings_main_fast_refresh();
            for (unsigned i = 0; i < s_main_band_count; ++i)
                has_gray |= clipped.y < s_main_bands[i].y + s_main_bands[i].height && clipped.y + clipped.height > s_main_bands[i].y;
            waveform = app_settings_main_refresh_mode()==APP_MAIN_REFRESH_NORMAL ? display_main_normal_waveform() :
                has_gray ? display_main_gray_waveform() : s_main_shelf_page
                ? display_main_shelf_exit_waveform() : display_main_bw_waveform();
            mode = has_gray ? MODE_GL16 : MODE_DU;
            allow_gl16_diff = true;
            epd_hl_waveform(hl, waveform);
        }
    }
    enum EpdDrawError intercepted;
    if (main_before_update(hl, &intercepted)) return intercepted;
    if (waveform != &E0470_FOLLOW_WAVEFORM && area == NULL) {
        if ((mode & 0xF) == MODE_GC16) {
            s_page_refreshes = 0;
        } else if (APP_UI_GC16_EVERY > 0 && ++s_page_refreshes >= APP_UI_GC16_EVERY) {
            s_page_refreshes = 0;
            mode = (enum EpdDrawMode)((mode & ~0xF) | MODE_GC16);
            full = true;
            ESP_LOGI(TAG, "promote to GC16 after %d page transitions", APP_UI_GC16_EVERY);
        }
    }
    full = full || ((mode & 0xF) == MODE_GL16 && !allow_gl16_diff);
    // 显式传入的 padding 一律生效；默认差分出口由 hl_update 只给 GL16 传 1,1，
    // 所以 DU 仍保持原节奏，只有主动要求膨胀的调用（滑杆拖动）才扩边。
    // Explicit padding always applies; hl_update passes 1,1 for GL16 only, so
    // ordinary DU keeps its cadence and only callers that ask for dilation expand.
    const int pad_l = !full ? pad_lines : 0;
    const int pad_c = !full ? pad_col_bytes : 0;
    // 比较完成后只切换一次扫描档，避免快刷前先切 FULL 再切 FAST。
    // Select scan timing once after comparison, without a FULL-to-FAST round trip before fast updates.
    use_scan_for(waveform, mode);
    enum EpdDrawError result;
    EpdRect native;
    const unsigned threshold = DISPLAY_STATIC_BLACK_EVERY;
    const unsigned reader_pushes = DISPLAY_READER_CHROME_PUSHES;
    const bool reader_ink = static_black == STATIC_BLACK_READER && area &&
        !protected_area && area->x == 0 && area->width == epd_rotated_display_width();
    const bool periodic_ink = static_black == STATIC_BLACK_PERIODIC;
    const bool changed = (reader_ink || (periodic_ink && !full)) && area && !skip_body &&
        mode == MODE_GL16 && display_static_black_changed(hl, *area, &native);
    const bool due = changed && periodic_ink && s_static_black_updates + 1 >= threshold;
    const unsigned pushes = reader_ink ? reader_pushes : DISPLAY_STATIC_BLACK_PUSHES;
    if ((due || (reader_ink && changed)) && display_static_black_draw(hl, waveform, native, reader_ink, full, pushes, &result)) {
        if (result != EPD_DRAW_SUCCESS && !protected_area) retain_failed_frame(result);
    } else if (skip_body) result = EPD_DRAW_SUCCESS;
    else if (area != NULL) {
        result = full ? epd_hl_update_area_full(hl, mode, 25, *area)
                    : epd_hl_update_area_padded(hl, mode, 25, *area, pad_l, pad_c);
    } else result = full ? epd_hl_update_screen_full(hl, mode, 25)
                         : epd_hl_update_screen_padded(hl, mode, 25, pad_l, pad_c);
    if (result == EPD_DRAW_SUCCESS) {
        const bool full_gc16 = full && (mode & 0xF) == MODE_GC16 &&
            (!area || (area->x == 0 && area->y == 0 &&
                       area->width == epd_rotated_display_width() &&
                       area->height == epd_rotated_display_height()));
        if (due || full_gc16) s_static_black_updates = 0;
        else if (changed && periodic_ink) ++s_static_black_updates;
        if (full_gc16) ++s_full_refresh_count;
    }
    if (result == EPD_DRAW_SUCCESS && update_edge) {
        result = main_update_edge(hl);
        epd_hl_waveform(hl, waveform);
        use_scan_for(waveform, mode);
    }

    return protected_area && result != EPD_DRAW_SUCCESS ? main_recover(hl, result) : result;
}

static enum EpdDrawError hl_update(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode, bool full,
    const EpdRect* area, bool allow_gl16_diff
) {
    // 默认出口只给 GL16 差分扩边，DU 仍按原节奏；需要擦细线残影的调用走 padded API。
    // The default exit dilates GL16 differentials only; callers that clean thin-line ghosts use the padded API.
    const bool gl16 = (mode & 0xF) == MODE_GL16;
    return hl_update_padded(hl, waveform, mode, full, area, allow_gl16_diff,
                            gl16 ? 1 : 0, gl16 ? 1 : 0, STATIC_BLACK_OFF);
}

static enum EpdDrawError update_display_mode_unlocked(
    EpdiyHighlevelState* hl, enum EpdDrawMode mode
) {
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    enum EpdDrawError result = hl_update(hl, &E0470_WAVEFORM, mode, false, NULL, false);
    return result;
}

static enum EpdDrawError update_display_mode_diff_unlocked(
    EpdiyHighlevelState* hl, enum EpdDrawMode mode
) {
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    enum EpdDrawError result = hl_update(hl, &E0470_WAVEFORM, mode, false, NULL, true);
    return result;
}

// 阅读页整页差分可带自己的白目标序列；输出后恢复默认表，后续局部刷新不受影响。
// Reader page differentials may carry their own white-target sequence; restore the
// default waveform afterward so later partial updates are unaffected.
static enum EpdDrawError update_display_mode_diff_with_unlocked(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
) {
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    enum EpdDrawError result = hl_update(hl, waveform, mode, false, NULL, true);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

static enum EpdDrawError update_display_white_restore_unlocked(EpdiyHighlevelState* hl, EpdRect area) {
    if (!hl || !hl->front_fb || !hl->back_fb || area.x < 0 || area.y < 0 ||
        area.width <= 0 || area.height <= 0 ||
        (int64_t)area.x + area.width > epd_rotated_display_width() ||
        (int64_t)area.y + area.height > epd_rotated_display_height()) return EPD_DRAW_INVALID_CROP;
    enum EpdDrawError intercepted;
    if (main_before_update(hl, &intercepted)) return intercepted;
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    const size_t bytes = (size_t)epd_width() / 2 * epd_height();
    uint8_t *target = heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    const EpdWaveform *wave = display_main_water_waveform();
    use_scan_for(wave, MODE_GL16);
    epd_hl_waveform(hl, wave);
    enum EpdDrawError result;
    if (target) {
        memcpy(target, hl->front_fb, bytes);
        // 白目标只向白推动；成功后 back 才成为真实白底，不能先伪造缓存。
        // White targets drive only white; only successful output commits the real white baseline.
        epd_fill_rect(area, 0xff, hl->front_fb);
        result = epd_hl_update_area_padded(hl, MODE_GL16, 25, area, 1, 1);
        memcpy(hl->front_fb, target, bytes);
        heap_caps_free(target);
        if (result == EPD_DRAW_SUCCESS)
            result = epd_hl_update_area_padded(hl, MODE_GL16, 25, area, 1, 1);
    } else {
        // 低内存仍呈现完整目标，退回单次同向擦白差分，不额外黑闪。
        // Low memory still presents the complete target in one directional-white differential without an extra black flash.
        system_log_display_event("EPD_FALLBACK", "white_restore", 0,
                                 s_pclk_mhz, s_pclk_mhz, 0, 0, s_bulk_io,
                                 s_power_fault, s_main_fault, "target_oom");
        result = epd_hl_update_area_padded(hl, MODE_GL16, 25, area, 1, 1);
    }
    if (result != EPD_DRAW_SUCCESS) result = main_recover(hl, result);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    if (area.x == 0 && area.y == 0 && area.width == epd_rotated_display_width() &&
        area.height == epd_rotated_display_height()) s_page_refreshes = 0;
    return result;
}

static enum EpdDrawError update_display_fast_page_unlocked(EpdiyHighlevelState* hl) {
    enum EpdDrawError navigation;
    if (main_begin(hl, &navigation)) return navigation;
    enum EpdDrawError intercepted;
    if (main_before_update(hl, &intercepted)) return intercepted;
    if (APP_UI_FAST_GC16_EVERY > 0 && ++s_page_refreshes >= APP_UI_FAST_GC16_EVERY) {
        s_page_refreshes = 0;
        use_scan_for(&E0470_WAVEFORM, MODE_GC16);
        if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
        epd_hl_waveform(hl, &E0470_WAVEFORM);
        enum EpdDrawError result = epd_hl_update_screen_full(hl, MODE_GC16, 25);

        if (result == EPD_DRAW_SUCCESS) {
            s_static_black_updates = 0;
            ++s_full_refresh_count;
        }
        ESP_LOGI(TAG, "fast navigation cleanup after %d transitions", APP_UI_FAST_GC16_EVERY);
        return result;
    }
    const bool ordinary = app_settings_main_refresh_mode() == APP_MAIN_REFRESH_NORMAL;
    const EpdWaveform* waveform = ordinary ? display_main_normal_waveform() : &E0470_WAVEFORM;
    use_scan_for(waveform, MODE_GL16);
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    // 普通子页面与四主页使用同一柔和灰阶，不另加黑白预刷或延迟补刷；其他模式保留原周期。
    // Ordinary subpages share the roots' soft grayscale in one pass, without BW prepasses or delayed output; other modes retain their cadence.
    const bool settle = !ordinary && APP_UI_FAST_GL16_SETTLE_EVERY > 0 &&
                        s_page_refreshes % APP_UI_FAST_GL16_SETTLE_EVERY == 0;
    enum EpdDrawError result = settle ? epd_hl_update_screen_full(hl, MODE_GL16, 25)
                                      : epd_hl_update_screen_padded(hl, MODE_GL16, 25, 1, 1);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

static enum EpdDrawError update_display_from_white_with_unlocked(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
) {
    enum EpdDrawError intercepted;
    if (main_before_update(hl, &intercepted)) return intercepted;
    use_scan_for(waveform, mode);
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    enum EpdDrawError result = epd_hl_update_screen_from_white(hl, mode, 25);
    if (result == EPD_DRAW_SUCCESS && mode == MODE_GC16) {
        s_static_black_updates = 0;
        ++s_full_refresh_count;
    }

    epd_hl_waveform(hl, &E0470_WAVEFORM);
    s_page_refreshes = 0;
    return result;
}

static enum EpdDrawError update_display_from_white_unlocked(EpdiyHighlevelState* hl) {
    return update_display_from_white_with(hl, &E0470_WAVEFORM, MODE_GC16);
}

static enum EpdDrawError update_display_white_unlocked(EpdiyHighlevelState* hl) {
    epd_hl_set_all_white(hl);
    return update_display_full(hl);
}

static bool s_white_exit;

void display_hold_white_exit(bool hold) {
    s_white_exit = hold;
}

bool display_take_white_exit(void) {
    const bool hold = s_white_exit;
    s_white_exit = false;
    return hold;
}

typedef enum {
    FULL_CLEAR_IF_NEEDED,
    FULL_CLEAR_STANDARD,
    FULL_CLEAR_ONCE,
    FULL_CLEAR_ONCE_IF_NEEDED,
} full_clear_policy_t;

static enum EpdDrawError update_display_full_impl_unlocked(EpdiyHighlevelState* hl, full_clear_policy_t clear) {
    display_main_transition_cancel();
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    const bool single_clear = clear == FULL_CLEAR_ONCE || clear == FULL_CLEAR_ONCE_IF_NEEDED;
    const bool need_clear = clear == FULL_CLEAR_ONCE || clear == FULL_CLEAR_STANDARD || s_power_fault || s_main_fault;
    const EpdWaveform* waveform = s_complete_refresh_requested || (single_clear && need_clear)
        ? &E0470_FULL_WAVEFORM : &E0470_WAVEFORM;
    epd_hl_waveform(hl, waveform);
    enum EpdDrawError result;
    if (need_clear) {
        // 显式清白或光学画面未知时，先清物理屏，再从真实白底提交当前目标。
        // For an explicit clear or an unknown optical frame, clear the panel before drawing the target from white.
        // 单轮清白后用 GL16 保持白底，避免 GC16 再把白色像素先压黑再推白。
        // Use GL16 after the single clear: unlike GC16 it does not blacken white-to-white pixels.
        const enum EpdDrawMode mode = single_clear ? MODE_GL16 : MODE_GC16;
        use_scan_for(waveform, mode);
        if (single_clear || clear == FULL_CLEAR_STANDARD) {
            // 清白必须确认完整，不重试也不把半清白画面当作白底。
            // Require the clear to finish; do not retry or treat an interrupted clear as a white baseline.
            result = epd_clear_area_cycles_checked(epd_full_screen(), single_clear ? 1 : 3, 15);
        } else {
            epd_clear();
            result = EPD_DRAW_SUCCESS;
        }
        if (result == EPD_DRAW_SUCCESS) result = epd_hl_update_screen_from_white(hl, mode, 25);
        s_page_refreshes = 0;
        if (result == EPD_DRAW_SUCCESS) {
            s_main_fault = false;
            ++s_full_refresh_count;
        }
        display_power_recovered(result);
    } else result = hl_update(hl, waveform, MODE_GC16, true, NULL, false);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    // 失败保留完整转场请求，后续重试不能降回裁剪表。/ Retain the complete transition on failure so retries cannot fall back to the trimmed table.
    if (result == EPD_DRAW_SUCCESS) {
        s_full_refresh_requested = s_complete_refresh_requested = false;
        s_static_black_updates = 0;
    }
    else if (single_clear || clear == FULL_CLEAR_STANDARD) retain_failed_frame(result);
    else if (s_complete_refresh_requested) s_main_fault = true;
    return result;
}

static enum EpdDrawError update_display_full_unlocked(EpdiyHighlevelState* hl) {
    return update_display_full_impl_unlocked(hl, FULL_CLEAR_IF_NEEDED);
}

static enum EpdDrawError update_display_area_diff_with_unlocked(EpdiyHighlevelState*, const EpdWaveform*, enum EpdDrawMode, EpdRect, static_black_policy_t);
static enum EpdDrawError update_display_area_full_with_unlocked(EpdiyHighlevelState*, const EpdWaveform*, enum EpdDrawMode, EpdRect);

static enum EpdDrawError update_display_image_gray_unlocked(EpdiyHighlevelState* hl, int clear_cycles) {
    enum EpdDrawError intercepted;
    if (main_before_update(hl, &intercepted)) return intercepted;
    // 图片保留十六级原始灰阶；白底和完整 48 相波形稳定呈现层次。
    // Images keep sixteen source grays; a white baseline and the full 48-phase table preserve tones.
    use_scan_for(&E0470_FULL_WAVEFORM, MODE_GC16);
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    if (clear_cycles > 0) epd_clear_area_cycles(epd_full_screen(), clear_cycles, 15);
    epd_hl_waveform(hl, &E0470_FULL_WAVEFORM);
    enum EpdDrawError result = epd_hl_update_screen_from_white(hl, MODE_GC16, 25);

    display_power_recovered(result);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    s_page_refreshes = 0;
    if (result == EPD_DRAW_SUCCESS) {
        s_static_black_updates = 0;
        ++s_full_refresh_count;
    }
    return result;
}

// 指定波形整屏刷一次，刷完把默认波形装回去。用来 A/B 两条灰阶表。
// Present the whole screen with a given waveform, then restore the default. Used to A/B two gray tables.
static enum EpdDrawError update_display_with_unlocked(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
) {
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    enum EpdDrawError result = hl_update(hl, waveform, mode, false, NULL, false);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

static enum EpdDrawError update_display_area_with_unlocked(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area
) {
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    enum EpdDrawError result = hl_update(hl, waveform, mode, false, &area, false);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

static enum EpdDrawError update_display_area_diff_with_unlocked(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area, static_black_policy_t static_black
) {
    // 触摸笔迹的 8 帧跟随 DU 固定走 FAST 档（一行 10µs 对 16µs）；否则档位由上一轮
    // 推屏遗留，滑块等跟手区域时而 11ms/帧、时而 6.9ms/帧。其余波形不改档位。
    // The 8-frame FOLLOW DU for touch ink always uses the FAST profile (10 µs/line vs 16);
    // otherwise the profile is whatever the previous push left, so tracking areas alternate
    // between 11 ms and 6.9 ms per frame. Other waveforms leave the profile untouched.
    if ((mode & 0xF) == MODE_DU && waveform == &E0470_FOLLOW_WAVEFORM)
        use_scan_for(waveform, mode);
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    const bool gl16 = (mode & 0xF) == MODE_GL16;
    enum EpdDrawError result = hl_update_padded(hl, waveform, mode, false, &area, true,
                                                gl16 ? 1 : 0, gl16 ? 1 : 0, static_black);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

static enum EpdDrawError update_display_area_diff_padded_unlocked(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area, int pad_lines, int pad_col_bytes
) {
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    enum EpdDrawError result = hl_update_padded(hl, waveform, mode, false, &area, true,
                                                pad_lines, pad_col_bytes, STATIC_BLACK_OFF);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

static enum EpdDrawError update_display_area_full_with_unlocked(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area
) {
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    epd_hl_waveform(hl, waveform);
    enum EpdDrawError result = hl_update(hl, waveform, mode, true, &area, false);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

static enum EpdDrawError recover_water_turn(EpdiyHighlevelState* hl, enum EpdDrawError result) {
    // 中断可能把物理屏留在半途。清屏后按目标 front 重建整屏基准。
    // An interrupted scan may leave intermediate pixels. Rebuild the whole baseline from white.
    const int pclk_before = s_pclk_mhz;
    const int64_t rec_t0 = esp_timer_get_time();
    if (result & EPD_DRAW_EMPTY_LINE_QUEUE) {
        pclk_fallback_on_underrun_unlocked();
    }
    use_scan_for(&E0470_WAVEFORM, MODE_GC16);
    epd_clear();
    enum EpdDrawError recovered = epd_hl_update_screen_from_white(hl, MODE_GC16, 25);

    if (recovered == EPD_DRAW_SUCCESS) {
        display_power_recovered(recovered);
        s_main_fault = false;
        if (!s_complete_refresh_requested) s_full_refresh_requested = false;
        s_static_black_updates = 0;
        ++s_full_refresh_count;
    }
    s_page_refreshes = 0;
    ESP_LOGW(TAG, "water turn failed (%d), recovery=%d", result, recovered);
    system_log_display_event((result & EPD_DRAW_EMPTY_LINE_QUEUE) ? "EPD_UNDERRUN" : "EPD_FAULT",
                             "recover_water_turn", result, pclk_before, s_pclk_mhz, recovered,
                             (esp_timer_get_time() - rec_t0) / 1000,
                             s_bulk_io, s_power_fault, s_main_fault, NULL);
    return recovered;
}

static enum EpdDrawError update_display_water_turn_unlocked(EpdiyHighlevelState* hl, EpdRect area,
                                             e0470_turn_dir_t dir) {
    enum EpdDrawError intercepted;
    if (main_before_update(hl, &intercepted)) return intercepted;
    // 阅读页显式选择时调用；主页面水波纹有独立裁剪路径，普通模式不受影响。
    // Explicit reader effect; main-tab water has its own bounded path, and ordinary mode is unaffected.
    board_epd_use_scan(BOARD_EPD_SCAN_FAST);
    epd_lcd_set_prefill_lines(scan_prefill_lines());
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    // 水波纹使用面板原厂GL16表：每种灰阶转换保留前导擦除，灰阶由原厂脉冲校准；
    // 纯白目标仍是原厂的 18 次擦白，只把裁表砍掉的 to=0 推黑补回原厂 18 次。
    // Ripple uses the vendor GL16 table: every gray transition keeps its leading erase
    // and factory-calibrated gray pulses, pure white keeps the vendor's 18 erases, and
    // only to=0 regains the 18 black pushes the trim had cut.
    enum EpdDrawError result = e0470_page_turn_reader(hl, area, dir, display_reader_water_waveform(), DISPLAY_READER_CHROME_PUSHES);
    use_scan_for(&E0470_WAVEFORM, MODE_GL16);
    if (result == EPD_DRAW_SUCCESS) return result;
    if (result == EPD_DRAW_NO_PHASES_AVAILABLE) {
        ESP_LOGW(TAG, "water turn phases unavailable; use regular GL16");
        system_log_display_event("EPD_FALLBACK", "water_turn", result,
                                 s_pclk_mhz, s_pclk_mhz, 0, 0, s_bulk_io,
                                 s_power_fault, s_main_fault, "no_phases");
        return update_display_area_with(hl, &E0470_WAVEFORM, MODE_GL16, area);
    }
    return recover_water_turn(hl, result);
}

// 供数不足时的兜底：把频率退回安全值，整屏白一次，让后面的差分刷有干净参考帧。
// Underrun fallback: drop to the safe clock and wipe the panel white so later differentials have a clean reference.
int display_pclk_mhz(void) { return s_pclk_mhz; }

static void guard_draw_result_unlocked(EpdiyHighlevelState* hl, enum EpdDrawError result) {
    if (!(result & EPD_DRAW_EMPTY_LINE_QUEUE)) return;
    const int pclk_before = s_pclk_mhz;
    const int64_t rec_t0 = esp_timer_get_time();
    display_main_transition_cancel();
    pclk_fallback_on_underrun_unlocked();
    // 清物理屏后仅重置旧帧基准，保留目标页；否则局部刷新会留下整页白屏。
    // Reset only the old-frame baseline after clearing; preserving the target prevents blank pages after partial updates.
    enum EpdDrawError recovered;
    const bool complete_requested = s_complete_refresh_requested;
    if (complete_requested) {
        s_main_fault = true;
        recovered = update_display_full_unlocked(hl);
    } else {
        use_scan_for(&E0470_WAVEFORM, MODE_GC16);
        if (!display_power_ready()) {
            system_log_display_event("EPD_UNDERRUN", "guard_draw_result", result, pclk_before,
                                     s_pclk_mhz, DISPLAY_DRAW_POWER_NOT_READY,
                                     (esp_timer_get_time() - rec_t0) / 1000,
                                     s_bulk_io, s_power_fault, s_main_fault, "power_not_ready");
            return;
        }
        epd_clear();
        recovered = epd_hl_update_screen_from_white(hl, MODE_GC16, 25);
    }

    s_main_fault = recovered != EPD_DRAW_SUCCESS;
    if (recovered == EPD_DRAW_SUCCESS) {
        if (!complete_requested) {
            // 非 48 相强刷请求的白底 GC16 恢复成功后，同步消费 retain_failed_frame 挂起的全刷标记，避免下一翻再连刷一次全刷。
            // After white-baseline GC16 recovery without a 48-phase transition request, clear retain_failed_frame's full-refresh flag so the next turn does not flash again.
            display_power_recovered(recovered);
            s_full_refresh_requested = false;
            ++s_full_refresh_count;
        }
        s_static_black_updates = 0;
    }

    if (recovered != EPD_DRAW_SUCCESS) ESP_LOGW(TAG, "underrun recovery failed (%d)", recovered);
    s_page_refreshes = 0;
    ESP_LOGW(TAG, "line queue underrun, pclk back to %d MHz, recovery=%d", DISPLAY_PCLK_SAFE_MHZ, recovered);
    system_log_display_event("EPD_UNDERRUN", "guard_draw_result", result, pclk_before,
                             s_pclk_mhz, recovered, (esp_timer_get_time() - rec_t0) / 1000,
                             s_bulk_io, s_power_fault, s_main_fault, NULL);
}

// 固定锁顺序：显示/OTA锁→供电锁→I2C；组内保留独立空闲期限，最外层结束即关电。
// Lock order is display/OTA -> power -> I2C; groups retain independent idle deadlines and shut down at their outermost end.
bool display_present_begin(void) {
    bool held = pico_online_display_begin();
    epd_power_session_begin();
    return held;
}
void display_present_end(bool held) {
    epd_power_session_end();
    pico_online_display_end(held);
}

void display_list_present_end_idle(bool held) {
    epd_power_session_end_idle();
    pico_online_display_end(held);
}

// 内部推屏包装：独立于外部 display_present_begin() 嵌套计数，确保仅在最外层推屏入口做一次
// 自动恢复检查与结果记账，不干扰 guard_draw_result() 或内部递归调用。
// Internal present wrapper with its own nesting depth so auto-recovery and result accounting
// run once per outermost present exit without colliding with external groups or guard_draw_result().
static bool present_begin(void) {
    bool held = display_present_begin();
    if (++s_update_depth == 1) {
        s_pclk_fallback_in_present = false;
        pclk_maybe_recover_unlocked();
    }
    return held;
}

static enum EpdDrawError present_end(bool held, enum EpdDrawError result, bool scanned) {
    if (s_update_depth == 1 && scanned) {
        pclk_note_scan_result_unlocked(result);
    }
    if (s_update_depth > 0) --s_update_depth;
    display_present_end(held);
    return result;
}

// 连续相位全部完成后，back已是真实黑白画面；不因尚未补灰阶而多做一次整屏GC16。
// Once continuous phases finish, back is the real binary frame; pending gray restoration alone does not require full GC16.
static bool display_needs_full(void) { return s_full_refresh_requested || s_power_fault; }

bool display_local_feedback_ready(void) {
    return !display_needs_full() && !s_main_fault && !s_main_armed;
}

static void list_clear_native(uint8_t *fb, EpdRect a, int stride) {
    for (int y = a.y; y < a.y + a.height; ++y)
        memset(fb + y * stride + a.x / 2, 0xff, a.width / 2);
}

static void list_publish_native(EpdiyHighlevelState *hl, EpdRect a, int stride, bool binary) {
    for (int y = a.y; y < a.y + a.height; ++y) {
        const int i = y * stride + a.x / 2;
        uint8_t *target = hl->front_fb + i;
        const uint8_t *scratch = hl->difference_fb + i;
        if (!binary) {
            memcpy(target, scratch, a.width / 2);
            continue;
        }
        // 每个灰阶半字节按 8 阈值变为黑白；back 记录 DU 的端点，定稿才能还原中灰。
        // Threshold each gray nibble at 8; back then records DU endpoints so settle restores midgrays.
        int x = 0;
        for (; x + 4 <= a.width / 2; x += 4) {
            uint32_t value;
            memcpy(&value, scratch + x, sizeof(value));
            value = ((value & UINT32_C(0x88888888)) >> 3) * 15u;
            memcpy(target + x, &value, sizeof(value));
        }
        for (; x < a.width / 2; ++x) target[x] = main_bw_byte(scratch[x]);
    }
}

static void list_copy_overlap(EpdiyHighlevelState *hl, EpdRect to, EpdRect from, int stride) {
    for (int y = 0; y < to.height; ++y) {
        uint8_t *dst = hl->front_fb + (to.y + y) * stride + to.x / 2;
        const uint8_t *src = hl->back_fb + (from.y + y) * stride + from.x / 2;
        if (!(from.x & 1)) {
            memcpy(dst, src, to.width / 2);
        } else {
            // 竖屏奇数位移跨越半字节；位移按真实位置，不取整或制造额外步进。
            // An odd portrait displacement swaps nibble alignment; keep the exact displacement.
            uint8_t lo = *src++ >> 4;
            for (int i = 0; i < to.width / 2; ++i) {
                uint8_t next = *src++;
                dst[i] = lo | (next << 4);
                lo = next >> 4;
            }
        }
    }
}

// 局刷前隔离绘图：行和圆角可以跨界，只发布视口，可信重叠时仅重绘两端。
// Isolate overhanging drawing; only publish the viewport and repaint the edges of trusted overlap.
bool display_list_paint(EpdiyHighlevelState *hl, EpdRect viewport, display_list_painter_t paint,
                        const void *arg, bool binary, int delta, int edge_top, int edge_bottom) {
    EpdRect a;
    if (!hl || !hl->front_fb || !hl->difference_fb || !paint || !display_static_black_native(viewport, &a) ||
        ((a.x | a.width) & 1)) return false;
    const int stride = epd_width() / 2;
    if (binary && hl->back_fb && hl->front_fb != hl->back_fb && delta &&
        delta >= -viewport.height / 3 && delta <= viewport.height / 3 &&
        edge_top > 0 && edge_top < viewport.height && edge_bottom > 0 && edge_bottom < viewport.height) {
        const int leading = (delta < 0 ? -delta : 0) + edge_top;
        const int trailing = (delta > 0 ? delta : 0) + edge_bottom;
        const int start = (leading + 1) & ~1;
        const int end = (viewport.height - trailing) & ~1;
        const EpdRect keep = {viewport.x, viewport.y + start, viewport.width, end - start};
        const EpdRect source = {keep.x, keep.y + delta, keep.width, keep.height};
        const EpdRect top = {viewport.x, viewport.y, viewport.width, start};
        const EpdRect bottom = {viewport.x, viewport.y + end, viewport.width, viewport.height - end};
        EpdRect d, s, t, b;
        if (keep.height >= viewport.height / 6 &&
            display_static_black_native(keep, &d) && display_static_black_native(source, &s) &&
            display_static_black_native(top, &t) && display_static_black_native(bottom, &b) &&
            !((d.x | d.width | t.x | t.width | b.x | b.width) & 1)) {
            list_clear_native(hl->difference_fb, t, stride);
            list_clear_native(hl->difference_fb, b, stride);
            paint(hl->difference_fb, keep, arg);
            list_copy_overlap(hl, d, s, stride);
            list_publish_native(hl, t, stride, true);
            list_publish_native(hl, b, stride, true);
            return true;
        }
    }
    list_clear_native(hl->difference_fb, a, stride);
    paint(hl->difference_fb, (EpdRect){0}, arg);
    list_publish_native(hl, a, stride, binary);
    return true;
}

static struct {
    const EpdiyHighlevelState *owner;
    EpdRect area;
    enum EpdRotation rotation;
    uint8_t *bits;
    int stride;
    bool touched;
} s_list_ghost;

void display_list_ghost_reset(void) {
    if (s_list_ghost.bits) heap_caps_free(s_list_ghost.bits);
    memset(&s_list_ghost, 0, sizeof(s_list_ghost));
}

static bool list_ghost_matches(const EpdiyHighlevelState *hl, EpdRect a) {
    const EpdRect b = s_list_ghost.area;
    return s_list_ghost.owner == hl && s_list_ghost.rotation == epd_get_rotation() &&
           a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

static void list_ghost_begin(const EpdiyHighlevelState *hl, EpdRect a) {
    if (list_ghost_matches(hl, a)) return;
    display_list_ghost_reset();
    s_list_ghost.owner = hl;
    s_list_ghost.area = a;
    s_list_ghost.rotation = epd_get_rotation();
    s_list_ghost.stride = (a.x + a.width + 7) / 8 - a.x / 8;
    const size_t bytes = (size_t)s_list_ghost.stride * a.height;
    s_list_ghost.bits = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    // 分配失败时整次等待窗口保持原波形，不逐帧重试。
    // On allocation failure keep the original settle for the entire burst; do not retry every frame.
    if (s_list_ghost.bits) memset(s_list_ghost.bits, 0, bytes);
}

// 从 4bpp 的一至四个原生字节找深色→纯白，把半字节最高位压成依次排列的位图。
// Find dark-to-white transitions in one to four native 4bpp bytes and compact each nibble's high bit.
static inline uint8_t list_ghost_erase_bits(uint32_t target, uint32_t old) {
    uint32_t bits = (target & (target << 1) & (target << 2) & (target << 3) & ~old) & 0x88888888u;
    bits >>= 3;
    bits = (bits | (bits >> 3)) & 0x03030303u;
    bits = (bits | (bits >> 6)) & 0x000f000fu;
    return (uint8_t)(bits | (bits >> 12));
}

static inline void list_ghost_mark(uint8_t *row, int start_group, int x, uint32_t target, uint32_t old) {
    if (!row) return;
    const uint8_t mask = list_ghost_erase_bits(target, old);
    if (!mask) return;
    row[x / 4 - start_group] |= (uint8_t)(mask << ((x & 3) * 2));
    s_list_ghost.touched = true;
}

static bool list_ghost_white_near(const uint8_t *front, int stride, int x) {
    const int pair = x / 2, neighbor = pair + ((x & 1) ? 1 : -1);
    const uint8_t mask = (x & 1) ? 0x0f : 0xf0;
    for (int dy = -1; dy <= 1; ++dy) {
        const uint8_t *row = front + dy * stride;
        if (row[pair] != 0xff || (row[neighbor] & mask) != mask) return false;
    }
    return true;
}

static bool list_ghost_tag_settle(EpdiyHighlevelState *hl, EpdRect a, int width) {
    if (!s_list_ghost.touched || !list_ghost_matches(hl, a)) return 0;
    const int x_end = a.x + a.width, y_end = a.y + a.height, stride = width / 2;
    // FE 在正常差分可能是真实 14→15，先查整个有效视口，再决定是否可重用编码。
    // FE can be a real 14→15 transition. Check the whole active viewport before reusing its code.
    for (int y = a.y; y < y_end; ++y)
        if (memchr(hl->difference_fb + (size_t)y * width + a.x, E0470_SETTINGS_SCROLL_WHITE_PAIR,
                   (size_t)a.width)) return 0;
    bool tagged = false;
    for (int y = a.y + 1; y < y_end - 1; ++y) {
        const uint8_t *history = s_list_ghost.bits + (size_t)(y - a.y) * s_list_ghost.stride;
        const uint8_t *front = hl->front_fb + (size_t)y * stride;
        uint8_t *diff = hl->difference_fb + (size_t)y * width;
        for (int j = 0; j < s_list_ghost.stride; ++j) {
            for (unsigned mask = history[j]; mask; mask &= mask - 1) {
                const int x = (a.x / 8 + j) * 8 + __builtin_ctz(mask);
                if (x <= a.x || x >= x_end - 1 || diff[x] != 0xff || !list_ghost_white_near(front, stride, x))
                    continue;
                diff[x] = E0470_SETTINGS_SCROLL_WHITE_PAIR;
                tagged = true;
            }
        }
    }
    if (tagged) epd_leading_skip_note_pair(hl->difference_fb, E0470_SETTINGS_SCROLL_WHITE_PAIR);
    return tagged;
}

// 把四个低/高半字节对按物理像素顺序交织成四个差分字节。
// Interleave four low/high nibble pairs into four transition bytes in native pixel order.
static inline uint32_t list_interleave2(uint32_t lo, uint32_t hi) {
    return (lo & 0xffu) | ((hi & 0xffu) << 8) | ((lo & 0xff00u) << 8) | ((hi & 0xff00u) << 16);
}

static inline uint8_t list_pack_pair(uint8_t to, uint8_t from, uint8_t *out, uint8_t *columns) {
    out[0] = ((to & 15u) << 4) | (from & 15u);
    out[1] = (to & 0xf0u) | (from >> 4);
    const uint8_t changed = to ^ from;
    *columns |= changed;
    return changed;
}

// FOLLOW 对任意变化从第 0 相即驱动；无需再遍历 PSRAM 统计像素对。这里只编码视口，
// 每次处理八个像素，同时标记脏行/列；首次预览的真实灰阶也按原值编码。
// FOLLOW drives every changed pair from phase 0, so omit a second PSRAM walk for presence stats.
// Pack exactly the viewport, eight pixels at a time with dirty masks; retain initial grayscale history.
static bool list_pack_preview(EpdiyHighlevelState *hl, EpdRect a, EpdRect full) {
    const int stride = full.width / 2, start = a.x / 2, stop = (a.x + a.width) / 2;
    memset(hl->dirty_columns, 0, stride);
    memset(hl->dirty_lines, 0, (size_t)full.height * sizeof(*hl->dirty_lines));
    const bool aligned = !((stride | (uintptr_t)hl->front_fb | (uintptr_t)hl->back_fb |
                            (uintptr_t)hl->difference_fb | (uintptr_t)hl->dirty_columns) & 3u);
    bool any = false;
    for (int y = a.y; y < a.y + a.height; ++y) {
        const size_t offset = (size_t)y * stride;
        const uint8_t *to = hl->front_fb + offset, *from = hl->back_fb + offset;
        // LCD 对干净行直接输出保持，不读差分缓冲，故整行相同不用写 PSRAM。
        // LCD emits hold on a clean row without reading its diff; avoid writing PSRAM for equal rows.
        if (!memcmp(to + start, from + start, (size_t)(stop - start))) continue;
        uint8_t *out = hl->difference_fb + offset * 2, *columns = hl->dirty_columns;
        uint32_t row = 0;
        uint8_t *history = s_list_ghost.bits ? s_list_ghost.bits + (size_t)(y - a.y) * s_list_ghost.stride : NULL;
        const int history_group = a.x / 8;
        int x = start;
        if (aligned) {
            for (; x < stop && (x & 3); ++x) {
                row |= list_pack_pair(to[x], from[x], out + x * 2, columns + x);
                list_ghost_mark(history, history_group, x, to[x], from[x]);
            }
            for (; x + 4 <= stop; x += 4) {
                uint32_t target, old;
                memcpy(&target, __builtin_assume_aligned(to + x, 4), sizeof(target));
                memcpy(&old, __builtin_assume_aligned(from + x, 4), sizeof(old));
                const uint32_t diff = target ^ old;
                uint32_t first = target, second = target;
                if (diff || (target != 0 && target != UINT32_MAX)) {
                    const uint32_t lo = ((target & 0x0f0f0f0fu) << 4) | (old & 0x0f0f0f0fu);
                    const uint32_t hi = (target & 0xf0f0f0f0u) | ((old & 0xf0f0f0f0u) >> 4);
                    first = list_interleave2(lo, hi);
                    second = list_interleave2(lo >> 16, hi >> 16);
                }
                memcpy(__builtin_assume_aligned(out + x * 2, 4), &first, sizeof(first));
                memcpy(__builtin_assume_aligned(out + x * 2 + 4, 4), &second, sizeof(second));
                if (diff) {
                    list_ghost_mark(history, history_group, x, target, old);
                    uint32_t mask;
                    memcpy(&mask, __builtin_assume_aligned(columns + x, 4), sizeof(mask));
                    mask |= diff;
                    memcpy(__builtin_assume_aligned(columns + x, 4), &mask, sizeof(mask));
                    row |= diff;
                }
            }
        }
        for (; x < stop; ++x) {
            row |= list_pack_pair(to[x], from[x], out + x * 2, columns + x);
            list_ghost_mark(history, history_group, x, to[x], from[x]);
        }
        hl->dirty_lines[y] = row != 0;
        any |= row != 0;
    }
    return any;
}

enum EpdDrawError display_list_refresh(EpdiyHighlevelState *hl, EpdRect viewport, bool preview,
                                      bool *preview_scanned) {
    if (preview_scanned) *preview_scanned = false;
    EpdRect a;
    if (!hl || !hl->front_fb || !hl->back_fb || !hl->difference_fb || !hl->dirty_lines || !hl->dirty_columns ||
        !display_static_black_native(viewport, &a) || ((a.x | a.width) & 1)) {
        display_list_ghost_reset();
        return EPD_DRAW_INVALID_CROP;
    }
    bool held = present_begin();
    enum EpdDrawError err;
    bool scanned = true;
    const EpdWaveform *white_wave = NULL;
    bool recorded_preview = false;
    if (display_needs_full()) err = update_display_full_unlocked(hl);
    else if (!main_before_update(hl, &err)) {
        const EpdRect full = epd_full_screen();
        const int stride = full.width / 2, start = a.x / 2, count = a.width / 2;
        if (preview) {
            list_ghost_begin(hl, a);
            // 若扫描失败或转入整屏恢复，下面会丢弃整段记录，不认作已擦除。
            // A failed scan or full recovery drops the entire burst's history, not just its last frame.
            recorded_preview = true;
            scanned = list_pack_preview(hl, a, full);
        } else {
            // GL16 保持原差分及前导相处理，掩码覆盖精确视口内所有像素。
            // Keep GL16's original difference and leading-phase handling; drive exactly the entire viewport.
            epd_difference_image_cropped(hl->front_fb, hl->back_fb, a, hl->difference_fb,
                                         hl->dirty_lines, hl->dirty_columns);
            memset(hl->dirty_columns, 0, start);
            memset(hl->dirty_columns + start, 0xff, count);
            memset(hl->dirty_columns + start + count, 0, stride - start - count);
            for (int y = a.y; y < a.y + a.height; ++y) hl->dirty_lines[y] = true;
            white_wave = e0470_settings_scroll_white_waveform();
            if (white_wave && !list_ghost_tag_settle(hl, a, full.width)) white_wave = NULL;
        }
        if (!scanned) {
            epd_leading_skip_discard();
            err = EPD_DRAW_SUCCESS;
        } else if (!display_power_ready()) {
            epd_leading_skip_discard();
            err = DISPLAY_DRAW_POWER_NOT_READY;
        } else {
            const EpdWaveform *wave = preview ? &E0470_SETTINGS_SCROLL_DU6_WAVEFORM : &E0470_WAVEFORM;
            if (white_wave) wave = white_wave;
            const enum EpdDrawMode mode = preview ? MODE_DU : MODE_GL16;
            use_scan_for(wave, mode);
            const enum EpdDrawMode packed = MODE_PACKING_1PPB_DIFFERENCE | mode |
                                            (preview ? MODE_NO_LEADING_SKIP : 0);
            err = epd_draw_base(full, hl->difference_fb, full, packed, 25, hl->dirty_lines, hl->dirty_columns, wave);
            if (err == EPD_DRAW_SUCCESS) {
                if (preview_scanned) *preview_scanned = preview;
                for (int y = a.y; y < a.y + a.height; ++y) {
                    if (preview && !hl->dirty_lines[y]) continue;
                    const int i = y * stride + start;
                    memcpy(hl->back_fb + i, hl->front_fb + i, count);
                }
            }
        }
    }
    if (!recorded_preview || err != EPD_DRAW_SUCCESS) display_list_ghost_reset();
    return present_end(held, err, scanned);
}

static void retain_failed_frame(enum EpdDrawError result) {
    const int pclk_before = s_pclk_mhz;
    s_main_fault = s_full_refresh_requested = true;
    if (result & EPD_DRAW_EMPTY_LINE_QUEUE) {
        pclk_fallback_on_underrun_unlocked();
    }
    system_log_display_event((result & EPD_DRAW_EMPTY_LINE_QUEUE) ? "EPD_UNDERRUN" : "EPD_FAULT",
                             "retain_failed_frame", result, pclk_before, s_pclk_mhz, 0, 0,
                             s_bulk_io, s_power_fault, s_main_fault, NULL);
}

#if MOGO_READER_NIGHT_27
enum EpdDrawError update_display_night_clean(EpdiyHighlevelState *hl, const EpdWaveform *waveform) {
    const bool held = present_begin();
    enum EpdDrawError result = EPD_DRAW_INVALID_CROP;
    bool scanned = false;
    if (!hl || !waveform) goto done;
    display_main_transition_cancel();
    if (!display_power_ready()) { result = DISPLAY_DRAW_POWER_NOT_READY; goto done; }

    // 至多清白一轮；确认所有相位扫完才按白底重画。
    // Attempt one clear at most; redraw from white only after every clear phase completes.
    use_scan_for(waveform, MODE_GL16);
    scanned = true;
    result = epd_clear_area_cycles_checked(epd_full_screen(), 1, 15);
    if (result == EPD_DRAW_SUCCESS) {
        epd_hl_waveform(hl, waveform);
        result = epd_hl_update_screen_from_white(hl, MODE_GL16, 25);
        epd_hl_waveform(hl, &E0470_WAVEFORM);
    }
    if (result == EPD_DRAW_SUCCESS) {
        display_power_recovered(result);
        s_main_fault = s_full_refresh_requested = s_complete_refresh_requested = false;
        s_page_refreshes = 0;
        s_static_black_updates = 0;
        ++s_full_refresh_count;
    } else {
        // 清白或重画失败都只登记后续恢复，欠载另降频；本次手刷不补清。
        // Queue recovery after a failed clear or redraw; downclock on underrun and do not retry this request.
        display_request_full_refresh();
        retain_failed_frame(result);
    }
done:
    return present_end(held, result, scanned);
}

enum EpdDrawError update_display_night_differential(EpdiyHighlevelState *hl, const EpdWaveform *waveform) {
    const bool held = present_begin();
    enum EpdDrawError result = EPD_DRAW_INVALID_CROP;
    bool scanned = false;
    if (!hl || !waveform || s_main_armed || s_bulk_io) goto done;
    if (display_needs_full()) {
        // 必要时走既有故障恢复；不按普通 27 号翻页处理。/ Use existing recovery when needed instead of issuing an ordinary recipe-27 turn.
        scanned = true;
        result = update_display_full_unlocked(hl);
        goto done;
    }
    if (s_main_fault) goto done;
    if (!display_power_ready()) { result = DISPLAY_DRAW_POWER_NOT_READY; goto done; }
    // 27 号整屏差分绕过系统整页升 GC16，不改变其他页面计数。
    // Recipe 27 uses a whole-panel differential without the system's GC16 promotion or counter changes.
    use_scan_for(waveform, MODE_GL16);
    epd_hl_waveform(hl, waveform);
    scanned = true;
    result = epd_hl_update_screen_full(hl, MODE_GL16, 25);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    if (result != EPD_DRAW_SUCCESS) retain_failed_frame(result);
done:
    return present_end(held, result, scanned);
}
#endif

enum EpdDrawError update_display_boot_frame(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    // 启动没有可信白底；由恢复路径统一清白一次，不在调用方预清。
    // Boot has no trusted white baseline; recovery clears once, without a caller-side erase.
    s_main_fault = s_full_refresh_requested = true;
    enum EpdDrawError result = update_display_full_unlocked(hl);
    if (result != EPD_DRAW_SUCCESS) retain_failed_frame(result);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_white_restore(EpdiyHighlevelState* hl, EpdRect area) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_white_restore_unlocked(hl, area);
    return present_end(held, result, true);
}

// 统一硬件出口，递归调用也必须覆盖整个扫描过程。/ Guard complete scans, including recursive fallback paths.
enum EpdDrawError update_display_mode(
    EpdiyHighlevelState* hl, enum EpdDrawMode mode
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_mode_unlocked(hl, mode);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_mode_diff(
    EpdiyHighlevelState* hl, enum EpdDrawMode mode
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_mode_diff_unlocked(hl, mode);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_mode_diff_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_mode_diff_with_unlocked(hl, waveform, mode);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_fast_page(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_fast_page_unlocked(hl);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_from_white_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_from_white_with_unlocked(hl, waveform, mode);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_from_white(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_from_white_unlocked(hl);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_white(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    enum EpdDrawError result = update_display_white_unlocked(hl);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_full(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    enum EpdDrawError result = update_display_full_unlocked(hl);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_full_clean(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    display_request_full_refresh();
    enum EpdDrawError result = update_display_full_impl_unlocked(hl, FULL_CLEAR_STANDARD);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_full_clean_once(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    display_request_full_refresh();
    enum EpdDrawError result = update_display_full_impl_unlocked(hl, FULL_CLEAR_ONCE);
    return present_end(held, result, result != DISPLAY_DRAW_POWER_NOT_READY);
}

enum EpdDrawError update_display_full_clean_once_if_needed(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    enum EpdDrawError result = update_display_full_impl_unlocked(hl, FULL_CLEAR_ONCE_IF_NEEDED);
    return present_end(held, result, result != DISPLAY_DRAW_POWER_NOT_READY);
}

enum EpdDrawError update_display_image_gray(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    enum EpdDrawError result = s_complete_refresh_requested
        ? update_display_full_unlocked(hl) : update_display_image_gray_unlocked(hl, 3);
    if (result == EPD_DRAW_SUCCESS) s_full_refresh_requested = false;
    return present_end(held, result, true);
}

enum EpdDrawError update_display_reader_image_gray(EpdiyHighlevelState* hl) {
    bool held = present_begin();
    enum EpdDrawError result = s_complete_refresh_requested
        ? update_display_full_unlocked(hl) : update_display_image_gray_unlocked(hl, 1);
    if (result == EPD_DRAW_SUCCESS) s_full_refresh_requested = false;
    return present_end(held, result, true);
}

enum EpdDrawError update_display_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_with_unlocked(hl, waveform, mode);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_area_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_area_with_unlocked(hl, waveform, mode, area);
    return present_end(held, result, true);
}

static enum EpdDrawError update_area_differential(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area, static_black_policy_t static_black
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_area_diff_with_unlocked(hl, waveform, mode, area, static_black);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_area_diff_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode, EpdRect area
) {
    return update_area_differential(hl, waveform, mode, area, STATIC_BLACK_OFF);
}

enum EpdDrawError update_display_area_stable_diff(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode, EpdRect area
) {
    return update_area_differential(hl, waveform, mode, area, STATIC_BLACK_PERIODIC);
}

enum EpdDrawError update_display_area_reader_turn(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode, EpdRect area, bool full_body
) {
    bool held = present_begin();
    enum EpdDrawError result;
    if (display_needs_full()) result = update_display_full_unlocked(hl);
    else if (!display_power_ready()) result = DISPLAY_DRAW_POWER_NOT_READY;
    else {
        epd_hl_waveform(hl, waveform);
        result = hl_update_padded(hl, waveform, mode, full_body, &area, true, 1, 1, STATIC_BLACK_READER);
        epd_hl_waveform(hl, &E0470_WAVEFORM);
    }
    return present_end(held, result, true);
}

enum EpdDrawError update_display_area_diff_padded(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area, int pad_lines, int pad_col_bytes
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl)
        : update_display_area_diff_padded_unlocked(hl, waveform, mode, area, pad_lines, pad_col_bytes);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_click_feedback(EpdiyHighlevelState* hl,EpdRect area) {
    bool held=present_begin();
    // 控件只扫自身；显示成功后还原未消费的主页许可，不缓存或回放页面像素。
    // Scan only the control, then restore the unused main permission without caching or replaying page pixels.
    const void* owner=s_main_armed;
    bool shelf=s_main_shelf_page,exit=s_main_shelf_exit,changing=s_main_changing_page;
    EpdRect bands[3];memcpy(bands,s_main_bands,sizeof(bands));
    unsigned count=s_main_band_count;
    bool full=display_needs_full(),restore=owner&&!s_main_fault&&!full;
    display_main_transition_disarm();
    enum EpdDrawError result=full?update_display_full_unlocked(hl):
        update_display_area_diff_with_unlocked(hl,&E0470_FOLLOW_WAVEFORM,MODE_DU,area,STATIC_BLACK_OFF);
    if(restore&&result==EPD_DRAW_SUCCESS&&!s_main_fault) {
        s_main_armed=owner;s_main_shelf_page=shelf;s_main_shelf_exit=exit;
        s_main_changing_page=changing;s_main_band_count=count;memcpy(s_main_bands,bands,sizeof(bands));
    }
    return present_end(held, result, true);
}

enum EpdDrawError update_display_area_full_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area
) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_area_full_with_unlocked(hl, waveform, mode, area);
    return present_end(held, result, true);
}

static inline uint8_t comic_drive_code(uint8_t pair, bool in_body) {
    if (!in_body && (pair >> 4) == (pair & 15)) return DISPLAY_COMIC_HOLD;
    return pair == DISPLAY_COMIC_HOLD ? DISPLAY_COMIC_EQUIVALENT : pair;
}

static enum EpdDrawError reader_gc16_regions(EpdiyHighlevelState* hl, const EpdWaveform* waveform,
                                             const EpdRect *areas, unsigned count) {
    const EpdRect screen = {0, 0, epd_rotated_display_width(), epd_rotated_display_height()};
    EpdRect boxes[2*DISPLAY_ART_REGIONS_PER_PAGE];
    if (!hl || !hl->front_fb || !hl->back_fb || !hl->difference_fb || !waveform ||
        !areas || !count || count > sizeof(boxes)/sizeof(*boxes)) return EPD_DRAW_INVALID_CROP;
    for (unsigned i=0; i<count; ++i)
        if (!display_static_black_native(areas[i], &boxes[i])) return EPD_DRAW_INVALID_CROP;
    const EpdRect native=boxes[0];
    bool held = present_begin();
    enum EpdDrawError result;
    if (display_needs_full()) result = update_display_full_unlocked(hl);
    else if (s_main_fault || s_main_armed || waveform == &E0470_FULL_WAVEFORM ||
             (areas[0].height == screen.height && areas[0].width == screen.width))
        result = update_display_area_full_with_unlocked(hl, &E0470_FULL_WAVEFORM, MODE_GC16, screen);
    else if (!display_power_ready()) result = DISPLAY_DRAW_POWER_NOT_READY;
    else {
        const EpdRect full = epd_full_screen();
        const int stride = full.width / 2;
        // 同一字节里的两个像素可能跨越正文边界，按原生坐标分别编码。
        // Two pixels in one byte can straddle the body edge. Encode each at its native coordinate.
        for (int y = 0; y < full.height; ++y) {
            const uint8_t *front = hl->front_fb + y * stride, *back = hl->back_fb + y * stride;
            uint8_t *diff = hl->difference_fb + y * full.width;
            const bool body_row = y >= native.y && y < native.y + native.height;
            const int x0 = native.x, x1 = body_row ? native.x + native.width : x0;
            for (int x = 0; x < full.width; x += 2) {
                const uint8_t target = front[x / 2], old = back[x / 2];
                diff[x] = comic_drive_code(((target & 15) << 4) | (old & 15), x >= x0 && x < x1);
                diff[x + 1] = comic_drive_code((target & 0xf0) | (old >> 4), x + 1 >= x0 && x + 1 < x1);
            }
        }
        // 首框已随差分编码；其余框只需恢复被保持的同灰像素。重叠不会重复驱动，框间文字不闪。
        // The first box is packed above. Restore only held equal pairs in the others; overlaps scan once and gaps stay differential.
        for (unsigned i=1; i<count; ++i) {
            const EpdRect box=boxes[i];
            for (int y=box.y; y<box.y+box.height; ++y) {
                uint8_t *diff=hl->difference_fb+y*full.width;
                const uint8_t *front=hl->front_fb+y*stride;
                for (int x=box.x; x<box.x+box.width; ++x) {
                    if (diff[x]!=DISPLAY_COMIC_HOLD) continue;
                    const uint8_t gray=(front[x/2] >> (4*(x&1))) & 15;
                    diff[x]=(gray<<4)|gray;
                }
            }
        }
        use_scan_for(waveform, MODE_GC16);
        epd_leading_skip_discard();
        result = epd_draw_base(full, hl->difference_fb, full, MODE_PACKING_1PPB_DIFFERENCE | MODE_GC16,
                               25, NULL, NULL, waveform);
        if (result == EPD_DRAW_SUCCESS) memcpy(hl->back_fb, hl->front_fb, (size_t)stride * full.height);
    }
    return present_end(held, result, true);
}

enum EpdDrawError update_display_reader_comic(EpdiyHighlevelState* hl, const EpdWaveform* waveform, EpdRect body) {
    return reader_gc16_regions(hl, waveform, &body, 1);
}

enum EpdDrawError update_display_reader_art(EpdiyHighlevelState* hl, const EpdRect *areas, unsigned count) {
    return reader_gc16_regions(hl, display_reader_comic_waveform(), areas, count);
}

bool update_display_reader_joined(EpdiyHighlevelState* hl, EpdRect body, EpdRect top, EpdRect footer,
                                  bool ripple, e0470_turn_dir_t dir, enum EpdDrawError* result) {
    EpdRect native, chrome[2] = {0};
    if (!hl || !hl->front_fb || !hl->back_fb || !hl->difference_fb || !result || body.x ||
        body.width != epd_rotated_display_width() || !display_static_black_native(body, &native) ||
        (top.width && (!display_static_black_native(top, &chrome[0]) || top.y + top.height > body.y)) ||
        (footer.width && (!display_static_black_native(footer, &chrome[1]) || footer.y < body.y + body.height)) ||
        (!top.width && !footer.width)) return false;
    bool held = present_begin();
    bool handled = false;
    // 保留原来的强刷、带宽恢复与主页保护出口；仅合并可直接扫的阅读帧。
    // Leave requested full refresh, underrun recovery and main protection to their existing paths.
    if (display_needs_full() || s_main_fault || s_main_armed) goto done;
    if (!display_power_ready()) {
        *result = DISPLAY_DRAW_POWER_NOT_READY;
        handled = true;
        goto done;
    }
    const unsigned pushes = DISPLAY_READER_CHROME_PUSHES;
    if (ripple) {
        if (!hl->dirty_lines || !hl->dirty_columns) goto done;
        board_epd_use_scan(BOARD_EPD_SCAN_FAST);
        epd_lcd_set_prefill_lines(scan_prefill_lines());
        bool scanned;
        *result = e0470_page_turn_reader_joined(hl, body, dir, display_reader_water_waveform(), pushes, chrome, &scanned);
        use_scan_for(&E0470_WAVEFORM, MODE_GL16);
        if (!scanned) goto done;
        if (*result != EPD_DRAW_SUCCESS) *result = recover_water_turn(hl, *result);
        handled = true;
    } else {
        const bool bg = app_settings_book_background_path()[0] != 0;
        const EpdWaveform* wave = bg ? display_reader_bg_waveform() : display_reader_text_waveform();
        use_scan_for(wave, MODE_GL16);
        handled = display_static_black_join(hl, wave, native, chrome, bg, pushes, result);
        if (handled && *result != EPD_DRAW_SUCCESS) retain_failed_frame(*result);
    }
done:
    (void)present_end(held, handled ? *result : EPD_DRAW_SUCCESS, handled);
    return handled;
}

static enum EpdDrawError update_display_main_water_area_unlocked(EpdiyHighlevelState* hl, EpdRect area,
                                                                 e0470_turn_dir_t dir) {
    if (!hl || !hl->front_fb || !hl->back_fb || area.x < 0 || area.y < 0 ||
        area.width <= 0 || area.height <= 0 ||
        (int64_t)area.x + area.width > epd_rotated_display_width() ||
        (int64_t)area.y + area.height > epd_rotated_display_height()) return EPD_DRAW_INVALID_CROP;
    enum EpdDrawError intercepted;
    if (main_before_update(hl, &intercepted)) return intercepted;
    if (!display_power_ready()) return DISPLAY_DRAW_POWER_NOT_READY;
    board_epd_use_scan(BOARD_EPD_SCAN_FAST);
    epd_lcd_set_prefill_lines(DISPLAY_PREFILL_BULK_IO_LINES);
    const int prior_tick = e0470_page_turn_tick_us();
    e0470_page_turn_set_tick_us(E0470_TURN_FAST_TICK_US);
    enum EpdDrawError result = e0470_page_turn_with_waveform_compact(
        hl, area, dir, display_main_water_waveform(), E0470_TURN_FAST_BANDS);
    e0470_page_turn_set_tick_us(prior_tick);
    if (result == EPD_DRAW_NO_PHASES_AVAILABLE) {
        system_log_display_event("EPD_FALLBACK", "main_water_area", result,
                                 s_pclk_mhz, s_pclk_mhz, 0, 0, s_bulk_io,
                                 s_power_fault, s_main_fault, "no_phases");
        use_scan_for(&E0470_WAVEFORM, MODE_GL16);
        epd_hl_waveform(hl, &E0470_WAVEFORM);
        result = epd_hl_update_area_padded(hl, MODE_GL16, 25, area, 1, 1);
    }
    e0470_page_turn_release();
    if (result != EPD_DRAW_SUCCESS) result = main_recover(hl, result);
    use_scan_for(&E0470_WAVEFORM, MODE_GL16);
    epd_hl_waveform(hl, &E0470_WAVEFORM);
    return result;
}

enum EpdDrawError update_display_main_water_area(EpdiyHighlevelState* hl, EpdRect area,
                                                 e0470_turn_dir_t dir) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_main_water_area_unlocked(hl, area, dir);
    return present_end(held, result, true);
}

enum EpdDrawError update_display_water_turn(EpdiyHighlevelState* hl, EpdRect area,
                                             e0470_turn_dir_t dir) {
    bool held = present_begin();
    enum EpdDrawError result = display_needs_full()
        ? update_display_full_unlocked(hl) : update_display_water_turn_unlocked(hl, area, dir);
    return present_end(held, result, true);
}

void guard_draw_result(EpdiyHighlevelState* hl, enum EpdDrawError result) {
    bool held = display_present_begin();
    guard_draw_result_unlocked(hl, result);
    display_present_end(held);
}
