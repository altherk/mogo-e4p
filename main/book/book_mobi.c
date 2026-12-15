/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：按 PDB 记录读取 MOBI6 与纯文本 PalmDOC，索引可丢弃，原书只读。
 * English: Record-based MOBI6 and plain PalmDOC reader with disposable indices and read-only originals.
 * 冻结：目录优先用作者索引，不从旧布局中删改段；续读继续使用原始 MOBI6 字节。
 * Frozen: Prefer authored navigation without changing layout segments; resume still uses original MOBI6 bytes.
 * 中文：新增 PalmDOC 纯文本容器分支，绝不当作 HTML；旧 MOBI6 解析与坐标不变。
 * English: Added a plain PalmDOC branch, never interpreted as HTML; preserve MOBI6 parsing and coordinates.
 */
#include "../ui/ui_locale.h"
#include "book_mobi.h"
#include "book_mobi_markup.h"
#include "book_index_cache.h"
#include "book_palm_ncx.h"
#include "book_palm_toc.h"
#include "../reader_engine/re_toc.h"
#include "../image/image_decode.h"
#include "../diagnostics/reader_memory.h"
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

#define RECORD_MAX 16384u
#define RECORD_BYTES 65536u
#define TEXT_MAX (64u * 1024u * 1024u)
#define META_MAX (1024u * 1024u)
#define SEGMENT_TARGET (96u * 1024u)
#define CACHE_VERSION 4u
#define META_CACHE_VERSION 2u
#define ICON_MAX 2048u
#define PATH_CAP 512u

typedef struct { uint32_t offset, raw, len; } record_t;
typedef struct {
    uint32_t offset; ///< UINT32_MAX 表示纯分组 / UINT32_MAX for a pure group
    uint8_t level; ///< 相对深度 / Hierarchy depth
    uint8_t reserved[3]; ///< 留空 / Reserved
    char title[MOBI_TITLE_CAP];
} navigation_t;
typedef struct { char title[256], author[160]; } metadata_t;
typedef struct { uint32_t image, note; } icon_note_t;
struct book_mobi {
    FILE *file;
    uint32_t size, records, text_records, total, encoding, first_image, cover;
    uint16_t compression, extra;
    bool plain, skip_cache;
    uint32_t fingerprint, ncx_rec;
    record_t *record;
    uint32_t *segments;
    size_t count, segment_cap;
    navigation_t *navigation;
    size_t nav_count, nav_cap;
    icon_note_t *icons;
    size_t icon_count;
    metadata_t metadata;
    char path[PATH_CAP];
};

