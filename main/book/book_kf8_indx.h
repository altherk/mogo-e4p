/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：KF8 有界只读 INDX / TAGX / IDXT / CNCX 二进制索引解析器。
 * English: Bounded read-only KF8 INDX / TAGX / IDXT / CNCX binary index parser.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define KF8_INDX_TAG_MAX 16u
#define KF8_INDX_VAL_MAX 16u

typedef struct {
    uint8_t id;                      ///< TAGX 标签编号 / TAGX tag identifier
    uint8_t count;                   ///< 已记录的值个数（上限 KF8_INDX_VAL_MAX） / Stored value count
    uint32_t values[KF8_INDX_VAL_MAX]; ///< 前向 VWI 解码后的整数序列 / Decoded forward-VWI values
} kf8_indx_tag_t;

typedef struct {
    const char *name;                ///< 条目名称（借用当前记录缓冲） / Entry name borrowed from current record
    size_t name_len;                 ///< 名称字节长度 / Name byte length
    size_t tag_count;                ///< 本条有效标签数 / Number of decoded tags
    kf8_indx_tag_t tags[KF8_INDX_TAG_MAX];
} kf8_indx_entry_t;

typedef struct kf8_cncx kf8_cncx_t;

/// 读取指定 PDB 记录到调用方（PSRAM）缓冲；回调失败时不转移所有权。
/// Read one PDB record into a caller-owned PSRAM buffer; no ownership transfer on error.
typedef esp_err_t (*kf8_read_record_fn)(void *ctx, uint32_t rec_index,
                                        uint8_t **out_data, size_t *out_len);

/// 逐条交付已解析的 INDX 条目；entry 与 cncx 仅在回调期间有效。
/// Receive each parsed INDX entry; entry and cncx are borrowed for the callback only.
typedef esp_err_t (*kf8_indx_entry_fn)(void *ctx, uint32_t index,
                                       const kf8_indx_entry_t *entry,
                                       const kf8_cncx_t *cncx);

/// 解析以 start_rec 为主头的整组 INDX 记录，流式回调所有条目。
/// Parse an INDX table starting at start_rec and stream all entries to the callback.
esp_err_t book_kf8_indx_parse(uint32_t start_rec, uint32_t total_records,
                              bool load_cncx,
                              kf8_read_record_fn read_rec, void *read_ctx,
                              kf8_indx_entry_fn on_entry, void *entry_ctx,
                              uint32_t *out_count);

/// 在条目中查找指定 TAGX 标签。/ Look up one TAGX tag in an entry.
const kf8_indx_tag_t *book_kf8_indx_tag(const kf8_indx_entry_t *entry, uint8_t tag_id);

/// 读取并解码 CNCX 字符串为 NUL 结尾的 PSRAM UTF-8；调用方 free。
/// Read and decode a CNCX string to NUL-terminated PSRAM UTF-8; caller frees it.
esp_err_t book_kf8_cncx_decode(const kf8_cncx_t *cncx, uint32_t offset, uint32_t encoding,
                               char **out, size_t *out_len);

/// 与完整版本相同，但只转码有界前缀。/ As above, but decode only a bounded prefix.
esp_err_t book_kf8_cncx_decode_prefix(const kf8_cncx_t *cncx, uint32_t offset, uint32_t encoding,
                                      size_t max_source, char **out, size_t *out_len);
