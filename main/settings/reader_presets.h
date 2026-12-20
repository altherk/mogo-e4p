/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：阅读排版样式（5 槽位预设）数据模型、参数归一化、当前配置比对与 TF 卡原子持久化
 *       （/sdcard/.readpico/reader-presets.bin）；零 NVS 占用，不依赖 UI 或渲染层。
 * English: Data model, field normalization, live-setting matching and atomic TF-card persistence
 *          (/sdcard/.readpico/reader-presets.bin) for 5 reader typography presets; zero NVS
 *          footprint and no UI/rendering dependencies.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "../book/book_reading_line.h"

#ifdef __cplusplus
extern "C" {
#endif

#define READER_PRESET_SLOTS 5
#define READER_PRESET_NAME_MAX 48
#define READER_PRESET_FONT_PATH_MAX 160
#define READER_PRESET_BG_PATH_MAX 288

/// 单条阅读排版样式快照（涵盖视觉与排版参数）。
/// One reader typography preset snapshot covering visual and layout settings.
typedef struct {
    bool used;                                        ///< 槽位是否已保存 / Whether this slot holds a saved preset
    char name[READER_PRESET_NAME_MAX];                ///< 自定义名称；空串表示按默认「样式 N」显示 / Custom name; empty uses default "样式 N"
    char font_path[READER_PRESET_FONT_PATH_MAX];      ///< 阅读字体路径；空串为内置字体 / Reading font path; empty is built-in
    char background_path[READER_PRESET_BG_PATH_MAX];  ///< 阅读背景路径或内置标识；空串为纯白 / Background path or builtin token; empty is white
    uint8_t book_px;                                  ///< 阅读字号 18..90 / Reading size
    int8_t weight_fine;                               ///< 字重微调 -32..32 (1/16 px) / Fine stroke weight
    uint8_t antialias;                                ///< 抗锯齿档位 app_book_antialias_t / Antialias mode
    uint8_t book_fonts;                               ///< 书内字体开关 / Embedded book fonts
    uint8_t margin_left;                              ///< 左边距 0..96 / Left margin
    uint8_t margin_right;                             ///< 右边距 0..96 / Right margin
    uint8_t margin_top;                               ///< 上边距 0..138 / Top margin
    uint8_t margin_bottom;                            ///< 下边距 0..138 / Bottom margin
    uint8_t line_spacing;                             ///< 行高百分比 100..200 / Line-height percentage
    uint8_t paragraph_spacing;                        ///< 段距百分比 0..100（11 档） / Paragraph gap percentage
    uint8_t tracking;                                 ///< 字距索引 0..30（-15..+15 px） / Tracking index
    uint8_t indent;                                   ///< 首行缩进 0..3 字 / First-line indent in em
    int8_t indent_adjust;                             ///< 缩进微调 -100..100 px / Indent pixel adjustment
    uint8_t vertical_text;                            ///< 竖排正文开关 / Vertical body text
    uint8_t text_ink;                                 ///< 正文黑度优化 / Darker authored text
    uint8_t book_styles;                              ///< 书内样式开关 / In-book styles
    uint8_t title_style;                              ///< 章节题头样式 / Chapter heading style
    uint8_t title_size;                               ///< 章节题头字号（像素）/ Chapter heading size in pixels
    uint8_t reading_line;                             ///< 阅读线样式 0..3 / Reading line style
    uint8_t reading_line_follow;                      ///< 阅读线跟随正文 / Limit guide to text span
    book_guide_t guide;                               ///< 阅读线五档参数 / Reading guide levels
    int8_t reading_line_offset;                       ///< 阅读线上下偏移 -8..+8（步长 2） / Guide vertical offset
    uint8_t hide_images;                              ///< 隐藏插图开关 / Skip inline illustrations
    uint8_t statusbar;                                ///< 顶部状态栏显隐 / Status bar visibility
    uint8_t chrome_visible[2];                        ///< 页眉/页脚显隐 / Header and footer visibility
    uint8_t chrome_height[2];                         ///< 页眉/页脚高度 / Header and footer height
    uint8_t chrome_items[2][3];                       ///< 页眉/页脚左中右 6 槽内容 / Header and footer L/C/R slot items
    uint8_t progress_bar;                             ///< 页脚进度条开关 / Footer progress bar
} reader_preset_t;

typedef struct {
    reader_preset_t slots[READER_PRESET_SLOTS];
} reader_preset_store_t;

/// 初始化空仓库（5 个空槽位）。/ Initialize an empty store with 5 unused slots.
void reader_preset_store_init(reader_preset_store_t *store);

/// 归一化并校验单条样式的全部字段；保证字符串 NUL 结尾与合法 UTF-8 边界。
/// Normalize and clamp all fields of one preset, ensuring NUL-terminated valid UTF-8 strings.
void reader_preset_sanitize(reader_preset_t *preset);

/// 采集中性出厂默认排版（与全新设备一致），不读 NVS 或任何旧存档。
/// Fill the neutral factory-default layout matching a fresh device, without reading NVS or legacy data.
void reader_preset_factory_default(reader_preset_t *out);

/// 采集当前真实日间阅读设置到 out（name 为 NULL 或空串时保留默认名称语义）。
/// Capture current daytime reader settings into out (NULL or empty name keeps default naming).
void reader_preset_capture_current(reader_preset_t *out, const char *name);

/// 判断单条已保存样式是否与当前全部阅读排版设置一致（忽略样式名称）。
/// Return whether a saved preset matches all current reader typography settings (ignoring name).
bool reader_preset_matches_current(const reader_preset_t *preset);

/// 返回与当前排版配置匹配的槽位索引（0..4），无匹配返回 -1。
/// Return the slot index (0..4) matching the current reader settings, or -1 if none matches.
int reader_preset_find_matching_current(const reader_preset_store_t *store);

/// 统计已保存槽位数量（0..5）。/ Count occupied preset slots (0..5).
unsigned reader_preset_used_count(const reader_preset_store_t *store);

/// 设置指定槽位名称（自动去除首尾空格并按 UTF-8 边界截断；全空时清空为默认名称语义）。
/// Update a slot's name (trimmed and UTF-8 bounded; blank reverts to default naming).
bool reader_preset_set_name(reader_preset_store_t *store, unsigned slot, const char *name);

/// 清空指定槽位。/ Clear a preset slot.
bool reader_preset_clear_slot(reader_preset_store_t *store, unsigned slot);

typedef enum {
    READER_PRESET_COMMIT_OK,        ///< 已保存 / Saved
    READER_PRESET_COMMIT_FAILED,    ///< 未保存，原 NVS 内容保留 / Not saved; original NVS preserved
    READER_PRESET_COMMIT_UNCERTAIN, ///< 保存和回滚均失败 / Save and rollback both failed
} reader_preset_commit_result_t;

/// 仅更新阅读设置的 RAM 副本，供 UI 任务先试排正文。调用方负责归一化字段和验证路径。
/// Preview normalized, path-validated reader settings in RAM only, on the UI task.
void reader_preset_preview_settings(const reader_preset_t *preset);

/// 试排成功后保存与 NVS 不同的非锁定设置，失败尝试恢复原键；调用方负责恢复 RAM 和布局。
/// Persist unlocked values that differ from NVS after reflow. On error, try to restore keys; caller restores RAM and layout.
reader_preset_commit_result_t reader_preset_commit_settings(const reader_preset_t *preset, bool night);

/// 从 TF 卡加载 5 槽位预设（主文件缺失或校验失败时自动尝试 .bak；均不存在时返回空仓库与 ESP_OK）。
/// Load presets from TF card (falling back to .bak if primary is missing/corrupt; absent files return an empty store and ESP_OK).
esp_err_t reader_preset_store_load(reader_preset_store_t *store);

/// 同步 .tmp 后发布 5 槽位预设；失败时保留上一份可读的主文件或 .bak。
/// Sync the staged 5-slot file before publication; on failure retain the last readable primary or .bak.
esp_err_t reader_preset_store_save(const reader_preset_store_t *store);

#ifdef __cplusplus
}
#endif
