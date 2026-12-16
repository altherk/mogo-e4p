/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 产品页面的统一接口。每个页面是一个 app_desc_t，放在 main/apps/ 下自己的文件里，
 * 绘制、命中、轮询和页内状态都封在那一个文件中；app_loop.c 只按这套回调调度，
 * 加一个页面不必再改主循环。
 *
 * Shared page contract. Each page is an app_desc_t in its own main/apps/ file.
 * Draw, hit-test, poll and page state stay there. app_loop.c only dispatches
 * these callbacks; adding a page does not touch the loop.
 *
 * 冻结：手势回调替代旧触摸回调；三键接管页须保留强刷与菜单出口。
 * Frozen: Gesture callbacks replace legacy touch callbacks. Pages owning keys
 * must retain full refresh and menu exits.
 * 冻结：返回恢复最近切页来源，菜单来源保留菜单位置。
 * Frozen: Return restores the latest page origin, preserving its menu position.
 * 冻结修订：侧滑与可选「返回」键共用退层语义，不是历史返回；为逐层退出，先退当前画面，纯正文回首页，四个根页不动。
 * Frozen revision: edge swipes and mapped Back unwind the visible layer, not key history; the bare reader exits to Home and roots stay put.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_touch.h"
#include "esp_err.h"
#include "../display/display_types.h"
#include "app_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 回调返回值告诉主循环该怎么把 framebuffer 推上屏。
/// / What the loop should do with the framebuffer.
typedef enum {
    /// 什么都没变，不刷屏。/ Nothing changed.
    APP_REDRAW_NONE = 0,
    /// 只有 area_hint() 那块变了，使用 APP_DYNAMIC_REFRESH_MODE。回调必须自己先画好 fb。
    /// / Push area_hint() with APP_DYNAMIC_REFRESH_MODE. Caller paints fb first.
    APP_REDRAW_AREA,
    /// 由主循环调 render() 重画整页，使用 APP_PAGE_REFRESH_MODE。
    /// / Loop calls render() and presents with APP_PAGE_REFRESH_MODE.
    APP_REDRAW_PAGE,
    /// 同上；APP_PAGE_FORCE_FULL 置 1 时升为整屏 GC16，否则仍走 APP_PAGE_REFRESH_MODE。
    /// / Same; full-screen GC16 when APP_PAGE_FORCE_FULL is 1.
    APP_REDRAW_FULL,
    /// 回调自己已经刷完屏了（自检、刷新测试这类要分步显示进度的页）。
    /// / Page already presented (self-test, refresh bench, …).
    APP_REDRAW_DONE,
} app_redraw_t;

/// 退层是否成功与如何显示结果无关。/ Navigation acceptance is independent of repainting.
typedef struct {
    app_redraw_t redraw; ///< 页面或错误提示所需刷新 / Refresh required by the page or error notice
    bool accepted;       ///< 已退一层或已请求离页 / Unwound one layer or requested departure
} app_back_result_t;

typedef enum {
    APP_HORIZONTAL_DEFAULT, ///< 普通区域；仅根页切主界面 / Ordinary area; cycle only on roots
    APP_HORIZONTAL_LOCAL,   ///< 当前控件独占 / Local control owns horizontal movement
    APP_HORIZONTAL_TABS,    ///< 当前同级标签 / Visible sibling tabs
    APP_HORIZONTAL_BLOCK,   ///< 吞掉横滑，不向外传递 / Consume without navigation
} app_horizontal_zone_t;

typedef struct app_desc_s app_desc_t;
typedef struct ui_gesture_event_s ui_gesture_event_t;

/// 同步读取快照，保留读取错误与载荷；context 由装配方持有，不转移所有权。
/// Read synchronously, retaining errors and payloads; the assembler owns context throughout the call.
typedef esp_err_t (*app_touch_read_t)(void *context, app_touch_t *touch);

struct sc7a20h_dev_t;

