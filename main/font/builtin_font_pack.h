/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：内置字体的只读度量和有界轮廓访问，原有 TTF 坐标保持不变。
 * English: Read-only metrics and bounded outline access in the original built-in TTF coordinate space.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BUILTIN_FONT_OUTLINE_MAX 1152u

typedef enum {
    BUILTIN_FONT_UI, ///< UI 字形缓存，由 UI 字体拥有 / UI face cache, owned by the UI font
    BUILTIN_FONT_READER, ///< 正文字形缓存，遵循阅读字体锁 / Body face cache, follows the reader font lock
} builtin_font_consumer_t;

/// 返回驻只读内存的原始 TTF 前缀（含 cmap、度量、loca）；不可直接遍历 glyf。/ Original flash-resident TTF prefix (cmap, metrics, loca); do not directly access glyf.
const uint8_t *builtin_font_prefix(size_t *bytes);
/// 原始 TTF 长度，不是压缩负载大小。/ Original TTF length, not the encoded payload size.
uint32_t builtin_font_size(void);
/// 返回指定字形大端框的八字节。空字形的框为零；非法字形返回 NULL。/ Eight big-endian bounds bytes; empty glyphs have zero bounds, invalid IDs return NULL.
const uint8_t *builtin_font_box(int glyph);
/// 读取原始 TTF 范围；每种消费者只使用自己的固定 PSRAM 解码缓存，由原调用方串行化。/ Read original TTF bytes with private bounded PSRAM scratch per serialized consumer.
bool builtin_font_read(builtin_font_consumer_t consumer,uint32_t offset,void *dst,size_t bytes);
