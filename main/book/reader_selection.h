/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：有界的页内 UTF-8 选区，不持有章节或绘图资源。
 * English: Bounded page-local UTF-8 selection without chapter or drawing ownership. */
#pragma once
#include "book_layout.h"
#define READER_SELECTION_BYTES 128u
#define READER_SELECTION_SCALARS 32u

typedef struct {
    bool active, dragging;
    size_t anchor, focus;
    size_t word_first, word_last;
    bool extend_word;
    bool dict_eligible; ///< 选区在查词长度上限内 / Within dictionary lookup length cap
    uint32_t generation;
    size_t page;
    char query[READER_SELECTION_BYTES + 1];
} reader_selection_t;
/// 命中字格并返回其章节起始字节偏移。/ Hit-test a glyph cell and return its chapter start byte offset.
bool reader_selection_hit_byte(const book_layout_glyph_t *glyphs, size_t count, int x, int y, uint32_t *byte_off);
/// 命中字格并给出其章节字节区间 [start,end)；nearest 为真时取最近字格，否则必须落在字格内。
/// Hit-test a glyph cell and return its chapter byte span; nearest picks the closest cell, otherwise the point must be inside one.
bool reader_selection_hit_span(const book_layout_glyph_t *glyphs, size_t count, int x, int y, bool nearest,
    uint32_t *start, uint32_t *end);
/// 按已知章节字节区间选中当前页内对应字格（用于长按已有划线）。/ Select glyphs matching a byte range on the current page.
bool reader_selection_select_range(reader_selection_t *selection, const char *text, size_t length,
    const book_layout_glyph_t *glyphs, size_t count, size_t page, uint32_t generation,
    uint32_t start_byte, uint32_t end_byte);
/// 英文整词或单字起选；所有指针仅本次调用借用。/ Start with a whole English word or one character; pointers are borrowed.
bool reader_selection_begin(reader_selection_t *selection, const char *text, size_t length,
    const book_layout_glyph_t *glyphs, size_t count, size_t page, uint32_t generation, int x, int y);
bool reader_selection_move(reader_selection_t *selection, const char *text, size_t length,
    const book_layout_glyph_t *glyphs, size_t count, int x, int y);
bool reader_selection_range(const reader_selection_t *selection, const book_layout_glyph_t *glyphs,
    size_t count, uint32_t *start, uint32_t *end);
void reader_selection_cancel(reader_selection_t *selection);
/// 把章节内字节区间 [start,end) 向外扩到完整句（paragraph=false）或完整段落（paragraph=true）。
/// 句末标点：。！？；!? 及引号/括号；段落边界：换行。返回是否成功并给出新区间。
/// Expand a chapter byte range to whole sentences or whole paragraphs using the source text.
bool reader_selection_expand_clause(const char *text, size_t len, uint32_t start, uint32_t end,
    bool paragraph, uint32_t *out_start, uint32_t *out_end);
/// 严格 UTF-8 检查并计数；错误返回 0。/ Strict UTF-8 validation and scalar count; zero on failure.
size_t reader_selection_utf8(const char *text, size_t bytes);
/// 逐字查询保留组合符，返回下一个字节位置；末尾返回 0。/ Per-character lookup keeps combining marks and returns the next byte offset, or zero at the end.
size_t reader_selection_character(const char *text, size_t offset, char output[READER_SELECTION_BYTES + 1]);

/// 英文词库键；不支持的选区返回 false，原选区不变。/ English index key; reject unsupported ranges without changing the original selection.
bool reader_selection_english_key(const char *text, char output[READER_SELECTION_BYTES + 1]);