static uint16_t be16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] << 8 | p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void *allocate(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
static esp_err_t read_at(book_mobi_t *b, uint32_t offset, void *out, size_t size) {
    if (offset > b->size || size > b->size - offset) return ESP_ERR_INVALID_SIZE;
    return fseek(b->file, (long)offset, SEEK_SET) == 0 && fread(out, 1, size, b->file) == size ? ESP_OK : ESP_FAIL;
}
static esp_err_t headers(const char *path, book_mobi_t **out) {
    *out = NULL;
    if (!path || !*path || strlen(path) >= PATH_CAP) return ESP_ERR_INVALID_ARG;
    book_mobi_t *b = allocate(sizeof(*b));
    if (!b) return ESP_ERR_NO_MEM;
    memset(b, 0, sizeof(*b));
    b->cover = b->first_image = b->ncx_rec = UINT32_MAX;
    memcpy(b->path, path, strlen(path) + 1);
    b->file = fopen(path, "rb");
    esp_err_t err = ESP_ERR_NOT_FOUND;
    uint8_t *table = NULL, *head = NULL;
    if (!b->file) goto fail;
    err = ESP_ERR_INVALID_SIZE;
    if (fseek(b->file, 0, SEEK_END)) goto fail;
    long size = ftell(b->file);
    if (size < 78 || (uint64_t)size > UINT32_MAX) goto fail;
    b->size = (uint32_t)size;
    uint8_t pdb[78];
    if ((err = read_at(b, 0, pdb, sizeof(pdb))) != ESP_OK) goto fail;
    err = ESP_ERR_NOT_SUPPORTED;
    b->plain = !memcmp(pdb + 60, "TEXtREAd", 8);
    if (!b->plain && memcmp(pdb + 60, "BOOKMOBI", 8)) goto fail;
    b->records = be16(pdb + 76);
    err = ESP_ERR_INVALID_SIZE;
    if (b->records < 2 || b->records > RECORD_MAX || b->records > (b->size - 78) / 8) goto fail;
    table = allocate(b->records * 8);
    b->record = allocate((b->records + 1) * sizeof(*b->record));
    if (!table || !b->record) { err = ESP_ERR_NO_MEM; goto fail; }
    memset(b->record, 0, (b->records + 1) * sizeof(*b->record));
    if ((err = read_at(b, 78, table, b->records * 8)) != ESP_OK) goto fail;
    b->fingerprint = re_legacy_hash(re_legacy_hash(2166136261u, pdb, sizeof(pdb)), table, b->records * 8);
    uint32_t previous = 78 + b->records * 8 - 1;
    for (size_t i = 0; i < b->records; ++i) {
        uint32_t offset = be32(table + i * 8);
        if (offset <= previous || offset >= b->size) { err = ESP_ERR_INVALID_SIZE; goto fail; }
        b->record[i].offset = offset;
        previous = offset;
    }
    b->record[b->records].offset = b->size;
    free(table); table = NULL;
    size_t head_len = b->record[1].offset - b->record[0].offset;
    if (head_len < (b->plain ? 16u : 132u) || head_len > META_MAX) { err = ESP_ERR_INVALID_SIZE; goto fail; }
    head = allocate(head_len);
    if (!head) { err = ESP_ERR_NO_MEM; goto fail; }
    if ((err = read_at(b, b->record[0].offset, head, head_len)) != ESP_OK) goto fail;
    b->fingerprint = re_legacy_hash(b->fingerprint, head, head_len);
    err = ESP_ERR_NOT_SUPPORTED;
    b->compression = be16(head);
    if (b->compression != 1 && b->compression != 2) goto fail;
    b->total = be32(head + 4); b->text_records = be16(head + 8);
    err = ESP_ERR_INVALID_SIZE;
    if (!b->total || b->total > TEXT_MAX || !b->text_records || b->text_records >= b->records ||
        !be16(head + 10)) goto fail;
    for (size_t i = 1; i <= b->text_records; ++i)
        if (b->record[i + 1].offset - b->record[i].offset > RECORD_BYTES) goto fail;
    if (b->plain) {
        // 偏移 12 是 PalmDOC 阅读位置，不是 MOBI DRM；读取时不改写。
        // Offset 12 holds PalmDOC's reading position, not MOBI DRM; never rewrite it.
        b->encoding = 1252;
        size_t name_len = strnlen((const char *)pdb, 32);
        if ((err = book_palm_metadata_text(pdb, name_len, b->encoding, b->metadata.title, sizeof(b->metadata.title))) != ESP_OK) goto fail;
        free(head); *out = b;
        return ESP_OK;
    }
    err = ESP_ERR_NOT_SUPPORTED;
    if (memcmp(head + 16, "MOBI", 4) || be16(head + 12)) goto fail;
    uint32_t mobi_len = be32(head + 20);
    if (mobi_len < 116 || mobi_len > head_len - 16) { err = ESP_ERR_INVALID_SIZE; goto fail; }
    if (be32(head + 24) != 2 || be32(head + 36) != 6) goto fail;
    b->encoding = be32(head + 28);
    if (b->encoding != 65001 && b->encoding != 1252) goto fail;
    b->first_image = be32(head + 108);
    if (mobi_len >= 228) b->extra = be16(head + 242);
    if (mobi_len >= 232) {
        uint32_t ncx = be32(head + 244);
        if (ncx > b->text_records && ncx < b->records) b->ncx_rec = ncx;
    }
    err = ESP_ERR_INVALID_SIZE;
    if (b->first_image != UINT32_MAX && (b->first_image <= b->text_records || b->first_image >= b->records)) goto fail;
    uint32_t name = be32(head + 84), name_len = be32(head + 88);
    if (name_len) {
        if (name > head_len || name_len > head_len - name) goto fail;
        if ((err = book_palm_metadata_text(head + name, name_len, b->encoding, b->metadata.title, sizeof(b->metadata.title))) != ESP_OK) goto fail;
    }
    if (be32(head + 128) & 0x40) {
        size_t at = 16 + mobi_len;
        err = ESP_ERR_INVALID_SIZE;
        if (at > head_len || head_len - at < 12 || memcmp(head + at, "EXTH", 4)) goto fail;
        uint32_t exth_len = be32(head + at + 4), count = be32(head + at + 8);
        if (exth_len < 12 || exth_len > head_len - at || count > 4096) goto fail;
        size_t end = at + exth_len; at += 12;
        for (uint32_t i = 0; i < count; ++i) {
            err = ESP_ERR_INVALID_SIZE;
            if (end - at < 8) goto fail;
            uint32_t type = be32(head + at), n = be32(head + at + 4);
            if (n < 8 || n > end - at) goto fail;
            const uint8_t *value = head + at + 8;
            if (type == 100 || type == 503) {
                if ((err = book_palm_metadata_text(value, n - 8, b->encoding,
                        type == 100 ? b->metadata.author : b->metadata.title,
                        type == 100 ? sizeof(b->metadata.author) : sizeof(b->metadata.title))) != ESP_OK) goto fail;
            } else if (type == 201 && n == 12 && b->first_image < b->records) {
                uint32_t index = be32(value);
                if (index < b->records - b->first_image) b->cover = b->first_image + index;
            }
            at += n;
        }
    }
    free(head);
    *out = b;
    return ESP_OK;
fail:
    free(table); free(head); book_mobi_close(b);
    return err;
}

static esp_err_t decode_record(book_mobi_t *b, size_t record, uint8_t *compressed, uint8_t *raw, size_t *len) {
    size_t n = b->record[record + 1].offset - b->record[record].offset;
    esp_err_t err = read_at(b, b->record[record].offset, compressed, n);
    if (err != ESP_OK) return err;
    for (int bit = 15; bit > 0; --bit) if (b->extra & (1u << bit)) {
        uint32_t size = 0; unsigned shift = 0; size_t bytes = 0;
        bool terminal = false;
        while (bytes < n && bytes < 4) {
            uint8_t c = compressed[n - 1 - bytes++];
            size |= (uint32_t)(c & 0x7f) << shift;
            shift += 7;
            if (c & 0x80) { terminal = true; break; }
        }
        if (!terminal || size < bytes || size > n) return ESP_ERR_INVALID_SIZE;
        n -= size;
    }
    if (b->extra & 1) {
        if (!n) return ESP_ERR_INVALID_SIZE;
        size_t count = (compressed[n - 1] & 3) + 1;
        if (count > n) return ESP_ERR_INVALID_SIZE;
        n -= count;
    }
    *len = RECORD_BYTES;
    if (b->compression == 2) {
        if (!mobi_codec_palmdoc(raw, len, compressed, n)) return ESP_ERR_INVALID_RESPONSE;
    } else { memcpy(raw, compressed, n); *len = n; }
    return ESP_OK;
}

static bool grow(void **array, size_t *capacity, size_t count, size_t item_size, size_t limit) {
    if (count < *capacity) return true;
    if (count >= limit) return false;
    size_t cap = *capacity ? *capacity * 2 : 16;
    if (cap > limit) cap = limit;
    void *p = heap_caps_realloc(*array, cap * item_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) return false;
    *array = p; *capacity = cap;
    return true;
}
static esp_err_t add_segment(book_mobi_t *b, uint32_t offset) {
    if (b->count && b->segments[b->count - 1] == offset) return ESP_OK;
    if (b->count == MOBI_NAV_MAX) return ESP_ERR_INVALID_SIZE;
    if (!grow((void **)&b->segments, &b->segment_cap, b->count, sizeof(*b->segments), MOBI_NAV_MAX)) return ESP_ERR_NO_MEM;
    b->segments[b->count++] = offset;
    return ESP_OK;
}
static esp_err_t add_nav_title(navigation_t **items, size_t *count, size_t *cap,
                                uint32_t offset, uint8_t level, const char *title, size_t len) {
    while (len && isspace((unsigned char)title[len - 1])) --len;
    if (!len || *count == MOBI_NAV_MAX) return ESP_OK;
    if (!grow((void **)items, cap, *count, sizeof(**items), MOBI_NAV_MAX)) return ESP_ERR_NO_MEM;
    navigation_t *nav = &(*items)[(*count)++];
    *nav = (navigation_t){.offset = offset, .level = level};
    size_t n = len < sizeof(nav->title) - 1 ? len : sizeof(nav->title) - 1;
    while (n < len && n && ((uint8_t)title[n] & 0xc0) == 0x80) --n;
    memcpy(nav->title, title, n);
    return ESP_OK;
}
static esp_err_t add_navigation(uint32_t encoding, navigation_t **items, size_t *count, size_t *cap,
                                 uint32_t offset, uint8_t level, const char *raw, size_t len) {
    if (!len) return ESP_OK;
    char *utf8 = NULL; size_t bytes;
    esp_err_t err = book_mobi_decode(raw, len, encoding, &utf8, &bytes);
    if (err != ESP_OK) return err == ESP_ERR_NO_MEM ? err : ESP_OK;
    err = book_palm_toc_label(&utf8, &bytes);
    if (err == ESP_OK && bytes) err = add_nav_title(items, count, cap, offset, level, utf8, bytes);
    free(utf8);
    return err == ESP_ERR_NO_MEM ? err : ESP_OK;
}
static esp_err_t read_indx_record(void *ctx, uint32_t row, uint8_t **out, size_t *len) {
    book_mobi_t *b = ctx;
    if (row <= b->text_records || row >= b->records) return ESP_ERR_INVALID_ARG;
    size_t n = b->record[row + 1].offset - b->record[row].offset;
    if (n > META_MAX) return ESP_ERR_INVALID_SIZE;
    uint8_t *buffer = allocate(n);
    if (!buffer) return ESP_ERR_NO_MEM;
    esp_err_t err = read_at(b, b->record[row].offset, buffer, n);
    if (err != ESP_OK) { free(buffer); return err; }
    *out = buffer; *len = n;
    return ESP_OK;
}
static esp_err_t emit_index_title(void *ctx, const book_palm_ncx_target_t *target, uint8_t level) {
    book_mobi_t *b = ctx;
    uint32_t pos = target->pos < b->total ? target->pos : UINT32_MAX;
    return add_nav_title(&b->navigation, &b->nav_count, &b->nav_cap, pos, level, target->title, strlen(target->title));
}
static bool mobi_toc_target(void *ctx, const mobi_token_t *token, book_palm_toc_target_t *target) {
    const char *value; size_t len; uint32_t pos;
    const book_mobi_t *b = ctx;
    if (!book_mobi_attr(token, "filepos", &value, &len) || !book_mobi_number(value, len, &pos) || pos >= b->total)
        return false;
    *target = (book_palm_toc_target_t){.byte = pos};
    return true;
}
static esp_err_t emit_html_title(void *ctx, book_palm_toc_target_t target, uint8_t level,
                                 const char *title, size_t len, bool *published) {
    book_mobi_t *b = ctx;
    size_t before = b->nav_count;
    esp_err_t err = add_navigation(b->encoding, &b->navigation, &b->nav_count, &b->nav_cap,
                                    target.section == UINT32_MAX ? UINT32_MAX : target.byte, level, title, len);
    *published = b->nav_count != before;
    return err;
}
static void prune_groups(book_mobi_t *b) {
    uint8_t next = 0;
    for (size_t i = b->nav_count; i; --i) {
        navigation_t *nav = &b->navigation[i - 1];
        if (nav->offset == UINT32_MAX && next <= nav->level) nav->title[0] = 0;
        else next = nav->level;
    }
    size_t used = 0;
    for (size_t i = 0; i < b->nav_count; ++i)
        if (b->navigation[i].title[0]) b->navigation[used++] = b->navigation[i];
    b->nav_count = used;
}

typedef struct {
    enum {
        ICON_IDLE,  ///< 不在候选块内 / Outside a candidate block
        ICON_START, ///< 等待段首回链 / Awaiting a leading backlink
        ICON_LABEL, ///< 正在收集角标 / Collecting the marker
        ICON_BODY   ///< 等待同块注释正文 / Awaiting note content in this block
    } phase;
    uint32_t image, note;
    size_t cap, used;
    bool disabled;
    unsigned excluded_depth;
    char excluded[sizeof(((mobi_token_t *)0)->name)], block[sizeof(((mobi_token_t *)0)->name)];
    char text[RE_MOBI_NOTE_PREFIX];
} icon_scan_t;

typedef struct {
    uint32_t toc, link, position, cut;
    icon_scan_t icon;
    bool head, hidden, visible, capture, indexed, toc_done;
    book_palm_toc_t tree;
    navigation_t *headings;
    size_t heading_count, heading_cap;
    char label[BOOK_PALM_TOC_LABEL]; size_t label_len;
} scanner_t;

/* ---- 单向图标脚注 / Backlink-only icon notes ---- */

static void save_icon_note(book_mobi_t *b,icon_scan_t *s) {
    if (b->icon_count==s->cap) {
        size_t cap=s->cap?s->cap*2:16;
        icon_note_t *more=cap<=ICON_MAX?heap_caps_realloc(b->icons,cap*sizeof(*more),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):NULL;
        // 残表不能排除后续重复，整表降级；临时缺内存时下次打开重试。
        // A partial table cannot rule out duplicates. Drop it and retry transient allocation failures on reopen.
        if (!more) {
            free(b->icons); b->icons=NULL; b->icon_count=0; s->disabled=true;
            b->skip_cache=cap<=ICON_MAX;
            return;
        }
        b->icons=more; s->cap=cap;
    }
    b->icons[b->icon_count++]=(icon_note_t){s->image,s->note};
}

// 只跟踪最外层被排除的容器及同名嵌套，不为全书建树。/ Track only the outer excluded container and same-name nesting.
static bool icon_excluded(icon_scan_t *s,const mobi_token_t *t) {
    const char *name=t->name;
    const bool empty=t->len>=2 && t->bytes[t->len-2]=='/';
    if (s->excluded_depth) {
        if (!strcmp(name,s->excluded)) {
            if (t->closing) --s->excluded_depth;
            else if (!empty) ++s->excluded_depth;
        }
        return true;
    }
    if (t->closing || !*name) return false;
    bool skip=!strcmp(name,"nav") || !strcmp(name,"template") || !strcmp(name,"figure") ||
              (name[0]=='h' && name[1]>='1' && name[1]<='6' && !name[2]);
    const char *at=t->bytes+1,*end=t->bytes+t->len-1;
    while (at<end && re_legacy_ascii_space((uint8_t)*at)) ++at;
    at+=strlen(name);
    re_markup_attr_t attr;
    while (!skip && at<end && re_markup_attr_next(&at,end,RE_MARKUP_HTML,&attr)==RE_MARKUP_ATTR) {
        if (attr.name_len==6 && !strncasecmp(attr.name,"hidden",6)) skip=true;
        else if (attr.value_len) {
            static const char *const keys[]={"id","role","class","type","epub:type"};
            for (size_t i=0;i<sizeof(keys)/sizeof(*keys);++i) {
                if (attr.name_len!=strlen(keys[i]) || strncasecmp(attr.name,keys[i],attr.name_len)) continue;
                skip=re_legacy_auxiliary_label(attr.value,attr.value_len);
                break;
            }
        }
    }
    if (skip && !empty && !re_legacy_void_tag(name)) {
        memcpy(s->excluded,name,sizeof(s->excluded)); s->excluded_depth=1;
    }
    return skip;
}

// 在同一块内依次找段首、短回链、非空正文；不依赖列表嵌套或具体符号。正文图片在回放时另验。
// Match block start, compact backlink and nonempty body in order, independent of list nesting or glyph. Verify art on replay.
static void scan_icon_note(book_mobi_t *b,scanner_t *scan,const mobi_token_t *t) {
    icon_scan_t *s=&scan->icon;
    if (s->disabled || b->first_image==UINT32_MAX || b->encoding!=65001u || t->comment) return;
    if (scan->head || scan->hidden) { s->phase=ICON_IDLE; return; }
    if (!t->tag) {
        if (s->phase==ICON_IDLE) return;
        // 标记和实体可以横跨 Palm 记录，只攒一个有界前缀。/ Carry a bounded prefix across split Palm records and entities.
        size_t room=sizeof(s->text)-s->used;
        size_t n=t->len<room?t->len:room;
        memcpy(s->text+s->used,t->bytes,n); s->used+=n;
        if (n<t->len && s->phase!=ICON_BODY) s->phase=ICON_IDLE;
        return;
    }
    const char *name=t->name,*v; size_t len;
    if (icon_excluded(s,t)) { s->phase=ICON_IDLE; return; }
    if (re_legacy_mobi_note_block(name)) {
        // 整块闭合后才接受，防止把下一个段落或整节内容并入弹窗。
        // Require a closed block so another paragraph or section cannot leak into the popup.
        if (t->closing && s->phase==ICON_BODY && !strcmp(name,s->block) &&
            re_legacy_mobi_note_content(s->text,s->used,true)) save_icon_note(b,s);
        s->phase=t->closing?ICON_IDLE:ICON_START;
        if (!t->closing) memcpy(s->block,name,sizeof(s->block));
        s->used=0;
        return;
    }
    if (s->phase==ICON_IDLE) return;
    if (!strcmp(name,"a")) {
        if (s->phase==ICON_START && !t->closing && !re_legacy_mobi_note_content(s->text,s->used,true) &&
            !book_mobi_attr(t,"href",&v,&len) && book_mobi_attr(t,"filepos",&v,&len) &&
            book_mobi_number(v,len,&s->image) && s->image && s->image<scan->position) {
            s->phase=ICON_LABEL; s->note=scan->position; s->used=0;
        } else if (s->phase==ICON_LABEL && t->closing && re_legacy_mobi_note_marker(s->text,s->used,true)) {
            s->phase=ICON_BODY; s->used=0;
        } else s->phase=ICON_IDLE;
    } else if (strcmp(name,"font") && strcmp(name,"span") && strcmp(name,"sup") && strcmp(name,"small") &&
               strcmp(name,"b") && strcmp(name,"i") && strcmp(name,"em") && strcmp(name,"strong")) s->phase=ICON_IDLE;
}

static int compare_icon(const void *a,const void *b) {
    const uint32_t x=((const icon_note_t *)a)->image,y=((const icon_note_t *)b)->image;
    return (x>y)-(x<y);
}
static void unique_icons(book_mobi_t *b) {
    if (!b->icon_count) return;
    qsort(b->icons,b->icon_count,sizeof(*b->icons),compare_icon);
    size_t kept=0;
    for (size_t i=0,j;i<b->icon_count;i=j) {
        for (j=i+1;j<b->icon_count && b->icons[j].image==b->icons[i].image;++j) {}
        if (j==i+1) b->icons[kept++]=b->icons[i];
    }
    b->icon_count=kept;
}
static uint32_t icon_note_at(const void *ctx,uint32_t image) {
    const book_mobi_t *b=ctx;
    size_t lo=0,hi=b->icon_count;
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (b->icons[mid].image<image) lo=mid+1; else hi=mid;
    }
    return lo<b->icon_count && b->icons[lo].image==image?b->icons[lo].note:0;
}

