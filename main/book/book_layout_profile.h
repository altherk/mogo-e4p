/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：每本书独立排版快照的只读/原子写存储。书路径经 FNV-1a 哈希匹配，
 *      文件放 /sdcard/.readpico/book-layouts.bin，带 CRC；与全局预设槽相互独立。
 * English: Per-book typography snapshot store. Books match by FNV-1a path hash,
 *          file at /sdcard/.readpico/book-layouts.bin with CRC; independent of global preset slots.
 */
#pragma once
#include "settings/reader_presets.h"
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BOOK_LAYOUT_PROFILE_MAX 256u

/// 保留键：保存"全局默认排版"，供没有独立快照的书回退使用。不会与真实书路径冲突。
/// Reserved key holding the global default layout that books without their own snapshot fall back to.
#define BOOK_LAYOUT_DEFAULT_KEY "/__default__"

/// 读取某本书的排版快照；无记录返回 ESP_ERR_NOT_FOUND，命中时填充 out。
/// Load a book's layout snapshot; ESP_ERR_NOT_FOUND when absent, otherwise fills out.
esp_err_t book_layout_profile_load(const char *book_path, reader_preset_t *out);

/// 原子保存某本书的排版快照（新增或覆盖）。/ Atomically save a book's layout snapshot (insert or update).
esp_err_t book_layout_profile_save(const char *book_path, const reader_preset_t *snapshot);

/// 删除某本书的排版快照，恢复为全局默认。/ Remove a book's snapshot so it reverts to global defaults.
esp_err_t book_layout_profile_remove(const char *book_path);

/// 是否存在该书快照。/ Whether a snapshot exists for the book.
bool book_layout_profile_has(const char *book_path);

#ifdef __cplusplus
}
#endif
