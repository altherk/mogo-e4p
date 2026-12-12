/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：提取 INDX 的 NCX 标签，恢复先序树并限制逐条标题与遍历成本。
 * English: Decode NCX tags from INDX, recover preorder and bound title and traversal costs.
 */
#include "book_palm_ncx.h"
#include "book_palm_toc.h"
#include "html_text.h"
#include "esp_heap_caps.h"
#include "../reader_engine/re_toc.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define NONE UINT16_MAX
#define NO_TAG UINT32_MAX

typedef struct {
    book_palm_ncx_target_t target;
    uint16_t parent, first, last;
    uint16_t child, next;
    uint8_t depth;
    bool visited;
} node_t;

typedef struct {
    node_t *rows;
    size_t used, capacity, limit;
    uint32_t encoding;
} source_t;

static uint32_t value(const kf8_indx_entry_t *item, uint8_t tag) {
    const kf8_indx_tag_t *field = book_kf8_indx_tag(item, tag);
    return field && field->count ? field->values[0] : NO_TAG;
}
static uint16_t row_ref(const kf8_indx_entry_t *item, uint8_t tag, size_t max) {
    uint32_t ref = value(item, tag);
    return ref < max ? (uint16_t)ref : NONE;
}
static esp_err_t read_label(const kf8_cncx_t *cncx, uint32_t offset, uint32_t enc, const char **out) {
    if (!cncx || offset == NO_TAG) return ESP_OK;
    size_t bytes;
    char *decoded = NULL;
    esp_err_t err = book_kf8_cncx_decode_prefix(cncx, offset, enc, 1024, &decoded, &bytes);
    if (err != ESP_OK) return err == ESP_ERR_NO_MEM ? err : ESP_OK;
    err = book_palm_toc_label(&decoded, &bytes);
    if (err == ESP_OK) {
        size_t width = bytes < BOOK_PALM_NCX_TITLE ? bytes : BOOK_PALM_NCX_TITLE - 1;
        while (width < bytes && width && ((uint8_t)decoded[width] & 0xc0) == 0x80) --width;
        while (width && isspace((unsigned char)decoded[width - 1])) --width;
        if (width) {
            char *copy = heap_caps_malloc(width + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!copy) err = ESP_ERR_NO_MEM;
            else { memcpy(copy, decoded, width); copy[width] = 0; *out = copy; }
        }
    }
    free(decoded);
    return err == ESP_ERR_NO_MEM ? err : ESP_OK;
}
static esp_err_t collect(void *ctx, uint32_t index, const kf8_indx_entry_t *item, const kf8_cncx_t *cncx) {
    source_t *s = ctx;
    if (index != s->used || index >= s->limit) return ESP_ERR_INVALID_SIZE;
    if (s->used == s->capacity) {
        size_t next = s->capacity ? s->capacity * 2 : 16;
        if (next > s->limit) next = s->limit;
        node_t *rows = heap_caps_realloc(s->rows, next * sizeof(*rows), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!rows) return ESP_ERR_NO_MEM;
        s->rows = rows; s->capacity = next;
    }
    node_t *n = &s->rows[s->used++];
    const kf8_indx_tag_t *fragment = book_kf8_indx_tag(item, 6);
    uint32_t raw_depth = value(item, 4);
    *n = (node_t){
        .target = {.pos = value(item, 1), .fid = NO_TAG},
        .parent = row_ref(item, 21, s->limit),
        .first = row_ref(item, 22, s->limit), .last = row_ref(item, 23, s->limit),
        .child = NONE, .next = NONE,
        .depth = raw_depth == NO_TAG ? UINT8_MAX : re_toc_bound_level(raw_depth),
    };
    if (fragment && fragment->count >= 2) {
        n->target.fid = fragment->values[0];
        n->target.offset = fragment->values[1];
    }
    return read_label(cncx, value(item, 3), s->encoding, &n->target.title);
}