static esp_err_t scan_token(book_mobi_t *b, scanner_t *s, const mobi_token_t *t) {
    const char *value; size_t len; uint32_t number;
    esp_err_t err;
    uint32_t end = s->position + (uint32_t)t->len;
    scan_icon_note(b,s,t);
    if (t->tag) {
        if (!strcmp(t->name, "head")) s->head = !t->closing;
        if (!strcmp(t->name, "script") || !strcmp(t->name, "style")) s->hidden = !t->closing;
        if (!s->indexed && !t->closing && s->toc == UINT32_MAX && !strcmp(t->name, "reference") &&
            book_mobi_attr(t, "type", &value, &len) && len == 3 && !strncasecmp(value, "toc", 3) &&
            book_mobi_attr(t, "filepos", &value, &len) && book_mobi_number(value, len, &number) && number < b->total) {
            s->toc = number;
        }
        if (!s->indexed && !s->toc_done && !s->tree.any && book_palm_toc_marker(t)) {
            s->toc = s->position;
            s->tree = (book_palm_toc_t){0};
        }
        bool heading = t->name[0] == 'h' && t->name[1] >= '1' && t->name[1] <= '6' && !t->name[2];
        if (!s->indexed && !s->head && !s->hidden && heading && !s->tree.any) {
            if (!t->closing) {
                s->capture = true; s->link = s->position; s->label_len = 0;
            } else if (s->capture) {
                if ((err = add_navigation(b->encoding, &s->headings, &s->heading_count, &s->heading_cap,
                                          s->link, 0, s->label, s->label_len)) != ESP_OK) return err;
                s->capture = false;
            }
        }
        if (!s->head && !s->hidden && !strcmp(t->name, "img")) s->visible = true;
        bool pagebreak = !strcmp(t->name, "mbp:pagebreak");
        bool safe = t->closing && (!strcmp(t->name, "p") || !strcmp(t->name, "div") ||
                    !strcmp(t->name, "blockquote") || heading);
        if ((pagebreak && s->position >= s->toc && s->tree.any && !s->tree.lists) ||
            (t->closing && (!strcmp(t->name, "body") || (s->tree.any && !strcmp(t->name, "nav"))))) s->toc_done = true;
        if (s->visible && (pagebreak || (safe && end - s->cut >= SEGMENT_TARGET))) {
            if (end - s->cut > MOBI_SEGMENT_MAX) return ESP_ERR_INVALID_SIZE;
            if (end < b->total && (err = add_segment(b, end)) != ESP_OK) return err;
            s->cut = end; s->visible = false;
        }
    } else if (!s->head && !s->hidden) {
        for (size_t i = 0; i < t->len; ++i) if (!isspace((unsigned char)t->bytes[i])) { s->visible = true; break; }
        if (s->capture) {
            size_t n = t->len < sizeof(s->label) - s->label_len ? t->len : sizeof(s->label) - s->label_len;
            while (n < t->len && n && ((uint8_t)t->bytes[n] & 0xc0) == 0x80) --n;
            memcpy(s->label + s->label_len, t->bytes, n); s->label_len += n;
        }
    }
    if (!s->indexed && !s->head && !s->hidden && !s->toc_done && s->position >= s->toc &&
        s->position - s->toc < MOBI_SEGMENT_MAX &&
        (err = book_palm_toc_consume(&s->tree, t, mobi_toc_target, emit_html_title, b)) != ESP_OK) return err;
    s->position = end;
    return end - s->cut > MOBI_SEGMENT_MAX ? ESP_ERR_INVALID_SIZE : ESP_OK;
}

