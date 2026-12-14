/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 墨水屏刷新、HV 轨空闲超时、pclk 回退。
 *
 * EPD present, HV-rail idle timeout, and pclk fallback.
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "display_geometry.h"
#include "epd_highlevel.h"
#include "epdiy.h"
#include "e0470_page_turn.h"
#include "board_epd_timing.h"

#ifdef __cplusplus
extern "C" {
#endif

// LCD 像素时钟：只决定有效像素段占一行的多少，剩下的由行结束段补足——行周期被锁在
// 波形标定的帧周期上，所以调 pclk 不会让刷新变快，只影响 DMA 的供数余量。
// Metalio S31 用 8-bit 总线，20 MHz 是板级已验证值；12 MHz 仍是欠载回退。
// LCD pixel clock: it only sets how much of the line the active pixels occupy;
// the line-end pad fills the rest. The line period is locked to the waveform
// frame time, so pclk does not make refresh faster — it only changes DMA slack.
// 20 MHz is the validated value for the S31 8-bit bus; 12 MHz remains the fallback.
#define DISPLAY_PCLK_DEFAULT_MHZ 20
// 出现供数不足（EPD_DRAW_EMPTY_LINE_QUEUE）时退回这个确定安全的频率。
// Fall back to this known-safe clock on underrun (EPD_DRAW_EMPTY_LINE_QUEUE).
#define DISPLAY_PCLK_SAFE_MHZ BOARD_EPD_PCLK_MIN_MHZ
// 扫描预填行数：S31 8-bit 双 32 槽队列可用 62 行，常规 64 夹到满容（≈1 ms 抗抖动余量）；
// 大文件 I/O 或升频试探期保留 127，在更大队列配置下也取满容。
// Scan prefill lines: 64 clamps to the full 62-line capacity of S31 8-bit dual 32-slot queues
// (~1 ms jitter margin); bulk I/O and pclk recovery probes keep 127 for maximum capacity.
#define DISPLAY_PREFILL_NORMAL_LINES 64
#define DISPLAY_PREFILL_BULK_IO_LINES 127
// 工程页上还能继续往上试。行消隐与 CKV 宽度会跟着频率重解。
// The lab page can still step higher. Line blanking and CKV width re-solve with the clock.
#define DISPLAY_PCLK_MIN_MHZ BOARD_EPD_PCLK_MIN_MHZ
#define DISPLAY_PCLK_MAX_MHZ BOARD_EPD_PCLK_MAX_MHZ
#define DISPLAY_PCLK_STEP_MHZ 1

/// 板级供电未就绪；没有推屏或推进差分基准，后续成功输出将重建整屏。
/// Board power is not ready; no scan or differential baseline commit occurred, and a later successful output rebuilds the screen.
#define DISPLAY_DRAW_POWER_NOT_READY ((enum EpdDrawError)0x800)

/// 大量文件I/O期间增加扫描预填，调用方离开时恢复。/ Increase scan prefill during bulk file I/O; caller restores on exit.
void display_set_bulk_io(bool active);
/// 浅睡唤醒后通知显示层：重置欠载降频退避，下次非高 I/O 扫描前尝试恢复默认像素时钟。
/// Notify the display layer after a light-sleep wake: reset underrun backoff and retry the default pixel clock before the next non-bulk-IO scan.
void display_notify_sleep_wake(void);

/// 将正文、顶底栏与动画包成一次完整显示；不持供电锁或提前上电，支持同任务嵌套。
/// Group body, chrome and animation into one complete presentation without holding the power lock or powering early; same-task nesting is supported.
bool display_present_begin(void);
/// 结束完整显示并主动关电，再释放显示/OTA锁。/ Complete presentation and shut down before releasing the display/OTA lock.
void display_present_end(bool held);


/// 解锁或阅读返回时，下一张完成绘制的画面使用完整48相GC16整屏全像素清理；成功才消费请求。
/// Clean the next completed unlock/reader-return frame with complete 48-phase full-pixel GC16; consume only on success.
void display_request_full_refresh(void);
/// 成功完成整屏全刷（含白底重建与整屏 GC16）的累计次数，用于同步上层周期清理计数。
/// Completed whole-screen full-refresh count (including white-baseline recoveries and whole-screen GC16) to align caller periodic cadences.
uint32_t display_full_refresh_count(void);
/// 显示会话内查询：可选局部动效不可占用待处理的全刷、恢复或主页面切换。/ Within a display session, optional local motion must yield to full refresh, recovery and main transitions.
bool display_local_feedback_ready(void);
/// 启动：在供电守卫内建立白底并提交已绘好的开机画面。
/// Boot: establish a white baseline under the power guard and present the prepared splash.
enum EpdDrawError update_display_boot_frame(EpdiyHighlevelState* hl);
enum EpdDrawError update_display_mode(EpdiyHighlevelState* hl, enum EpdDrawMode mode);
/// 普通页面切换使用真实差分 GL16；未变化像素不进入 dirty map。
/// True differential GL16 for ordinary page transitions; unchanged pixels stay clean.
enum EpdDrawError update_display_mode_diff(EpdiyHighlevelState* hl, enum EpdDrawMode mode);
/// 同上，但使用指定波形；用于阅读页纯白目标的完整擦白列。
/// Same as above with a supplied waveform; used for the reader's full white column.
enum EpdDrawError update_display_mode_diff_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode);
#if MOGO_READER_NIGHT_27
/// 夜间普通翻页使用一次整屏差分，保留既有故障恢复。/ Night turns use one whole-panel differential with existing fault recovery.
enum EpdDrawError update_display_night_differential(EpdiyHighlevelState *hl, const EpdWaveform *waveform);
/// 夜间手刷只清白一轮；重画失败不提交目标，登记后续恢复。/ Manual night cleanup clears once; a failed redraw leaves the target uncommitted and requests recovery.
enum EpdDrawError update_display_night_clean(EpdiyHighlevelState *hl, const EpdWaveform *waveform);
#endif
/// 系统页切换：普通模式柔和16灰阶差分，等灰保持、黑白端点单向推动，周期GC16清残影；不安排二次刷新。
/// System transitions: ordinary soft 16-gray differences hold equal grays and drive BW endpoints directionally, with periodic GC16 cleanup and no second pass.
/// 四主页面固定底栏，仅横条局部更新；普通保留灰阶与内容区整理，快刷用完整黑白表及棋盘格亚克力。
/// All main screens retain navigation with local markers; ordinary uses soft gray differences and periodic body cleanup, fast uses monochrome/checkerboard acrylic.
enum EpdDrawError update_display_fast_page(EpdiyHighlevelState* hl);
/// 保留目标帧，先向白擦除覆盖区再重绘灰阶；复用已有波形，两步共持有显示互斥。
/// Preserve the target, whiten the covered area and redraw its grays with existing waveforms under one display lock.
enum EpdDrawError update_display_white_restore(EpdiyHighlevelState* hl, EpdRect area);
/// 为下一次主页面输出启用固定底栏；标记书架切出与真正切页，避免同页重绘播放动画。
/// Arm fixed navigation for the next main-screen output; tag shelf exit and actual navigation so same-page repaints do not animate.
void display_main_transition_arm(const void* owner, bool leaving_shelf, bool changing_page);
/// 当前主页面最多三个横向灰阶条带，其余内容按黑白驱动；无入口许可时忽略。
/// Register at most three horizontal gray bands on the armed main page; other content uses black/white. Ignore without permission.
void display_main_transition_gray_bands(const EpdRect* bands, unsigned count);
/// 书架分页加强白色擦除，保持底栏边界。/ Strengthen shelf-page whitening within the fixed navigation boundary.
void display_main_transition_shelf_page(void);
/// 解除尚未使用的入口许可。/ Disarm unused entry permission.
void display_main_transition_disarm(void);
/// 取消尚未使用的入口；不打断物理波形，无延迟补刷任务。
/// Cancel unused permission without interrupting a physical waveform; no deferred completion exists.
void display_main_transition_cancel(void);
enum EpdDrawError update_display_from_white(EpdiyHighlevelState* hl);
enum EpdDrawError update_display_from_white_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
);
/// 把前缓冲铺白再 GC16 全刷，物理屏回到白底。
/// Paint the front buffer white and GC16 the panel back to white.
enum EpdDrawError update_display_white(EpdiyHighlevelState* hl);
enum EpdDrawError update_display_full(EpdiyHighlevelState* hl);
/// 三轮受检物理清白后，以完整48相GC16提交现有前缓冲。/ After three checked clears, present the front buffer with complete 48-phase GC16.
enum EpdDrawError update_display_full_clean(EpdiyHighlevelState* hl);
/// 只尝试一轮物理清白，成功才从白底用完整 GL16 出图；失败留待下次恢复。/ Attempt one physical clear before full GL16; defer recovery on failure.
enum EpdDrawError update_display_full_clean_once(EpdiyHighlevelState* hl);
/// 可靠屏史直接用 GC16；屏史未知才单轮清白并以完整 GL16 出图，不在本次重试。
/// Present from valid history with GC16; otherwise clear once and use full GL16, without retrying inline.
enum EpdDrawError update_display_full_clean_once_if_needed(EpdiyHighlevelState* hl);