typedef struct {
    /// 显示服务借用状态，生命周期由启动装配与显示层管理。/ Borrowed display state; boot assembly and display services manage its lifetime.
    display_state_t* hl;
    uint8_t* fb;
    /// 慢速加载时同步轮询导航；缺省表示没有触摸设备。
    /// Synchronous navigation polling during long loads; absent when no touch device is bound.
    app_touch_read_t read_touch;
    /// 非阻塞查询是否有待处理输入（触摸队列或实体键），供空闲预热即时让路；可为空。
    /// Non-blocking check for pending touch/key input so idle warmup yields immediately; may be NULL.
    bool (*input_pending)(void);
    /// 输入适配器借用的设备上下文，页面不得释放。/ Borrowed input context; pages must not free it.
    void *touch_context;
    int64_t now_ms;
    /// 主循环给页面轮询的最近输入时刻。/ Latest input timestamp supplied to page polling.
    int64_t last_input_ms;
    /// 去抖后的触摸快照：空槽已清零，抬手后保留最后一次坐标。
    /// / Debounced touch: empty slots cleared; last coords kept after lift.
    const app_touch_t* touch;
    /// 借用的加速度计句柄，主循环装配填入；为空表示板上无传感器。
    /// / Borrowed accelerometer handle filled by the loop; NULL when the board has none.
    struct sc7a20h_dev_t* acc;
    /// 本轮是不是按下沿 / 抬起沿，触摸页的跟随节流要用。
    /// / Press/release edge this tick. Touch tracking uses this to throttle.
    bool pressed;
    bool released;
    /// 分页页（字体列表）当前停在第几页，由 KEY1 和页内按钮共同改。
    /// / Leaf page index (font list). KEY1 and in-page buttons both change it.
    int leaf;
    /// 本轮已经被别的分支处理掉了，页内的跟随逻辑要跳过这一轮。
    /// / Another branch already handled this tick; skip in-page tracking.
    bool consumed;
    /// 页面识别到输入时置位，主循环消费后清除，避免晃动翻页被当成空闲。
    /// Set for recognized input; the loop consumes and clears it so shake turns reset idle time.
    bool user_activity;
    /// 页面想跳到别的页时填这里，主循环会在本轮末尾切过去。
    /// / Request a page switch; the loop applies it at the end of the tick.
    const struct app_desc_s* request_app;
    /// 本轮末打开菜单；切页请求优先。/ Open the menu at tick end; page requests take priority.
    bool request_menu;
    /// 返回最近切页来源；菜单来源直接恢复菜单，无历史打开当前所属菜单；优先于其它请求。
    /// Return to the latest page origin and its menu; no history opens the current menu leaf. Overrides other requests.
    bool request_return;
} app_ctx_t;