typedef struct { char bytes[4]; uint8_t used, width; } utf8_state_t;
static bool validate_bytes(utf8_state_t *s,const uint8_t *raw,size_t len,uint32_t encoding) {
    if (encoding==1252) return !memchr(raw,0,len);
    // ASCII 不暂存；跨记录的非 ASCII 标量由同一个 UTF-8 解码器核验。
    // Fast-path ASCII; check non-ASCII scalars crossing records with the shared UTF-8 decoder.
    for (size_t i=0;i<len;++i) {
        const uint8_t c=raw[i];
        if (!s->used) {
            if (!c) return false;
            if (c<0x80) continue;
            if (c<0xc2 || c>0xf4) return false;
            s->width=2+(c>=0xe0)+(c>=0xf0);
        }
        s->bytes[s->used++]=(char)c;
        if (s->used==s->width) {
            if (!re_utf8_read_nonzero(s->bytes,s->width,NULL)) return false;
            s->used=0;
        }
    }
    return true;
}

static esp_err_t build_index(book_mobi_t *b) {
    esp_err_t err = add_segment(b, 0);
    if (err != ESP_OK) return err;
    if (b->ncx_rec != UINT32_MAX) {
        err = book_palm_ncx_walk(b->ncx_rec, b->records, b->encoding, MOBI_NAV_MAX,
                                 read_indx_record, b, emit_index_title, b);
        if (err == ESP_ERR_NO_MEM) return err;
        if (err == ESP_OK) prune_groups(b);
        else b->nav_count = 0;
        err = ESP_OK;
    }
    uint8_t *compressed = allocate(RECORD_BYTES), *raw = allocate(RECORD_BYTES);
    char *pending = b->plain ? NULL : allocate(RECORD_BYTES + MOBI_TAG_MAX);
    scanner_t *scan = b->plain ? NULL : allocate(sizeof(*scan));
    if (scan) *scan = (scanner_t){.toc = UINT32_MAX, .indexed = b->nav_count != 0};
    if (!compressed || !raw || (!b->plain && (!pending || !scan))) { err = ESP_ERR_NO_MEM; goto done; }
    size_t remaining = 0; uint32_t total = 0;
    utf8_state_t utf8 = {0};
#ifdef ESP_PLATFORM
    int64_t began = esp_timer_get_time();
#endif
    for (size_t i = 1; i <= b->text_records; ++i) {
        size_t n;
        if ((err = decode_record(b, i, compressed, raw, &n)) != ESP_OK) goto done;
        if (!n || total >= b->total) { err = ESP_ERR_INVALID_SIZE; goto done; }
        if (n > b->total - total) {
            if (i != b->text_records) { err = ESP_ERR_INVALID_SIZE; goto done; }
            n = b->total - total;
        }
        if (!validate_bytes(&utf8, raw, n, b->encoding)) { err = ESP_ERR_INVALID_RESPONSE; goto done; }
        b->record[i].raw = total; b->record[i].len = (uint32_t)n;
        if (b->plain && total - b->segments[b->count - 1] + n > SEGMENT_TARGET &&
            (err = add_segment(b, total)) != ESP_OK) goto done;
        total += (uint32_t)n;
        if (!b->plain) {
            memcpy(pending + remaining, raw, n); remaining += n;
            size_t at = 0;
            while (at < remaining) {
                mobi_token_t token;
                size_t used = book_mobi_token(pending + at, remaining - at, i == b->text_records, &token);
                if (!used) break;
                if (token.tag && used > MOBI_TAG_MAX) { err = ESP_ERR_INVALID_SIZE; goto done; }
                if ((err = scan_token(b, scan, &token)) != ESP_OK) goto done;
                at += used;
            }
            remaining -= at;
            if (remaining > MOBI_TAG_MAX) { err = ESP_ERR_INVALID_SIZE; goto done; }
            memmove(pending, pending + at, remaining);
        }
#ifdef ESP_PLATFORM
        if (esp_timer_get_time() - began > 30000000) { err = ESP_ERR_TIMEOUT; goto done; }
        if (!(i % 16)) vTaskDelay(1);
#endif
    }
    if (total != b->total || remaining || utf8.used) { err = ESP_ERR_INVALID_SIZE; goto done; }
    if (b->plain) goto done;
    unique_icons(b);
    if (b->count > 1 && !scan->visible) --b->count;
    if (!scan->indexed) {
        prune_groups(b);
        if (!b->nav_count) {
            free(b->navigation);
            b->navigation = scan->headings; scan->headings = NULL;
            b->nav_count = scan->heading_count; b->nav_cap = scan->heading_cap;
        }
    }
done:
    if (scan) free(scan->headings);
    free(compressed); free(raw); free(pending); free(scan);
    return err;
}