static esp_err_t build_edges(node_t *rows, size_t num) {
    for (size_t i = 0; i < num; ++i)
        if (rows[i].parent >= num || rows[i].parent == i) rows[i].parent = NONE;
    // 子项的显式 parent 优先。旧书只有 first/last 时，尝试补全，但拒绝病态重叠。
    // Honor explicit parent tags first. Fill old range-only indexes, rejecting pathological overlaps.
    size_t visits = num * 4u;
    for (size_t i = 0; i < num; ++i) {
        if (rows[i].first > rows[i].last || rows[i].last >= num) continue;
        size_t width = rows[i].last - rows[i].first + 1u;
        if (width > visits) return ESP_ERR_INVALID_SIZE;
        visits -= width;
        for (size_t j = rows[i].first; j <= rows[i].last; ++j) {
            if (i != j && rows[j].parent == NONE && (rows[j].depth != 0 || rows[i].depth == UINT8_MAX))
                rows[j].parent = (uint16_t)i;
        }
    }
    uint16_t recent[RE_TOC_LEVELS];
    for (size_t i = 0; i < RE_TOC_LEVELS; ++i) recent[i] = NONE;
    for (size_t i = 0; i < num; ++i) {
        node_t *n = &rows[i];
        if (n->depth == UINT8_MAX) continue;
        if (n->parent == NONE) for (size_t depth = n->depth; depth; --depth) {
            if (recent[depth - 1] != NONE) { n->parent = recent[depth - 1]; break; }
        }
        recent[n->depth] = (uint16_t)i;
        for (size_t depth = n->depth + 1u; depth < RE_TOC_LEVELS; ++depth) recent[depth] = NONE;
    }
    for (size_t i = num; i; --i) {
        node_t *n = &rows[i - 1u];
        if (n->parent == NONE) continue;
        n->next = rows[n->parent].child;
        rows[n->parent].child = (uint16_t)(i - 1u);
    }
    return ESP_OK;
}

static esp_err_t preorder(node_t *rows, size_t num, book_palm_ncx_visit_fn visit, void *ctx) {
    // 破损的环形父链在第二遍提升为根；每项最多访问一次，不用递归。
    // Promote broken parent cycles to roots on pass two, visiting each node at most once without recursion.
    for (unsigned pass = 0; pass < 2; ++pass) for (size_t i = 0; i < num; ++i) {
        if (rows[i].visited || (!pass && rows[i].parent != NONE)) continue;
        uint16_t at = (uint16_t)i;
        size_t named_depth = 0;
        while (true) {
            node_t *n = &rows[at]; n->visited = true;
            if (n->target.title) {
                esp_err_t err = visit(ctx, &n->target, re_toc_bound_level(named_depth));
                if (err != ESP_OK) return err;
                ++named_depth;
            }
            uint16_t child = n->child;
            while (child != NONE && rows[child].visited) child = rows[child].next;
            if (child != NONE) { at = child; continue; }
            while (true) {
                if (rows[at].target.title) --named_depth;
                if (at == i) break;
                uint16_t next = rows[at].next;
                while (next != NONE && rows[next].visited) next = rows[next].next;
                if (next != NONE) { at = next; break; }
                at = rows[at].parent;
            }
            if (at == i) break;
        }
    }
    return ESP_OK;
}

esp_err_t book_palm_ncx_walk(uint32_t rec, uint32_t records, uint32_t encoding, size_t limit,
                              kf8_read_record_fn read_record, void *source,
                              book_palm_ncx_visit_fn visit, void *user) {
    if (rec >= records || !limit || limit >= NONE || !visit) return ESP_ERR_INVALID_ARG;
    source_t s = {.limit = limit, .encoding = encoding};
    esp_err_t err = book_kf8_indx_parse(rec, records, true, read_record, source, collect, &s, NULL);
    if (err == ESP_OK) err = build_edges(s.rows, s.used);
    if (err == ESP_OK) err = preorder(s.rows, s.used, visit, user);
    for (size_t i = 0; i < s.used; ++i) free((void *)s.rows[i].target.title);
    free(s.rows);
    return err;
}
