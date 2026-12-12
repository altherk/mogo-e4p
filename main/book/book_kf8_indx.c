/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：按 PDB 记录流式解析 KF8 INDX / TAGX / IDXT / CNCX，全程有界且零栈大对象。
 * English: Stream-parse KF8 INDX / TAGX / IDXT / CNCX per record with strict bounds and small stack frames.
 */
#include "book_kf8_indx.h"
#include "book_mobi_markup.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include <string.h>

#define KF8_INDX_SUBREC_MAX 256u
#define KF8_INDX_ENTRY_MAX 65536u
#define KF8_INDX_CNCX_REC_MAX 32u
#define KF8_INDX_CNCX_BYTES_MAX (1024u * 1024u)
#define KF8_TAGX_CTRL_MAX 16u
#define KF8_TAGX_DEF_MAX 64u

typedef struct {
    uint8_t id;
    uint8_t nvals;
    uint8_t mask;
    uint8_t eof;
} tagx_def_t;

typedef struct {
    uint8_t *data;
    size_t len;
} cncx_chunk_t;

struct kf8_cncx {
    cncx_chunk_t *chunks;
    size_t count;
};

static uint16_t be16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void *psram_alloc(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

/* 中文：解析大端前向变长无符号整数（高位继续、bit7=1 终止）。
 * English: Decode a forward big-endian variable-width integer (bit 7 marks the final byte). */
static bool vwi_fwd(const uint8_t *buf, size_t end, size_t *pos, uint32_t *out) {
    uint32_t value = 0;
    for (unsigned step = 0; step < 5u; ++step) {
        if (*pos >= end) return false;
        uint8_t b = buf[(*pos)++];
        if (value > (UINT32_MAX >> 7)) return false;
        value = (value << 7) | (uint32_t)(b & 0x7fu);
        if (b & 0x80u) {
            *out = value;
            return true;
        }
    }
    return false;
}

static void cncx_free(kf8_cncx_t *cncx) {
    if (!cncx) return;
    if (cncx->chunks) {
        for (size_t i = 0; i < cncx->count; ++i) free(cncx->chunks[i].data);
        free(cncx->chunks);
    }
    cncx->chunks = NULL;
    cncx->count = 0;
}

const kf8_indx_tag_t *book_kf8_indx_tag(const kf8_indx_entry_t *entry, uint8_t tag_id) {
    if (!entry) return NULL;
    for (size_t i = 0; i < entry->tag_count; ++i) {
        if (entry->tags[i].id == tag_id) return &entry->tags[i];
    }
    return NULL;
}

esp_err_t book_kf8_cncx_decode_prefix(const kf8_cncx_t *cncx, uint32_t offset, uint32_t encoding,
                                      size_t max_source, char **out, size_t *out_len) {
    if (!out || !out_len) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    *out_len = 0;
    if (!cncx || !cncx->chunks) return ESP_ERR_NOT_FOUND;
    uint32_t rec_idx = offset >> 16;
    size_t pos = offset & 0xffffu;
    if (rec_idx >= cncx->count) return ESP_ERR_INVALID_SIZE;
    const cncx_chunk_t *chunk = &cncx->chunks[rec_idx];
    uint32_t str_len = 0;
    if (!vwi_fwd(chunk->data, chunk->len, &pos, &str_len)) return ESP_ERR_INVALID_SIZE;
    if (str_len > chunk->len - pos) return ESP_ERR_INVALID_SIZE;
    size_t len = str_len < max_source ? str_len : max_source;
    if (encoding == 65001) while (len && len < str_len && (chunk->data[pos + len] & 0xc0) == 0x80) --len;
    return book_mobi_decode((const char *)(chunk->data + pos), len, encoding, out, out_len);
}

esp_err_t book_kf8_cncx_decode(const kf8_cncx_t *cncx, uint32_t offset, uint32_t encoding,
                               char **out, size_t *out_len) {
    return book_kf8_cncx_decode_prefix(cncx, offset, encoding, SIZE_MAX, out, out_len);
}

typedef struct {
    uint8_t id;
    uint8_t nvals;
    uint8_t count;
    bool has_vbytes;
} pending_tag_t;

static esp_err_t parse_entry(const uint8_t *eb, size_t eb_len,
                             const tagx_def_t *defs, size_t def_count, uint32_t ctrl_bytes,
                             kf8_indx_entry_t *out) {
    memset(out, 0, sizeof(*out));
    if (!eb_len) return ESP_ERR_INVALID_SIZE;
    size_t name_len = eb[0];
    if (name_len > eb_len - 1u) return ESP_ERR_INVALID_SIZE;
    out->name = (const char *)(eb + 1u);
    out->name_len = name_len;
    size_t pos = 1u + name_len;
    if (!def_count || !ctrl_bytes) return ESP_OK;
    if (ctrl_bytes > eb_len - pos) return ESP_ERR_INVALID_SIZE;
    const uint8_t *ctrl = eb + pos;
    pos += ctrl_bytes;

    pending_tag_t pending[KF8_TAGX_DEF_MAX];
    size_t pending_count = 0;
    uint32_t cidx = 0;
    for (size_t i = 0; i < def_count; ++i) {
        if (defs[i].eof == 1u) {
            ++cidx;
            continue;
        }
        if (cidx >= ctrl_bytes) return ESP_ERR_INVALID_SIZE;
        uint8_t mask = defs[i].mask;
        if (!mask) continue;
        uint8_t val = (uint8_t)(ctrl[cidx] & mask);
        if (!val) continue;
        unsigned shift = 0;
        uint8_t m = mask;
        while ((m & 1u) == 0u) { m >>= 1; ++shift; }
        val >>= shift;
        uint8_t maxv = (uint8_t)(mask >> shift);
        pending_tag_t p = {.id = defs[i].id, .nvals = defs[i].nvals};
        if ((mask & (mask - 1u)) == 0u) {
            p.count = 1u;
            p.has_vbytes = false;
        } else if (val == maxv) {
            p.count = 0u;
            p.has_vbytes = true;
        } else {
            p.count = val;
            p.has_vbytes = false;
        }
        pending[pending_count++] = p;
    }

    for (size_t i = 0; i < pending_count; ++i) {
        kf8_indx_tag_t *slot = out->tag_count < KF8_INDX_TAG_MAX ? &out->tags[out->tag_count] : NULL;
        if (slot) {
            memset(slot, 0, sizeof(*slot));
            slot->id = pending[i].id;
            ++out->tag_count;
        }
        if (pending[i].has_vbytes) {
            uint32_t vbytes = 0;
            if (!vwi_fwd(eb, eb_len, &pos, &vbytes) || vbytes > eb_len - pos) return ESP_ERR_INVALID_SIZE;
            size_t endp = pos + vbytes;
            while (pos < endp) {
                uint32_t val = 0;
                if (!vwi_fwd(eb, endp, &pos, &val)) return ESP_ERR_INVALID_SIZE;
                if (slot && slot->count < KF8_INDX_VAL_MAX) slot->values[slot->count++] = val;
            }
        } else {
            uint32_t total = (uint32_t)pending[i].count * (uint32_t)pending[i].nvals;
            for (uint32_t k = 0; k < total; ++k) {
                uint32_t val = 0;
                if (!vwi_fwd(eb, eb_len, &pos, &val)) return ESP_ERR_INVALID_SIZE;
                if (slot && slot->count < KF8_INDX_VAL_MAX) slot->values[slot->count++] = val;
            }
        }
    }
    return ESP_OK;
}

esp_err_t book_kf8_indx_parse(uint32_t start_rec, uint32_t total_records,
                              bool load_cncx,
                              kf8_read_record_fn read_rec, void *read_ctx,
                              kf8_indx_entry_fn on_entry, void *entry_ctx,
                              uint32_t *out_count) {
    if (out_count) *out_count = 0;
    if (!read_rec || !on_entry || start_rec >= total_records) return ESP_ERR_INVALID_ARG;

    uint8_t *head = NULL;
    size_t head_len = 0;
    esp_err_t err = read_rec(read_ctx, start_rec, &head, &head_len);
    if (err != ESP_OK) return err;

    tagx_def_t *defs = NULL;
    size_t def_count = 0;
    uint32_t ctrl_bytes = 0;
    kf8_cncx_t cncx = {0};
    kf8_indx_entry_t *entry = NULL;
    uint8_t *sub = NULL;

    if (head_len < 56u || memcmp(head, "INDX", 4) != 0) {
        err = ESP_ERR_INVALID_RESPONSE;
        goto done;
    }
    uint32_t hdr_len = be32(head + 4);
    uint32_t sub_recs = be32(head + 24);
    uint32_t total_entries = be32(head + 36);
    uint32_t cncx_recs = be32(head + 52);
    if (hdr_len < 56u || hdr_len > head_len || !sub_recs || sub_recs > KF8_INDX_SUBREC_MAX) {
        err = ESP_ERR_INVALID_SIZE;
        goto done;
    }
    if (total_entries != UINT32_MAX && total_entries > KF8_INDX_ENTRY_MAX) {
        err = ESP_ERR_INVALID_SIZE;
        goto done;
    }
    if (cncx_recs > KF8_INDX_CNCX_REC_MAX ||
        sub_recs > total_records - start_rec - 1u ||
        cncx_recs > total_records - start_rec - 1u - sub_recs) {
        err = ESP_ERR_INVALID_SIZE;
        goto done;
    }

    /* 中文：若主头紧跟 TAGX 区块，解析标签定义；无 TAGX 时仍可读取纯名称条目。
     * English: Parse TAGX definitions when present after the primary header. */
    if (head_len - hdr_len >= 12u && memcmp(head + hdr_len, "TAGX", 4) == 0) {
        uint32_t tagx_len = be32(head + hdr_len + 4);
        ctrl_bytes = be32(head + hdr_len + 8);
        if (tagx_len < 12u || tagx_len > head_len - hdr_len || ((tagx_len - 12u) & 3u) != 0u ||
            ctrl_bytes > KF8_TAGX_CTRL_MAX) {
            err = ESP_ERR_INVALID_SIZE;
            goto done;
        }
        def_count = (tagx_len - 12u) / 4u;
        if (def_count > KF8_TAGX_DEF_MAX) {
            err = ESP_ERR_INVALID_SIZE;
            goto done;
        }
        if (def_count) {
            defs = psram_alloc(def_count * sizeof(*defs));
            if (!defs) { err = ESP_ERR_NO_MEM; goto done; }
            for (size_t i = 0; i < def_count; ++i) {
                const uint8_t *p = head + hdr_len + 12u + i * 4u;
                defs[i] = (tagx_def_t){p[0], p[1], p[2], p[3]};
            }
        }
    }
    free(head);
    head = NULL;

    /* 中文：按需预载 CNCX 文本记录，总容量上限 1 MiB。
     * English: Optionally preload CNCX text records, capped at 1 MiB total. */
    if (load_cncx && cncx_recs) {
        cncx.chunks = psram_alloc(cncx_recs * sizeof(*cncx.chunks));
        if (!cncx.chunks) { err = ESP_ERR_NO_MEM; goto done; }
        memset(cncx.chunks, 0, cncx_recs * sizeof(*cncx.chunks));
        cncx.count = cncx_recs;
        size_t total_cncx = 0;
        for (uint32_t c = 0; c < cncx_recs; ++c) {
            err = read_rec(read_ctx, start_rec + 1u + sub_recs + c, &cncx.chunks[c].data, &cncx.chunks[c].len);
            if (err != ESP_OK) goto done;
            if (cncx.chunks[c].len > KF8_INDX_CNCX_BYTES_MAX - total_cncx) {
                err = ESP_ERR_INVALID_SIZE;
                goto done;
            }
            total_cncx += cncx.chunks[c].len;
        }
    }

    entry = psram_alloc(sizeof(*entry));
    if (!entry) { err = ESP_ERR_NO_MEM; goto done; }

    uint32_t emitted = 0;
    for (uint32_t s = 0; s < sub_recs; ++s) {
        size_t sub_len = 0;
        err = read_rec(read_ctx, start_rec + 1u + s, &sub, &sub_len);
        if (err != ESP_OK) goto done;
        if (sub_len < 28u || memcmp(sub, "INDX", 4) != 0) {
            err = ESP_ERR_INVALID_RESPONSE;
            goto done;
        }
        uint32_t sh_len = be32(sub + 4);
        uint32_t idxt_off = be32(sub + 20);
        uint32_t count = be32(sub + 24);
        if (sh_len < 28u || idxt_off < sh_len || idxt_off > sub_len || sub_len - idxt_off < 4u ||
            memcmp(sub + idxt_off, "IDXT", 4) != 0) {
            err = ESP_ERR_INVALID_SIZE;
            goto done;
        }
        if (count > KF8_INDX_ENTRY_MAX - emitted || (size_t)count * 2u > sub_len - idxt_off - 4u) {
            err = ESP_ERR_INVALID_SIZE;
            goto done;
        }
        for (uint32_t k = 0; k < count; ++k) {
            uint16_t start = be16(sub + idxt_off + 4u + (size_t)k * 2u);
            uint16_t stop = k + 1u < count ? be16(sub + idxt_off + 4u + (size_t)(k + 1u) * 2u) : (uint16_t)idxt_off;
            if (start < sh_len || stop <= start || stop > idxt_off) {
                err = ESP_ERR_INVALID_SIZE;
                goto done;
            }
            err = parse_entry(sub + start, (size_t)(stop - start), defs, def_count, ctrl_bytes, entry);
            if (err != ESP_OK) goto done;
            err = on_entry(entry_ctx, emitted, entry, cncx.chunks ? &cncx : NULL);
            if (err != ESP_OK) goto done;
            ++emitted;
        }
        free(sub);
        sub = NULL;
    }
    if (out_count) *out_count = emitted;
    err = ESP_OK;

done:
    free(head);
    free(sub);
    free(defs);
    free(entry);
    cncx_free(&cncx);
    return err;
}
