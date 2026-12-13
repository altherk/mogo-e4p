/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：墨水屏布局产物、命中与纯指令重放；无 UI、字库、解码器或设备依赖。
 * English: E-paper layout output, hit testing and pure replay; no UI, font, decoder, or device dependencies.
 */
#pragma once
#include "re_css.h"
#include "re_xpointer.h"

#define RE_PAINT_EDGE_MAX 4096u
#define RE_PAINT_COMMAND_LIMIT 16384u
#define RE_PAINT_HIT_LIMIT 2048u
#define RE_PAINT_MIN_TOUCH 96
#define RE_PAINT_TOUCH_PAD 24

typedef struct { int16_t x, y, w, h; } re_rect_t;
typedef enum {
    RE_PAINT_TEXT_RUN, RE_PAINT_INLINE_IMG, RE_PAINT_BLOCK_IMG, RE_PAINT_RECT_FILL,
    RE_PAINT_LINE_RULE, RE_PAINT_RUBY, RE_PAINT_DECORATED_HEADING, RE_PAINT_LIST_MARKER,
    RE_PAINT_READING_GUIDE ///< 用户指南占位，offset/length 为轴向文本区间起止 / Optional guide; offset/length hold text span edges
} re_paint_kind_t;
enum { RE_PAINT_GENERATED_HYPHEN = 1, RE_PAINT_ROTATE_CW = 2, RE_PAINT_NOTE_FALLBACK = 4, RE_PAINT_CONTINUATION = 8,
       RE_PAINT_COLLAPSED_SPACE = 16, RE_PAINT_TAB = 32, RE_PAINT_VERTICAL = 64,
       RE_PAINT_CLASSIC_HEADING = 128 }; ///< 经典横排题头：文字 aux 为字号，pattern 标记章号 / Classic heading: text aux is size, pattern marks the label

typedef struct {
    re_rect_t box; ///< 页坐标；文本框含行内视觉范围 / Page coordinates including inline visual extents
    uint32_t node, offset, length; ///< DOM 节点与 UTF-8 字节切片 / Borrowed DOM node and UTF-8 byte slice
    int16_t baseline; ///< 像素基线；竖排由指令标志解释 / Pixel baseline, interpreted with vertical flags
    uint16_t aux; ///< 主题、列表编号；普通横排缩格为左裁白量加一 / Theme, ordinal, or left trim + 1 for a compressed horizontal cell
    uint8_t kind, flags, gray, pattern; ///< 类型、标志、灰度；pattern 为线型或正文选区基线上距 / Opcode, flags, gray; stroke pattern or body cell ascent
} re_paint_cmd_t;

typedef struct re_page re_page_t;
typedef struct re_paint_cmd_block re_paint_cmd_block_t;
typedef struct {
    const re_page_t *page; ///< 游标所属页，借用同一 Arena / Owning page borrowed from the same arena
    const re_paint_cmd_block_t *block; ///< 当前命令段 / Current command block
    uint32_t index; ///< 段内索引 / Index within the block
} re_paint_cursor_t;
typedef esp_err_t (*re_paint_emit_fn)(void *ctx, const re_page_t *page, const re_paint_cmd_t *command);

/// 创建尚可追加的页；DOM/计算样式须活到最后一次重放或命中查询。/ Create a mutable page; keep the DOM/styles through final replay and hit checks.
re_page_t *re_page_create(re_arena_t *arena, const re_dom_t *dom, const re_css_styles_t *styles,
                           uint16_t fragment, uint16_t width, uint16_t height);
esp_err_t re_page_append(re_page_t *page, const re_paint_cmd_t *command);
/// 排版可在封页之前调整占位盒；返回的短期指针不得跨封页或 Arena 重置。
/// Layout can size a placeholder before sealing. The borrowed mutation handle cannot outlive sealing or reset.
esp_err_t re_page_append_placeholder(re_page_t *page, const re_paint_cmd_t *command, re_rect_t **box);
/// 命中区可沿本行合并；最小触控区域仅影响查询，不修改指令几何。/ Coalesce hits on one line; expand only the touch target, not the paint rectangle.
esp_err_t re_page_add_hit(re_page_t *page, uint32_t link, re_rect_t visual, bool small_icon);
/// 封装后不再持有分配器或允许写入。/ Sealing releases the allocator borrow and disables mutation.
void re_page_seal(re_page_t *page);
/// 将已封页的指令与命中复制到驻留 Arena；DOM 与样式仍借用，失败不改变目标。
/// Copy a sealed page into a retained arena, still borrowing DOM and styles. Output is unchanged on failure.
esp_err_t re_page_clone(re_arena_t *arena, const re_page_t *source, const re_page_t **out);
const re_dom_t *re_page_dom(const re_page_t *page);
const re_css_styles_t *re_page_styles(const re_page_t *page);
uint32_t re_page_command_count(const re_page_t *page);
uint32_t re_page_hit_count(const re_page_t *page);
/// 优先命中真实绘制区，其次选择最近的扩充热区；0 为未命中。/ Prefer visual hits, then nearest expanded target; zero is a miss.
uint32_t re_page_hit(const re_page_t *page, int x, int y);
/// 返回第一页可定位的可见文本或图片，不包含背景/边框等装饰。/ Return the first positionable text/image, excluding decoration.
bool re_page_start(const re_page_t *page, re_xpointer_t *out);
/// 同树分页索引用节点和字节，不往返编码路径。/ Same-tree page indexes use the node and byte without a wire round trip.
uint32_t re_page_start_node(const re_page_t *page,uint32_t *offset);
/// 按命令顺序重放；每次最多 budget 条，失败保留当前指令。/ Replay in order, at most budget commands per call; failed commands remain pending.
void re_paint_begin(const re_page_t *page, re_paint_cursor_t *cursor);
esp_err_t re_paint_replay(re_paint_cursor_t *cursor, uint32_t budget, re_paint_emit_fn emit, void *ctx, bool *done);
