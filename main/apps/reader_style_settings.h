/*
 * 中文：题头与页眉页脚面板的滚动、选择与设置事务；页面负责版心、画屏及锁。
 * English: Heading and chrome sheet input, scrolling and settings transactions; the caller owns body geometry, locking and presentation.
 */
#pragma once
#include "reader_controls_ui.h"
#include "reader_reflow.h"
#include "ui_gesture.h"

typedef struct {
    int heights[2]; ///< 当前页眉和页脚的高度 / Active header and footer heights
    bool visible[2],progress; ///< 当前显隐与进度线 / Active visibility and progress line
} reader_style_chrome_geometry_t;

typedef enum {
    READER_STYLE_MISS, ///< 空白或越界 / Inert gap or out of range
    READER_STYLE_REDRAW, ///< 留在当前面板并绘制 / Remain on the current sheet and repaint
    READER_STYLE_PICK, ///< 打开内容选择器 / Open the item picker
    READER_STYLE_SAVED, ///< 已保存内容项，回主面板 / Item saved; go back to the main sheet
    READER_STYLE_TRIAL, ///< 需要应用布局事务 / Apply a layout transaction
} reader_style_chrome_event_t;

typedef struct {
    reader_style_chrome_geometry_t *geometry; ///< 有绘制锁时允许临时修改，失败恢复 / Staged under draw lock, restored on failure
    reader_position_t *position; ///< 成功后才改变页 / Page is committed only on success
    size_t offset; ///< 旧页的 UTF-8 书位 / UTF-8 anchor on the original page
    bool (*build)(size_t offset,size_t *page); ///< 重新布局并选中目标页；NULL 表示只恢复布局 / Reflow and resolve page; NULL restores layout only
} reader_style_chrome_trial_t;

/// 进入页眉页脚面板时清理临时滚动和错误。/ Reset local scroll and errors when opening chrome settings.
void reader_style_chrome_begin(void);
/// 内容选择器题签；不读书源。/ Current item picker title, without reading the book.
const char *reader_style_chrome_picker_title(void);
/// 绘制主面板快照或内容选择器。/ Paint the main snapshot or the item picker.
void reader_style_chrome_paint(uint8_t *fb,bool picker,const reader_style_chrome_geometry_t *geometry);
/// 处理一次命中，只有选择内容项会直接保存；布局变更按值交还。/ Handle a hit; item choices save directly, geometry changes return an intent.
reader_style_chrome_event_t reader_style_chrome_tap(bool picker,int x,int y,const reader_style_chrome_geometry_t *geometry,
                                                    reader_controls_chrome_action_t *intent);
/// 持绘制锁应用几何和设置；失败恢复前值。/ Apply geometry and settings under the draw lock, restoring old geometry on failure.
reader_reflow_trial_result_t reader_style_chrome_apply_locked(const reader_controls_chrome_action_t *intent,
                                                             const reader_style_chrome_trial_t *trial,bool *needs_layout);
/// 清除拖动闩；移动内容仅返回局刷区域，不推屏。/ Reset drag latches; scrolling returns a dirty band without presenting it.
void reader_style_chrome_release(void);
bool reader_style_chrome_scroll(bool picker,const ui_gesture_event_t *event,EpdRect *dirty);

/// 每次打开题头样式面板都回首屏；单独释放手势不改页。/ Reset heading settings on entry; releasing a drag preserves the page.
void reader_style_heading_begin(void);
void reader_style_heading_release(void);
bool reader_style_heading_scroll(const ui_gesture_event_t *event,EpdRect *dirty);
/// 用已准备的章名、状态和真实题头绘制。/ Paint prepared chapter details using the real heading artwork.
void reader_style_heading_paint(uint8_t *fb,const reader_controls_heading_t *view);
/// 文字大小和样式分别是单字段意图；调用方执行锚定重排。/ A tap changes size or style; the caller runs anchored reflow.
typedef enum {
    READER_STYLE_HEADING_MISS, ///< 留白 / Inert gap
    READER_STYLE_HEADING_SIZE, ///< 字号意图 / Size intent
    READER_STYLE_HEADING_THEME, ///< 样式意图 / Theme intent
} reader_style_heading_action_t;
reader_style_heading_action_t reader_style_heading_tap(int x,int y,uint8_t *value);
