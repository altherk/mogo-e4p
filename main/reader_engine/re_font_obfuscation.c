/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：为书内字体还原有界字节前缀；不写书文件。
 * English: Restore a bounded embedded-font prefix without writing to the book.
 */
#include "re_font_obfuscation.h"

#include <string.h>
#include <strings.h>

static uint32_t rotate(uint32_t x, unsigned n) {
    return (x << n) | (x >> (32 - n));
}

// SHA-1 仅用于 EPUB 兼容；循环缓冲保存最近 16 个消息字。/ SHA-1 is for EPUB compatibility only; retain the last 16 schedule words.
static void sha1_block(uint32_t state[5], const uint8_t bytes[64]) {
    uint32_t w[16], a = state[0], b = state[1], c = state[2], d = state[3], e = state[4];
    for (unsigned i = 0; i < 16; ++i) {
        const uint8_t *p = bytes + 4 * i;
        w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    }
    for (unsigned i = 0; i < 80; ++i) {
        unsigned slot = i & 15;
        if (i >= 16) w[slot] = rotate(w[(i - 3) & 15] ^ w[(i - 8) & 15] ^ w[(i - 14) & 15] ^ w[slot], 1);
        uint32_t f, k;
        if (i < 20) { f = (b & c) | (~b & d); k = 0x5a827999u; }
        else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcu; }
        else { f = b ^ c ^ d; k = 0xca62c1d6u; }
        uint32_t next = rotate(a, 5) + f + e + k + w[slot];
        e = d; d = c; c = rotate(b, 30); b = a; a = next;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d; state[4] += e;
}

void re_font_idpf_key(re_font_keys_t *keys, const char *identifier) {
    size_t len = strlen(identifier);
    keys->has_idpf = len != 0;
    if (!len) return;
    uint32_t state[5] = { 0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u };
    const uint8_t *p = (const uint8_t *)identifier;
    uint64_t bits = (uint64_t)len * 8;
    while (len >= 64) { sha1_block(state, p); p += 64; len -= 64; }
    uint8_t last[64] = {0};
    memcpy(last, p, len);
    last[len] = 0x80;
    if (len >= 56) { sha1_block(state, last); memset(last, 0, sizeof(last)); }
    for (unsigned i = 0; i < 8; ++i) last[63 - i] = (uint8_t)(bits >> (i * 8));
    sha1_block(state, last);
    for (unsigned i = 0; i < 20; ++i) keys->idpf[i] = (uint8_t)(state[i / 4] >> ((3 - i % 4) * 8));
}

static int hex_digit(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 32u;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

bool re_font_adobe_key(re_font_keys_t *keys, const char *identifier) {
    if (!strncasecmp(identifier, "urn:uuid:", 9)) identifier += 9;
    if (strlen(identifier) != 36) return false;
    uint8_t uuid[16];
    for (unsigned i = 0, j = 0; i < sizeof(uuid); ++i) {
        if ((i == 4 || i == 6 || i == 8 || i == 10) && identifier[j++] != '-') return false;
        int hi = hex_digit(identifier[j++]), lo = hex_digit(identifier[j++]);
        if (hi < 0 || lo < 0) return false;
        uuid[i] = (uint8_t)(hi * 16 + lo);
    }
    memcpy(keys->adobe, uuid, sizeof(uuid));
    keys->has_adobe = true;
    return true;
}

bool re_font_unwrap(const re_font_keys_t *keys, re_font_method_t method, uint8_t *bytes, size_t len) {
    const uint8_t *key;
    size_t count, limit;
    if (method == RE_FONT_PLAIN) return true;
    if (method == RE_FONT_IDPF && keys->has_idpf) {
        key = keys->idpf; count = sizeof(keys->idpf); limit = 1040;
    } else if (method == RE_FONT_ADOBE && keys->has_adobe) {
        key = keys->adobe; count = sizeof(keys->adobe); limit = 1024;
    } else return false;
    if (len > limit) len = limit;
    for (size_t i = 0, j = 0; i < len; ++i) {
        bytes[i] ^= key[j++];
        if (j == count) j = 0;
    }
    return true;
}
