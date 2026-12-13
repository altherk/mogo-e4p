/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：TXT、EPUB、MOBI 与 AZW3 单实例书源分派，不依赖界面。
 * English: Singleton TXT, EPUB, MOBI and AZW3 source dispatch without UI dependencies.
 * 冻结：TXT 保留源字节；EPUB 采用累计 spine HTML 字节；MOBI6 固定 v1 原始 HTML 分段；AZW3 采用 v1 组装章节 HTML 字节；不改原书。
 * Frozen: TXT keeps source bytes; EPUB uses cumulative spine HTML; MOBI6 fixes v1 raw HTML segments; AZW3 uses v1 assembled chapter HTML bytes; never modify originals.
 * 中文：按用户要求新增原生 AZW3（KF8）书源，不改变 TXT/EPUB/MOBI6 的既有进度语义。
 * English: User-requested native AZW3 (KF8) support preserves existing TXT/EPUB/MOBI6 progress semantics.
 * 冻结：混合 .mobi 可借用另一个只读分支改善版面；所有旧书源查询仍固定使用原 MOBI6。
 * Frozen: Hybrid .mobi may borrow a second read-only branch for layout; legacy source queries still use MOBI6.
 */
#include "re_fmt.h"
#include "book_epub.h"
#include "book_mobi.h"
#include "../reader_engine/re_legacy_text.h"

#include "book_source_internal.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static re_doc_t s_doc, s_hybrid;
static char *s_hybrid_path;

const re_doc_t *book_active_doc(void) { return &s_doc; }

static const re_doc_ops_t *select_format(re_doc_format_t format) {
    switch (format) {
    case RE_DOC_EPUB: return &re_fmt_epub.doc;
    case RE_DOC_PALMDOC:
    case RE_DOC_MOBI6: return &re_fmt_mobi.doc;
    case RE_DOC_KF8: return &re_fmt_kf8.doc;
    case RE_DOC_TXT: return &re_fmt_txt.doc;
    }
    return NULL;
}
static const book_fmt_t *adapter(void) { return (const book_fmt_t *)s_doc.ops; }
const char *book_active_font_family(unsigned slot) {
    const book_fmt_t *fmt=adapter();
    return fmt&&fmt->font_family?fmt->font_family(s_doc.state,slot):NULL;
}

