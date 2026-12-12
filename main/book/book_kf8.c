/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：按 PDB 记录流式读取无 DRM KF8（AZW3），支持纯/混合分支、PalmDOC 与 HUFF/CDIC、
 *       FDST/SKEL/FRAG/NCX 索引、跨章 CSS 缓存、SVG 封面解包与可丢弃 TF 缓存。
 * English: Record-based DRM-free KF8 (AZW3) reader supporting pure/hybrid books, PalmDOC and
 *          HUFF/CDIC, FDST/SKEL/FRAG/NCX indices, cross-chapter CSS caching, SVG unpacking
 *          and disposable SD caches.
 * 冻结：目录保留 INDX 的先序层级与可用分组，不改变已装配正文的偏移。原因：目录展示与续读坐标必须分开。
 * Frozen: Preserve INDX preorder and navigable groups without changing assembled body offsets; TOC presentation is separate from resume coordinates.
 * 冻结：旧整章上限不扩缓冲；仅此前无法载入的超长组装章走流式切片，保留原先可读章的所有分段与字节。
 * Frozen: Do not grow the old flat buffer. Stream formerly unreadable oversized chapters in slices without changing any previously readable segmentation or bytes.
 */
#include "../ui/ui_locale.h"
#include "book_kf8.h"
#include "book_kf8_indx.h"
#include "book_palm_ncx.h"
#include "book_palm_toc.h"
#include "book_kf8_markup.h"
#include "book_mobi_markup.h"
#include "book_index_cache.h"
#include "../image/image_decode.h"
#include "../diagnostics/reader_memory.h"
#include "../reader_engine/re_toc.h"
#include "mobi_codec.h"
#include "esp_heap_caps.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

#define KF8_RECORD_MAX 32768u
#define KF8_RECORD_BYTES 65536u
#define KF8_TEXT_MAX (64u * 1024u * 1024u)
#define KF8_META_MAX (1024u * 1024u)
#define KF8_FLOW_MAX 1024u
#define KF8_CHAPTER_MAX 8192u
#define KF8_NAV_MAX 8192u
#define KF8_FRAG_MAX 65536u
#define KF8_SPLIT_THRESHOLD (512u * 1024u)
#define KF8_SPLIT_TARGET (128u * 1024u)
#define KF8_FALLBACK_SEG_TARGET (96u * 1024u)
#define KF8_FALLBACK_SEG_MAX (256u * 1024u)
#define KF8_CSS_CACHE_MAX (64u * 1024u)
#define KF8_TITLE_CAP 160u
#define KF8_CACHE_VERSION 3u
#define KF8_META_CACHE_VERSION 1u
#define KF8_TOC_PROBE_CHAPTERS 12u
#define KF8_TOC_CHAPTER_BYTES (256u * 1024u)
#define KF8_TOC_PROBE_TOTAL (512u * 1024u)
#define KF8_TOC_ANCHORS 1024u
#define KF8_PATH_CAP 512u
#define KF8_TEXT_BLOCK_MIN 4096u
#define KF8_HUFF_CDIC_REC_MAX 64u

typedef struct { uint32_t offset, raw, len; } kf8_record_t;
typedef struct { uint32_t start, end; } kf8_flow_t;
typedef struct { uint32_t skel_ins, raw_off, len; } kf8_frag_t;
typedef struct {
    uint32_t skel_pos;
    uint32_t skel_len;
    uint32_t frag_first;
    uint32_t frag_count;
    uint32_t assembled_len;
    uint32_t byte_offset;
} kf8_chapter_t;
typedef struct {
    uint16_t chapter; ///< UINT16_MAX 为无正文坐标的组 / UINT16_MAX for a group without a destination
    uint8_t level; ///< 深度，自零起 / Zero-based depth
    uint32_t source_offset;
    const char *title;
} kf8_nav_t;
typedef struct kf8_text_block {
    struct kf8_text_block *next;
    size_t used, cap;
    char data[];
} kf8_text_block_t;
typedef struct { char title[256], author[160]; } kf8_meta_t;

struct book_kf8 {
    FILE *file;
    uint32_t size, records, kf8_base, boundary;
    uint32_t text_records, header_text, total_text, total_bytes, encoding;
    uint32_t first_image, cover, huff_rec, huff_cnt;
    uint32_t fdst_rec, fdst_cnt, ncx_rec, frag_rec, skel_rec, oth_rec;
    uint16_t compression, extra;
    uint32_t fingerprint;
    kf8_record_t *record;
    mobi_huff_ctx_t *huff;
    kf8_flow_t *flows;
    size_t flow_count;
    kf8_frag_t *frags;
    size_t frag_count, frag_cap;
    kf8_chapter_t *chapters;
    size_t chapter_count, chapter_cap;
    kf8_nav_t *navigation;
    size_t nav_count, nav_cap;
    kf8_text_block_t *text_blocks, *text_last;
    char *css_cache;
    size_t css_cache_len;
    uint16_t css_cache_flows[KF8_CSS_FLOW_MAX];
    size_t css_cache_flow_count;
    kf8_meta_t metadata;
    char path[KF8_PATH_CAP];
};

