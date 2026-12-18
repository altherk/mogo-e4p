/*
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：系统与阅读使用独立保存的字体；页面边界切换活动字形。
 * English: System and reader fonts persist separately; page boundaries switch the active face.
 */
#pragma once
#include <stdbool.h>
#include "ttf_font.h"

typedef struct {
    char path[TTF_FONT_PATH_MAX];
    bool reading;
    bool stashed; ///< 是否暂存了锁屏前 0 号槽 / Whether slot 0 was stashed for zero-cost restore
} app_lock_font_t;
/// 票根与书架拼贴暂用系统字体；先收齐字体预渲染，解锁后恢复原字体上下文。
/// Temporarily use the system face for tickets and library collages; join page preparation first and restore the context after waking.
void app_font_begin_lock(app_lock_font_t *saved);
void app_font_end_lock(const app_lock_font_t *saved);

typedef struct {
    int slot; ///< 进入面板前的字库游标 / Font cursor before panel drawing
    int stroke; ///< 阅读笔画微调 / Reader stroke adjustment
    bool antialias; ///< 阅读抗锯齿状态 / Reader antialias state
} app_panel_font_t;
/// 在推屏准备阶段加载系统字库。/ Load the system face during presentation preparation.
void app_font_prepare_reader_panel(void);
/// 绘制锁内成对使用，正文及内嵌字体不换槽。/ Pair under the draw lock without replacing the reading or embedded faces.
app_panel_font_t app_font_begin_reader_panel(void);
void app_font_end_reader_panel(app_panel_font_t saved);
/// 面板退出后释放流式字体。/ Release the streamed face on panel dismissal.
void app_font_release_reader_panel(void);

bool app_font_activate_system(void);
bool app_font_activate_reading(void);
/// 临时禁用阅读抗锯齿，不改保存的偏好；在阅读绘制锁内切换，或先交还预绘。
/// Suppress reader antialiasing without changing saved preferences; hold the reader draw lock or join prefetch first.
void app_font_suppress_reading_antialias(bool suppress);
bool app_font_retry_active(void);