struct app_desc_s {
    /// 菜单里显示的标题与副标题。/ Menu title and subtitle.
    const char* title;
    const char* detail;
    /// true = 这一页会长时间独占 PMU，主循环的锁屏按键轮询要让路（设备功能自检）。
    /// / true = page owns the PMU; lock-key poll yields (device self-test).
    bool holds_pmu;
    /// true = 进页走 APP_REDRAW_FULL（均衡配置下整屏 GC16）。内容和上一页差别大的页面用，避免差分刷留边。
    /// / true = enter with APP_REDRAW_FULL so a differential update does not leave a seam.
    bool enter_full;
    /// 菜单关闭时接管三键，页面必须提供强刷和菜单入口。
    /// Own all three keys outside the menu; provide full refresh and menu exits.
    bool owns_keys;
    /// 中键短按在抬起时执行，便于长按触发不同动作。/ Fire middle-key short action on release so a hold can differ.
    bool defer_middle_short;
    /// 可选：按当前页面决定右下角菜单把手是否响应。/ Decide whether the bottom-right menu handle is active.
    bool (*menu_handle_enabled)(app_ctx_t* ctx);
    /// 页内弹窗独占页面输入时暂停快捷栏与全局键，不影响电源键。/ A page modal suppresses quick settings and global keys, not the power key.
    bool (*modal_input_owned)(app_ctx_t* ctx);
    /// 可选：当前确实显示主页面，允许本地测试优化底栏切页；阅读/子页面返回 false。
    /// Optional: true only for a main-tab view eligible for local transition testing; reader/subviews return false.
    bool (*main_page_visible)(app_ctx_t* ctx);
    /// 可选：归一时是否保护当前阅读背景灰阶；全局背景设置不能代替当前画面判断。
    /// 快捷栏收起整屏归一与阅读呈现共用此属性。
    /// Optional: protect current reading-background grays during normalization, based on the visible frame.
    /// Whole-screen quick-layer close normalization and reader presentation share this property.
    bool (*normalize_hold_gray)(app_ctx_t* ctx);
    /// 可选：当前阅读画面能否使用方向控制、自动状态及切换动作。/ Optional: reader orientation availability, automatic state and toggle.
    bool (*rotation_available)(app_ctx_t* ctx);
    bool (*rotation_enabled)(app_ctx_t* ctx);
    void (*on_rotation_toggle)(app_ctx_t* ctx);
    /// 系统菜单/电源弹层绘制前准备竖屏底页；返回 true 时底页已改变，需要整页推屏。
    /// Prepare a portrait underlay before system menu/power overlays; true means the underlay changed and needs a whole-page push.
    bool (*on_system_overlay)(app_ctx_t* ctx);
    /// 进页/离页。on_enter 里做上电、唤醒传感器、拉一次数据这类副作用。
    /// / Enter/exit. on_enter powers up, wakes sensors, takes a first sample.
    void (*on_enter)(app_ctx_t* ctx);
    void (*on_exit)(app_ctx_t* ctx);
    /// TF 挂载失效：停止并等待后台任务、关闭文件；主循环随后回退字体并重绘，菜单打开时也通知。
    /// On TF mount loss, join background work and close files before font fallback/redraw; also called behind menus.
    void (*on_media_lost)(app_ctx_t* ctx);
    /// TF 首次挂载或显式重新挂载后，页面按需更新目录与封面缓存。
    /// Refresh page-owned listings or cover caches after a first or explicit TF mount.
    void (*on_media_ready)(app_ctx_t* ctx);
    /// 字体重试已换槽且预绘已作废；在首次推屏前更新页面布局，不推屏。
    /// Font retry committed a face and invalidated prefetch; update layout before the first push without presenting here.
    void (*on_font_changed)(app_ctx_t* ctx);
    /// 锁屏前轻量收尾（取消弹层/预绘/方向与内存统计）；不含慢速持久写盘时由 on_lock_persist 延后至推屏后、进睡前提交。
    /// Lightweight pre-lock preparation (cancel overlays/prefetch/orientation and capture stats); slow durable writes move to on_lock_persist after presentation and before sleep.
    void (*on_before_lock)(app_ctx_t* ctx);
    /// 可选：锁屏出图完成并断电后、进入浅睡/密码/关机前提交页面持久化状态。
    /// Optional: commit durable page state after lock presentation/panel power-off and before sleep, PIN or power-off.
    void (*on_lock_persist)(app_ctx_t* ctx);
    /// 可选：消费电源键短按；NONE 交还给系统锁屏策略，DONE 表示已消费但无需刷新。
    /// Optional: consume a short power press; NONE defers to the system lock policy, DONE consumes without redraw.
    app_redraw_t (*on_power_short)(app_ctx_t* ctx);
    /// 可选：处理按键手动全刷；返回 NONE 可由页面稍后提交，不影响进页或系统恢复推屏。
    /// Optional: handle a key-requested full refresh; NONE lets the page defer it without changing entry or system recovery draws.
    app_redraw_t (*on_manual_refresh)(app_ctx_t* ctx);
    /// 快捷栏收起后处理全刷；返回 NONE 则保留通用全刷。/ Handle full refresh after the quick layer closes; NONE keeps the generic full refresh.
    app_redraw_t (*on_quick_full_refresh)(app_ctx_t* ctx);
    /// 纯绘制，不做 I2C 写、蜂鸣这类副作用，整屏强刷才能安全复用它。
    /// / Paint only. No I2C writes or buzzer. KEY2 full redraw reuses this.
    void (*render)(app_ctx_t* ctx, uint8_t* fb);
    /// 自定义推屏。返回 true 表示页面已经刷过。
    /// / Custom present. Return true if the page updated the display.
    bool (*present)(app_ctx_t* ctx, app_redraw_t redraw);
    /// 可选：启用本次接触的长按拖动释放事件。/ Enable long-drag release events for a new contact.
    bool (*gesture_long_drag)(app_ctx_t* ctx);
    /// 可选纯查询：按单指起点捕获连续横拖，优先于侧滑返回。/ Capture a continuous drag at a single-finger origin before edge Back.
    bool (*gesture_capture_drag)(const app_ctx_t* ctx, int x, int y);
    /// 可选纯查询：仅为起点命中的列表提前确认纵拖；零沿用默认。/ Opt in to earlier vertical drag at the contact origin; zero keeps the default.
    uint16_t (*gesture_vertical_slop)(const app_ctx_t* ctx, int x, int y);
    /// 可选纯查询：仅放宽短点按容差，按下时取值，零沿用默认。/ Extend short-tap slop at press only; zero keeps the default.
    uint16_t (*gesture_short_tap_slop)(const app_ctx_t* ctx);
    /// 可选纯查询：顶部快捷栏尚未展开时，允许页内手势识别短点按；下拉仍由快捷栏接管。
    /// Optional pure query: share a short top-edge tap with the page gesture recognizer, never a pull-down.
    bool (*share_top_edge_tap)(const app_ctx_t* ctx);
    /// 可选：屏蔽屏幕触摸，底部三键继续分发；主循环在摄取每帧前查询。
    /// Optional: suppress screen touch while retaining panel keys; queried before ingesting each frame.
    bool (*screen_touch_disabled)(app_ctx_t* ctx);
    /// 按下时纯查询局部横滑归属；不能用整页遮盖根页导航。/ Pure origin hit test; never shadow root navigation with a whole-screen control.
    app_horizontal_zone_t (*horizontal_zone)(app_ctx_t *ctx, int x, int y);
    /// 相邻标签（+1 下一项），到头停留。/ Adjacent tab (+1 for next); stop at endpoints.
    app_redraw_t (*step_tab)(app_ctx_t *ctx, int delta);
    /// 只退当前最上层；根页和不可取消状态无动作。/ Unwind one visible layer; roots and protected states do nothing.
    app_back_result_t (*edge_back)(app_ctx_t *ctx);
    /// 边缘按下待判定时仅取消自动操作，不触发页面控件。/ Cancel automatic actions on deferred press without activating controls.
    void (*on_deferred_press)(void);
    /// 设置后独占触摸派发，替代 on_touch。/ Exclusive gesture dispatch replaces on_touch.
    app_redraw_t (*on_gesture)(app_ctx_t* ctx, const ui_gesture_event_t* event);
    app_redraw_t (*on_touch)(app_ctx_t* ctx, const app_touch_t* touch);
    /// 默认只收 UI_KEY_1；owns_keys 页面在菜单外接收三键。
    /// / Only KEY1 normally; owns_keys pages receive all three keys outside the menu.
    app_redraw_t (*on_key)(app_ctx_t* ctx, int key);
    /// 可选主页面短按覆盖；返回true表示已消费，边界也不能误切主页面。
    /// Optional main-page short-key override; true consumes the input, including paging boundaries.
    bool (*on_main_key)(app_ctx_t* ctx,int key,app_redraw_t *redraw);
    /// 可选：owns_keys 页面同键持续按住500ms触发一次；defer_middle_short 时中键短按只在抬起执行。
    /// Optional: fire after a 500ms hold; with defer_middle_short, the middle short action runs only on release.
    app_redraw_t (*on_key_long)(app_ctx_t* ctx, int key);
    /// 每轮都调，页面自己判断到不到刷新间隔。
    /// / Called every tick; the page decides if its interval has elapsed.
    app_redraw_t (*on_tick)(app_ctx_t* ctx);
    /// APP_REDRAW_AREA 要刷的区域。/ Area for APP_REDRAW_AREA.
    display_rect_t (*area_hint)(app_ctx_t* ctx);
    /// 同一份实现挂多个 app 时用来区分（加速度计的读数页与诊断页共享绘制代码）。
    /// / Distinguishes views that share one implementation (IMU live vs lab).
    void* user;
};