static uint16_t be16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void *allocate(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

static esp_err_t read_at(book_kf8_t *b, uint32_t offset, void *out, size_t size) {
    if (offset > b->size || size > b->size - offset) return ESP_ERR_INVALID_SIZE;
    return fseek(b->file, (long)offset, SEEK_SET) == 0 && fread(out, 1, size, b->file) == size ? ESP_OK : ESP_FAIL;
}

static bool grow(void **array, size_t *capacity, size_t count, size_t item_size, size_t limit) {
    if (count < *capacity) return true;
    if (count >= limit) return false;
    size_t cap = *capacity ? *capacity * 2u : 16u;
    if (cap > limit) cap = limit;
    void *p = heap_caps_realloc(*array, cap * item_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) return false;
    *array = p;
    *capacity = cap;
    return true;
}

/* ---- 标题池 / Pooled strings ---- */

static const char *text_intern(book_kf8_t *b, const char *s, size_t len) {
    if (!s) return "";
    if (len >= KF8_TITLE_CAP) {
        len = KF8_TITLE_CAP - 1u;
        while (len && ((uint8_t)s[len] & 0xc0u) == 0x80u) --len;
    }
    kf8_text_block_t *blk = b->text_last;
    if (!blk || blk->cap - blk->used < len + 1u) {
        size_t cap = len + 1u > KF8_TEXT_BLOCK_MIN ? len + 1u : KF8_TEXT_BLOCK_MIN;
        kf8_text_block_t *next = allocate(sizeof(*next) + cap);
        if (!next) return NULL;
        next->next = NULL;
        next->used = 0;
        next->cap = cap;
        if (blk) blk->next = next;
        else b->text_blocks = next;
        b->text_last = next;
        blk = next;
    }
    char *at = blk->data + blk->used;
    if (len) memcpy(at, s, len);
    at[len] = 0;
    blk->used += len + 1u;
    return at;
}

static void text_pool_free(book_kf8_t *b) {
    kf8_text_block_t *blk = b->text_blocks;
    while (blk) {
        kf8_text_block_t *next = blk->next;
        free(blk);
        blk = next;
    }
    b->text_blocks = b->text_last = NULL;
}

static esp_err_t read_record_alloc(void *ctx, uint32_t rec_index, uint8_t **out_data, size_t *out_len) {
    book_kf8_t *b = ctx;
    *out_data = NULL;
    *out_len = 0;
    if (rec_index >= b->records) return ESP_ERR_INVALID_SIZE;
    size_t len = b->record[rec_index + 1u].offset - b->record[rec_index].offset;
    if (!len || len > KF8_META_MAX) return ESP_ERR_INVALID_SIZE;
    uint8_t *buf = allocate(len);
    if (!buf) return ESP_ERR_NO_MEM;
    esp_err_t err = read_at(b, b->record[rec_index].offset, buf, len);
    if (err != ESP_OK) {
        free(buf);
        return err;
    }
    *out_data = buf;
    *out_len = len;
    return ESP_OK;
}

/* ---- 头部与混合分支解析 / Header and hybrid branch parsing ---- */

typedef struct {
    char title[256];
    char author[160];
    uint32_t cover_off;
    uint32_t thumb_off;
    uint32_t has_fake_cover;
    uint32_t kf8_boundary;
} exth_info_t;

static esp_err_t parse_exth(const uint8_t *head, size_t head_len, uint32_t mobi_len,
                            uint32_t enc, exth_info_t *info) {
    memset(info, 0, sizeof(*info));
    info->cover_off = info->thumb_off = info->kf8_boundary = UINT32_MAX;
    if ((be32(head + 128) & 0x40u) == 0u) return ESP_OK;
    size_t at = 16u + mobi_len;
    if (at > head_len || head_len - at < 12u || memcmp(head + at, "EXTH", 4) != 0) return ESP_ERR_INVALID_SIZE;
    uint32_t exth_len = be32(head + at + 4);
    uint32_t count = be32(head + at + 8);
    if (exth_len < 12u || exth_len > head_len - at || count > 4096u) return ESP_ERR_INVALID_SIZE;
    size_t end = at + exth_len;
    at += 12u;
    for (uint32_t i = 0; i < count; ++i) {
        if (end - at < 8u) return ESP_ERR_INVALID_SIZE;
        uint32_t type = be32(head + at);
        uint32_t n = be32(head + at + 4);
        if (n < 8u || n > end - at) return ESP_ERR_INVALID_SIZE;
        const uint8_t *val = head + at + 8u;
        size_t vlen = n - 8u;
        if (type == 100u && !info->author[0] && vlen) {
            /* 中文：保留首条非空作者，避免多作者合集被末尾别名覆盖。
             * English: Keep the first non-empty author so anthology aliases do not overwrite it. */
            esp_err_t err = book_palm_metadata_text(val, vlen, enc, info->author, sizeof(info->author));
            if (err != ESP_OK) return err;
        } else if (type == 503u && vlen) {
            esp_err_t err = book_palm_metadata_text(val, vlen, enc, info->title, sizeof(info->title));
            if (err != ESP_OK) return err;
        } else if (type == 201u && vlen == 4u) {
            info->cover_off = be32(val);
        } else if (type == 202u && vlen == 4u) {
            info->thumb_off = be32(val);
        } else if (type == 203u && vlen == 4u) {
            info->has_fake_cover = be32(val);
        } else if (type == 121u && vlen == 4u) {
            info->kf8_boundary = be32(val);
        }
        at += n;
    }
    return ESP_OK;
}

static uint32_t rebase_rec(uint32_t base, uint32_t rel, uint32_t total) {
    if (rel == UINT32_MAX || base >= total || rel >= total - base) return UINT32_MAX;
    return base + rel;
}

static esp_err_t headers(const char *path, book_kf8_t **out) {
    *out = NULL;
    if (!path || !*path || strlen(path) >= KF8_PATH_CAP) return ESP_ERR_INVALID_ARG;
    book_kf8_t *b = allocate(sizeof(*b));
    if (!b) return ESP_ERR_NO_MEM;
    memset(b, 0, sizeof(*b));
    b->cover = b->first_image = b->boundary = UINT32_MAX;
    b->fdst_rec = b->ncx_rec = b->frag_rec = b->skel_rec = b->oth_rec = b->huff_rec = UINT32_MAX;
    memcpy(b->path, path, strlen(path) + 1u);

    uint8_t *table = NULL, *head0 = NULL, *head8 = NULL;
    exth_info_t *exth0 = NULL, *exth8 = NULL;
    esp_err_t err = ESP_ERR_NOT_FOUND;

    b->file = fopen(path, "rb");
    if (!b->file) goto fail;
    err = ESP_ERR_INVALID_SIZE;
    if (fseek(b->file, 0, SEEK_END) != 0) goto fail;
    long fsize = ftell(b->file);
    if (fsize < 78 || (uint64_t)fsize > UINT32_MAX) goto fail;
    b->size = (uint32_t)fsize;

    uint8_t pdb[78];
    if ((err = read_at(b, 0, pdb, sizeof(pdb))) != ESP_OK) goto fail;
    err = ESP_ERR_NOT_SUPPORTED;
    if (memcmp(pdb + 60, "BOOKMOBI", 8) != 0) goto fail;
    b->records = be16(pdb + 76);
    err = ESP_ERR_INVALID_SIZE;
    if (b->records < 2u || b->records > KF8_RECORD_MAX || b->records > (b->size - 78u) / 8u) goto fail;

    table = allocate((size_t)b->records * 8u);
    b->record = allocate(((size_t)b->records + 1u) * sizeof(*b->record));
    if (!table || !b->record) { err = ESP_ERR_NO_MEM; goto fail; }
    memset(b->record, 0, ((size_t)b->records + 1u) * sizeof(*b->record));
    if ((err = read_at(b, 78u, table, (size_t)b->records * 8u)) != ESP_OK) goto fail;
    b->fingerprint = re_legacy_hash(re_legacy_hash(2166136261u, pdb, sizeof(pdb)), table, (size_t)b->records * 8u);

    uint32_t previous = 78u + b->records * 8u - 1u;
    for (uint32_t i = 0; i < b->records; ++i) {
        uint32_t off = be32(table + (size_t)i * 8u);
        if (off <= previous || off >= b->size) { err = ESP_ERR_INVALID_SIZE; goto fail; }
        b->record[i].offset = off;
        previous = off;
    }
    b->record[b->records].offset = b->size;
    free(table);
    table = NULL;

    size_t len0 = 0;
    if ((err = read_record_alloc(b, 0, &head0, &len0)) != ESP_OK) goto fail;
    if (len0 < 132u) { err = ESP_ERR_INVALID_SIZE; goto fail; }
    b->fingerprint = re_legacy_hash(b->fingerprint, head0, len0);

    err = ESP_ERR_NOT_SUPPORTED;
    if (memcmp(head0 + 16, "MOBI", 4) != 0 || be16(head0 + 12) != 0u) goto fail;
    uint32_t mobi_len0 = be32(head0 + 20);
    if (mobi_len0 < 116u || mobi_len0 > len0 - 16u) { err = ESP_ERR_INVALID_SIZE; goto fail; }
    if (be32(head0 + 24) != 2u) goto fail;
    uint32_t enc0 = be32(head0 + 28);
    if (enc0 != 65001u && enc0 != 1252u) goto fail;
    uint32_t ver0 = be32(head0 + 36);
    uint32_t r0_first_image = be32(head0 + 108);

    exth0 = allocate(sizeof(*exth0));
    if (!exth0) { err = ESP_ERR_NO_MEM; goto fail; }
    if ((err = parse_exth(head0, len0, mobi_len0, enc0, exth0)) != ESP_OK) goto fail;

    const uint8_t *kf8 = NULL;
    size_t kf8_len = 0;
    uint32_t mobi_len8 = 0;
    const exth_info_t *active_exth = exth0;

    if (ver0 == 8u) {
        b->kf8_base = 0;
        kf8 = head0;
        kf8_len = len0;
        mobi_len8 = mobi_len0;
    } else if (ver0 == 6u) {
        /* 中文：混合 MOBI6+KF8 文件须经 EXTH 121 指向确切的 BOUNDARY 记录，再解析其后 KF8 头。
         * English: Hybrid MOBI6+KF8 files follow EXTH 121 to the BOUNDARY record and read the KF8 header after it. */
        err = ESP_ERR_NOT_SUPPORTED;
        if (exth0->kf8_boundary == UINT32_MAX || exth0->kf8_boundary == 0u ||
            exth0->kf8_boundary + 1u >= b->records) goto fail;
        uint32_t b_idx = exth0->kf8_boundary;
        size_t blen = b->record[b_idx + 1u].offset - b->record[b_idx].offset;
        if (blen != 8u) goto fail;
        uint8_t magic[8];
        if ((err = read_at(b, b->record[b_idx].offset, magic, sizeof(magic))) != ESP_OK) goto fail;
        if (memcmp(magic, "BOUNDARY", 8) != 0) { err = ESP_ERR_NOT_SUPPORTED; goto fail; }
        b->boundary = b_idx;
        b->kf8_base = b_idx + 1u;

        size_t len8 = 0;
        if ((err = read_record_alloc(b, b->kf8_base, &head8, &len8)) != ESP_OK) goto fail;
        if (len8 < 264u) { err = ESP_ERR_INVALID_SIZE; goto fail; }
        b->fingerprint = re_legacy_hash(b->fingerprint, head8, len8);
        err = ESP_ERR_NOT_SUPPORTED;
        if (memcmp(head8 + 16, "MOBI", 4) != 0 || be16(head8 + 12) != 0u) goto fail;
        mobi_len8 = be32(head8 + 20);
        if (mobi_len8 < 248u || mobi_len8 > len8 - 16u) { err = ESP_ERR_INVALID_SIZE; goto fail; }
        if (be32(head8 + 24) != 2u || be32(head8 + 36) != 8u) goto fail;
        uint32_t enc8 = be32(head8 + 28);
        if (enc8 != 65001u && enc8 != 1252u) goto fail;
        exth8 = allocate(sizeof(*exth8));
        if (!exth8) { err = ESP_ERR_NO_MEM; goto fail; }
        if ((err = parse_exth(head8, len8, mobi_len8, enc8, exth8)) != ESP_OK) goto fail;
        kf8 = head8;
        kf8_len = len8;
        active_exth = exth8;
    } else {
        err = ESP_ERR_NOT_SUPPORTED;
        goto fail;
    }

    err = ESP_ERR_NOT_SUPPORTED;
    if (mobi_len8 < 248u || kf8_len < 264u) goto fail;
    b->compression = be16(kf8);
    if (b->compression != 1u && b->compression != 2u && b->compression != 17480u) goto fail;
    b->encoding = be32(kf8 + 28);
    if (b->encoding != 65001u && b->encoding != 1252u) goto fail;
    b->header_text = be32(kf8 + 4);
    b->total_text = b->header_text;
    b->text_records = be16(kf8 + 8);
    b->extra = be16(kf8 + 242);

    err = ESP_ERR_INVALID_SIZE;
    if (!b->header_text || b->header_text > KF8_TEXT_MAX || !b->text_records || !be16(kf8 + 10) ||
        b->text_records >= b->records - b->kf8_base) goto fail;
    for (uint32_t i = 1u; i <= b->text_records; ++i) {
        uint32_t rec = b->kf8_base + i;
        if (b->record[rec + 1u].offset - b->record[rec].offset > KF8_RECORD_BYTES) goto fail;
    }

    /* 中文：组合文件共享 Record 0 指定的绝对首图记录，纯 KF8 直接使用本头 first_image。
     * English: Hybrids share Record 0's absolute first_image; pure KF8 uses its own header field. */
    uint32_t kf8_first_img = be32(kf8 + 108);
    if (kf8_first_img != UINT32_MAX && kf8_first_img < b->records) b->first_image = kf8_first_img;
    else if (r0_first_image != UINT32_MAX && r0_first_image < b->records) b->first_image = r0_first_image;

    if (b->compression == 17480u) {
        uint32_t h_off = be32(kf8 + 112);
        uint32_t h_cnt = be32(kf8 + 116);
        uint32_t h_abs = rebase_rec(b->kf8_base, h_off, b->records);
        if (h_abs == UINT32_MAX || h_cnt < 2u || h_cnt > KF8_HUFF_CDIC_REC_MAX + 1u ||
            h_cnt > b->records - h_abs) {
            err = ESP_ERR_INVALID_SIZE;
            goto fail;
        }
        b->huff_rec = h_abs;
        b->huff_cnt = h_cnt;
    }

    uint32_t fdst_rel = be32(kf8 + 192);
    b->fdst_cnt = be32(kf8 + 196);
    if (fdst_rel != UINT32_MAX && b->fdst_cnt > 1u) {
        b->fdst_rec = rebase_rec(b->kf8_base, fdst_rel, b->records);
        if (b->fdst_rec == UINT32_MAX) { err = ESP_ERR_INVALID_SIZE; goto fail; }
    }
    uint32_t ncx_rel = be32(kf8 + 244);
    uint32_t frag_rel = be32(kf8 + 248);
    uint32_t skel_rel = be32(kf8 + 252);
    uint32_t oth_rel = be32(kf8 + 260);
    if (ncx_rel != UINT32_MAX) b->ncx_rec = rebase_rec(b->kf8_base, ncx_rel, b->records);
    if (frag_rel != UINT32_MAX) b->frag_rec = rebase_rec(b->kf8_base, frag_rel, b->records);
    if (skel_rel != UINT32_MAX) b->skel_rec = rebase_rec(b->kf8_base, skel_rel, b->records);
    if (oth_rel != UINT32_MAX) b->oth_rec = rebase_rec(b->kf8_base, oth_rel, b->records);

    /* 中文：提取书名、作者与封面偏移（组合文件缺失时回退 Record 0）。
     * English: Resolve title, author and cover offset, falling back to Record 0 in hybrids. */
    uint32_t name_off = be32(kf8 + 84), name_len = be32(kf8 + 88);
    if (name_len) {
        if (name_off > kf8_len || name_len > kf8_len - name_off) { err = ESP_ERR_INVALID_SIZE; goto fail; }
        if ((err = book_palm_metadata_text(kf8 + name_off, name_len, b->encoding,
                                 b->metadata.title, sizeof(b->metadata.title))) != ESP_OK) goto fail;
    }
    if (active_exth->title[0]) book_palm_copy_title(active_exth->title, b->metadata.title, sizeof(b->metadata.title));
    else if (exth0->title[0] && !b->metadata.title[0]) book_palm_copy_title(exth0->title, b->metadata.title, sizeof(b->metadata.title));
    if (active_exth->author[0]) book_palm_copy_title(active_exth->author, b->metadata.author, sizeof(b->metadata.author));
    else if (exth0->author[0]) book_palm_copy_title(exth0->author, b->metadata.author, sizeof(b->metadata.author));

    uint32_t cover_off = active_exth->cover_off;
    if (cover_off == UINT32_MAX) cover_off = exth0->cover_off;
    if (cover_off == UINT32_MAX && !active_exth->has_fake_cover) {
        cover_off = active_exth->thumb_off != UINT32_MAX ? active_exth->thumb_off : exth0->thumb_off;
    }
    if (cover_off != UINT32_MAX && b->first_image < b->records && cover_off < b->records - b->first_image) {
        uint32_t cidx = b->first_image + cover_off;
        if (cidx != b->boundary) b->cover = cidx;
    }

    free(head0); free(head8); free(exth0); free(exth8);
    *out = b;
    return ESP_OK;

fail:
    free(table); free(head0); free(head8); free(exth0); free(exth8);
    book_kf8_close(b);
    return err;
}

/* ---- 解压与区间读取 / Record decoding and range reading ---- */

static esp_err_t load_huff(book_kf8_t *b) {
    if (b->compression != 17480u || b->huff) return ESP_OK;
    uint32_t cdic_count = b->huff_cnt - 1u;
    uint8_t *huff_raw = NULL;
    size_t huff_len = 0;
    uint8_t **cdic_raws = allocate(cdic_count * sizeof(*cdic_raws));
    if (cdic_raws) memset(cdic_raws, 0, cdic_count * sizeof(*cdic_raws));
    mobi_codec_slice_t *slices = allocate(cdic_count * sizeof(*slices));
    if (slices) memset(slices, 0, cdic_count * sizeof(*slices));
    esp_err_t err = ESP_ERR_NO_MEM;
    if (!cdic_raws || !slices) goto done;

    if ((err = read_record_alloc(b, b->huff_rec, &huff_raw, &huff_len)) != ESP_OK) goto done;
    for (uint32_t i = 0; i < cdic_count; ++i) {
        if ((err = read_record_alloc(b, b->huff_rec + 1u + i, &cdic_raws[i], &slices[i].len)) != ESP_OK) goto done;
        slices[i].data = cdic_raws[i];
    }
    size_t needed = mobi_codec_huff_needed(slices, cdic_count);
    if (!needed) { err = ESP_ERR_INVALID_RESPONSE; goto done; }
    void *ws = allocate(needed);
    if (!ws) { err = ESP_ERR_NO_MEM; goto done; }
    b->huff = mobi_codec_huff_init(ws, needed, huff_raw, huff_len, slices, cdic_count);
    if (!b->huff) {
        free(ws);
        err = ESP_ERR_INVALID_RESPONSE;
        goto done;
    }
    err = ESP_OK;

done:
    free(huff_raw);
    if (cdic_raws) {
        for (uint32_t i = 0; i < cdic_count; ++i) free(cdic_raws[i]);
        free(cdic_raws);
    }
    free(slices);
    return err;
}

static esp_err_t decode_text_record(book_kf8_t *b, uint32_t text_idx,
                                    uint8_t *compressed, uint8_t *raw, size_t *len) {
    uint32_t rec = b->kf8_base + text_idx;
    size_t n = b->record[rec + 1u].offset - b->record[rec].offset;
    esp_err_t err = read_at(b, b->record[rec].offset, compressed, n);
    if (err != ESP_OK) return err;
    for (int bit = 15; bit > 0; --bit) {
        if ((b->extra & (1u << bit)) == 0u) continue;
        uint32_t size = 0;
        unsigned shift = 0;
        size_t bytes = 0;
        bool terminal = false;
        while (bytes < n && bytes < 4u) {
            uint8_t c = compressed[n - 1u - bytes++];
            size |= (uint32_t)(c & 0x7fu) << shift;
            shift += 7u;
            if (c & 0x80u) { terminal = true; break; }
        }
        if (!terminal || size < bytes || size > n) return ESP_ERR_INVALID_SIZE;
        n -= size;
    }
    if (b->extra & 1u) {
        if (!n) return ESP_ERR_INVALID_SIZE;
        size_t overlap = (size_t)(compressed[n - 1u] & 3u) + 1u;
        if (overlap > n) return ESP_ERR_INVALID_SIZE;
        n -= overlap;
    }
    *len = KF8_RECORD_BYTES;
    if (b->compression == 2u) {
        if (!mobi_codec_palmdoc(raw, len, compressed, n)) return ESP_ERR_INVALID_RESPONSE;
    } else if (b->compression == 17480u) {
        if (!b->huff || !mobi_codec_huff_decode(b->huff, raw, len, compressed, n)) return ESP_ERR_INVALID_RESPONSE;
    } else {
        memcpy(raw, compressed, n);
        *len = n;
    }
    return ESP_OK;
}

typedef struct {
    book_kf8_t *book;
    uint8_t *compressed, *raw;
    uint32_t loaded;
    size_t length;
} kf8_range_reader_t;

static esp_err_t range_reader_init(kf8_range_reader_t *r, book_kf8_t *b) {
    *r = (kf8_range_reader_t){.book = b};
    if (b->compression == 17480u && !b->huff) {
        esp_err_t err = load_huff(b);
        if (err != ESP_OK) return err;
    }
    r->compressed = allocate(KF8_RECORD_BYTES);
    r->raw = allocate(KF8_RECORD_BYTES);
    return r->compressed && r->raw ? ESP_OK : ESP_ERR_NO_MEM;
}
static void range_reader_close(kf8_range_reader_t *r) {
    free(r->compressed); free(r->raw);
}

// 二分查找覆盖记录，重复访问同一记录时复用已解压内容。
// Binary-search intersecting records and reuse the last decoded record on repeated access.
static esp_err_t stream_raw_range(kf8_range_reader_t *reader, uint32_t begin, uint32_t end,
                                  re_doc_sink_fn sink, void *ctx) {
    book_kf8_t *b = reader->book;
    if (begin > end || end > b->total_text) return ESP_ERR_INVALID_SIZE;
    if (begin == end) return ESP_OK;
    uint32_t lo = 1u, hi = b->text_records + 1u;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        const kf8_record_t *r = &b->record[b->kf8_base + mid];
        if (r->raw + r->len <= begin) lo = mid + 1u;
        else hi = mid;
    }
    size_t written = 0;
    for (uint32_t i = lo; i <= b->text_records; ++i) {
        const kf8_record_t *r = &b->record[b->kf8_base + i];
        if (r->raw >= end) break;
        if (r->raw + r->len <= begin) continue;
        if (i != reader->loaded) {
            esp_err_t err = decode_text_record(b, i, reader->compressed, reader->raw, &reader->length);
            if (err != ESP_OK) return err;
            reader->loaded = i;
        }
        if (reader->length < r->len) return ESP_ERR_INVALID_SIZE;
        uint32_t from = r->raw < begin ? begin - r->raw : 0u;
        uint32_t to = r->raw + r->len > end ? end - r->raw : r->len;
        esp_err_t err = sink(ctx, reader->raw + from, to - from);
        if (err != ESP_OK) return err;
        written += to - from;
    }
    return written == end - begin ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

static esp_err_t read_raw_range(book_kf8_t *b, uint32_t begin, uint32_t end, char *out) {
    if (begin > end || end > b->total_text) return ESP_ERR_INVALID_SIZE;
    if (begin == end) return ESP_OK;
    kf8_range_reader_t reader;
    esp_err_t err = range_reader_init(&reader, b);
    if (err == ESP_OK) err = stream_raw_range(&reader, begin, end, book_palm_copy_span, &out);
    range_reader_close(&reader);
    return err;
}

static esp_err_t read_flow_cb(void *ctx, uint32_t flow_index, char **out_data, size_t *out_len, size_t max_bytes) {
    book_kf8_t *b = ctx;
    *out_data = NULL;
    *out_len = 0;
    if (flow_index == 0u || flow_index >= b->flow_count) return ESP_ERR_NOT_FOUND;
    uint32_t s = b->flows[flow_index].start, e = b->flows[flow_index].end;
    if (e < s || e - s > max_bytes) return ESP_ERR_INVALID_SIZE;
    size_t len = e - s;
    if (!len) return ESP_OK;
    char *buf = allocate(len + 1u);
    if (!buf) return ESP_ERR_NO_MEM;
    esp_err_t err = read_raw_range(b, s, e, buf);
    if (err != ESP_OK) {
        free(buf);
        return err;
    }
    buf[len] = 0;
    *out_data = buf;
    *out_len = len;
    return ESP_OK;
}

/* ---- FDST / SKEL / FRAG / NCX 索引构建 / Index builders ---- */

static esp_err_t parse_fdst(book_kf8_t *b) {
    if (b->fdst_rec == UINT32_MAX) {
        b->flows = allocate(sizeof(*b->flows));
        if (!b->flows) return ESP_ERR_NO_MEM;
        b->flows[0] = (kf8_flow_t){0u, b->header_text};
        b->flow_count = 1u;
        b->total_text = b->header_text;
        return ESP_OK;
    }
    uint8_t *raw = NULL;
    size_t len = 0;
    esp_err_t err = read_record_alloc(b, b->fdst_rec, &raw, &len);
    if (err != ESP_OK) return err;
    if (len < 12u || memcmp(raw, "FDST", 4) != 0) {
        free(raw);
        return ESP_ERR_INVALID_RESPONSE;
    }
    uint32_t off = be32(raw + 4);
    uint32_t count = be32(raw + 8);
    if (!count || count > KF8_FLOW_MAX || off < 12u || off > len || (size_t)count * 8u > len - off) {
        free(raw);
        return ESP_ERR_INVALID_SIZE;
    }
    b->flows = allocate((size_t)count * sizeof(*b->flows));
    if (!b->flows) {
        free(raw);
        return ESP_ERR_NO_MEM;
    }
    /* 中文：KindleGen 生成的 KF8 头 text_length 仅计 Flow 0，而 Calibre 计入全部流；
     *       实际解压流总长以 FDST 末流终点为准，且不得小于头 text_length 或超过上限。
     * English: KindleGen sets header text_length to Flow 0 only while Calibre includes all flows;
     *          the actual uncompressed stream length is FDST's final end, bounded by header_text..KF8_TEXT_MAX. */
    uint32_t prev = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t s = be32(raw + off + (size_t)i * 8u);
        uint32_t e = be32(raw + off + (size_t)i * 8u + 4u);
        if (s < prev || e < s || e > KF8_TEXT_MAX) {
            free(raw);
            return ESP_ERR_INVALID_SIZE;
        }
        b->flows[i] = (kf8_flow_t){s, e};
        prev = e;
    }
    free(raw);
    if (b->flows[0].start != 0u || b->flows[0].end == 0u || prev < b->header_text) return ESP_ERR_INVALID_SIZE;
    b->flow_count = count;
    b->total_text = prev;
    return ESP_OK;
}