typedef struct { uint32_t fingerprint, records, segments, navigation, icons, checksum; } cache_t;
static uint32_t index_checksum(const book_mobi_t *b) {
    uint32_t h = re_legacy_hash(2166136261u, b->record + 1, b->text_records * sizeof(*b->record));
    h = re_legacy_hash(h, b->segments, b->count * sizeof(*b->segments));
    if (b->icon_count) h=re_legacy_hash(h,b->icons,b->icon_count*sizeof(*b->icons));
    return re_legacy_hash(h, b->navigation, b->nav_count * sizeof(*b->navigation));
}
static bool cache_read(book_mobi_t *b, const char *path, const book_index_cache_header_t *key) {
    FILE *file = book_index_cache_open_read(path, key);
    if (!file) return false;
    cache_t c;
    bool ok = fread(&c, sizeof(c), 1, file) == 1 && c.fingerprint == b->fingerprint &&
        c.records == b->text_records && c.segments && c.segments <= MOBI_NAV_MAX && c.navigation <= MOBI_NAV_MAX &&
        c.icons <= ICON_MAX && (!c.icons || (!b->plain && b->encoding==65001u && b->first_image!=UINT32_MAX));
    record_t *records = NULL;
    if (ok) {
        records = allocate(c.records * sizeof(*records));
        b->segments = allocate(c.segments * sizeof(*b->segments));
        if (c.navigation) b->navigation = allocate(c.navigation * sizeof(*b->navigation));
        if (c.icons) b->icons=allocate(c.icons*sizeof(*b->icons));
        ok = (!c.icons || b->icons) && records && b->segments && (!c.navigation || b->navigation);
    }
    if (ok) ok = fread(records, sizeof(*records), c.records, file) == c.records &&
        fread(b->segments, sizeof(*b->segments), c.segments, file) == c.segments &&
        (!c.navigation || fread(b->navigation, sizeof(*b->navigation), c.navigation, file) == c.navigation) &&
        (!c.icons || fread(b->icons,sizeof(*b->icons),c.icons,file)==c.icons) && fgetc(file) == EOF;
    if (ok) for (size_t i=0;i<c.icons;++i) {
        const icon_note_t *v=&b->icons[i];
        if (!v->image || v->image>=v->note || v->note>=b->total || (i && b->icons[i-1].image>=v->image)) { ok=false; break; }
    }
    uint32_t total = 0;
    if (ok) for (size_t i = 0; i < c.records; ++i) {
        if (records[i].offset != b->record[i + 1].offset || records[i].raw != total ||
            !records[i].len || records[i].len > RECORD_BYTES || records[i].len > b->total - total) { ok = false; break; }
        total += records[i].len;
    }
    if (ok) ok = total == b->total && b->segments[0] == 0;
    if (ok) for (size_t i = 0; i < c.segments; ++i) {
        uint32_t end = i + 1 < c.segments ? b->segments[i + 1] : b->total;
        if (end <= b->segments[i] || end - b->segments[i] > MOBI_SEGMENT_MAX) { ok = false; break; }
    }
    if (ok) for (size_t i = 0; i < c.navigation; ++i) {
        navigation_t *n = &b->navigation[i];
        const char *end = memchr(n->title, 0, sizeof(n->title));
        if ((n->offset != UINT32_MAX && n->offset >= b->total) || !end || end == n->title ||
            n->level >= RE_TOC_LEVELS || (!i && n->level) || (i && n->level > b->navigation[i - 1].level + 1u) ||
            n->reserved[0] || n->reserved[1] || n->reserved[2] ||
            (n->offset == UINT32_MAX && (i + 1 == c.navigation || b->navigation[i + 1].level <= n->level)) ||
            !book_mobi_utf8(n->title, (size_t)(end - n->title))) { ok = false; break; }
    }
    if (ok) {
        memcpy(b->record + 1, records, c.records * sizeof(*records));
        b->count = b->segment_cap = c.segments; b->nav_count = b->nav_cap = c.navigation;
        b->icon_count=c.icons;
        ok = index_checksum(b) == c.checksum;
    }
    free(records); fclose(file);
    if (!ok) {
        free(b->icons); b->icons=NULL; b->icon_count=0;
        free(b->segments); free(b->navigation);
        b->segments = NULL; b->navigation = NULL;
        b->count = b->segment_cap = b->nav_count = b->nav_cap = 0;
    }
    return ok;
}
static void cache_write(book_mobi_t *b, const char *path, const book_index_cache_header_t *key) {
    char temp[PATH_CAP];
    FILE *f = book_index_cache_open_write(path, key, temp, sizeof(temp));
    if (!f) return;
    cache_t c = {b->fingerprint, b->text_records, (uint32_t)b->count, (uint32_t)b->nav_count, (uint32_t)b->icon_count, index_checksum(b)};
    bool ok = fwrite(&c, sizeof(c), 1, f) == 1 &&
        fwrite(b->record + 1, sizeof(*b->record), b->text_records, f) == b->text_records &&
        fwrite(b->segments, sizeof(*b->segments), b->count, f) == b->count &&
        (!b->nav_count || fwrite(b->navigation, sizeof(*b->navigation), b->nav_count, f) == b->nav_count) &&
        (!b->icon_count || fwrite(b->icons,sizeof(*b->icons),b->icon_count,f)==b->icon_count);
    book_index_cache_finish_write(f, temp, path, ok);
}
static void metadata_write(const book_mobi_t *b) {
    char path[PATH_CAP], temp[PATH_CAP]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(b->path, "mobi-meta", META_CACHE_VERSION, path, sizeof(path), &key)) return;
    FILE *f = book_index_cache_open_write(path, &key, temp, sizeof(temp));
    if (!f) return;
    uint32_t checksum = re_legacy_hash(2166136261u, &b->metadata, sizeof(b->metadata));
    bool ok = fwrite(&b->metadata, sizeof(b->metadata), 1, f) == 1 && fwrite(&checksum, sizeof(checksum), 1, f) == 1;
    book_index_cache_finish_write(f, temp, path, ok);
}

