/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读设置面板的绘制和命中几何，不写设置、不触发重排。
 * English: Paint and hit geometry for reader controls, without setting changes or reflow.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "epdiy.h"
#include "settings.h"

// 用户 2026-11-08 修订：取消底部返回按钮后，面板仍占三分之二屏，内容按 230 一槽整槽滚动；视口正好三槽，卡片永远整张可见，
// 不需要给 ui_kit 加裁剪。槽 0 是说明与字号行，槽 1..6 是原书与五张装饰卡。
// User revision 2026-11-08: without a footer button the sheet keeps two thirds of the screen and scrolls in 230 px slots; the
// viewport is exactly three slots, so every card stays whole and ui_kit needs no clipping. Slot 0
// holds the note and size row, slots 1..6 the original and five decorative cards.
#define TITLE_STYLE_SHEET_TOP 405
#define TITLE_STYLE_VIEW_TOP 501
#define TITLE_STYLE_VIEW_BOTTOM 1191
#define TITLE_STYLE_VIEW_HEIGHT 690
#define TITLE_STYLE_VIEW_SLOTS 3
#define TITLE_STYLE_CARD_PITCH 230
#define TITLE_STYLE_CARD_HEIGHT 222
#define TITLE_STYLE_WINDOW_TOP 38
#define TITLE_STYLE_WINDOW_HEIGHT 176
// 预览窗贴的是题头块本身：块在带内居中，窗口偏移就是带高与块高之差的一半。
// The preview window holds the heading block itself: the block is centred in the band, so the
// window's offset is half the difference between the band and the block.
#define TITLE_STYLE_BAND_WINDOW_TOP 59
typedef struct {
    int scroll,selected,size;
    bool book_has_headings,vertical;
    const char *title,*label;
} reader_controls_heading_t;

/// 已本地化档位名称。/ Localized style name.
const char *reader_title_style_name(int style);
/// 同一几何用于绘制与命中；scroll 始终按槽高递增。/ Shared draw/hit geometry; scroll moves by whole slots.
EpdRect reader_controls_heading_card_rect(int scroll,int index);
EpdRect reader_controls_heading_size_rect(int scroll,int index);
/// 绘制面板内容，外壳由阅读页显示。/ Paint the panel contents; the reading page owns its sheet shell.
void reader_controls_heading_paint(uint8_t *fb,const reader_controls_heading_t *panel);

#define BOOK_TOOL_COUNT 5
/// 悬浮跳章栏中间区的章内进度快照，不访问书源或排版。/ Intra-chapter progress snapshot for the floating chapter bar center, without accessing book state.
typedef struct {
    bool active;        ///< 是否显示章内进度与可点击提示 / Enable intra-chapter progress cue in center area
    bool sliced;        ///< true：超长切片章按百分比显示；false：按章内页号 / Percentage mode for sliced chapters vs exact pages
    unsigned current;   ///< 普通章 1..total 页号；切片章 0..100 百分比 / 1-based page or 0..100 percent
    unsigned total;     ///< 普通章总页数（>1）；切片章 100 / Total pages (>1) or 100 for sliced
} reader_controls_chapter_progress_t;

/// 展开后的章内进度条快照（纯绘制，不改页面状态）。/ Expanded intra-chapter scrubber snapshot (paint-only, no state mutation).
typedef struct {
    bool sliced;        ///< true：按章内百分比 0..100；false：按章内页号 1..total / Percentage vs exact page mode
    bool dragging;      ///< 连续拖动预览态（提示松手跳转并微调滑块） / Active drag preview state
    bool can_undo;      ///< 当前是否已跳离进入进度条时的原页 / Whether current value differs from entry origin
    unsigned value;     ///< 当前显示或拖动预览值 / Displayed or drag-preview value
    unsigned total;     ///< 普通章总页数（>=2）；切片章 100 / Total pages (>=2) or 100
    unsigned origin;    ///< 进入进度条时的原页号或原百分比 / Entry origin page or percent
} reader_controls_chapter_scrubber_t;

/// 章内进度条命中区域。/ Hit regions of the expanded intra-chapter scrubber card.
typedef enum {
    READER_SCRUBBER_HIT_NONE,   ///< 卡片外 / Outside the card
    READER_SCRUBBER_HIT_BACK,   ///< 返回默认跳章栏 / Collapse back to chapter-jump bar
    READER_SCRUBBER_HIT_UNDO,   ///< 回到进入时的原页 / Return to entry origin
    READER_SCRUBBER_HIT_MINUS,  ///< 向前微调 1 页或 1% / Step back 1 page or 1%
    READER_SCRUBBER_HIT_PLUS,   ///< 向后微调 1 页或 1% / Step forward 1 page or 1%
    READER_SCRUBBER_HIT_TRACK,  ///< 滑杆轨道（支持点按与拖动） / Slider track (tap and drag)
    READER_SCRUBBER_HIT_BODY,   ///< 卡片内部空白区（不关闭工具栏） / Inert card interior
} reader_controls_scrubber_hit_t;

/// 工具和章跳转所需数据由页面快照提供，控件不访问书源。/ Paint toolbar and chapter controls from a page snapshot, never the book source.
void reader_controls_chapter_bar_title(uint8_t *fb,EpdRect box,int max_px,const char *title);
void reader_controls_chapter_bar_paint(uint8_t *fb,EpdRect bar,EpdRect previous,EpdRect next,
                                       const char *title,bool can_previous,bool can_next);
void reader_controls_chapter_bar_progress_paint(uint8_t *fb,EpdRect bar,EpdRect previous,EpdRect next,
                                                const char *title,bool can_previous,bool can_next,
                                                const reader_controls_chapter_progress_t *progress);