typedef struct {
    uint32_t frag_count;
    uint32_t pos;
    uint32_t len;
} raw_skel_t;

typedef struct {
    uint32_t insert_pos;
    uint32_t skel_idx;
    uint32_t rel_off;
    uint32_t len;
} raw_frag_t;

typedef struct {
    raw_skel_t *items;
    size_t count, cap;
    uint32_t flow0_end;
} skel_collect_t;

static esp_err_t on_skel_entry(void *ctx, uint32_t index, const kf8_indx_entry_t *entry, const kf8_cncx_t *cncx) {
    (void)index; (void)cncx;
    skel_collect_t *c = ctx;
    const kf8_indx_tag_t *t1 = book_kf8_indx_tag(entry, 1u);
    const kf8_indx_tag_t *t6 = book_kf8_indx_tag(entry, 6u);
    if (!t1 || t1->count < 1u || !t6 || t6->count < 2u) return ESP_ERR_INVALID_RESPONSE;
    uint32_t pos = t6->values[0], len = t6->values[1];
    if (pos > c->flow0_end || len > c->flow0_end - pos) return ESP_ERR_INVALID_SIZE;
    if (!grow((void **)&c->items, &c->cap, c->count, sizeof(*c->items), KF8_CHAPTER_MAX)) {
        return c->count >= KF8_CHAPTER_MAX ? ESP_ERR_INVALID_SIZE : ESP_ERR_NO_MEM;
    }
    c->items[c->count++] = (raw_skel_t){.frag_count = t1->values[0], .pos = pos, .len = len};
    return ESP_OK;
}

typedef struct {
    raw_frag_t *items;
    size_t count, cap;
} frag_collect_t;

static esp_err_t on_frag_entry(void *ctx, uint32_t index, const kf8_indx_entry_t *entry, const kf8_cncx_t *cncx) {
    (void)index; (void)cncx;
    frag_collect_t *c = ctx;
    uint32_t ins = 0;
    if (!book_mobi_number(entry->name, entry->name_len, &ins)) return ESP_ERR_INVALID_RESPONSE;
    const kf8_indx_tag_t *t3 = book_kf8_indx_tag(entry, 3u);
    const kf8_indx_tag_t *t6 = book_kf8_indx_tag(entry, 6u);
    if (!t3 || t3->count < 1u || !t6 || t6->count < 2u) return ESP_ERR_INVALID_RESPONSE;
    if (!grow((void **)&c->items, &c->cap, c->count, sizeof(*c->items), KF8_FRAG_MAX)) {
        return c->count >= KF8_FRAG_MAX ? ESP_ERR_INVALID_SIZE : ESP_ERR_NO_MEM;
    }
    c->items[c->count++] = (raw_frag_t){
        .insert_pos = ins,
        .skel_idx = t3->values[0],
        .rel_off = t6->values[0],
        .len = t6->values[1],
    };
    return ESP_OK;
}