esp_err_t book_mobi_open(const char *path, book_mobi_t **out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    book_mobi_t *b = NULL;
    esp_err_t err = headers(path, &b);
    if (err != ESP_OK) return err;
    char cache[PATH_CAP]; book_index_cache_header_t key;
    bool enabled = book_index_cache_prepare(path, "mobi", CACHE_VERSION, cache, sizeof(cache), &key);
    if (!enabled || !cache_read(b, cache, &key)) {
        err = build_index(b);
        if (err != ESP_OK) { book_mobi_close(b); return err; }
        if (enabled && !b->skip_cache) cache_write(b, cache, &key);
    }
    metadata_write(b);
    *out = b;
    return ESP_OK;
}
void book_mobi_close(book_mobi_t *b) {
    if (!b) return;
    if (b->file) fclose(b->file);
    free(b->record); free(b->segments); free(b->navigation); free(b->icons); free(b);
}
size_t book_mobi_chapter_count(const book_mobi_t *b) { return b ? b->count : 0; }
size_t book_mobi_navigation_count(const book_mobi_t *b) { return b ? b->nav_count ? b->nav_count : b->count : 0; }
static size_t chapter_at(const book_mobi_t *b, uint32_t offset) {
    size_t i = 0;
    while (i + 1 < b->count && b->segments[i + 1] <= offset) ++i;
    return i;
}
bool book_mobi_link_target(const book_mobi_t *b,const char *uri,size_t *fragment,uint32_t *offset) {
    uint32_t absolute;
    if (!b || !b->count || !uri || !fragment || !offset || strncmp(uri,"mobi-pos:",9) ||
        !book_mobi_number(uri+9,strlen(uri+9),&absolute) || absolute>=b->total) return false;
    size_t chapter=chapter_at(b,absolute);
    if (absolute<b->segments[chapter]) return false;
    *fragment=chapter; *offset=absolute-b->segments[chapter];
    return true;
}
size_t book_mobi_navigation_chapter(const book_mobi_t *b, size_t pos) {
    if (!b || pos >= book_mobi_navigation_count(b)) return SIZE_MAX;
    return b->nav_count ? b->navigation[pos].offset == UINT32_MAX ? SIZE_MAX : chapter_at(b, b->navigation[pos].offset) : pos;
}
uint8_t book_mobi_navigation_level(const book_mobi_t *b, size_t pos) {
    return b && pos < b->nav_count ? b->navigation[pos].level : 0;
}
size_t book_mobi_navigation_source_offset(const book_mobi_t *b, size_t pos) {
    size_t chapter = book_mobi_navigation_chapter(b, pos);
    return chapter == SIZE_MAX ? SIZE_MAX : b->nav_count ? b->navigation[pos].offset - b->segments[chapter] : 0;
}
esp_err_t book_mobi_navigation_title(const book_mobi_t *b, size_t pos, char *buf, size_t cap) {
    if (!b || pos >= book_mobi_navigation_count(b)) return ESP_ERR_INVALID_ARG;
    return b->nav_count ? book_palm_copy_title(b->navigation[pos].title, buf, cap) : book_mobi_chapter_title(b, pos, buf, cap);
}
esp_err_t book_mobi_chapter_title(const book_mobi_t *b, size_t i, char *buf, size_t cap) {
    if (!b || i >= b->count) return ESP_ERR_INVALID_ARG;
    for (size_t n = 0; n < b->nav_count; ++n)
        if (b->navigation[n].offset != UINT32_MAX && chapter_at(b, b->navigation[n].offset) == i) return book_palm_copy_title(b->navigation[n].title, buf, cap);
    char name[64]; snprintf(name, sizeof(name), ui_tr("第%u节"), (unsigned)i + 1);
    return book_palm_copy_title(name, buf, cap);
}
esp_err_t book_mobi_chapter_name(const book_mobi_t *b, size_t i, char *buf, size_t cap) {
    if (!b || i >= b->count) return ESP_ERR_INVALID_ARG;
    char name[48]; snprintf(name, sizeof(name), "mobi-%u.html", (unsigned)i);
    return book_palm_copy_title(name, buf, cap);
}
uint32_t book_mobi_total_bytes(const book_mobi_t *b) { return b ? b->total : 0; }
uint32_t book_mobi_chapter_byte_offset(const book_mobi_t *b, size_t i) { return b && i < b->count ? b->segments[i] : 0; }