/// 图片页清除旧光学状态，再驱动完整灰阶。/ Clear the prior optical state and drive the full gray ladder for images.
enum EpdDrawError update_display_image_gray(EpdiyHighlevelState* hl);
/// 阅读开书首帧只做一轮清理，再驱动完整灰阶，减少黑闪。/ Reader entry image frame uses one cleanup cycle before the full gray ladder.
enum EpdDrawError update_display_reader_image_gray(EpdiyHighlevelState* hl);
enum EpdDrawError update_display_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode
);
/// 灰阶图还在屏上时置位：菜单盖上来或离页先刷白，避免从中间灰差分。
/// Set while a gray image is still on panel: wipe to white before the menu or leave so the next update is not a mid-gray differential.
void display_hold_white_exit(bool hold);
bool display_take_white_exit(void);
enum EpdDrawError update_display_area_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area
);
/// 动画定稿只驱动真实差异，不强制把区域内所有 GL16 像素重刷。
/// Animation settle drives real differences only instead of forcing every GL16 pixel in the area.
/// 在指定区域驱动全部像素，用于局部定稿和清残影。/ Drive all pixels within an area for local settling and ghost cleanup.
/// 控件局部反馈暂存后续主页刷新入口，不提前消耗其裁剪、灰阶和底栏保护。/ Local control feedback preserves the pending main crop, gray policy and footer protection.
enum EpdDrawError update_display_click_feedback(EpdiyHighlevelState* hl,EpdRect area);
enum EpdDrawError update_display_area_full_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area
);
enum EpdDrawError update_display_area_diff_with(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area
);
/// 稳定 GL16 局刷可同帧补偿区外已上屏纯黑，不提前提交区外目标。
/// Stable GL16 differentials may reinforce presented outside black in the same scan without publishing pending outside targets.
enum EpdDrawError update_display_area_stable_diff(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode, EpdRect area
);
/// 差分刷新并把脏行/脏列向外扩，让差分跳过的邻像素重新走 LUT，用于擦除细线残影。
/// Differential update with dilated dirty masks so skipped neighbours run the LUT again.
/// 全宽正文翻页：同帧补正文带外新旧都为纯黑的顶底栏像素。/ Full-width body turn: reinforce chrome that stays pure black outside the body.
enum EpdDrawError update_display_area_reader_turn(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode, EpdRect area, bool full_body
);
enum EpdDrawError update_display_area_diff_padded(
    EpdiyHighlevelState* hl, const EpdWaveform* waveform, enum EpdDrawMode mode,
    EpdRect area, int pad_lines, int pad_col_bytes
);
/// 正文与指定栏位一次呈现。false 表示未扫描，可走分步出口；结果有误不得回放局刷。
/// Present body and requested bars together. False means no scan and allows legacy fallback; never replay a failed scan.
bool update_display_reader_joined(EpdiyHighlevelState* hl, EpdRect body, EpdRect top, EpdRect footer,
                                  bool ripple, e0470_turn_dir_t dir, enum EpdDrawError* result);
