/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：ZIP64 元数据解码；不拥有文件、索引或解压缓冲。
 * English: ZIP64 metadata decoding without ownership of files, indices or inflate buffers.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// 读取调用方提供的有界字节源。/ Read from a bounded byte source owned by the caller.
typedef bool (*re_zip_read_at_fn)(void *ctx, uint32_t offset, void *dst, size_t len);

typedef struct {
    uint32_t offset; ///< 中央目录起点 / Start of the central directory
    uint32_t size; ///< 中央目录长度 / Central directory length
    uint32_t count; ///< 单磁盘条目数 / Single-disk entry count
    uint32_t end; ///< 中央目录终点（ZIP64 结束记录起点） / End of directory (start of ZIP64 end record)
} re_zip_directory_t;

/// 解码位于经典结束记录之前的 ZIP64 结束记录与定位器；仍需调用方检查业务配额。
/// Decode the ZIP64 end record and locator before the classic end record; the caller still enforces quotas.
bool re_zip_directory64(re_zip_read_at_fn read_at, void *ctx, uint32_t classic_at,
                        const uint8_t classic[22], re_zip_directory_t *out);

typedef struct {
    uint32_t unpacked; ///< 解压长度 / Uncompressed size
    uint32_t packed; ///< 压缩长度 / Compressed size
    uint32_t offset; ///< 本地头位置 / Local header offset
    uint16_t disk; ///< 起始磁盘 / Starting disk
} re_zip_entry_fields_t;

/// 只从有哨兵值的字段取扩展值；超 32 位或跨盘时拒绝。
/// Resolve only fields marked with sentinels; reject values above 32 bits or spanning disks.
bool re_zip_entry64(const uint8_t *data, size_t len, re_zip_entry_fields_t *fields);

/// 比较 ZIP 路径的数字分段，不转换到固定宽度整数；相同自然序时以原始字节打破并列。
/// Compare numeric runs without fixed-width conversion, breaking natural-order ties by raw bytes.
int re_zip_natural_compare(const char *a, const char *b);

#define RE_ZIP_PATH_CAP 512u

/// 归一包内路径；可选解码百分号，不接受外部地址、绝对路径或逃出包根。
/// Normalize an archive path, optionally decoding escapes; reject external/absolute paths and traversal above root.
bool re_zip_path_normalize(const char *path, bool decode_escapes, char out[RE_ZIP_PATH_CAP]);
/// 相对文档解析书内引用，去掉片段；支持反斜杠与一次百分号解码。
/// Resolve a book reference relative to a document, dropping the fragment; supports backslashes and one percent decode.
bool re_zip_path_resolve(const char *base, const char *href, char out[RE_ZIP_PATH_CAP]);
/// 只折叠 ASCII 大小写，不改变 UTF-8 字节。/ Fold ASCII case only, leaving UTF-8 bytes unchanged.
unsigned char re_zip_path_fold(unsigned char c);
/// 借用原路径的最后一段，识别两种分隔符。/ Borrow the source path's final component, recognizing both separators.
const char *re_zip_path_basename(const char *path);