static bool frag_ends_safe_block(book_kf8_t *b, uint32_t raw_off, uint32_t len) {
    if (!len) return false;
    uint32_t tail_len = len > 64u ? 64u : len;
    char tail[65];
    if (read_raw_range(b, raw_off + len - tail_len, raw_off + len, tail) != ESP_OK) return false;
    tail[tail_len] = 0;
    while (tail_len && isspace((unsigned char)tail[tail_len - 1u])) tail[--tail_len] = 0;
    if (!tail_len || tail[tail_len - 1u] != '>') return false;
    static const char *const closers[] = {
        "</p>", "</div>", "</section>", "</blockquote>",
        "</h1>", "</h2>", "</h3>", "</h4>", "</h5>", "</h6>", "</table>", "</ul>", "</ol>"
    };
    for (size_t i = 0; i < sizeof(closers) / sizeof(closers[0]); ++i) {
        size_t n = strlen(closers[i]);
        if (tail_len >= n && !strncasecmp(tail + tail_len - n, closers[i], n)) return true;
    }
    return false;
}

static esp_err_t push_chapter(book_kf8_t *b, uint32_t skel_pos, uint32_t skel_len,
                              uint32_t frag_first, uint32_t frag_count, uint32_t assembled_len) {
    if (!assembled_len || assembled_len > KF8_TEXT_MAX) return ESP_ERR_INVALID_SIZE;
    if (b->total_bytes > UINT32_MAX - assembled_len) return ESP_ERR_INVALID_SIZE;
    if (!grow((void **)&b->chapters, &b->chapter_cap, b->chapter_count, sizeof(*b->chapters), KF8_CHAPTER_MAX)) {
        return b->chapter_count >= KF8_CHAPTER_MAX ? ESP_ERR_INVALID_SIZE : ESP_ERR_NO_MEM;
    }
    b->chapters[b->chapter_count++] = (kf8_chapter_t){
        .skel_pos = skel_pos,
        .skel_len = skel_len,
        .frag_first = frag_first,
        .frag_count = frag_count,
        .assembled_len = assembled_len,
        .byte_offset = b->total_bytes,
    };
    b->total_bytes += assembled_len;
    return ESP_OK;
}

static esp_err_t build_spine_from_skel(book_kf8_t *b) {
    uint32_t flow0_end = b->flows[0].end;
    skel_collect_t skels = {.flow0_end = flow0_end};
    frag_collect_t frags = {0};
    esp_err_t err = book_kf8_indx_parse(b->skel_rec, b->records, false, read_record_alloc, b,
                                        on_skel_entry, &skels, NULL);
    if (err == ESP_OK) {
        err = book_kf8_indx_parse(b->frag_rec, b->records, false, read_record_alloc, b,
                                  on_frag_entry, &frags, NULL);
    }
    if (err != ESP_OK || !skels.count) {
        if (err == ESP_OK) err = ESP_ERR_INVALID_SIZE;
        goto done;
    }

    if (frags.count) {
        b->frags = allocate(frags.count * sizeof(*b->frags));
        if (!b->frags) { err = ESP_ERR_NO_MEM; goto done; }
        b->frag_cap = frags.count;
    }

    size_t fc = 0;
    for (size_t s = 0; s < skels.count; ++s) {
        const raw_skel_t *sk = &skels.items[s];
        if (sk->frag_count > frags.count - fc) { err = ESP_ERR_INVALID_SIZE; goto done; }
        uint32_t prev_frags_len = 0;
        uint32_t prev_ins = 0;
        uint32_t total_len = sk->len;
        for (uint32_t j = 0; j < sk->frag_count; ++j) {
            const raw_frag_t *rf = &frags.items[fc + j];
            if (rf->skel_idx != s) { err = ESP_ERR_INVALID_SIZE; goto done; }
            if (sk->pos + sk->len > flow0_end || rf->rel_off > flow0_end - (sk->pos + sk->len) ||
                rf->len > flow0_end - (sk->pos + sk->len) - rf->rel_off) {
                err = ESP_ERR_INVALID_SIZE;
                goto done;
            }
            if (rf->insert_pos < sk->pos || rf->insert_pos - sk->pos < prev_frags_len) {
                err = ESP_ERR_INVALID_SIZE;
                goto done;
            }
            uint32_t skel_ins = (rf->insert_pos - sk->pos) - prev_frags_len;
            if (skel_ins < prev_ins || skel_ins > sk->len) {
                err = ESP_ERR_INVALID_SIZE;
                goto done;
            }
            b->frags[fc + j] = (kf8_frag_t){
                .skel_ins = skel_ins,
                .raw_off = sk->pos + sk->len + rf->rel_off,
                .len = rf->len,
            };
            prev_ins = skel_ins;
            prev_frags_len += rf->len;
            if (rf->len > UINT32_MAX - total_len) { err = ESP_ERR_INVALID_SIZE; goto done; }
            total_len += rf->len;
        }
        b->frag_count = fc + sk->frag_count;

        /* 中文：常规骨架保持 1 SKEL = 1 章节；超 512 KiB 的巨型单骨架仅在安全闭标签 FRAG 边界再切分。
         * English: Keep 1 SKEL = 1 chapter normally; split oversized (>512 KiB) skeletons only at safe block-closing FRAG bounds. */
        // 超出旧上限的单个骨架不能反复复制；首次新增支持时让原生切片保持其单一章身份。
        // Avoid repeating a skeleton that by itself exceeds the legacy cap; let native slices retain one fragment identity.
        if (total_len <= KF8_SPLIT_THRESHOLD || sk->frag_count <= 1u || sk->len > BOOK_KF8_FLAT_CHAPTER_LIMIT) {
            err = push_chapter(b, sk->pos, sk->len, (uint32_t)fc, sk->frag_count, total_len);
            if (err != ESP_OK) goto done;
        } else {
            uint32_t seg_start = 0;
            uint32_t seg_bytes = sk->len;
            for (uint32_t j = 0; j < sk->frag_count; ++j) {
                uint32_t flen = b->frags[fc + j].len;
                if (seg_bytes + flen > KF8_SPLIT_THRESHOLD && j > seg_start) {
                    err = push_chapter(b, sk->pos, sk->len, (uint32_t)(fc + seg_start), j - seg_start, seg_bytes);
                    if (err != ESP_OK) goto done;
                    seg_start = j;
                    seg_bytes = sk->len;
                }
                seg_bytes += flen;
                if (seg_bytes >= KF8_SPLIT_TARGET && j + 1u < sk->frag_count &&
                    frag_ends_safe_block(b, b->frags[fc + j].raw_off, flen)) {
                    err = push_chapter(b, sk->pos, sk->len, (uint32_t)(fc + seg_start), j + 1u - seg_start, seg_bytes);
                    if (err != ESP_OK) goto done;
                    seg_start = j + 1u;
                    seg_bytes = sk->len;
                }
            }
            if (seg_start < sk->frag_count) {
                err = push_chapter(b, sk->pos, sk->len, (uint32_t)(fc + seg_start),
                                   sk->frag_count - seg_start, seg_bytes);
                if (err != ESP_OK) goto done;
            }
        }
        fc += sk->frag_count;
    }
    if (fc != frags.count || !b->chapter_count) err = ESP_ERR_INVALID_SIZE;

done:
    free(skels.items);
    free(frags.items);
    return err;
}

/* 中文：极少数无 SKEL/FRAG 的极简 KF8 退回按 Flow 0 安全闭段切分。
 * English: Fallback segmentation on Flow 0 for rare minimal KF8 files without SKEL/FRAG. */
static esp_err_t build_spine_fallback(book_kf8_t *b) {
    uint32_t flow0_end = b->flows[0].end;
    uint8_t *compressed = allocate(KF8_RECORD_BYTES);
    uint8_t *raw = allocate(KF8_RECORD_BYTES);
    char *pending = allocate(KF8_RECORD_BYTES + MOBI_TAG_MAX);
    esp_err_t err = ESP_ERR_NO_MEM;
    if (!compressed || !raw || !pending) goto done;
    if ((err = load_huff(b)) != ESP_OK) goto done;

    size_t remaining = 0;
    uint32_t position = 0, cut = 0, read_total = 0;
    bool head = false, hidden = false, visible = false;
    for (uint32_t i = 1u; i <= b->text_records && read_total < flow0_end; ++i) {
        size_t n = 0;
        if ((err = decode_text_record(b, i, compressed, raw, &n)) != ESP_OK) goto done;
        uint32_t rec_len = b->record[b->kf8_base + i].len;
        if (n < rec_len) { err = ESP_ERR_INVALID_SIZE; goto done; }
        uint32_t take = rec_len > flow0_end - read_total ? flow0_end - read_total : rec_len;
        read_total += take;
        memcpy(pending + remaining, raw, take);
        remaining += take;
        bool is_final = read_total >= flow0_end;
        size_t at = 0;
        while (at < remaining) {
            mobi_token_t t;
            size_t used = book_mobi_token(pending + at, remaining - at, is_final, &t);
            if (!used) break;
            if (t.tag && used > MOBI_TAG_MAX) { err = ESP_ERR_INVALID_SIZE; goto done; }
            uint32_t end = position + (uint32_t)t.len;
            if (t.tag) {
                if (!strcmp(t.name, "head")) head = !t.closing;
                if (!strcmp(t.name, "script") || !strcmp(t.name, "style")) hidden = !t.closing;
                if (!head && !hidden && !strcmp(t.name, "img")) visible = true;
                bool pb = !strcmp(t.name, "mbp:pagebreak");
                bool heading = t.name[0] == 'h' && t.name[1] >= '1' && t.name[1] <= '6' && !t.name[2];
                bool safe = t.closing && (!strcmp(t.name, "p") || !strcmp(t.name, "div") ||
                            !strcmp(t.name, "blockquote") || heading);
                if (visible && (pb || (safe && end - cut >= KF8_FALLBACK_SEG_TARGET))) {
                    if (end - cut > KF8_FALLBACK_SEG_MAX) { err = ESP_ERR_INVALID_SIZE; goto done; }
                    if ((err = push_chapter(b, cut, end - cut, 0, 0, end - cut)) != ESP_OK) goto done;
                    cut = end;
                    visible = false;
                }
            } else if (!head && !hidden) {
                for (size_t k = 0; k < t.len; ++k) {
                    if (!isspace((unsigned char)t.bytes[k])) { visible = true; break; }
                }
            }
            position = end;
            if (position - cut > KF8_FALLBACK_SEG_MAX) { err = ESP_ERR_INVALID_SIZE; goto done; }
            at += used;
        }
        remaining -= at;
        if (remaining > MOBI_TAG_MAX) { err = ESP_ERR_INVALID_SIZE; goto done; }
        memmove(pending, pending + at, remaining);
    }
    if (cut < flow0_end) {
        if (flow0_end - cut > KF8_FALLBACK_SEG_MAX) { err = ESP_ERR_INVALID_SIZE; goto done; }
        err = push_chapter(b, cut, flow0_end - cut, 0, 0, flow0_end - cut);
    } else {
        err = b->chapter_count ? ESP_OK : ESP_ERR_INVALID_SIZE;
    }

done:
    free(compressed);
    free(raw);
    free(pending);
    return err;
}

/* ---- NCX 树形先序目录构建 / NCX DFS pre-order TOC ---- */