size_t book_open_min_psram_block(const char *path) {
    const char *ext = path ? strrchr(path, '.') : NULL;
    re_doc_format_t format;
    return ext && !strcasecmp(ext, ".txt") && re_doc_probe(path, &format) == ESP_OK && format == RE_DOC_TXT ?
        sizeof(book_entry_t) * BOOK_CHAPTER_MAX : 0;
}
esp_err_t book_open(const char *path) {
    book_close();
    esp_err_t err=re_doc_open(&s_doc,path,select_format);
    if (err==ESP_OK && s_doc.hybrid && s_doc.format==RE_DOC_MOBI6) {
        size_t len=strlen(path)+1;
        s_hybrid_path=malloc(len);
        if (s_hybrid_path) memcpy(s_hybrid_path,path,len);
    }
    return err;
}
const re_doc_t *book_active_hybrid_doc(void) {
    if (s_hybrid_path) {
        if (re_doc_open_hybrid_kf8(&s_hybrid,s_hybrid_path,select_format)==ESP_OK) s_hybrid.shadow=&s_doc;
        free(s_hybrid_path); s_hybrid_path=NULL;
    }
    return s_hybrid.ops?&s_hybrid:NULL;
}
void book_close(void) {
    re_doc_close(&s_hybrid);
    free(s_hybrid_path); s_hybrid_path=NULL;
    re_doc_close(&s_doc);
}
size_t book_chapter_count(void) { return re_doc_count(&s_doc); }
uint32_t book_total_bytes(void) { return re_doc_total(&s_doc); }
uint32_t book_chapter_byte_offset(size_t i) { return re_doc_offset(&s_doc, i); }
book_kind_t book_kind(void) {
    switch (s_doc.format) {
    case RE_DOC_EPUB: return BOOK_KIND_EPUB;
    case RE_DOC_PALMDOC: return BOOK_KIND_PALMDOC;
    case RE_DOC_MOBI6: return BOOK_KIND_MOBI;
    case RE_DOC_KF8: return BOOK_KIND_AZW3;
    case RE_DOC_TXT: return BOOK_KIND_TXT;
    }
    return BOOK_KIND_TXT;
}
void book_set_embedded_fonts(bool on) {
    const book_fmt_t *a = adapter();
    if (a && a->fonts) a->fonts(s_doc.state, on);
}
bool book_is_epub_comic(void) {
    const book_fmt_t *a = adapter();
    return a && a->comic && a->comic(s_doc.state);
}
size_t book_navigation_count(void) {
    const book_fmt_t *a = adapter();
    return a ? a->nav_count(s_doc.state) : 0;
}
size_t book_navigation_chapter(size_t item) {
    const book_fmt_t *a = adapter();
    return a ? a->nav_chapter(s_doc.state, item) : SIZE_MAX;
}
uint8_t book_navigation_level(size_t item) {
    const book_fmt_t *a = adapter();
    return a ? a->nav_level(s_doc.state, item) : 0;
}
esp_err_t book_navigation_title(size_t item, char *buf, size_t cap) {
    const book_fmt_t *a = adapter();
    return a ? a->nav_title(s_doc.state, item, buf, cap) : ESP_ERR_INVALID_ARG;
}
esp_err_t book_navigation_title_cached(size_t item, char *buf, size_t cap) {
    const book_fmt_t *a = adapter();
    return a ? (a->nav_cached ? a->nav_cached : a->nav_title)(s_doc.state, item, buf, cap) : ESP_ERR_INVALID_ARG;
}
const char *book_navigation_anchor(size_t item) {
    const book_fmt_t *a = adapter();
    return a && a->nav_anchor ? a->nav_anchor(s_doc.state, item) : NULL;
}
size_t book_navigation_source_offset(size_t item) {
    const book_fmt_t *a = adapter();
    return a ? a->nav_offset(s_doc.state, item) : SIZE_MAX;
}
bool book_navigation_txt_position(size_t chapter, size_t text_offset, size_t *position) {
    const book_fmt_t *a = adapter();
    return a && a->nav_txt_pos && a->nav_txt_pos(s_doc.state, chapter, text_offset, position);
}
esp_err_t book_chapter_title(size_t i, char *buf, size_t cap) {
    const book_fmt_t *a = adapter();
    return a ? a->title(s_doc.state, i, buf, cap) : ESP_ERR_INVALID_ARG;
}
esp_err_t book_chapter_title_cached(size_t i, char *buf, size_t cap) {
    const book_fmt_t *a = adapter();
    return a ? (a->title_cached ? a->title_cached : a->title)(s_doc.state, i, buf, cap) : ESP_ERR_INVALID_ARG;
}
esp_err_t book_chapter_source_name(size_t i, char *buf, size_t cap) {
    const book_fmt_t *a = adapter();
    if (buf && cap) buf[0] = 0;
    return a && a->name ? a->name(s_doc.state, i, buf, cap) : ESP_ERR_NOT_SUPPORTED;
}
esp_err_t book_source_load_plain(size_t i,size_t src,size_t *offset,html_text_t *out) {
    if (offset) *offset=0;
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(html_text_t){0};
    if (!s_doc.state) return ESP_ERR_INVALID_ARG;
    if (s_doc.format==RE_DOC_PALMDOC) return book_mobi_load_plain(s_doc.state,i,&out->utf8,&out->len);
    if (s_doc.format!=RE_DOC_TXT) return ESP_ERR_NOT_SUPPORTED;
    book_txt_t *txt = s_doc.state;
    esp_err_t err = book_txt_load(txt, i, &out->utf8, &out->len);
    if (err != ESP_OK || !txt->nav_count || src == SIZE_MAX) return err;
    // TXT 目录目标已经是转码后的 UTF-8 字节。/ TXT TOC offsets are already decoded UTF-8 bytes.
    if (src >= out->len || ((unsigned char)out->utf8[src] & 0xc0) == 0x80) {
        html_text_free(out);
        return ESP_ERR_INVALID_SIZE;
    }
    if (offset) *offset = src;
    return ESP_OK;
}
static esp_err_t load(size_t i,const char *anchor,size_t src,size_t *offset,html_text_t *out,html_body_output_t output) {
    const book_fmt_t *a=adapter();
    if (s_doc.format==RE_DOC_TXT) return book_source_load_plain(i,src,offset,out);
    if (offset) *offset=0;
    if (!out) return ESP_ERR_INVALID_ARG;
    *out=(html_text_t){0};
    return a?a->load(s_doc.state,i,anchor,src,offset,out,output):ESP_ERR_INVALID_ARG;
}
esp_err_t book_hybrid_probe(const re_doc_t *doc,size_t chapter,size_t source,book_hybrid_probe_t *out) {
    if (doc!=&s_doc || s_doc.format!=RE_DOC_MOBI6) return ESP_ERR_INVALID_ARG;
    html_text_t evidence={0};
    size_t landing;
    const esp_err_t err=book_mobi_load_projection(doc->state,chapter,NULL,source,&landing,&evidence,HTML_BODY_COORDINATES);
    if (err!=ESP_OK) return err;
    bool eligible=evidence.len && !evidence.image_count;
    if (source==SIZE_MAX) eligible=eligible && !evidence.link_count;
    else if (eligible) {
        char uri[RE_LEGACY_MOBI_LINK_CAP];
        size_t found;
        const uint32_t base=re_doc_offset(doc,chapter);
        const size_t n=re_legacy_mobi_link_uri(uri,base+(uint32_t)source,true);
        eligible=source<=UINT32_MAX-base && landing<evidence.len &&
            html_text_find_anchor(&evidence,uri+1,n-1,&found) && found==landing;
    }
    *out=(book_hybrid_probe_t){.utf8=eligible?evidence.utf8:NULL,.len=evidence.len,.landing=landing};
    if (eligible) evidence.utf8=NULL;
    html_text_free(&evidence);
    return ESP_OK;
}
esp_err_t book_chapter_load_flow(size_t i, html_text_t *out) {
    return load(i,NULL,SIZE_MAX,NULL,out,HTML_BODY_FLOW);
}
esp_err_t book_chapter_load_slice_proof(size_t i,html_text_t *out) {
    const esp_err_t err=load(i,NULL,SIZE_MAX,NULL,out,HTML_BODY_PROOF);
    if (err==ESP_OK) html_text_prepare_slice_proof(out);
    return err;
}

