/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：按 WOFF1 表目录安全解包，并保留字体层的现行承载接口。
 * English: Safely unpack the WOFF1 table directory without changing the font engine's storage interface.
 */
#include "re_woff1.h"
#include "re_arena.h"
#include <stdbool.h>
#include <string.h>
#include <zlib.h>

#define HEADER 44u
#define DIRECTORY 20u
#define TABLE_LIMIT 128u
#define MAGIC UINT32_C(0x774f4646)
#define HEAD UINT32_C(0x68656164)
#define CHECK_ADJUST UINT32_C(0xb1b0afba)

typedef struct {
    uint16_t count;
    uint8_t order[TABLE_LIMIT];
    uint32_t sfnt, flavor;
} index_t;
static uint32_t read32(const uint8_t *s) {
    return ((uint32_t)s[0] << 24) | ((uint32_t)s[1] << 16) | ((uint32_t)s[2] << 8) | s[3];
}
static unsigned read16(const uint8_t *s) { return (unsigned)s[0] << 8 | s[1]; }
static void write16(uint8_t *s, unsigned v) { s[0] = (uint8_t)(v >> 8); s[1] = (uint8_t)v; }
static void write32(uint8_t *s, uint32_t v) { write16(s, v >> 16); write16(s + 2, v); }
static uint32_t padded(uint32_t n) { return (n + 3u) & ~UINT32_C(3); }
static const uint8_t *table(const uint8_t *src, unsigned i) { return src + HEADER + i * DIRECTORY; }
static bool span(uint32_t file, uint32_t at, uint32_t size) { return at <= file && size <= file - at; }
static bool zeros(const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n; ++i) if (s[i]) return false;
    return true;
}
static uint32_t checksum(const uint8_t *s, size_t bytes) {
    uint32_t sum = 0;
    for (size_t i = 0; i < bytes; i += 4) sum += read32(s + i);
    return sum;
}
static esp_err_t woff_index(const uint8_t *src, size_t size, size_t limit, index_t *out) {
    if (!src || size < HEADER || size > UINT32_MAX - 3u) return ESP_ERR_INVALID_SIZE;
    if (read32(src) != MAGIC) return ESP_ERR_NOT_SUPPORTED;
    uint32_t file = (uint32_t)size, flavor = read32(src + 4), sfnt = read32(src + 16);
    unsigned count = read16(src + 12);
    if (flavor != 0x00010000u && flavor != 0x4f54544fu && flavor != 0x74727565u) return ESP_ERR_NOT_SUPPORTED;
    if (read32(src + 8) != file || read16(src + 14) || !count || count > TABLE_LIMIT || sfnt > limit || sfnt & 3u ||
        !span(file, HEADER, count * DIRECTORY)) return ESP_ERR_INVALID_SIZE;
    uint32_t unpacked = 12 + count * 16u;
    if (sfnt < unpacked) return ESP_ERR_INVALID_SIZE;
    uint32_t prior = 0;
    bool has_head = false;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *e = table(src, i);
        uint32_t tag = read32(e), offset = read32(e + 4), comp = read32(e + 8), raw = read32(e + 12);
        if (tag <= prior || offset & 3u || comp > raw || raw > sfnt - unpacked || !span(file, offset, padded(comp)))
            return ESP_ERR_INVALID_SIZE;
        if (tag == HEAD) { if (raw < 12) return ESP_ERR_INVALID_SIZE; has_head = true; }
        prior = tag;
        unpacked += padded(raw);
        unsigned pos = i;
        while (pos) {
            const uint8_t *prev = table(src, out->order[pos - 1]);
            uint32_t prev_off = read32(prev + 4);
            if (prev_off < offset || (prev_off == offset && read32(prev + 8) <= comp)) break;
            out->order[pos] = out->order[pos - 1]; --pos;
        }
        out->order[pos] = (uint8_t)i;
    }
    if (!has_head || sfnt != unpacked) return ESP_ERR_INVALID_SIZE;
    uint32_t cursor = HEADER + count * DIRECTORY;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *e = table(src, out->order[i]);
        uint32_t off = read32(e + 4), bytes = read32(e + 8);
        if (off != cursor || !zeros(src + cursor + bytes, padded(bytes) - bytes)) return ESP_ERR_INVALID_RESPONSE;
        cursor += padded(bytes);
    }
    uint32_t meta = read32(src + 24), meta_bytes = read32(src + 28), meta_raw = read32(src + 32);
    uint32_t priv = read32(src + 36), priv_bytes = read32(src + 40);
    if (meta) {
        if (meta != cursor || !meta_bytes || !meta_raw || !span(file, meta, meta_bytes)) return ESP_ERR_INVALID_SIZE;
        cursor += meta_bytes;
    } else if (meta_bytes || meta_raw) return ESP_ERR_INVALID_SIZE;
    if (priv) {
        if (priv != padded(cursor) || !priv_bytes || !span(file, priv, priv_bytes) || !zeros(src + cursor, priv - cursor))
            return ESP_ERR_INVALID_SIZE;
        cursor = priv + priv_bytes;
    } else if (priv_bytes) return ESP_ERR_INVALID_SIZE;
    if (file != cursor && (file != padded(cursor) || !zeros(src + cursor, file - cursor))) return ESP_ERR_INVALID_SIZE;
    out->count = (uint16_t)count; out->sfnt = sfnt; out->flavor = flavor;
    return ESP_OK;
}
esp_err_t re_woff1_size(const void *src, size_t src_size, size_t limit, size_t *size) {
    if (!size) return ESP_ERR_INVALID_ARG;
    index_t idx;
    esp_err_t err = woff_index(src, src_size, limit, &idx);
    if (err == ESP_OK) *size = idx.sfnt;
    return err;
}
static voidpf zalloc_arena(voidpf arena, uInt count, uInt size) { return re_arena_calloc(arena, count, size); }
static void zfree_arena(voidpf arena, voidpf block) { (void)arena; (void)block; }
esp_err_t re_woff1_unpack(const void *src, size_t src_size, void *dst, size_t dst_size, size_t reserve) {
    if (!dst) return ESP_ERR_INVALID_ARG;
    index_t idx;
    esp_err_t err = woff_index(src, src_size, dst_size, &idx);
    if (err != ESP_OK) return err;
    if (idx.sfnt != dst_size) return ESP_ERR_INVALID_SIZE;
    const uint8_t *input = src;
    uint8_t *out = dst;
    uint32_t next = 12 + idx.count * 16u, head = 0;
    unsigned power = 1, log = 0;
    while (power * 2u <= idx.count) { power *= 2u; ++log; }
    write32(out, idx.flavor); write16(out + 4, idx.count); write16(out + 6, power * 16u);
    write16(out + 8, log); write16(out + 10, idx.count * 16u - power * 16u);
    re_arena_t arena;
    re_arena_init(&arena, RE_ARENA_BLOCK_SMALL, RE_WOFF1_WORK_BUDGET, reserve);
    z_stream z = {.zalloc = zalloc_arena, .zfree = zfree_arena, .opaque = &arena};
    bool initialized = false;
    for (unsigned i = 0; i < idx.count; ++i) {
        unsigned number = idx.order[i];
        const uint8_t *e = table(input, number);
        uint32_t tag = read32(e), offset = read32(e + 4), comp = read32(e + 8), raw = read32(e + 12), sum = read32(e + 16);
        uint8_t *dir = out + 12 + number * 16u, *data = out + next;
        if (comp == raw) memcpy(data, input + offset, raw);
        else {
            int code = initialized ? inflateReset(&z) : inflateInit(&z);
            if (code != Z_OK) { err = code == Z_MEM_ERROR ? ESP_ERR_NO_MEM : ESP_ERR_INVALID_RESPONSE; break; }
            initialized = true;
            z.next_in = (Bytef *)input + offset; z.avail_in = comp;
            z.next_out = data; z.avail_out = raw;
            code = inflate(&z, Z_FINISH);
            if (code != Z_STREAM_END || z.avail_in || z.avail_out) {
                err = code == Z_MEM_ERROR ? ESP_ERR_NO_MEM : ESP_ERR_INVALID_CRC;
                break;
            }
        }
        memset(data + raw, 0, padded(raw) - raw);
        if (tag == HEAD) { head = next; write32(data + 8, 0); }
        if (checksum(data, padded(raw)) != sum) { err = ESP_ERR_INVALID_CRC; break; }
        write32(dir, tag); write32(dir + 4, sum); write32(dir + 8, next); write32(dir + 12, raw);
        next += padded(raw);
    }
    if (initialized) (void)inflateEnd(&z);
    re_arena_reset(&arena);
    if (err == ESP_OK) write32(out + head + 8, CHECK_ADJUST - checksum(out, dst_size));
    return err;
}
