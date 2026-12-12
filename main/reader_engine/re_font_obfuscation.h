/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：EPUB 字体混淆算法，不提供 DRM 解密。
 * English: EPUB font obfuscation algorithms, not DRM decryption.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    RE_FONT_PLAIN = 0, ///< 未声明保护 / No protection declared
    RE_FONT_IDPF, ///< IDPF 字体混淆 / IDPF font obfuscation
    RE_FONT_ADOBE, ///< Adobe 字体混淆 / Adobe font obfuscation
    RE_FONT_PROTECTED, ///< 非字体混淆算法 / Other protection algorithm
} re_font_method_t;

typedef struct {
    uint8_t idpf[20], adobe[16];
    bool has_idpf, has_adobe;
} re_font_keys_t;

/// 标识为已去除 XML 空白的 UTF-8，散列仅用于字体兼容，不用于安全认证。
/// Identifier is UTF-8 without XML whitespace; the digest is only for font compatibility, not security.
void re_font_idpf_key(re_font_keys_t *keys, const char *identifier);

/// 解析 UUID（可带 urn:uuid: 前缀），失败时保留已有密钥。
/// Parse a UUID with an optional urn:uuid: prefix; preserve the existing key on failure.
bool re_font_adobe_key(re_font_keys_t *keys, const char *identifier);

/// 只修改已校验的内存字体头；缺密钥或未知保护算法时返回 false。
/// Change only the validated in-memory font prefix; return false on missing keys or other protection.
bool re_font_unwrap(const re_font_keys_t *keys, re_font_method_t method, uint8_t *bytes, size_t len);