static bool resolve_ncx_target(const book_kf8_t *b, const book_palm_ncx_target_t *item,
                               uint16_t *out_chap, uint32_t *out_off) {
    if (item->fid < b->frag_count) {
        /* 中文：二分定位包含 fid 的章节，并换算为组装 HTML 内偏移。
         * English: Binary-search the chapter owning fid and compute its assembled HTML offset. */
        size_t lo = 0, hi = b->chapter_count;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2u;
            const kf8_chapter_t *ch = &b->chapters[mid];
            if (ch->frag_first + ch->frag_count <= item->fid) lo = mid + 1u;
            else hi = mid;
        }
        if (lo < b->chapter_count) {
            const kf8_chapter_t *ch = &b->chapters[lo];
            if (item->fid >= ch->frag_first && item->fid < ch->frag_first + ch->frag_count) {
                uint32_t off = b->frags[item->fid].skel_ins;
                for (uint32_t f = ch->frag_first; f < item->fid; ++f) off += b->frags[f].len;
                uint32_t clamped = item->offset <= b->frags[item->fid].len ? item->offset : b->frags[item->fid].len;
                off += clamped;
                if (off >= ch->assembled_len) off = ch->assembled_len - 1u;
                *out_chap = (uint16_t)lo;
                *out_off = off;
                return true;
            }
        }
    }
    if (b->chapter_count && b->flow_count && item->pos < b->flows[0].end) {
        size_t lo = 0, hi = b->chapter_count;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2u;
            if (b->chapters[mid].skel_pos <= item->pos) lo = mid + 1u;
            else hi = mid;
        }
        size_t idx = lo ? lo - 1u : 0u;
        const kf8_chapter_t *ch = &b->chapters[idx];
        uint32_t off = 0;
        if (!ch->frag_count && item->pos >= ch->skel_pos && item->pos - ch->skel_pos < ch->assembled_len) {
            off = item->pos - ch->skel_pos;
        }
        *out_chap = (uint16_t)idx;
        *out_off = off;
        return true;
    }
    return false;
}

static bool kf8_decimal_position(const char *s,uint32_t *fid,uint32_t *off) {
    const char *sep=strchr(s,':');
    return sep && book_mobi_number(s,(size_t)(sep-s),fid) && book_mobi_number(sep+1,strlen(sep+1),off);
}
bool book_kf8_link_target(const book_kf8_t *b,const char *uri,size_t *fragment,uint32_t *offset) {
    uint32_t fid,within;
    if (!b || !uri || !fragment || !offset) return false;
    const bool decimal=!strncmp(uri,"kf8-pos:",8);
    if (!(decimal?kf8_decimal_position(uri+8,&fid,&within):book_kf8_parse_pos_uri(uri,strlen(uri),&fid,&within)) ||
        fid>=b->frag_count || within>=b->frags[fid].len) return false;
    book_palm_ncx_target_t target={.fid=fid,.offset=within,.pos=UINT32_MAX};
    uint16_t chapter;
    if (!resolve_ncx_target(b,&target,&chapter,offset)) return false;
    *fragment=chapter;
    return true;
}

static esp_err_t add_navigation(book_kf8_t *b, uint16_t chap, uint32_t off, uint8_t level,
                                  const char *name, size_t len) {
    if (b->nav_count >= KF8_NAV_MAX) return ESP_OK;
    if (!grow((void **)&b->navigation, &b->nav_cap, b->nav_count, sizeof(*b->navigation), KF8_NAV_MAX))
        return ESP_ERR_NO_MEM;
    const char *title = text_intern(b, name, len);
    if (!title) return ESP_ERR_NO_MEM;
    b->navigation[b->nav_count++] = (kf8_nav_t){
        .chapter = chap, .level = level, .source_offset = off, .title = title,
    };
    return ESP_OK;
}

static esp_err_t emit_ncx_node(void *ctx, const book_palm_ncx_target_t *item, uint8_t level) {
    book_kf8_t *b = ctx;
    uint16_t chap = UINT16_MAX;
    uint32_t off = UINT32_MAX;
    (void)resolve_ncx_target(b, item, &chap, &off);
    return add_navigation(b, chap, off, level, item->title, strlen(item->title));
}

static void prune_empty_groups(book_kf8_t *b) {
    uint8_t next_level = 0;
    for (size_t i = b->nav_count; i; --i) {
        kf8_nav_t *item = &b->navigation[i - 1];
        if (item->chapter == UINT16_MAX && next_level <= item->level) item->title = NULL;
        else next_level = item->level;
    }
    size_t write = 0;
    for (size_t i = 0; i < b->nav_count; ++i)
        if (b->navigation[i].title) b->navigation[write++] = b->navigation[i];
    b->nav_count = write;
    if (!write) { free(b->navigation); b->navigation = NULL; b->nav_cap = 0; }
}

static esp_err_t build_ncx(book_kf8_t *b) {
    if (b->ncx_rec == UINT32_MAX) return ESP_OK;
    esp_err_t err = book_palm_ncx_walk(b->ncx_rec, b->records, b->encoding, KF8_NAV_MAX,
                                      read_record_alloc, b, emit_ncx_node, b);
    if (err == ESP_OK) prune_empty_groups(b);
    else if (!b->nav_count && err != ESP_ERR_NO_MEM) return ESP_OK;
    return err;
}

// 按组装顺序流式读取，目录扫描也可用同一入口读前缀。
// Stream in assembly order; TOC discovery can use the same path for prefixes.
static esp_err_t stream_skeleton(kf8_range_reader_t *reader, const kf8_chapter_t *ch, size_t limit,
                                 re_doc_sink_fn sink, void *ctx) {
    book_kf8_t *b = reader->book;
    uint32_t cursor = 0;
    size_t used = 0;
    if (limit > ch->assembled_len) return ESP_ERR_INVALID_SIZE;
    for (uint32_t j = 0; j <= ch->frag_count && used < limit; ++j) {
        const kf8_frag_t *f = j < ch->frag_count ? &b->frags[ch->frag_first + j] : NULL;
        uint32_t edge = f ? f->skel_ins : ch->skel_len;
        if (edge < cursor || edge > ch->skel_len) return ESP_ERR_INVALID_SIZE;
        size_t gap = edge - cursor;
        if (gap > limit - used) gap = limit - used;
        if (gap) {
            esp_err_t err = stream_raw_range(reader, ch->skel_pos + cursor, ch->skel_pos + cursor + (uint32_t)gap, sink, ctx);
            if (err != ESP_OK) return err;
            used += gap;
        }
        cursor = edge;
        if (!f) break;
        size_t len = f->len < limit - used ? f->len : limit - used;
        if (len) {
            esp_err_t err = stream_raw_range(reader, f->raw_off, f->raw_off + (uint32_t)len, sink, ctx);
            if (err != ESP_OK) return err;
            used += len;
        }
    }
    return used == limit ? ESP_OK : ESP_ERR_INVALID_SIZE;
}

static esp_err_t stream_chapter(book_kf8_t *b, const kf8_chapter_t *ch, size_t limit, re_doc_sink_fn sink, void *ctx) {
    kf8_range_reader_t reader;
    esp_err_t err = range_reader_init(&reader, b);
    if (err == ESP_OK) err = stream_skeleton(&reader, ch, limit, sink, ctx);
    range_reader_close(&reader);
    return err;
}

typedef struct { book_kf8_t *book; const kf8_chapter_t *chapter; } kf8_replay_t;

static esp_err_t replay_kf8(void *ctx,re_doc_sink_fn sink,void *sink_ctx) {
    const kf8_replay_t *r=ctx;
    return stream_chapter(r->book,r->chapter,r->chapter->assembled_len,sink,sink_ctx);
}

re_fragment_kind_t book_kf8_fragment_kind(const book_kf8_t *b) {
    return b->encoding == 1252 ? RE_FRAGMENT_HTML_CP1252 : RE_FRAGMENT_HTML_UTF8;
}

esp_err_t book_kf8_stream(book_kf8_t *b, size_t i, re_doc_sink_fn sink, void *ctx) {
    if (!b || i >= b->chapter_count || !sink) return ESP_ERR_INVALID_ARG;
    const kf8_chapter_t *ch = &b->chapters[i];
    return stream_chapter(b, ch, ch->assembled_len, sink, ctx);
}

typedef struct { const char *key; uint32_t off; uint16_t len; } toc_anchor_t;
typedef struct {
    book_kf8_t *book;
    toc_anchor_t *anchors;
    uint16_t chapter;
} html_toc_t;

static toc_anchor_t *anchor_slot(html_toc_t *toc, const char *key, size_t len) {
    size_t slot = re_legacy_hash(2166136261u, key, len) & (KF8_TOC_ANCHORS - 1);
    for (size_t n = 0; n < KF8_TOC_ANCHORS; ++n, slot = (slot + 1u) & (KF8_TOC_ANCHORS - 1)) {
        toc_anchor_t *cur = &toc->anchors[slot];
        if (!cur->key || (len == cur->len && !memcmp(key, cur->key, len))) return cur;
    }
    return NULL;
}
static bool kf8_toc_target(void *ctx, const mobi_token_t *token, book_palm_toc_target_t *target) {
    html_toc_t *toc = ctx;
    const char *v; size_t n;
    if (!book_mobi_attr(token, "href", &v, &n) || !n) return false;
    uint32_t fid, offset;
    if (book_kf8_parse_pos_uri(v, n, &fid, &offset)) {
        if (fid >= toc->book->frag_count || offset >= toc->book->frags[fid].len) return false;
        book_palm_ncx_target_t pos = {.fid = fid, .offset = offset, .pos = UINT32_MAX};
        uint16_t chapter; uint32_t off;
        if (!resolve_ncx_target(toc->book, &pos, &chapter, &off)) return false;
        *target = (book_palm_toc_target_t){.section = chapter, .byte = off};
        return true;
    }
    if (v[0] == '#' && n > 1) {
        toc_anchor_t *slot = anchor_slot(toc, v + 1, n - 1);
        if (!slot || !slot->key || slot->off == UINT32_MAX) return false;
        *target = (book_palm_toc_target_t){.section = toc->chapter, .byte = slot->off};
        return true;
    }
    return false;
}
static esp_err_t emit_html_title(void *ctx, book_palm_toc_target_t dest, uint8_t level,
                                 const char *title, size_t len, bool *published) {
    html_toc_t *toc = ctx;
    char *utf8 = NULL; size_t bytes;
    esp_err_t err = book_mobi_decode(title, len, toc->book->encoding, &utf8, &bytes);
    if (err != ESP_OK) return err == ESP_ERR_NO_MEM ? err : ESP_OK;
    err = book_palm_toc_label(&utf8, &bytes);
    if (err == ESP_OK) {
        size_t n = bytes < KF8_TITLE_CAP ? bytes : KF8_TITLE_CAP - 1;
        while (n && n < bytes && ((uint8_t)utf8[n] & 0xc0) == 0x80) --n;
        while (n && isspace((unsigned char)utf8[n - 1])) --n;
        if (n) {
            size_t before = toc->book->nav_count;
            err = add_navigation(toc->book, (uint16_t)dest.section, dest.section == UINT32_MAX ? UINT32_MAX : dest.byte,
                                 level, utf8, n);
            *published = toc->book->nav_count > before;
        }
    }
    free(utf8);
    return err == ESP_ERR_NO_MEM ? err : ESP_OK;
}

static size_t token_at(const char *html, size_t len, size_t at, mobi_token_t *token) {
    size_t n = book_mobi_token(html + at, len - at, false, token);
    return n && n <= MOBI_TAG_MAX ? n : 0;
}
static esp_err_t scan_html_toc(book_kf8_t *b, uint16_t chapter, size_t limit, size_t guide) {
    char *html = allocate(limit);
    if (!html) return ESP_ERR_NO_MEM;
    char *cursor = html;
    esp_err_t err = stream_chapter(b, &b->chapters[chapter], limit, book_palm_copy_span, &cursor);
    if (err != ESP_OK) { free(html); return err; }
    size_t start = SIZE_MAX, end = limit;
    for (size_t i = 0, n; i < limit; i += n) {
        mobi_token_t token;
        if (!(n = token_at(html, limit, i, &token))) break;
        if (book_palm_toc_marker(&token)) { start = i + n; break; }
    }
    if (start == SIZE_MAX) {
        if (guide >= limit) { free(html); return ESP_OK; }
        start = guide;
    }
    html_toc_t toc = {.book = b, .chapter = chapter};
    toc.anchors = allocate(KF8_TOC_ANCHORS * sizeof(*toc.anchors));
    if (!toc.anchors) { free(html); return ESP_ERR_NO_MEM; }
    memset(toc.anchors, 0, KF8_TOC_ANCHORS * sizeof(*toc.anchors));
    size_t indexed = 0;
    for (size_t i = 0, n; i < limit && indexed < KF8_TOC_ANCHORS * 3 / 4; i += n) {
        mobi_token_t token;
        if (!(n = token_at(html, limit, i, &token))) break;
        if (!token.tag || token.closing) continue;
        const char *key; size_t len;
        if ((!book_mobi_attr(&token, "id", &key, &len) && !book_mobi_attr(&token, "name", &key, &len)) || !len || len > 255) continue;
        toc_anchor_t *slot = anchor_slot(&toc, key, len);
        if (slot) {
            if (slot->key) slot->off = UINT32_MAX;
            else { *slot = (toc_anchor_t){.key = key, .off = (uint32_t)i, .len = (uint16_t)len}; ++indexed; }
        }
    }
    book_palm_toc_t tree = {0};
    for (size_t i = start, n; i < end && err == ESP_OK; i += n) {
        mobi_token_t token;
        if (!(n = token_at(html, end, i, &token))) break;
        if (token.tag && ((token.closing && (!strcmp(token.name, "nav") || !strcmp(token.name, "body"))) ||
             (tree.any && !tree.lists && !strcmp(token.name, "mbp:pagebreak")))) break;
        err = book_palm_toc_consume(&tree, &token, kf8_toc_target, emit_html_title, &toc);
    }
    free(toc.anchors); free(html);
    if (err == ESP_OK) prune_empty_groups(b);
    return err;
}

