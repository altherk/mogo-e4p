/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：有界 ZIP64 元数据解码（PKWARE APPNOTE §4.3.14–16、§4.5.3）。
 * English: Bounded ZIP64 metadata decoding (PKWARE APPNOTE §4.3.14–16, §4.5.3).
 * 冻结：先验证 64 位取值再缩窄；不支持跨盘。
 * Frozen: Validate 64-bit values before narrowing; do not support spanned archives.
 */
#include "re_zip.h"
#include <string.h>

static uint16_t le16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t le32(const uint8_t *p) {
    return le16(p) | ((uint32_t)le16(p + 2) << 16);
}

static uint64_t le64(const uint8_t *p) {
    return le32(p) | ((uint64_t)le32(p + 4) << 32);
}

bool re_zip_directory64(re_zip_read_at_fn read_at, void *ctx, uint32_t classic_at,
                        const uint8_t classic[22], re_zip_directory_t *out) {
    uint8_t locator[20], record[56];
    if (classic_at < sizeof(locator) || le16(classic + 4) || le16(classic + 6)) return false;
    uint32_t locator_at = classic_at - sizeof(locator);
    if (!read_at(ctx, locator_at, locator, sizeof(locator)) || le32(locator) != UINT32_C(0x07064b50) ||
        le32(locator + 4) != 0 || le32(locator + 16) != 1) return false;
    uint64_t record_at = le64(locator + 8);
    if (record_at > locator_at || locator_at - record_at < sizeof(record) ||
        !read_at(ctx, (uint32_t)record_at, record, sizeof(record)) ||
        le32(record) != UINT32_C(0x06064b50) || le64(record + 4) != locator_at - record_at - 12 ||
        le32(record + 16) || le32(record + 20)) return false;

    uint64_t count = le64(record + 32), size = le64(record + 40), offset = le64(record + 48);
    if (le64(record + 24) != count || count > UINT32_MAX || offset > record_at || size != record_at - offset ||
        (le16(classic + 8) != UINT16_MAX && le16(classic + 8) != count) ||
        (le16(classic + 10) != UINT16_MAX && le16(classic + 10) != count) ||
        (le32(classic + 12) != UINT32_MAX && le32(classic + 12) != size) ||
        (le32(classic + 16) != UINT32_MAX && le32(classic + 16) != offset)) return false;

    *out = (re_zip_directory_t){(uint32_t)offset, (uint32_t)size, (uint32_t)count, (uint32_t)record_at};
    return true;
}

static bool resolve_u32(const uint8_t **data, size_t *len, uint32_t *field) {
    if (*field != UINT32_MAX) return true;
    if (*len < 8 || le32(*data + 4) != 0) return false;
    *field = le32(*data);
    *data += 8;
    *len -= 8;
    return true;
}

bool re_zip_entry64(const uint8_t *data, size_t len, re_zip_entry_fields_t *fields) {
    re_zip_entry_fields_t resolved = *fields;
    if (!resolve_u32(&data, &len, &resolved.unpacked) || !resolve_u32(&data, &len, &resolved.packed) ||
        !resolve_u32(&data, &len, &resolved.offset)) return false;
    if (resolved.disk == UINT16_MAX) {
        if (len != 4 || le32(data) != 0) return false;
        resolved.disk = 0;
        len = 0;
    }
    if (len || resolved.disk) return false;
    *fields = resolved;
    return true;
}

static bool digit(unsigned char c) { return c >= '0' && c <= '9'; }

int re_zip_natural_compare(const char *a, const char *b) {
    const unsigned char *pa = (const unsigned char *)a, *pb = (const unsigned char *)b;
    while (*pa && *pb) {
        if (digit(*pa) && digit(*pb)) {
            while (*pa == '0') ++pa;
            while (*pb == '0') ++pb;
            const unsigned char *ea = pa, *eb = pb;
            while (digit(*ea)) ++ea;
            while (digit(*eb)) ++eb;
            if (ea - pa != eb - pb) return ea - pa < eb - pb ? -1 : 1;
            while (pa < ea) {
                unsigned char ca = *pa++, cb = *pb++;
                if (ca != cb) return ca < cb ? -1 : 1;
            }
        } else {
            unsigned char ca = *pa++, cb = *pb++;
            ca = re_zip_path_fold(ca);
            cb = re_zip_path_fold(cb);
            if (ca != cb) return ca < cb ? -1 : 1;
        }
    }
    if (*pa || *pb) return *pa ? 1 : -1;
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a - (unsigned char)*b;
}