/// 每页最多六个不重叠的 15% 图框；一次接收前后两页。/ Up to six disjoint 15% frames per page; one scan accepts both pages.
enum { DISPLAY_ART_REGIONS_PER_PAGE = 6 };
/// 同帧完整驱动新旧大图矩形的并集，其余像素只驱动差分。/ Drive the union of old/new large art fully and only changes elsewhere.
enum EpdDrawError update_display_reader_art(EpdiyHighlevelState* hl, const EpdRect *areas, unsigned count);
/// 漫画正文与四周栏位同时输出，正文使用完整 GC16，栏位保持静止像素。
/// Present full GC16 in the comic body and hold stationary chrome pixels in the same scan.
enum EpdDrawError update_display_reader_comic(EpdiyHighlevelState* hl, const EpdWaveform* waveform, EpdRect body);
/// 阅读页可选的真实错相 GL16 翻页，使用面板原厂灰阶表；缺相位时回退现有 GL16，扫描失败重建真实基准。
/// Optional staggered GL16 reader turn using the vendor table; fall back on missing phases and rebuild the baseline after failure.
enum EpdDrawError update_display_water_turn(EpdiyHighlevelState* hl, EpdRect area,
                                             e0470_turn_dir_t dir);
/// 主页内容区局部水波纹切页（复用主页水波纹波形与紧凑条带，不触碰题头和底栏）。
/// Main-page local water ripple for content-band tab switches (reuses main water waveform and compact bands, keeping header/nav untouched).
enum EpdDrawError update_display_main_water_area(EpdiyHighlevelState* hl, EpdRect area,
                                                 e0470_turn_dir_t dir);
/// 动画中间帧使用灰阶波形，但不累计周期清屏计数；动画最终帧走普通刷新出口。
/// Use grayscale for animation strips without advancing periodic cleanup; the final frame uses the normal path.

/// 当前像素时钟。/ Current pixel clock.
int display_pclk_mhz(void);
/// 出现供数不足就退回安全频率并整屏重刷，其它错误码原样忽略。
/// On underrun, drop to the safe clock and full-refresh; other error bits are ignored.
void guard_draw_result(EpdiyHighlevelState* hl, enum EpdDrawError result);

#ifdef __cplusplus
}
#endif