static esp_err_t guide_toc_entry(void *ctx, uint32_t index, const kf8_indx_entry_t *entry,
                                   const kf8_cncx_t *cncx) {
    (void)index; (void)cncx;
    uint32_t *fid = ctx;
    if (*fid != UINT32_MAX || entry->name_len != 3 || strncasecmp(entry->name, "toc", 3)) return ESP_OK;
    const kf8_indx_tag_t *tag = book_kf8_indx_tag(entry, 6);
    if (!tag || !tag->count) tag = book_kf8_indx_tag(entry, 3);
    if (tag && tag->count) *fid = tag->values[0];
    return ESP_OK;
}
static esp_err_t build_html_toc(book_kf8_t *b) {
    uint16_t guide_ch = UINT16_MAX;
    if (b->oth_rec != UINT32_MAX) {
        uint32_t fid = UINT32_MAX, guide_pos;
        esp_err_t err = book_kf8_indx_parse(b->oth_rec, b->records, false, read_record_alloc, b,
                                            guide_toc_entry, &fid, NULL);
        if (err == ESP_ERR_NO_MEM) return err;
        book_palm_ncx_target_t pos = {.fid = fid, .pos = UINT32_MAX};
        if (err == ESP_OK && resolve_ncx_target(b, &pos, &guide_ch, &guide_pos)) {
            size_t limit = b->chapters[guide_ch].assembled_len;
            if (limit > KF8_TOC_CHAPTER_BYTES) limit = KF8_TOC_CHAPTER_BYTES;
            err = scan_html_toc(b, guide_ch, limit, guide_pos);
            if (err == ESP_ERR_NO_MEM || b->nav_count) return err;
        }
    }
    size_t scanned = 0;
    for (uint16_t chapter = 0; chapter < b->chapter_count && chapter < KF8_TOC_PROBE_CHAPTERS; ++chapter) {
        if (chapter == guide_ch) continue;
        size_t limit = b->chapters[chapter].assembled_len, room = KF8_TOC_PROBE_TOTAL - scanned;
        if (limit > KF8_TOC_CHAPTER_BYTES) limit = KF8_TOC_CHAPTER_BYTES;
        if (limit > room) limit = room;
        if (!limit) break;
        esp_err_t err = scan_html_toc(b, chapter, limit, SIZE_MAX);
        if (err == ESP_ERR_NO_MEM || b->nav_count) return err;
        scanned += limit;
    }
    return ESP_OK;
}

static esp_err_t build_index(book_kf8_t *b) {
    esp_err_t err = parse_fdst(b);
    if (err != ESP_OK) return err;
    if ((err = load_huff(b)) != ESP_OK) return err;
    uint8_t *compressed = allocate(KF8_RECORD_BYTES);
    uint8_t *raw = allocate(KF8_RECORD_BYTES);
    if (!compressed || !raw) {
        free(compressed);
        free(raw);
        return ESP_ERR_NO_MEM;
    }

    uint32_t total = 0;
#ifdef ESP_PLATFORM
    int64_t began = esp_timer_get_time();
#endif
    for (uint32_t i = 1u; i <= b->text_records; ++i) {
        size_t n = 0;
        if ((err = decode_text_record(b, i, compressed, raw, &n)) != ESP_OK) goto done;
        if (!n || total >= b->total_text) { err = ESP_ERR_INVALID_SIZE; goto done; }
        if (n > b->total_text - total) {
            if (i != b->text_records) { err = ESP_ERR_INVALID_SIZE; goto done; }
            n = b->total_text - total;
        }
        kf8_record_t *rec = &b->record[b->kf8_base + i];
        rec->raw = total;
        rec->len = (uint32_t)n;
        total += (uint32_t)n;
#ifdef ESP_PLATFORM
        if (esp_timer_get_time() - began > 30000000) { err = ESP_ERR_TIMEOUT; goto done; }
        if ((i & 15u) == 0u) vTaskDelay(1);
#endif
    }
    free(compressed); compressed = NULL;
    free(raw); raw = NULL;
    if (total != b->total_text) { err = ESP_ERR_INVALID_SIZE; goto done; }

    if (b->skel_rec != UINT32_MAX && b->frag_rec != UINT32_MAX) {
        err = build_spine_from_skel(b);
    } else {
        err = build_spine_fallback(b);
    }
    if (err != ESP_OK) goto done;
    err = build_ncx(b);
    if (err == ESP_OK && !b->nav_count) err = build_html_toc(b);

done:
    free(compressed);
    free(raw);
    return err;
}

/* ---- 可丢弃 TF 缓存 / Disposable SD caches ---- */

typedef struct {
    uint32_t fingerprint;
    uint32_t text_records;
    uint32_t flows;
    uint32_t frags;
    uint32_t chapters;
    uint32_t navs;
    uint32_t total_bytes;
    uint32_t checksum;
} kf8_cache_t;

typedef struct {
    uint16_t chapter;
    uint16_t title_len;
    uint32_t source_offset;
    uint8_t level;
    uint8_t reserved[3];
} kf8_nav_disk_t;

static uint32_t index_checksum(const book_kf8_t *b) {
    uint32_t h = re_legacy_hash(2166136261u, b->record + b->kf8_base + 1u,
                            (size_t)b->text_records * sizeof(*b->record));
    h = re_legacy_hash(h, b->flows, b->flow_count * sizeof(*b->flows));
    if (b->frag_count) h = re_legacy_hash(h, b->frags, b->frag_count * sizeof(*b->frags));
    h = re_legacy_hash(h, b->chapters, b->chapter_count * sizeof(*b->chapters));
    for (size_t i = 0; i < b->nav_count; ++i) {
        uint16_t tlen = (uint16_t)strlen(b->navigation[i].title);
        kf8_nav_disk_t d = { .chapter = b->navigation[i].chapter, .title_len = tlen,
            .source_offset = b->navigation[i].source_offset, .level = b->navigation[i].level };
        h = re_legacy_hash(h, &d, sizeof(d));
        if (tlen) h = re_legacy_hash(h, b->navigation[i].title, tlen);
    }
    return h;
}

static bool cache_read(book_kf8_t *b, const char *path, const book_index_cache_header_t *key) {
    FILE *file = book_index_cache_open_read(path, key);
    if (!file) return false;
    kf8_cache_t c;
    bool ok = fread(&c, sizeof(c), 1, file) == 1 &&
        c.fingerprint == b->fingerprint &&
        c.text_records == b->text_records &&
        c.flows >= 1u && c.flows <= KF8_FLOW_MAX &&
        c.frags <= KF8_FRAG_MAX &&
        c.chapters >= 1u && c.chapters <= KF8_CHAPTER_MAX &&
        c.navs <= KF8_NAV_MAX &&
        c.total_bytes > 0u;
    kf8_record_t *recs = NULL;
    if (ok) {
        recs = allocate((size_t)c.text_records * sizeof(*recs));
        b->flows = allocate((size_t)c.flows * sizeof(*b->flows));
        if (c.frags) b->frags = allocate((size_t)c.frags * sizeof(*b->frags));
        b->chapters = allocate((size_t)c.chapters * sizeof(*b->chapters));
        if (c.navs) b->navigation = allocate((size_t)c.navs * sizeof(*b->navigation));
        ok = recs && b->flows && (!c.frags || b->frags) && b->chapters && (!c.navs || b->navigation);
    }
    if (ok) {
        ok = fread(recs, sizeof(*recs), c.text_records, file) == c.text_records &&
             fread(b->flows, sizeof(*b->flows), c.flows, file) == c.flows &&
             (!c.frags || fread(b->frags, sizeof(*b->frags), c.frags, file) == c.frags) &&
             fread(b->chapters, sizeof(*b->chapters), c.chapters, file) == c.chapters;
    }
    for (uint32_t i = 0; ok && i < c.navs; ++i) {
        kf8_nav_disk_t d;
        char tbuf[KF8_TITLE_CAP];
        ok = fread(&d, sizeof(d), 1, file) == 1 &&
             (d.chapter < c.chapters || d.chapter == UINT16_MAX) &&
             d.level < RE_TOC_LEVELS && (i ? d.level <= b->navigation[i - 1].level + 1u : !d.level) &&
             !d.reserved[0] && !d.reserved[1] && !d.reserved[2] &&
             d.title_len && d.title_len < KF8_TITLE_CAP && fread(tbuf, 1, d.title_len, file) == d.title_len;
        if (ok) {
            tbuf[d.title_len] = 0;
            ok = !memchr(tbuf, 0, d.title_len) && book_mobi_utf8(tbuf, d.title_len);
        }
        if (ok) {
            const char *interned = text_intern(b, tbuf, d.title_len);
            ok = interned != NULL;
            if (ok) {
                b->navigation[i] = (kf8_nav_t){
                    .chapter = d.chapter,
                    .level = d.level,
                    .source_offset = d.source_offset,
                    .title = interned,
                };
            }
        }
    }
    if (ok) ok = fgetc(file) == EOF;

    uint32_t prev_flow = 0;
    for (uint32_t i = 0; ok && i < c.flows; ++i) {
        if (b->flows[i].start < prev_flow || b->flows[i].end < b->flows[i].start ||
            b->flows[i].end > KF8_TEXT_MAX) ok = false;
        prev_flow = b->flows[i].end;
    }
    if (ok) {
        ok = b->flows[0].start == 0u && b->flows[0].end > 0u && prev_flow >= b->header_text &&
             (b->fdst_rec != UINT32_MAX || (c.flows == 1u && prev_flow == b->header_text));
    }
    uint32_t expected_text = ok ? prev_flow : 0u;
    uint32_t total_text = 0;
    for (uint32_t i = 0; ok && i < c.text_records; ++i) {
        if (recs[i].offset != b->record[b->kf8_base + 1u + i].offset ||
            recs[i].raw != total_text || !recs[i].len || recs[i].len > KF8_RECORD_BYTES ||
            recs[i].len > expected_text - total_text) {
            ok = false;
        } else {
            total_text += recs[i].len;
        }
    }
    if (ok) ok = total_text == expected_text;
    uint32_t flow0_end = ok ? b->flows[0].end : 0u;
    for (uint32_t i = 0; ok && i < c.frags; ++i) {
        if (b->frags[i].raw_off > flow0_end || b->frags[i].len > flow0_end - b->frags[i].raw_off) ok = false;
    }
    uint32_t running_bytes = 0;
    for (uint32_t i = 0; ok && i < c.chapters; ++i) {
        const kf8_chapter_t *ch = &b->chapters[i];
        if (ch->skel_pos > flow0_end || ch->skel_len > flow0_end - ch->skel_pos ||
            ch->frag_first > c.frags || ch->frag_count > c.frags - ch->frag_first ||
            !ch->assembled_len || ch->assembled_len > KF8_TEXT_MAX ||
            ch->byte_offset != running_bytes || ch->assembled_len > UINT32_MAX - running_bytes) {
            ok = false;
        } else {
            uint32_t expected_len = ch->skel_len;
            uint32_t prev_ins = 0;
            for (uint32_t j = 0; j < ch->frag_count; ++j) {
                const kf8_frag_t *f = &b->frags[ch->frag_first + j];
                if (f->skel_ins < prev_ins || f->skel_ins > ch->skel_len ||
                    expected_len > KF8_TEXT_MAX || f->len > KF8_TEXT_MAX - expected_len) {
                    ok = false;
                    break;
                }
                prev_ins = f->skel_ins;
                expected_len += f->len;
            }
            if (expected_len != ch->assembled_len) ok = false;
            running_bytes += ch->assembled_len;
        }
    }
    if (ok) ok = running_bytes == c.total_bytes;
    for (uint32_t i = 0; ok && i < c.navs; ++i) {
        const kf8_nav_t *item = &b->navigation[i];
        if (item->chapter == UINT16_MAX)
            ok = item->source_offset == UINT32_MAX && i + 1 < c.navs && b->navigation[i + 1].level > item->level;
        else ok = item->source_offset < b->chapters[item->chapter].assembled_len;
    }
    if (ok) {
        memcpy(b->record + b->kf8_base + 1u, recs, (size_t)c.text_records * sizeof(*recs));
        b->flow_count = c.flows;
        b->total_text = expected_text;
        b->frag_count = b->frag_cap = c.frags;
        b->chapter_count = b->chapter_cap = c.chapters;
        b->nav_count = b->nav_cap = c.navs;
        b->total_bytes = c.total_bytes;
        ok = index_checksum(b) == c.checksum;
    }
    free(recs);
    fclose(file);
    if (!ok) {
        free(b->flows); b->flows = NULL; b->flow_count = 0;
        free(b->frags); b->frags = NULL; b->frag_count = b->frag_cap = 0;
        free(b->chapters); b->chapters = NULL; b->chapter_count = b->chapter_cap = 0;
        free(b->navigation); b->navigation = NULL; b->nav_count = b->nav_cap = 0;
        text_pool_free(b);
        b->total_text = b->header_text;
        b->total_bytes = 0;
    }
    return ok;
}