/* ---- 包内路径 / In-archive paths ---- */

unsigned char re_zip_path_fold(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}

static bool alpha(unsigned char c) {
    c = re_zip_path_fold(c);
    return c >= 'a' && c <= 'z';
}

static int hex_digit(unsigned char c) {
    if (digit(c)) return c - '0';
    c = re_zip_path_fold(c);
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static bool path_decode(const char *src, bool escapes, bool fragment, char decoded[RE_ZIP_PATH_CAP]) {
    size_t used = 0;
    for (const char *p = src; *p && (!fragment || *p != '#'); ++p) {
        unsigned char c = (unsigned char)*p;
        if (escapes && c == '%') {
            if (!p[1] || !p[2]) return false;
            int hi = hex_digit(p[1]), lo = hex_digit(p[2]);
            if (hi < 0 || lo < 0) return false;
            c = (unsigned char)((hi << 4) | lo);
            p += 2;
        }
        if (c < 32 || c == 127 || c == '?' || used + 1 >= RE_ZIP_PATH_CAP) return false;
        decoded[used++] = (char)(c == '\\' ? '/' : c);
    }
    decoded[used] = 0;
    if (decoded[0] == '/') return false;
    bool scheme = alpha((unsigned char)decoded[0]);
    for (const unsigned char *p = (const unsigned char *)decoded; *p && *p != '/'; ++p) {
        if (*p == ':' && scheme) return false;
        if (!alpha(*p) && !digit(*p) && *p != '+' && *p != '-' && *p != '.') scheme = false;
    }
    return true;
}

static bool path_join(const char *decoded, char out[RE_ZIP_PATH_CAP], size_t length) {
    for (const char *p = decoded; *p;) {
        const char *start = p;
        while (*p && *p != '/') ++p;
        size_t width = (size_t)(p - start);
        if (*p) ++p;
        if (!width || (width == 1 && start[0] == '.')) continue;
        if (width == 2 && start[0] == '.' && start[1] == '.') {
            if (!length) return false;
            while (length && out[length - 1] != '/') --length;
            if (length) --length;
        } else {
            if (length + (length != 0) + width >= RE_ZIP_PATH_CAP) return false;
            if (length) out[length++] = '/';
            memcpy(out + length, start, width);
            length += width;
        }
    }
    out[length] = 0;
    // “./https:...” 去点段后仍不是包内相对资源。
    // Removing dot segments must not expose a URI scheme at the start of the result.
    bool scheme = alpha((unsigned char)out[0]);
    for (const unsigned char *p = (const unsigned char *)out; scheme && *p && *p != '/'; ++p) {
        if (*p == ':') return false;
        if (!alpha(*p) && !digit(*p) && *p != '+' && *p != '-' && *p != '.') scheme = false;
    }
    return length != 0;
}

bool re_zip_path_normalize(const char *path, bool decode_escapes, char out[RE_ZIP_PATH_CAP]) {
    char decoded[RE_ZIP_PATH_CAP];
    return path_decode(path, decode_escapes, false, decoded) && path_join(decoded, out, 0);
}

bool re_zip_path_resolve(const char *base, const char *href, char out[RE_ZIP_PATH_CAP]) {
    char decoded[RE_ZIP_PATH_CAP];
    size_t length = 0;
    if (*base) {
        if (!path_decode(base, false, false, decoded) || !path_join(decoded, out, 0)) return false;
        if (*href == '#') return true;
        const char *slash = strrchr(out, '/');
        if (slash) length = (size_t)(slash - out);
    }
    return *href && path_decode(href, true, true, decoded) && decoded[0] && path_join(decoded, out, length);
}

const char *re_zip_path_basename(const char *path) {
    const char *base = path;
    for (; *path; ++path) if (*path == '/' || *path == '\\') base = path + 1;
    return base;
}
