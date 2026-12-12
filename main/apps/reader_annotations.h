/*
 * 中文：活动书的划线快照、结构坐标、列表和笔记草稿；不切换页面或推屏。
 * English: Active-book highlight snapshot, structural positions, list and note draft; no page routing or presentation.
 */
#pragma once
#include "reader_session.h"
#include "book_highlight_store.h"
#include "ui_keyboard.h"

typedef enum {
    READER_ANNOTATIONS_REDRAW, ///< 原面板重绘 / Keep and repaint the list
    READER_ANNOTATIONS_DISMISS, ///< 点击面板外 / Tapped outside the list
    READER_ANNOTATIONS_MORE, ///< 返回更多 / Return to More
    READER_ANNOTATIONS_LAND, ///< 按值交还书位 / Return a landing by value
    READER_ANNOTATIONS_DELETE_ERROR, ///< 删除后的存储写入失败 / Storage write failed after removing the entry
} reader_annotations_event_t;

typedef struct {
    uint16_t chapter; ///< 兼容章节号 / Compatibility chapter index
    uint32_t byte; ///< 兼容开始字节 / Compatibility start byte
    bool has_position; ///< 有原生位置时优先精确跳转 / Prefer the native position when present
    re_xpointer_t position; ///< 不借用会话或列表 / Copied, with no chapter or list borrow
} reader_annotations_target_t;

typedef enum {
    READER_ANNOTATION_NOTE_MISS, ///< 不请求重绘 / No redraw needed
    READER_ANNOTATION_NOTE_REDRAW, ///< 完整笔记页重绘 / Repaint the editor
    READER_ANNOTATION_NOTE_FIELD, ///< 重绘输入区域 / Repaint the editing field
    READER_ANNOTATION_NOTE_INPUT, ///< 重绘键盘反馈 / Repaint keyboard feedback
    READER_ANNOTATION_NOTE_CANCEL, ///< 退出不保存 / Leave without saving
    READER_ANNOTATION_NOTE_SAVED, ///< 已保存并交还键盘 / Saved and released keyboard
} reader_annotation_note_event_t;

/// 判断书籍是否支持 TF 划线。/ Check whether the book supports TF-backed highlights.
bool reader_annotations_available(const reader_session_t *session);
/// 释放快照和列表交互状态；此后不得使用先前的借用。/ Invalidate borrows and release the snapshot and list state.
void reader_annotations_clear(void);
/// 只在事件路径读卡；会话只在调用期间借用。/ Load storage in an event, borrowing the session for this call only.
void reader_annotations_load(const reader_session_t *session);
/// 借用当前快照用于同步绘制；未载入返回空。/ Borrow for synchronous paint, or return NULL if not loaded.
const book_highlights_t *reader_annotations_view(void);
/// 用实际引文迁移该章中可验证的旧划线；不可在绘制时调用。/ Upgrade verified old highlights in this chapter using their quotes; never call while painting.
void reader_annotations_upgrade(const reader_session_t *session);
/// 按当前布局投影旧或结构字节，失败时不可见。/ Project legacy or structural ranges for the active layout; failed projection is invisible.
void reader_annotations_project(const reader_session_t *session,const book_highlight_entry_t *entry,uint32_t *start,uint32_t *end);
/// 查询命中的划线及其可见范围；零表示无命中。/ Look up a visible hit and range; zero means none.
uint32_t reader_annotations_hit(const reader_session_t *session,uint16_t chapter,uint32_t byte,uint32_t *start,uint32_t *end);
/// 只读查询，不持有笔记字符串。/ Read note presence without borrowing its string.
bool reader_annotations_has_note(uint32_t id);
/// 查询当前布局中的划线范围。/ Read a highlight's range in the active layout.
bool reader_annotations_range(const reader_session_t *session,uint32_t id,uint32_t *start,uint32_t *end);
/// 写入新划线或修改端点；保留已准备的快照与文件格式。/ Save a new highlight or update its endpoints using the existing snapshot and file format.
bool reader_annotations_change(const reader_session_t *session,uint32_t id,uint32_t start,uint32_t end,uint32_t *saved);
/// 删除并保存，仅存储失败时返回 true。/ Remove and save, returning true only on a storage write failure.
bool reader_annotations_remove_failed(uint32_t id);
/// 打开时回到首屏和非编辑态；返回先退出编辑。/ Open the first page out of edit mode; Back first leaves edit mode.
void reader_annotations_list_reset(void);
bool reader_annotations_list_back(void);
/// 列表按原几何处理滚动、删除、跳转；不会绘制或加载章节。/ Handle paging, deletion and landing with the existing list geometry, without painting or loading chapters.
reader_annotations_event_t reader_annotations_list_tap(int x,int y,reader_annotations_target_t *target);
/// 只读绘制列表内容，调用方保留弹层外框和返回键。/ Paint list content read-only; the caller owns the panel shell and Back.
void reader_annotations_list_paint(uint8_t *fb,const reader_session_t *session,void (*fit)(char *,int,int));
/// 切换页面前按值复制草稿；只有成功切到笔记页才调用 begin。/ Copy a draft before switching views; begin only after the editor opens.
bool reader_annotations_note_stage(uint32_t id);
void reader_annotations_note_begin(void);
/// 绘制笔记页或获取一次输入局刷范围；调用方执行推屏。/ Paint the editor or return an input update rectangle; the caller presents it.
void reader_annotations_note_paint(uint8_t *fb);
ui_keyboard_update_t reader_annotations_note_update(uint8_t *fb,bool force_field);
/// 修改草稿、提交或返回，不切换页面。/ Edit, save or cancel the draft without changing views.
reader_annotation_note_event_t reader_annotations_note_tap(int x,int y,int64_t now_ms);
