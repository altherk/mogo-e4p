/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从读页提取字体布局身份及试排提交事务。
 * English: Layout identity and font trials extracted from the reader page.
 */
#pragma once
#include "reader_reflow.h"
#include "font/ttf_font.h"

typedef struct {
    char path[TTF_FONT_PATH_MAX]; ///< 当前已排版字体的路径 / Path of the face used for the laid-out page
    uint64_t key; ///< 字形度量身份；同路径也可能变更 / Metrics identity; may change at the same path
} reader_font_layout_t;

/// 页准备成功后才记录度量身份。/ Record the metrics identity only after page preparation succeeds.
void reader_font_layout_capture(reader_font_layout_t *font);
/// 核对当前槽的路径及度量是否仍对应已排页面。/ Check both the live slot's path and metrics against the laid-out page.
bool reader_font_layout_matches(const reader_font_layout_t *font);
/// 用调用方的精确落点锁内试排；设置保存成功才发布页号，失败验证原字体与原页后才允许继续阅读。
/// Trial the face at the caller’s exact anchor under lock. Publish only after settings save, or verify the original face/page before resuming.
reader_reflow_trial_result_t reader_font_reflow_select(const reader_reflow_t *reflow,
                                                       reader_font_layout_t *font, const char *path, size_t offset);