EpdRect reader_controls_chapter_scrubber_track_rect(EpdRect bar);
EpdRect reader_controls_chapter_scrubber_control_rect(EpdRect bar,reader_controls_scrubber_hit_t kind);
reader_controls_scrubber_hit_t reader_controls_chapter_scrubber_hit(EpdRect bar,int x,int y);
unsigned reader_controls_chapter_scrubber_value_at(EpdRect bar,int x,bool sliced,unsigned total);
void reader_controls_chapter_scrubber_paint(uint8_t *fb,EpdRect bar,
                                            const reader_controls_chapter_scrubber_t *scrubber);
void reader_controls_toolbar_paint(uint8_t *fb,EpdRect band,const EpdRect tools[BOOK_TOOL_COUNT],bool marked);

// 显隐与高度共用一行，六槽、两条信息栏、进度条和恢复默认一屏可见。
// Visibility and height share each bar's row, keeping all six slots, both bars, progress and reset visible.
#define CHROME_SETTINGS_TOP (UI_LOCK_HEIGHT / 3)
#define CHROME_ROW_TOP (CHROME_SETTINGS_TOP + 104)
#define CHROME_ROW_HEIGHT 60
#define CHROME_ROW_GAP 4
#define CHROME_ROW_PITCH (CHROME_ROW_HEIGHT + CHROME_ROW_GAP)
#define CHROME_ROW_VISIBLE 10
#define CHROME_ROW_VIEW_HEIGHT (CHROME_ROW_VISIBLE * CHROME_ROW_HEIGHT + (CHROME_ROW_VISIBLE - 1) * CHROME_ROW_GAP)
#define CHROME_PROGRESS_ROW 8
#define CHROME_ROW_COUNT 10
#define CHROME_ROW_MAX_SCROLL ((CHROME_ROW_COUNT - CHROME_ROW_VISIBLE) * CHROME_ROW_PITCH)
#define CHROME_PICK_TOP 390
#define CHROME_PICK_PITCH 86
#define CHROME_PICK_HEIGHT 78
#define CHROME_PICK_VISIBLE 9
#define CHROME_PICK_VIEW_HEIGHT ((CHROME_PICK_VISIBLE - 1) * CHROME_PICK_PITCH + CHROME_PICK_HEIGHT)
#define READER_CHROME_ITEM_ROWS 11
#define CHROME_PICK_MAX_SCROLL ((READER_CHROME_ITEM_ROWS - CHROME_PICK_VISIBLE) * CHROME_PICK_PITCH)

typedef struct {
    app_reader_slot_item_t item[2][3];
    int height[2];
    bool visible[2],progress;
    const char *error;
} reader_controls_chrome_t;

typedef enum {
    READER_CHROME_ACTION_NONE, READER_CHROME_ACTION_PICK_SLOT, READER_CHROME_ACTION_SELECT_ITEM,
    READER_CHROME_ACTION_PROGRESS, READER_CHROME_ACTION_VISIBILITY, READER_CHROME_ACTION_HEIGHT,
    READER_CHROME_ACTION_RESET,
} reader_controls_chrome_kind_t;
typedef struct {
    reader_controls_chrome_kind_t kind;
    unsigned bar,slot;
    int delta;
    app_reader_slot_item_t item;
} reader_controls_chrome_action_t;

/// 绘制和命中共用整行几何；越界与半张卡均不命中。
/// Paint and hit testing share full-row geometry; offscreen and partial cards never match.
EpdRect reader_controls_chrome_row_rect(int scroll,int row);
EpdRect reader_controls_chrome_pick_rect(int scroll,int index);
reader_controls_chrome_action_t reader_controls_chrome_hit(bool picker,int scroll,int x,int y);
/// 只根据传入快照绘制，不读写设置或排版。/ Paint the supplied snapshot without reading or writing settings or reflowing.
void reader_controls_chrome_paint(uint8_t *fb,const reader_controls_chrome_t *values,int scroll);
const char *reader_controls_chrome_pick_title(unsigned bar,unsigned slot);
void reader_controls_chrome_pick_paint(uint8_t *fb,app_reader_slot_item_t selected,const char *error,int scroll);

#define READER_KEY_SETTINGS_TOP 300
#define READER_KEY_TABS 4u
#define READER_KEY_ROW_COUNT 5

typedef struct {
    unsigned tab;
    app_reader_key_action_t binding[APP_KEY_GESTURES];
    bool volume,reverse;
} reader_controls_keys_t;
typedef enum {
    READER_KEY_MISS, READER_KEY_TAB, READER_KEY_EDIT, READER_KEY_SELECT, READER_KEY_VOLUME, READER_KEY_REVERSE,
} reader_controls_key_kind_t;
typedef struct {
    reader_controls_key_kind_t kind;
    int value; ///< 选项卡、手势或按键动作编号，按 kind 解释 / Tab, gesture, or binding action according to kind
} reader_controls_key_action_t;
/// 按键面板绘制和命中；不写入绑定、音量设置或页面状态。/ Paint and hit key sheets without saving bindings, volume settings, or page state.
unsigned reader_controls_key_slot(unsigned tab);
const char *reader_controls_key_label(app_reader_key_action_t action);
int reader_controls_key_picker_top(unsigned tab);
void reader_controls_key_title(char *out,size_t cap,unsigned tab,app_key_gesture_t gesture);
void reader_controls_keys_paint(uint8_t *fb,const reader_controls_keys_t *keys);
void reader_controls_key_picker_paint(uint8_t *fb,unsigned tab,app_reader_key_action_t current,const char *error);
reader_controls_key_action_t reader_controls_key_hit(bool picker,unsigned tab,int x,int y);
