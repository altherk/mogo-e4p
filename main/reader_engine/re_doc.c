/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：有界文件头探测；不读取记录表和正文到内存。
 * English: Bounded file-header probe without allocating a record table or loading the body.
 * 冻结：混合书默认入口保留存量坐标；仅可显式打开已验证的 KF8 分支用于双坐标排版。
 * Frozen: Keep existing hybrid coordinates on default open; only open the validated KF8 branch explicitly for dual-coordinate layout.
 * 中文：精排迁移需要读取 KF8，但仅凭文件头不能证明旧书位可转换。
 * English: Enhanced layout needs KF8 access, but a header alone cannot prove old positions are convertible.
 */
#include "re_doc.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static bool read_at(FILE *f, uint32_t offset, void *out, size_t n) {
    return offset <= INT32_MAX && n <= (size_t)INT32_MAX - offset &&
           fseek(f, (long)offset, SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

static bool hybrid_boundary(FILE *file, uint32_t count, uint32_t first, uint32_t second, bool *declared) {
    uint8_t field[20];
    if (second - first < 132u || !read_at(file, first + 20u, field, 4)) return false;
    uint32_t header = be32(field);
    if (header < 116u || header > second - first - 16u ||
        !read_at(file, first + 128u, field, 4) || !(be32(field) & 0x40u)) return false;
    uint32_t at = first + 16u + header;
    if (second - at < 12u || !read_at(file, at, field, 12) || memcmp(field, "EXTH", 4)) return false;
    uint32_t size = be32(field + 4), n = be32(field + 8);
    if (size < 12u || size > second - at || n > 4096u) return false;
    uint32_t end = at + size, boundary = 0;
    for (at += 12u; n; --n) {
        if (end - at < 8u || !read_at(file, at, field, 8)) return false;
        size = be32(field + 4);
        if (size < 8u || size > end - at) return false;
        if (be32(field) == 121u && size == 12u) {
            if (!read_at(file, at + 8u, field, 4)) return false;
            boundary = be32(field);
            *declared = boundary != UINT32_MAX && boundary != 0;
        }
        at += size;
    }
    if (boundary < 2u || boundary >= count - 2u || !read_at(file, 78u + boundary * 8u, field, sizeof(field))) return false;
    uint32_t from = be32(field), to = be32(field + 8), next = be32(field + 16);
    if (from < second || to <= from || to - from != 8u || !read_at(file, from, field, 8) ||
        memcmp(field, "BOUNDARY", 8)) return false;
    return next > to && next - to >= 264u && read_at(file, to + 16u, field, sizeof(field)) &&
           !memcmp(field, "MOBI", 4) && be32(field + 4) >= 248u && be32(field + 4) <= next - to - 16u &&
           read_at(file, to + 36u, field, 4) && be32(field) == 8u;
}

esp_err_t re_doc_detect(const char *path, re_doc_probe_t *out) {
    if (!path || !*path || !out) return ESP_ERR_INVALID_ARG;
    const char *ext = strrchr(path, '.');
    if (!ext) return ESP_ERR_NOT_SUPPORTED;
    re_doc_format_t fallback;
    if (!strcasecmp(ext, ".txt")) fallback = RE_DOC_TXT;
    else if (!strcasecmp(ext, ".epub")) fallback = RE_DOC_EPUB;
    else if (!strcasecmp(ext, ".mobi")) fallback = RE_DOC_MOBI6;
    else if (!strcasecmp(ext, ".azw3")) fallback = RE_DOC_KF8;
    else return ESP_ERR_NOT_SUPPORTED;

    FILE *file = fopen(path, "rb");
    if (!file) return ESP_ERR_NOT_FOUND;
    uint8_t pdb[94];
    size_t len = fread(pdb, 1, sizeof(pdb), file);
    re_doc_probe_t result = {.preferred = fallback, .active = fallback};
    if (len >= 4 && !memcmp(pdb, "PK\x03\x04", 4)) result.preferred = result.active = RE_DOC_EPUB;
    else if (len >= 78 && !memcmp(pdb + 60, "TEXtREAd", 8)) result.preferred = result.active = RE_DOC_PALMDOC;
    else if (len >= 78 && !memcmp(pdb + 60, "BOOKMOBI", 8)) {
        uint32_t count = ((uint32_t)pdb[76] << 8) | pdb[77];
        uint32_t first = len >= sizeof(pdb) ? be32(pdb + 78) : 0,
                 second = len >= sizeof(pdb) ? be32(pdb + 86) : 0;
        uint8_t fields[24];
        if (count >= 2u && first >= 78u + count * 8u && second <= INT32_MAX &&
            second > first && second - first >= 40u &&
            read_at(file, first + 16u, fields, sizeof(fields)) && !memcmp(fields, "MOBI", 4)) {
            uint32_t version = be32(fields + 20);
            bool declared = false;
            result.hybrid = version == 6u && hybrid_boundary(file, count, first, second, &declared);
            result.preferred = version >= 8u || result.hybrid ? RE_DOC_KF8 : RE_DOC_MOBI6;
            result.active = result.hybrid && fallback != RE_DOC_KF8 ? RE_DOC_MOBI6 : result.preferred;
            // 损坏的混合 .azw3 仍由 KF8 拒绝，避免静默切换存量坐标。
            // Keep malformed hybrid .azw3 on KF8 so a bad boundary cannot silently switch coordinates.
            if (declared && fallback == RE_DOC_KF8) result.active = RE_DOC_KF8;
        } else if (fallback == RE_DOC_TXT) {
            // 已知二进制容器损坏时仍交给容器校验，不能把记录当正文文本。
            // Send malformed known containers to the validator, not the plain-text decoder.
            result.preferred = result.active = RE_DOC_MOBI6;
        }
    }
    fclose(file);
    *out = result;
    return ESP_OK;
}

esp_err_t re_doc_probe(const char *path, re_doc_format_t *out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    re_doc_probe_t info;
    esp_err_t err = re_doc_detect(path, &info);
    if (err == ESP_OK) *out = info.active;
    return err;
}

void re_doc_close(re_doc_t *doc) {
    if (!doc) return;
    re_doc_t old = *doc;
    *doc = (re_doc_t){0};
    if (old.ops) old.ops->close(old.state);
}

static esp_err_t open_doc(re_doc_t *doc, const char *path, re_doc_select_fn select, bool alternate) {
    if (!doc) return ESP_ERR_INVALID_ARG;
    re_doc_close(doc);
    if (!select) return ESP_ERR_INVALID_ARG;
    re_doc_probe_t info;
    esp_err_t err = re_doc_detect(path, &info);
    if (err != ESP_OK) return err;
    if (alternate && (!info.hybrid || info.active != RE_DOC_MOBI6)) return ESP_ERR_NOT_SUPPORTED;
    re_doc_format_t format = alternate ? RE_DOC_KF8 : info.active;
    const re_doc_ops_t *ops = select(format);
    if (!ops) return ESP_ERR_NOT_SUPPORTED;
    if (!ops->open || !ops->close || !ops->count || !ops->offset || !ops->total || !ops->kind || !ops->stream) return ESP_ERR_INVALID_ARG;
    void *state = NULL;
    err = ops->open(path, &state);
    if (err != ESP_OK) return err;
    if (!state) return ESP_FAIL;
    *doc = (re_doc_t){.ops = ops, .state = state, .format = format, .hybrid = info.hybrid};
    return ESP_OK;
}

esp_err_t re_doc_open(re_doc_t *doc, const char *path, re_doc_select_fn select) {
    return open_doc(doc, path, select, false);
}

esp_err_t re_doc_open_hybrid_kf8(re_doc_t *doc, const char *path, re_doc_select_fn select) {
    return open_doc(doc, path, select, true);
}

size_t re_doc_count(const re_doc_t *doc) { return doc && doc->ops ? doc->ops->count(doc->state) : 0; }
uint32_t re_doc_offset(const re_doc_t *doc, size_t i) {
    return i < re_doc_count(doc) ? doc->ops->offset(doc->state, i) : 0;
}
uint32_t re_doc_total(const re_doc_t *doc) { return doc && doc->ops ? doc->ops->total(doc->state) : 0; }

re_fragment_kind_t re_doc_fragment_kind(const re_doc_t *doc) {
    return doc && doc->ops ? doc->ops->kind(doc->state) : RE_FRAGMENT_TEXT_UTF8;
}

esp_err_t re_doc_stream_fragment(const re_doc_t *doc, size_t i, re_doc_sink_fn sink, void *ctx) {
    if (!sink || i >= re_doc_count(doc)) return ESP_ERR_INVALID_ARG;
    return doc->ops->stream(doc->state, i, sink, ctx);
}

esp_err_t re_doc_stream_resource(const re_doc_t *doc, size_t i, const char *href, size_t limit,
                                  re_doc_sink_fn sink, void *ctx) {
    if (!sink || !href || !*href || !limit || i >= re_doc_count(doc)) return ESP_ERR_INVALID_ARG;
    if (!doc->ops->resource) return ESP_ERR_NOT_SUPPORTED;
    return doc->ops->resource(doc->state, i, href, limit, sink, ctx);
}

size_t re_doc_resource_size(const re_doc_t *doc,size_t i,const char *href) {
    if (!href || !*href || i>=re_doc_count(doc) || !doc->ops->resource_size) return SIZE_MAX;
    return doc->ops->resource_size(doc->state,i,href);
}

bool re_doc_same_asset(const re_doc_t *doc,const re_doc_t *ref,const char *uri,const char *alias) {
    if (!doc || !ref || (doc!=ref && doc->shadow!=ref) || !doc->ops || !ref->ops ||
        !doc->ops->asset_key || !ref->ops->asset_key || !uri || !alias) return false;
    uint64_t key=doc->ops->asset_key(doc->state,uri);
    return key && key==ref->ops->asset_key(ref->state,alias);
}

bool re_doc_link_target(const re_doc_t *doc,const char *uri,size_t *fragment,uint32_t *source_offset) {
    size_t f;
    uint32_t off;
    if (!doc || !doc->ops || !doc->ops->target || !uri || !fragment || !source_offset ||
        !doc->ops->target(doc->state,uri,&f,&off) || f>=re_doc_count(doc) || off==UINT32_MAX) return false;
    *fragment=f; *source_offset=off;
    return true;
}