re_fragment_kind_t book_mobi_fragment_kind(const book_mobi_t *b) {
    if (b->plain) return RE_FRAGMENT_TEXT_CP1252;
    return b->encoding == 1252 ? RE_FRAGMENT_HTML_CP1252 : RE_FRAGMENT_HTML_UTF8;
}

esp_err_t book_mobi_stream(book_mobi_t *b, size_t i, re_doc_sink_fn sink, void *ctx) {
    if (!b || i >= b->count || !sink) return ESP_ERR_INVALID_ARG;
    uint32_t begin = b->segments[i], end = i + 1 < b->count ? b->segments[i + 1] : b->total;
    if (end <= begin || end - begin > MOBI_SEGMENT_MAX) return ESP_ERR_INVALID_SIZE;
    uint8_t *compressed = allocate(RECORD_BYTES), *raw = allocate(RECORD_BYTES);
    esp_err_t err = ESP_ERR_NO_MEM;
    if (!compressed || !raw) goto done;
    utf8_state_t utf8={0};
    size_t written = 0, lo = 1, hi = b->text_records + 1u;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u;
        const record_t *r = &b->record[mid];
        if (r->raw + r->len <= begin) lo = mid + 1u;
        else hi = mid;
    }
    for (size_t r = lo; r <= b->text_records; ++r) {
        const record_t *record = &b->record[r];
        if (record->raw >= end) break;
        if (record->raw + record->len <= begin) continue;
        size_t n;
        if ((err = decode_record(b, r, compressed, raw, &n)) != ESP_OK) goto done;
        if (n < record->len) { err = ESP_ERR_INVALID_SIZE; goto done; }
        uint32_t from = record->raw < begin ? begin - record->raw : 0;
        uint32_t to = record->raw + record->len > end ? end - record->raw : record->len;
        // 回放也校验整条字节流，包括 DOM 不显示的属性和注释；不可依赖曾验证过的索引。
        // Validate all replayed bytes, including attributes and comments suppressed by the DOM; the index is not proof.
        if (!validate_bytes(&utf8,raw+from,to-from,b->encoding)) { err=ESP_ERR_INVALID_RESPONSE;goto done; }
        err = sink(ctx, raw + from, to - from);
        if (err != ESP_OK) goto done;
        written += to - from;
    }
    if (utf8.used) err=ESP_ERR_INVALID_RESPONSE;
    else if (written != end - begin) err = ESP_ERR_INVALID_SIZE;
done:
    free(compressed); free(raw);
    return err;
}

static esp_err_t decode_plain_record(void *ctx, const uint8_t *bytes, size_t n) {
    return book_palm_markup_decode(ctx, (const char *)bytes, n, 1252);
}

esp_err_t book_mobi_load_plain(book_mobi_t *b,size_t i,char **utf8,size_t *len) {
    if (!b || !b->plain || !utf8 || !len) return ESP_ERR_INVALID_ARG;
    // 完整记录流成功后才交出 UTF-8 字节。/ Publish UTF-8 bytes only after the complete record stream succeeds.
    book_palm_markup_buf_t body={0};
    const esp_err_t err=book_mobi_stream(b,i,decode_plain_record,&body);
    if (err==ESP_OK) { *utf8=body.s; *len=body.len; }
    else free(body.s);
    return err;
}

typedef struct { book_mobi_t *book; size_t chapter; } mobi_replay_t;

static esp_err_t replay_mobi(void *ctx,re_doc_sink_fn sink,void *sink_ctx) {
    const mobi_replay_t *r=ctx;
    return book_mobi_stream(r->book,r->chapter,sink,sink_ctx);
}

esp_err_t book_mobi_load_projection(book_mobi_t *b,size_t i,const char *anchor,size_t source_offset,
                                   size_t *text_offset,html_text_t *out,html_body_output_t output) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out));
    if (text_offset) *text_offset = 0;
    if (!b || i >= b->count) return ESP_ERR_INVALID_ARG;
    uint32_t begin = b->segments[i], end = i + 1 < b->count ? b->segments[i + 1] : b->total;
    size_t len = end - begin;
    if (!len || len > MOBI_SEGMENT_MAX) return ESP_ERR_INVALID_SIZE;
    if (b->plain) return book_mobi_load_plain(b,i,&out->utf8,&out->len);
    mobi_replay_t replay={b,i};
    const book_palm_projection_t p={.read=replay_mobi,.source=&replay,.len=len,.encoding=b->encoding,
        .format=b,.icon_note=b->icon_count?icon_note_at:NULL,
        .origin=begin,.art={b->first_image,b->records,UINT32_MAX,false},.output=output};
    const esp_err_t err=book_palm_project(&p,anchor,source_offset,text_offset,out);
    if (err==ESP_OK && output!=HTML_BODY_COORDINATES) for (size_t n = 0; n < b->nav_count; ++n) {
        if (b->navigation[n].offset == UINT32_MAX || chapter_at(b, b->navigation[n].offset) != i) continue;
        book_palm_mark_heading(out,b->navigation[n].title);
    }
    return err;
}

esp_err_t book_mobi_load_target(book_mobi_t *b,size_t i,const char *anchor,size_t source_offset,
                                size_t *text_offset,html_text_t *out) {
    return book_mobi_load_projection(b,i,anchor,source_offset,text_offset,out,HTML_BODY_FLOW);
}

int book_mobi_record_image(const book_mobi_t *b,const char *value,size_t len) {
    return book_mobi_image_index(value,len,b->first_image,b->records);
}

static bool mobi_raster(const uint8_t *data,bool *png) {
    *png = !memcmp(data,"\x89PNG\r\n\x1a\n",8);
    return *png || (data[0]==0xff && data[1]==0xd8);
}

esp_err_t __attribute__((cold)) book_mobi_verify_image(book_mobi_t *b,unsigned index,size_t *used) {
    if (index<b->first_image || index>=b->records) return ESP_ERR_NOT_SUPPORTED;
    uint32_t start=b->record[index].offset;
    size_t left=b->record[index+1].offset-start;
    if (left<8 || left>512u*1024u || left>2u*1024u*1024u-*used) return ESP_ERR_NOT_SUPPORTED;
    uint8_t bytes[512];
    const size_t first=left<sizeof(bytes)?left:sizeof(bytes);
    bool png;
    const esp_err_t err=read_at(b,start,bytes,first);
    if (err!=ESP_OK) return err;
    if (!mobi_raster(bytes,&png)) return ESP_ERR_NOT_SUPPORTED;
    *used+=left;
    left-=first;
    while (left) {
        const size_t n=left<sizeof(bytes)?left:sizeof(bytes);
        if (fread(bytes,1,n,b->file)!=n) return ESP_FAIL;
        left-=n;
    }
    return ESP_OK;
}

