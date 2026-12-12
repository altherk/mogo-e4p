/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：结构定位的固定 60 字节协议，不依赖 DOM。
 * English: The 60-byte structural position protocol, with no DOM dependency.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RE_XP_PATH_MAX_BYTES 48u
#define RE_XP_WIRE_BYTES 60u
#define RE_XP_ELEMENT 1u
#define RE_XP_HINT_ONLY 2u
#define RE_XP_KF8_SPINE 0x40u ///< 末尾两字节存独立 KF8 章号，只与混合标志并用 / Last two bytes identify a separate KF8 spine item; hybrid only
#define RE_XP_HYBRID_KF8 0x80u ///< 混合书 KF8 DOM 命名空间 / Hybrid book KF8 DOM namespace

typedef struct {
    uint16_t fragment; ///< 旧章或 TXT 段索引（零起）；混合版的真实章号可独立标记 / Legacy fragment, zero-based; a hybrid may tag a distinct physical spine item
    uint8_t path_len, flags; ///< ULEB128 路径长度与标志 / ULEB128 path length and flags
    uint32_t offset; ///< 节点内 UTF-8 字节偏移 / UTF-8 byte offset within the node
    uint32_t text_off_hint; ///< 规范文本流回退 / Normalized text-flow fallback
    uint8_t path[RE_XP_PATH_MAX_BYTES]; ///< body 至目标的逐层完整子项序号（一起）/ One-based child ordinals below body
} re_xpointer_t;

#define RE_XP_NO_HINT UINT32_MAX

/// 校验内存结构与规范 ULEB128。/ Validate the in-memory representation and canonical ULEB128.
bool re_xpointer_valid(const re_xpointer_t *xp);
/// 为已验证的书脊路径注入旧章号，不改变影子字节。元素路径放不下时失败；文字可用同树提示。
/// Stamp a verified native path with its legacy chapter, without changing the legacy byte. No truncation: an overlong element fails; text may use a same-DOM hint.
bool re_xpointer_pack_hybrid(re_xpointer_t *xp,uint16_t legacy);
/// 仅在旧章和实际书脊章均吻合时交付可供 DOM 解析的路径。/ Unpack for DOM resolution only when both legacy and physical fragment match.
bool re_xpointer_unpack_hybrid(const re_xpointer_t *xp,uint16_t legacy,uint16_t physical,re_xpointer_t *out);
/// 两个区间端点必须属于同一旧章、同一表示和同一物理书脊项。/ Range endpoints must share the legacy chapter, representation and physical spine item.
bool re_xpointer_same_origin(const re_xpointer_t *a,const re_xpointer_t *b);
/// 固定小端编码，严格验证标志、规范 ULEB128 与填充。/ Fixed little-endian encoding with strict flags, canonical ULEB128 and padding.
bool re_xpointer_encode(const re_xpointer_t *xp, uint8_t out[RE_XP_WIRE_BYTES]);
bool re_xpointer_decode(const uint8_t *bytes, size_t len, re_xpointer_t *out);