static void cache_write(const book_kf8_t *b, const char *path, const book_index_cache_header_t *key) {
    char temp[KF8_PATH_CAP];
    FILE *f = book_index_cache_open_write(path, key, temp, sizeof(temp));
    if (!f) return;
    kf8_cache_t c = {
        .fingerprint = b->fingerprint,
        .text_records = b->text_records,
        .flows = (uint32_t)b->flow_count,
        .frags = (uint32_t)b->frag_count,
        .chapters = (uint32_t)b->chapter_count,
        .navs = (uint32_t)b->nav_count,
        .total_bytes = b->total_bytes,
        .checksum = index_checksum(b),
    };
    bool ok = fwrite(&c, sizeof(c), 1, f) == 1 &&
        fwrite(b->record + b->kf8_base + 1u, sizeof(*b->record), b->text_records, f) == b->text_records &&
        fwrite(b->flows, sizeof(*b->flows), b->flow_count, f) == b->flow_count &&
        (!b->frag_count || fwrite(b->frags, sizeof(*b->frags), b->frag_count, f) == b->frag_count) &&
        fwrite(b->chapters, sizeof(*b->chapters), b->chapter_count, f) == b->chapter_count;
    for (size_t i = 0; ok && i < b->nav_count; ++i) {
        uint16_t tlen = (uint16_t)strlen(b->navigation[i].title);
        kf8_nav_disk_t d = { .chapter = b->navigation[i].chapter, .title_len = tlen,
            .source_offset = b->navigation[i].source_offset, .level = b->navigation[i].level };
        ok = fwrite(&d, sizeof(d), 1, f) == 1 &&
             (!tlen || fwrite(b->navigation[i].title, 1, tlen, f) == tlen);
    }
    book_index_cache_finish_write(f, temp, path, ok);
}

static void metadata_write(const book_kf8_t *b) {
    char path[KF8_PATH_CAP], temp[KF8_PATH_CAP];
    book_index_cache_header_t key;
    if (!book_index_cache_prepare(b->path, "azw3-meta", KF8_META_CACHE_VERSION, path, sizeof(path), &key)) return;
    FILE *f = book_index_cache_open_write(path, &key, temp, sizeof(temp));
    if (!f) return;
    uint32_t checksum = re_legacy_hash(2166136261u, &b->metadata, sizeof(b->metadata));
    bool ok = fwrite(&b->metadata, sizeof(b->metadata), 1, f) == 1 &&
              fwrite(&checksum, sizeof(checksum), 1, f) == 1;
    book_index_cache_finish_write(f, temp, path, ok);
}

/* ---- 跨章 CSS 缓存 / Cross-chapter CSS cache ---- */

static const char *chapter_css(void *ctx,const uint16_t *links,size_t count,bool overflow,
                               size_t *css_len,bool *borrowed) {
    book_kf8_t *b=ctx;
    *css_len=0;
    *borrowed=false;
    if (!count) return NULL;
    if (!overflow && b->css_cache && b->css_cache_flow_count == count &&
        !memcmp(b->css_cache_flows, links, count * sizeof(links[0]))) {
        *css_len = b->css_cache_len;
        *borrowed = true;
        return b->css_cache;
    }
    char *merged = NULL;
    size_t merged_len = 0;
    bool complete = !overflow;
    for (size_t i = 0; i < count; ++i) {
        char *flow_raw = NULL;
        size_t flow_len = 0;
        if (read_flow_cb(b, links[i], &flow_raw, &flow_len, KF8_CSS_FILE_MAX) != ESP_OK || !flow_raw) {
            complete = false;
            continue;
        }
        char *rewritten = NULL;
        size_t rewritten_len = 0;
        esp_err_t rerr = book_kf8_rewrite_css(flow_raw, flow_len, b->first_image,
                                              b->records, b->boundary, &rewritten, &rewritten_len);
        free(flow_raw);
        if (rerr != ESP_OK || !rewritten || !rewritten_len) {
            free(rewritten);
            if (rerr != ESP_OK) complete = false;
            continue;
        }
        if (merged_len >= KF8_CSS_TOTAL_MAX || rewritten_len >= KF8_CSS_TOTAL_MAX - merged_len) {
            free(rewritten);
            complete = false;
            break;
        }
        char *next = heap_caps_realloc(merged, merged_len + rewritten_len + 2u,
                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!next) {
            free(rewritten);
            complete = false;
            break;
        }
        merged = next;
        memcpy(merged + merged_len, rewritten, rewritten_len);
        merged_len += rewritten_len;
        merged[merged_len++] = '\n';
        merged[merged_len] = 0;
        free(rewritten);
    }
    if (!merged || !merged_len) {
        free(merged);
        return NULL;
    }
    *css_len = merged_len;
    if (complete && merged_len <= KF8_CSS_CACHE_MAX) {
        free(b->css_cache);
        b->css_cache = merged;
        b->css_cache_len = merged_len;
        memcpy(b->css_cache_flows, links, count * sizeof(links[0]));
        b->css_cache_flow_count = count;
        *borrowed = true;
        return b->css_cache;
    }
    return merged;
}

/* ---- 公开书源接口 / Public source API ---- */

esp_err_t book_kf8_open(const char *path, book_kf8_t **out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    book_kf8_t *b = NULL;
    esp_err_t err = headers(path, &b);
    if (err != ESP_OK) return err;
    char cache[KF8_PATH_CAP];
    book_index_cache_header_t key;
    bool enabled = book_index_cache_prepare(path, "azw3", KF8_CACHE_VERSION, cache, sizeof(cache), &key);
    if (!enabled || !cache_read(b, cache, &key)) {
        err = build_index(b);
        if (err != ESP_OK) {
            book_kf8_close(b);
            return err;
        }
        if (enabled) cache_write(b, cache, &key);
    }
    metadata_write(b);
    *out = b;
    return ESP_OK;
}

void book_kf8_close(book_kf8_t *b) {
    if (!b) return;
    if (b->file) fclose(b->file);
    free(b->record);
    free(b->huff);
    free(b->flows);
    free(b->frags);
    free(b->chapters);
    free(b->navigation);
    text_pool_free(b);
    free(b->css_cache);
    free(b);
}

size_t book_kf8_chapter_count(const book_kf8_t *b) { return b ? b->chapter_count : 0; }
size_t book_kf8_navigation_count(const book_kf8_t *b) {
    return b ? (b->nav_count ? b->nav_count : b->chapter_count) : 0;
}
size_t book_kf8_navigation_chapter(const book_kf8_t *b, size_t pos) {
    if (!b || pos >= book_kf8_navigation_count(b)) return SIZE_MAX;
    if (!b->nav_count) return pos;
    size_t chapter = b->navigation[pos].chapter;
    return chapter == UINT16_MAX ? SIZE_MAX : chapter;
}
uint8_t book_kf8_navigation_level(const book_kf8_t *b, size_t pos) {
    return b && pos < b->nav_count ? b->navigation[pos].level : 0;
}
size_t book_kf8_navigation_source_offset(const book_kf8_t *b, size_t pos) {
    if (book_kf8_navigation_chapter(b, pos) == SIZE_MAX) return SIZE_MAX;
    return b->nav_count ? b->navigation[pos].source_offset : 0u;
}
esp_err_t book_kf8_navigation_title(const book_kf8_t *b, size_t pos, char *buf, size_t cap) {
    if (!b || pos >= book_kf8_navigation_count(b)) return ESP_ERR_INVALID_ARG;
    return b->nav_count ? book_palm_copy_title(b->navigation[pos].title, buf, cap) : book_kf8_chapter_title(b, pos, buf, cap);
}
esp_err_t book_kf8_chapter_title(const book_kf8_t *b, size_t i, char *buf, size_t cap) {
    if (!b || i >= b->chapter_count) return ESP_ERR_INVALID_ARG;
    for (size_t n = 0; n < b->nav_count; ++n) {
        if (b->navigation[n].chapter == i) return book_palm_copy_title(b->navigation[n].title, buf, cap);
    }
    char name[64];
    snprintf(name, sizeof(name), ui_tr("第%u节"), (unsigned)i + 1u);
    return book_palm_copy_title(name, buf, cap);
}
esp_err_t book_kf8_chapter_name(const book_kf8_t *b, size_t i, char *buf, size_t cap) {
    if (!b || i >= b->chapter_count) return ESP_ERR_INVALID_ARG;
    char name[48];
    snprintf(name, sizeof(name), "kf8-%u.html", (unsigned)i);
    return book_palm_copy_title(name, buf, cap);
}
uint32_t book_kf8_total_bytes(const book_kf8_t *b) { return b ? b->total_bytes : 0; }
uint32_t book_kf8_chapter_byte_offset(const book_kf8_t *b, size_t i) {
    return b && i < b->chapter_count ? b->chapters[i].byte_offset : 0;
}