// 锁屏：浅睡按键或拿起回原页；软睡 EN=0，再短按开机；关机 EN=0，长按开机。
// Lock: light-sleep key or pickup returns to the page; soft sleep drops EN
// and a short press powers on; power-off drops EN and needs a long press.
#define APP_LOCK_POLL_MS 200
#define APP_LOCK_IGNORE_BOOT_MS 2000
#define APP_LOCK_IGNORE_SELFTEST_MS 2000

/// 按 redraw 把 framebuffer 推上屏，顺带做 pclk 欠载兜底。APP_REDRAW_DONE 直接返回。
/// / Present fb for redraw, with a pclk-underrun fallback. APP_REDRAW_DONE returns.
void app_present(app_ctx_t* ctx, const app_desc_t* app, app_redraw_t redraw);
/// 之后 ms 毫秒内忽略电源键短按，避免开机或自检的残留事件立刻把屏锁掉。
/// / Ignore short power-key presses for ms so boot/self-test leftovers do not lock.
void app_lock_ignore_for(int64_t ms);

#ifdef __cplusplus
}
#endif

/// Yield a long main-page load when another bottom tab is pressed. No display or lifecycle calls.
bool app_poll_main_navigation(app_ctx_t *ctx);
/// 首页等其他主页的慢加载指定当前标签，保留接触锁存。/ Other main-page loads supply their current tab, retaining contact latching.
bool app_poll_main_navigation_from(app_ctx_t *ctx, unsigned current_tab);