esp_err_t book_chapter_load_flow_target(size_t i, const char *anchor, size_t source_offset,
                                         size_t *text_offset, html_text_t *out) {
#if CONFIG_READER_PERF
    READER_PERF_SCOPE(READER_PERF_SOURCE);
#endif
    return load(i,anchor,source_offset,text_offset,out,HTML_BODY_FLOW);
}
bool book_source_prose_headings(size_t fragment,book_prose_headings_t *out) {
    // 碰撞只会拒绝候选；同一路径供整片和分片证明使用。/ Collisions only reject candidates; share this seal across whole and sliced proofs.
    char title[160];
    for (size_t i=0,n=book_navigation_count();i<n;++i) {
        if (book_navigation_chapter(i)!=fragment) continue;
        if (out->count==sizeof(out->hashes)/sizeof(*out->hashes) ||
            book_navigation_title_cached(i,title,sizeof(title))!=ESP_OK) return false;
        out->hashes[out->count++]=re_legacy_hash(2166136261u,title,strlen(title));
    }
    return true;
}

static bool supports_prose(const re_doc_t *doc) {
    return doc->format==RE_DOC_EPUB || doc->format==RE_DOC_MOBI6 || doc->format==RE_DOC_KF8;
}

esp_err_t book_source_verify_projection(const re_doc_t *doc,size_t fragment,const char *text,size_t len,
                                        book_epub_prose_site_fn site,void *ctx) {
    if (doc!=&s_doc || !supports_prose(doc) || !text || !len) return ESP_ERR_NOT_SUPPORTED;
    book_prose_headings_t headings={0};
    if (doc->format!=RE_DOC_EPUB && !book_source_prose_headings(fragment,&headings)) return ESP_ERR_NOT_SUPPORTED;
    return book_verify_prose(doc,fragment,NULL,SIZE_MAX,NULL,text,len,site,ctx,&headings);
}
esp_err_t book_chapter_prose_landing(size_t fragment,const char *id,size_t source,size_t *landing) {
    if (!supports_prose(&s_doc)) return ESP_ERR_NOT_SUPPORTED;
    if (!landing || (id && (!*id || source!=SIZE_MAX))) return ESP_ERR_INVALID_ARG;
    return book_verify_prose(&s_doc,fragment,id,source,landing,NULL,0,NULL,NULL,NULL);
}
esp_err_t book_chapter_image(size_t i, const char *src, uint8_t **data, size_t *size, bool *png) {
    const book_fmt_t *a = adapter();
    return a && a->image ? a->image(s_doc.state, i, src, data, size, png) : ESP_ERR_NOT_SUPPORTED;
}
esp_err_t book_chapter_image_dimensions(size_t i, const char *src, unsigned *width, unsigned *height) {
    const book_fmt_t *a = adapter();
    return a && a->dimensions ? a->dimensions(s_doc.state, i, src, width, height) : ESP_ERR_NOT_SUPPORTED;
}
uint64_t book_chapter_image_key(size_t i, const char *src) {
    const book_fmt_t *a = adapter();
    if (!a || !src) return 0;
    if (a->image_key) return a->image_key(s_doc.state, i, src);
    return a->doc.asset_key ? a->doc.asset_key(s_doc.state, src) : 0;
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
void book_source_memory_stats(reader_source_memory_stats_t *stats) {
    const book_fmt_t *a = adapter();
    *stats = (reader_source_memory_stats_t){0};
    if (a && a->memory_stats) a->memory_stats(s_doc.state, stats);
}
#endif