esp_err_t book_kf8_load_projection(book_kf8_t *b, size_t i, const char *anchor, size_t source_offset,
                               size_t *text_offset, html_text_t *out,html_body_output_t output) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    if (text_offset) *text_offset = 0;
    if (!b || i >= b->chapter_count) return ESP_ERR_INVALID_ARG;

    const kf8_chapter_t *ch = &b->chapters[i];
    if (!ch->assembled_len || ch->assembled_len > BOOK_KF8_FLAT_CHAPTER_LIMIT) return ESP_ERR_INVALID_SIZE;

    kf8_chapter_frag_t *cfrags = ch->frag_count ? allocate((size_t)ch->frag_count * sizeof(*cfrags)) : NULL;
    if (ch->frag_count && !cfrags) return ESP_ERR_NO_MEM;

    // kindle:pos 的相对偏移保持原来的组装字节语义。 / Relative kindle:pos offsets keep the original assembled byte semantics.
    uint32_t inserted = 0;
    for (uint32_t j = 0; j < ch->frag_count; ++j) {
        const kf8_frag_t *f = &b->frags[ch->frag_first + j];
        cfrags[j] = (kf8_chapter_frag_t){
            .frag_id = ch->frag_first + j, .assembled_off = f->skel_ins + inserted, .len = f->len,
        };
        inserted += f->len;
    }

    kf8_replay_t replay={b,ch};
    const book_palm_art_t art={b->first_image,b->records,b->boundary,true};
    const esp_err_t err=book_kf8_project(replay_kf8,&replay,ch->assembled_len,b->encoding,art,cfrags,ch->frag_count,
        read_flow_cb,b,chapter_css,anchor,source_offset,text_offset,out,output);

    if (err == ESP_OK) {
        for (size_t n = 0; n < b->nav_count; ++n) {
            if (b->navigation[n].chapter != i) continue;
            book_palm_mark_heading(out,b->navigation[n].title);
        }
    }

    free(cfrags);
    return err;
}

esp_err_t book_kf8_load_target(book_kf8_t *b, size_t i, const char *anchor, size_t source_offset,
                               size_t *text_offset, html_text_t *out) {
    return book_kf8_load_projection(b,i,anchor,source_offset,text_offset,out,HTML_BODY_FLOW);
}

bool book_kf8_compat_part(const char *path, size_t *chapter_out) {
    if (!path || !*path || strstr(path, "..") || strchr(path, ':')) return false;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    if (strncasecmp(base, "part", 4) != 0) return false;
    const char *digits = base + 4;
    const char *dot = strchr(digits, '.');
    if (!dot || dot == digits || (size_t)(dot - digits) > 6u) return false;
    if (strcasecmp(dot, ".html") != 0 && strcasecmp(dot, ".xhtml") != 0 && strcasecmp(dot, ".htm") != 0) {
        return false;
    }
    uint32_t num = 0;
    if (!book_mobi_number(digits, (size_t)(dot - digits), &num)) return false;
    *chapter_out = (size_t)num;
    return true;
}

/* ---- 图片、封面与独立元数据 / Images, covers and independent metadata ---- */

static bool image_record(const book_kf8_t *b, const char *src, uint32_t *index) {
    if (!b || !src) return false;
    if (strncmp(src,"kf8-",4))
        return book_kf8_resolve_embed_uri(src,strlen(src),b->first_image,b->records,b->boundary,index);
    return book_mobi_number(src+4,strlen(src+4),index) &&
        *index>=b->first_image && *index<b->records && *index!=b->boundary;
}

uint64_t book_kf8_asset_key(const book_kf8_t *b,const char *src) {
    uint32_t index;
    if (!image_record(b,src,&index)) return 0;
    return (uint64_t)b->record[index].offset<<32 | b->record[index+1u].offset;
}

static bool detect_image_signature(const uint8_t *sig, size_t len, bool *is_png, bool *is_jpeg) {
    *is_png = len >= 8u && memcmp(sig, "\x89PNG\r\n\x1a\n", 8) == 0;
    *is_jpeg = len >= 2u && sig[0] == 0xffu && sig[1] == 0xd8u;
    bool webp = len >= 12u && memcmp(sig, "RIFF", 4) == 0 && memcmp(sig + 8, "WEBP", 4) == 0;
    return *is_png || *is_jpeg || webp;
}

static esp_err_t load_image(book_kf8_t *b, uint32_t index, uint8_t **data, size_t *size,
                            bool *png, size_t budget) {
    *data = NULL;
    *size = 0;
    *png = false;
    if (index < b->first_image || index >= b->records || index == b->boundary) return ESP_ERR_NOT_FOUND;
    size_t len = b->record[index + 1u].offset - b->record[index].offset;
    if (len < 12u) return ESP_ERR_INVALID_SIZE;
    size_t free_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    size_t available = free_bytes > 2u * 1024u * 1024u ? free_bytes - 2u * 1024u * 1024u : 0u;
    if (budget > available) budget = available;
    if (len > 4u * 1024u * 1024u || len > budget) return ESP_ERR_NO_MEM;
    uint8_t sig[12];
    esp_err_t err = read_at(b, b->record[index].offset, sig, sizeof(sig));
    if (err != ESP_OK) return err;
    bool is_png = false, is_jpeg = false;
    if (!detect_image_signature(sig, sizeof(sig), &is_png, &is_jpeg)) return ESP_ERR_NOT_SUPPORTED;
    uint8_t *bytes = allocate(len);
    if (!bytes) return ESP_ERR_NO_MEM;
    err = read_at(b, b->record[index].offset, bytes, len);
    if (err != ESP_OK) {
        free(bytes);
        return err;
    }
    *data = bytes;
    *size = len;
    *png = is_png;
    return ESP_OK;
}

esp_err_t book_kf8_image(book_kf8_t *b, size_t chapter, const char *src,
                         uint8_t **data, size_t *size, bool *png) {
    if (!data || !size || !png) return ESP_ERR_INVALID_ARG;
    *data = NULL;
    *size = 0;
    *png = false;
    uint32_t index = 0;
    if (!b || chapter >= b->chapter_count || !image_record(b, src, &index)) return ESP_ERR_NOT_FOUND;
    size_t free_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    return load_image(b, index, data, size, png,
                      free_bytes > 2u * 1024u * 1024u ? free_bytes - 2u * 1024u * 1024u : 0u);
}

esp_err_t book_kf8_image_dimensions(book_kf8_t *b, size_t chapter, const char *src,
                                    unsigned *w, unsigned *h) {
    if (!w || !h) return ESP_ERR_INVALID_ARG;
    *w = *h = 0;
    uint32_t index = 0;
    if (!b || chapter >= b->chapter_count || !image_record(b, src, &index)) return ESP_ERR_NOT_FOUND;
    size_t full_len = b->record[index + 1u].offset - b->record[index].offset;
    if (full_len < 12u) return ESP_ERR_INVALID_SIZE;
    static const size_t probe_caps[] = {1024u, KF8_RECORD_BYTES};
    esp_err_t err = ESP_ERR_NOT_SUPPORTED;
    bool retry_full_jpeg = false;
    for (size_t pass = 0; pass < sizeof(probe_caps) / sizeof(probe_caps[0]); ++pass) {
        size_t len = full_len < probe_caps[pass] ? full_len : probe_caps[pass];
        uint8_t *data = allocate(len);
        if (!data) return ESP_ERR_NO_MEM;
        err = read_at(b, b->record[index].offset, data, len);
        bool is_png = false, is_jpeg = false;
        bool retry_next = false;
        if (err == ESP_OK) {
            bool supported = detect_image_signature(data, len, &is_png, &is_jpeg);
            if (!supported || !book_image_dimensions(data, len, is_png, w, h) || !*w || !*h) {
                *w = *h = 0;
                err = ESP_ERR_NOT_SUPPORTED;
                if (is_jpeg && full_len > len) {
                    if (pass == 0u) retry_next = true;
                    else retry_full_jpeg = true;
                }
            }
        }
        free(data);
        if (err != ESP_ERR_NOT_SUPPORTED || !retry_next) break;
    }
    if (err == ESP_ERR_NOT_SUPPORTED && retry_full_jpeg) {
        uint8_t *image = NULL;
        size_t bytes = 0;
        bool image_png = false;
        err = book_kf8_image(b, chapter, src, &image, &bytes, &image_png);
        if (err == ESP_OK && (!book_image_dimensions(image, bytes, image_png, w, h) || !*w || !*h)) {
            *w = *h = 0;
            err = ESP_ERR_NOT_SUPPORTED;
        }
        free(image);
    }
    return err;
}

esp_err_t book_kf8_cover_bounded(const char *path, uint8_t **data, size_t *size,
                                 bool *png, size_t budget) {
    if (!data || !size || !png) return ESP_ERR_INVALID_ARG;
    *data = NULL;
    *size = 0;
    *png = false;
    book_kf8_t *b = NULL;
    esp_err_t err = headers(path, &b);
    if (err == ESP_OK) {
        err = load_image(b, b->cover, data, size, png, budget);
        book_kf8_close(b);
    }
    return err;
}

esp_err_t book_kf8_metadata(const char *path, char *title, size_t title_cap,
                            char *author, size_t author_cap) {
    if (!title || !title_cap || !author || !author_cap) return ESP_ERR_INVALID_ARG;
    title[0] = author[0] = 0;
    book_kf8_t *b = NULL;
    esp_err_t err = headers(path, &b);
    if (err != ESP_OK) return err;
    metadata_write(b);
    err = book_palm_copy_title(b->metadata.title, title, title_cap);
    if (err == ESP_OK) err = book_palm_copy_title(b->metadata.author, author, author_cap);
    book_kf8_close(b);
    return err;
}

esp_err_t book_kf8_metadata_cached(const char *source, char *title, size_t title_cap,
                                   char *author, size_t author_cap) {
    if (!title || !title_cap || !author || !author_cap) return ESP_ERR_INVALID_ARG;
    title[0] = author[0] = 0;
    char path[KF8_PATH_CAP];
    book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, "azw3-meta", KF8_META_CACHE_VERSION, path, sizeof(path), &key)) {
        return ESP_ERR_NOT_FOUND;
    }
    FILE *f = book_index_cache_open_read(path, &key);
    if (!f) return ESP_ERR_NOT_FOUND;
    kf8_meta_t meta;
    uint32_t checksum = 0;
    bool ok = fread(&meta, sizeof(meta), 1, f) == 1 &&
              fread(&checksum, sizeof(checksum), 1, f) == 1 &&
              fgetc(f) == EOF &&
              checksum == re_legacy_hash(2166136261u, &meta, sizeof(meta)) &&
              memchr(meta.title, 0, sizeof(meta.title)) != NULL &&
              memchr(meta.author, 0, sizeof(meta.author)) != NULL;
    fclose(f);
    if (!ok || !book_mobi_utf8(meta.title, strlen(meta.title)) ||
        !book_mobi_utf8(meta.author, strlen(meta.author))) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    esp_err_t err = book_palm_copy_title(meta.title, title, title_cap);
    return err == ESP_OK ? book_palm_copy_title(meta.author, author, author_cap) : err;
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
void book_kf8_memory_stats(const book_kf8_t *b, reader_source_memory_stats_t *stats) {
    if (!b) return;
    stats->azw3_state = reader_memory_owned(b);
    stats->azw3_index = reader_memory_owned(b->record) + reader_memory_owned(b->huff) +
        reader_memory_owned(b->flows) + reader_memory_owned(b->frags) +
        reader_memory_owned(b->chapters) + reader_memory_owned(b->navigation);
    stats->azw3_text = reader_memory_owned(b->css_cache);
    for (const kf8_text_block_t *blk = b->text_blocks; blk; blk = blk->next) {
        stats->azw3_text += reader_memory_owned(blk);
    }
    stats->open_files += b->file != NULL;
}
#endif

esp_err_t book_kf8_resource(book_kf8_t *b, size_t i, const char *href, size_t limit,
                             re_doc_sink_fn sink, void *ctx) {
    if (!b || i >= b->chapter_count || !href || !limit || !sink) return ESP_ERR_INVALID_ARG;
    uint32_t flow;
    if (!book_kf8_parse_flow_uri(href, strlen(href), &flow) || flow >= b->flow_count) return ESP_ERR_NOT_FOUND;
    uint32_t start = b->flows[flow].start, end = b->flows[flow].end;
    if (end < start || end - start > limit) return ESP_ERR_INVALID_SIZE;
    if (end == start) return ESP_OK;
    kf8_range_reader_t reader;
    esp_err_t err = range_reader_init(&reader, b);
    if (err == ESP_OK) err = stream_raw_range(&reader, start, end, sink, ctx);
    range_reader_close(&reader);
    return err;
}
