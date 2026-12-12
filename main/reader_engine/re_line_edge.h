/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：原生盒布局与兼容字节流的行边规则和断词选择。
 * English: Line-edge rules and hyphen selection for native boxes and compatibility byte streams.
 * 冻结：两个配置的标点差异是既有分页行为，旧书位不得因此迁移。
 * Frozen: The profile differences are existing pagination behavior and must not move legacy positions.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef enum { RE_LINE_FREE, RE_LINE_OPEN, RE_LINE_CLOSE } re_line_edge_t;

/// 行首避闭标点、行尾避开标点；兼容配置保留原字节流换行范围。/ Keep closers off the start and openers off the end; retain legacy byte-flow coverage by profile.
re_line_edge_t re_line_edge(uint32_t cp, bool compatibility);

#define RE_LINE_ENGLISH_LIMIT 48u

static inline bool re_line_ascii_letter(uint32_t cp) {
    return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
}

typedef uint64_t (*re_line_hyphen_fn)(const char *word, size_t bytes);
/// 回调按递增顺序度量允许的断点，含生成的连字符；负数表示不可用。
/// Measure permitted boundaries in increasing order, including the generated dash; negative means unavailable.
typedef int64_t (*re_line_hyphen_width_fn)(void *ctx, size_t boundary);

/// 在词内允许范围选最靠右、且连字符也能放下的断点；返回 0 表示无断点。
/// Pick the furthest fitting word boundary, including the dash; zero means no split.
size_t re_line_hyphen_fit(uint64_t mask,size_t first,size_t last,int room,
                          re_line_hyphen_width_fn measure,void *ctx,int *width);

/// 按原文字节位置查字体；生成的连字符在其前一字的原文字节处度量。
/// Resolve glyph metrics by source byte; a generated dash uses the preceding glyph's byte.
typedef int (*re_line_glyph_fn)(void *ctx,size_t at,const char *utf8,size_t bytes);

typedef struct {
    int room,px,tracking,hang; ///< 行内宽度、字高、字距、标点悬挂量 / Width, em height, tracking, and punctuation overhang
    bool squeeze; ///< 是否允许横排压缩字距 / Whether horizontal tracking can compress
    re_line_glyph_fn measure; ///< 字形度量接口 / Glyph measurement
    re_line_hyphen_fn hyphen; ///< 可选英文断词字典 / Optional English hyphen dictionary
    void *ctx; ///< 字体选择上下文 / Font selection context
} re_line_bytes_t;

typedef struct {
    size_t end,next; ///< 可见终点及下一行源偏移 / Visible end and next source offset
    int width; ///< 含生成连字符的行宽 / Advance including a generated dash
    bool hyphen; ///< 生成连字符无源字节 / A generated dash has no source byte
} re_line_cut_t;

/// 对兼容字节流作无分配断行；limit 为输入上界，换行符由调用方消费。
/// Break a compatibility byte stream without allocation, bounded by limit; the caller consumes line endings.
bool re_line_break_bytes(const char *text,size_t start,size_t limit,const re_line_bytes_t *policy,re_line_cut_t *out);
