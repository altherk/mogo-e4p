/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * EPUB 使用的只读、有界 ZIP 条目访问。
 * Read-only, bounded ZIP entry access for EPUB.
 *
 * 冻结：最多 8192 条目，单次解压最多 8 MiB；大于解压上限的未使用资源可留在书内。
 * Frozen: at most 8192 entries and 8 MiB per extraction; unused larger resources may remain in a book.
 * 通用入口仅接受经典 ZIP32；EPUB 阅读入口接受配额内的 ZIP64。均不写原书、不接受加密或跨盘。
 * Generic open is strict ZIP32; EPUB reading accepts bounded ZIP64. Neither writes to books nor accepts encryption or multiple disks.
 * 只读恢复仅供 EPUB 正文打开，避免尾部索引缺失导致完整正文不可读。
 * Recovery keeps the book read-only and is limited to EPUB reading so a missing tail index does not hide intact chapters.
 * 为避免重复扫描，调用方可独立缓存重建索引。
 * Callers may cache the rebuilt index separately to avoid repeated scans.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include "esp_err.h"

#define RE_ZIP_ENTRY_MAX 8192
#define RE_ZIP_OUTPUT_MAX (8U * 1024U * 1024U)
#define RE_ZIP_INPUT_MAX (RE_ZIP_OUTPUT_MAX + 65536U)

/// 持有文件与 PSRAM 目录；由 re_zip_close 释放。/ Owns the file and PSRAM directory; released by re_zip_close.
typedef struct re_zip_archive re_zip_archive_t;
/// 打开并验证中央目录，失败时 *out 为 NULL。/ Open and validate the central directory; set *out to NULL on failure.
esp_err_t re_zip_open(const char* path, re_zip_archive_t** out);
typedef enum {
    RE_ZIP_EPUB_STRICT, ///< 完整中央目录 / Intact central directory
    RE_ZIP_EPUB_REBUILT, ///< 从原书重建 / Rebuilt from the book
    RE_ZIP_EPUB_CACHED, ///< 使用独立恢复索引 / Used the separate recovery index
} re_zip_epub_open_mode_t;
/// 仅缺失结束记录时调用；ZIP 层负责关闭返回的缓存流。/ Called only without an end record; ZIP closes the returned stream.
typedef FILE* (*re_zip_epub_cache_open_fn)(void* ctx);
/// 使用有界中央目录（支持 ZIP64）；仅缺失结束记录时尝试缓存或重建。
/// Use a bounded central directory (supports ZIP64); try cache/rebuild only without an end record.
esp_err_t re_zip_open_epub(const char* path, re_zip_archive_t** out, re_zip_epub_open_mode_t* mode,
                        re_zip_epub_cache_open_fn open_cache, void* ctx);
/// 将重建目录写入调用方独立缓存流，不关闭流。/ Write a rebuilt directory to the caller's separate cache stream without closing it.
bool re_zip_write_epub_recovery_cache(const re_zip_archive_t* reader, FILE* cache);
/// 释放所有资源，允许 NULL。/ Release all resources; accepts NULL.
void re_zip_close(re_zip_archive_t* reader);
/// 按精确路径查找，未找到返回 -1。/ Find an exact path, returning -1 if absent.
int re_zip_find(const re_zip_archive_t* reader, const char* name);
/// 对已验证的包内引用先精确查找，再查唯一归一或 ASCII 大小写别名；仅完整 EPUB 正文允许别名。
/// For a validated in-archive reference, find an exact, unique normalized, or unique ASCII-folded match; aliases require an intact EPUB reading index.
int re_zip_find_compat(re_zip_archive_t* reader, const char* name);
/// 已验证条目的借用路径；读者关闭后失效。/ Borrowed validated entry path, valid until close.
const char* re_zip_entry_name(const re_zip_archive_t* reader, int index);
size_t re_zip_entry_count(const re_zip_archive_t* reader);
/// 返回解压大小，无效索引返回 0；合法条目也可能为空。/ Return output size, or zero for an invalid index or empty entry.
size_t re_zip_entry_size(const re_zip_archive_t* reader, int index);
/// 返回索引记录的 CRC；实际读取仍独立核验。/ Return the recorded CRC; extraction still verifies independently.
uint32_t re_zip_entry_crc32(const re_zip_archive_t* reader, int index);
/// 解压并校验 CRC；调用方持有 dst，不补 NUL。失败后缓冲内容未定义。
/// Extract and verify CRC; caller owns dst, with no NUL appended. Buffer contents are undefined on failure.
esp_err_t re_zip_extract(re_zip_archive_t* reader, int index, void* dst, size_t cap);

typedef esp_err_t (*re_zip_sink_fn)(void *ctx, const uint8_t *bytes, size_t len);
/// 流式读取至多 64 MiB，单块 32 KiB，缓冲只在回调内有效；最终成功才确认长度和 CRC。回调不可重入同一 ZIP。
/// Stream up to 64 MiB in chunks of at most 32 KiB; buffers last only for the callback. Only success confirms length and CRC. Do not reenter the same ZIP.
esp_err_t re_zip_extract_stream(re_zip_archive_t *reader, int index, re_zip_sink_fn sink, void *ctx);

/// 只读取资源前缀（最多 64 KiB），仅供尺寸探测，不代替完整提取的 CRC 校验。
/// Read at most 64 KiB for advisory dimensions; full extraction still verifies CRC.
esp_err_t re_zip_extract_prefix(re_zip_archive_t *reader, int index, void *dst, size_t cap);