static bool image_record(const book_mobi_t *b, const char *src, uint32_t *index) {
    return b && src && !strncmp(src, "mobi-", 5) && book_mobi_number(src + 5, strlen(src + 5), index) &&
        *index >= b->first_image && *index < b->records;
}
uint64_t book_mobi_asset_key(const book_mobi_t *b,const char *src) {
    uint32_t index;
    if (!image_record(b,src,&index)) return 0;
    return (uint64_t)b->record[index].offset<<32 | b->record[index+1u].offset;
}

static esp_err_t load_image(book_mobi_t *b, uint32_t index, uint8_t **data, size_t *size, bool *png, size_t budget) {
    *data = NULL; *size = 0; *png = false;
    if (index < b->first_image || index >= b->records) return ESP_ERR_NOT_FOUND;
    size_t len = b->record[index + 1].offset - b->record[index].offset;
    if (len < 8) return ESP_ERR_INVALID_SIZE;
    size_t free_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    size_t available = free_bytes > 2u * 1024u * 1024u ? free_bytes - 2u * 1024u * 1024u : 0;
    if (budget > available) budget = available;
    if (len > 4u * 1024u * 1024u || len > budget) return ESP_ERR_NO_MEM;
    uint8_t signature[8];
    esp_err_t err = read_at(b, b->record[index].offset, signature, sizeof(signature));
    if (err != ESP_OK) return err;
    if (!mobi_raster(signature,png)) return ESP_ERR_NOT_SUPPORTED;
    uint8_t *bytes = allocate(len);
    if (!bytes) return ESP_ERR_NO_MEM;
    err = read_at(b, b->record[index].offset, bytes, len);
    if (err != ESP_OK) { free(bytes); return err; }
    *data = bytes; *size = len;
    return ESP_OK;
}
esp_err_t book_mobi_image(book_mobi_t *b, size_t chapter, const char *src, uint8_t **data, size_t *size, bool *png) {
    if (!data || !size || !png) return ESP_ERR_INVALID_ARG;
    *data = NULL; *size = 0; *png = false;
    uint32_t index;
    if (!b || chapter >= b->count || !image_record(b, src, &index)) return ESP_ERR_NOT_FOUND;
    size_t free_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    return load_image(b, index, data, size, png, free_bytes > 2u * 1024u * 1024u ? free_bytes - 2u * 1024u * 1024u : 0);
}
esp_err_t book_mobi_image_dimensions(book_mobi_t *b, size_t chapter, const char *src, unsigned *w, unsigned *h) {
    if (!w || !h) return ESP_ERR_INVALID_ARG;
    *w = *h = 0;
    uint32_t index;
    if (!b || chapter >= b->count || !image_record(b, src, &index)) return ESP_ERR_NOT_FOUND;
    size_t full_len = b->record[index + 1].offset - b->record[index].offset;
    if (full_len < 8) return ESP_ERR_INVALID_SIZE;
    size_t len = full_len > RECORD_BYTES ? RECORD_BYTES : full_len;
    uint8_t *data = allocate(len);
    if (!data) return ESP_ERR_NO_MEM;
    esp_err_t err = read_at(b, b->record[index].offset, data, len);
    if (err != ESP_OK) { free(data); return err; }
    bool png;
    bool supported=mobi_raster(data,&png);
    if (!supported || !book_image_dimensions(data, len, png, w, h) || !*w || !*h) {
        *w = *h = 0;
        err = ESP_ERR_NOT_SUPPORTED;
    }
    free(data);
    if (err == ESP_ERR_NOT_SUPPORTED && supported && !png && full_len > len) {
        // 少数 JPEG 帧头在 4 KiB 之后，回退完整读取以保持排版尺寸兼容。
        // Fall back to a full read for JPEGs whose frame header lies past 4 KiB.
        uint8_t *image = NULL; size_t bytes = 0; bool image_png = false;
        err = book_mobi_image(b, chapter, src, &image, &bytes, &image_png);
        if (err == ESP_OK && (!book_image_dimensions(image, bytes, image_png, w, h) || !*w || !*h)) {
            *w = *h = 0;
            err = ESP_ERR_NOT_SUPPORTED;
        }
        free(image);
    }
    return err;
}
esp_err_t book_mobi_cover_bounded(const char *path, uint8_t **data, size_t *size, bool *png, size_t budget) {
    if (!data || !size || !png) return ESP_ERR_INVALID_ARG;
    *data = NULL; *size = 0; *png = false;
    book_mobi_t *b = NULL;
    esp_err_t err = headers(path, &b);
    if (err == ESP_OK) {
        err = load_image(b, b->cover, data, size, png, budget);
        book_mobi_close(b);
    }
    return err;
}
esp_err_t book_mobi_metadata(const char *path, char *title, size_t title_cap, char *author, size_t author_cap) {
    if (!title || !title_cap || !author || !author_cap) return ESP_ERR_INVALID_ARG;
    title[0] = author[0] = 0;
    book_mobi_t *b = NULL;
    esp_err_t err = headers(path, &b);
    if (err != ESP_OK) return err;
    metadata_write(b);
    err = book_palm_copy_title(b->metadata.title, title, title_cap);
    if (err == ESP_OK) err = book_palm_copy_title(b->metadata.author, author, author_cap);
    book_mobi_close(b);
    return err;
}
esp_err_t book_mobi_metadata_cached(const char *source, char *title, size_t title_cap, char *author, size_t author_cap) {
    if (!title || !title_cap || !author || !author_cap) return ESP_ERR_INVALID_ARG;
    title[0] = author[0] = 0;
    char path[PATH_CAP]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, "mobi-meta", META_CACHE_VERSION, path, sizeof(path), &key)) return ESP_ERR_NOT_FOUND;
    FILE *f = book_index_cache_open_read(path, &key);
    if (!f) return ESP_ERR_NOT_FOUND;
    metadata_t meta; uint32_t checksum;
    bool ok = fread(&meta, sizeof(meta), 1, f) == 1 && fread(&checksum, sizeof(checksum), 1, f) == 1 &&
        fgetc(f) == EOF && checksum == re_legacy_hash(2166136261u, &meta, sizeof(meta)) &&
        memchr(meta.title, 0, sizeof(meta.title)) && memchr(meta.author, 0, sizeof(meta.author));
    fclose(f);
    if (!ok || !book_mobi_utf8(meta.title, strlen(meta.title)) || !book_mobi_utf8(meta.author, strlen(meta.author))) return ESP_ERR_INVALID_RESPONSE;
    esp_err_t err = book_palm_copy_title(meta.title, title, title_cap);
    return err == ESP_OK ? book_palm_copy_title(meta.author, author, author_cap) : err;
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
void book_mobi_memory_stats(const book_mobi_t *b, reader_source_memory_stats_t *stats) {
    if (!b) return;
    stats->mobi_state = reader_memory_owned(b);
    stats->mobi_index = reader_memory_owned(b->record) + reader_memory_owned(b->segments) + reader_memory_owned(b->navigation) + reader_memory_owned(b->icons);
    stats->open_files += b->file != NULL;
}
#endif
