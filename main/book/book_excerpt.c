/* SPDX-License-Identifier: Apache-2.0
 * 中文：确认显示后从有界正文选句，随进度交替保存双副本；绘制与逐页观察不读卡。
 * English: Select from bounded confirmed text and save alternating copies with progress; painting and page observation perform no storage IO.
 */
#include "book_excerpt.h"
#include "book_index_cache.h"
#include "book_path.h"
#include "../reader_engine/re_utf8_scalar.h"
#include <stddef.h>
#include <string.h>
#include <sys/stat.h>

#define EXCERPT_HISTORY 4u

typedef struct { uint32_t checksum; char text[BOOK_EXCERPT_CAP]; } legacy_excerpt_t;
typedef struct {
    uint32_t checksum, sequence, positioned, chapter, begin, end, pages;
    uint32_t history[EXCERPT_HISTORY];
    char text[BOOK_EXCERPT_CAP];
} excerpt_t;

static excerpt_t s_value;
static book_index_cache_header_t s_source;
static char s_path[BOOK_STORE_PATH_MAX];
static int s_slot;
static bool s_dirty, s_visible;
static size_t s_visible_chapter, s_visible_begin, s_visible_end;
static uint32_t s_visible_slice;
static const char *const s_tags[] = {"quote-a", "quote-b"};

static uint32_t hash_bytes(const void *data, size_t len) {
    const uint8_t *bytes = data;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < len; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static uint32_t checksum(const char *text) { return hash_bytes(text, strlen(text)); }

static uint32_t record_checksum(const excerpt_t *value) {
    size_t skip = offsetof(excerpt_t, sequence);
    return hash_bytes((const uint8_t *)value + skip, sizeof(*value) - skip);
}

static bool read_record(const char *source, unsigned slot, excerpt_t *out) {
    char path[160]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, s_tags[slot], 2, path, sizeof(path), &key)) return false;
    FILE *file = book_index_cache_open_read(path, &key);
    if (!file) return false;
    bool ok = fread(out, 1, sizeof(*out), file) == sizeof(*out) && fgetc(file) == EOF;
    fclose(file);
    return ok && out->sequence && out->positioned == 1 && out->begin <= out->end &&
        out->pages <= BOOK_EXCERPT_INTERVAL && strnlen(out->text, sizeof(out->text)) < sizeof(out->text) &&
        out->checksum == record_checksum(out);
}

static bool read_latest(const char *source, excerpt_t *out, int *slot) {
    excerpt_t other;
    bool a = read_record(source, 0, out), b = read_record(source, 1, &other);
    if (b && (!a || (other.sequence != out->sequence &&
                    (uint32_t)(other.sequence - out->sequence) < UINT32_C(0x80000000)))) {
        *out = other; *slot = 1;
    } else *slot = a ? 0 : -1;
    return a || b;
}

static bool read_legacy(const char *source, char out[BOOK_EXCERPT_CAP]) {
    char path[160]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, "quote", 1, path, sizeof(path), &key)) return false;
    FILE *file = book_index_cache_open_read(path, &key);
    if (!file) return false;
    legacy_excerpt_t value;
    bool ok = fread(&value, 1, sizeof(value), file) == sizeof(value) && fgetc(file) == EOF;
    fclose(file);
    ok = ok && strnlen(value.text, sizeof(value.text)) < sizeof(value.text) && value.text[0] &&
        value.checksum == checksum(value.text);
    if (ok) memcpy(out, value.text, sizeof(value.text));
    return ok;
}

// 路径逐字节比较，缓存哈希包含槽名，不能用 A 槽哈希校验 B 槽。
// Compare the entire path. Cache hashes include the slot tag, so A's hash cannot validate B.
static bool current_slot(const char *source, unsigned slot, char path[160], book_index_cache_header_t *key) {
    return source && s_path[0] && !strcmp(source, s_path) &&
        book_index_cache_prepare(source, s_tags[slot], 2, path, 160, key) &&
        key->source_size == s_source.source_size && key->modified == s_source.modified;
}

bool book_excerpt_load(const char *source, char out[BOOK_EXCERPT_CAP]) {
    if (!out) return false;
    out[0] = 0;
    char path[160]; book_index_cache_header_t key;
    if (current_slot(source, 0, path, &key)) {
        memcpy(out, s_value.text, sizeof(s_value.text));
        return out[0] != 0;
    }
    excerpt_t value; int slot;
    if (read_latest(source, &value, &slot)) {
        memcpy(out, value.text, sizeof(value.text));
        return out[0] != 0;
    }
    return read_legacy(source, out);
}

void book_excerpt_reset(void) {
    s_value = (excerpt_t){0}; s_path[0] = 0; s_slot = -1;
    s_dirty = s_visible = false;
}

void book_excerpt_begin(const char *source) {
    book_excerpt_reset();
    char path[160];
    if (!source || strlen(source) >= sizeof(s_path) ||
        !book_index_cache_prepare(source, s_tags[0], 2, path, sizeof(path), &s_source)) return;
    memcpy(s_path, source, strlen(source) + 1);
    if (!read_latest(source, &s_value, &s_slot)) {
        s_value = (excerpt_t){0};
        if (read_legacy(source, s_value.text)) s_value.history[0] = checksum(s_value.text);
    }
}

void book_excerpt_reposition(size_t chapter, size_t begin, size_t end) {
    if (!s_path[0] || chapter > UINT32_MAX || begin > end || end > UINT32_MAX) return;
    s_value.positioned = 1; s_value.chapter = (uint32_t)chapter;
    s_value.begin = (uint32_t)begin; s_value.end = (uint32_t)end;
    s_value.pages = 0; s_visible = false; s_dirty = true;
}

static bool terminator(uint32_t cp) {
    return cp == 0x3002 || cp == 0xff01 || cp == 0xff1f || cp == '!' || cp == '?';
}

static bool starts_sentence(const char *text, size_t begin) {
    if (!begin) return true;
    size_t previous = begin - 1;
    while (previous && ((uint8_t)text[previous] & 0xc0) == 0x80) --previous;
    uint32_t cp;
    return re_utf8_read_scalar(text + previous, begin - previous, &cp) &&
        (terminator(cp) || cp == '\n' || cp == '\r');
}

static bool contains_ascii(const char *text, const char *needle) {
    for (; *text; ++text) {
        size_t i = 0;
        while (needle[i] && text[i]) {
            unsigned c = (uint8_t)text[i];
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
            if (c != (unsigned char)needle[i]) break;
            ++i;
        }
        if (!needle[i]) return true;
    }
    return false;
}

static bool usable(const char *text) {
    const char *const notices[] = {"版权", "著作权", "仅供", "禁止转载", "copyright",
                                  "all rights reserved", "isbn", "http://", "https://", "www."};
    for (size_t i = 0; i < sizeof(notices) / sizeof(notices[0]); ++i)
        if (strstr(text, notices[i]) || contains_ascii(text, notices[i])) return false;
    uint32_t hash = checksum(text);
    for (unsigned i = 0; i < EXCERPT_HISTORY; ++i) if (s_value.history[i] == hash) return false;
    return true;
}

static void sentence(const char *s, size_t len, size_t available, bool boundary, char *out, unsigned *best) {
    size_t start = 0; unsigned units = 0, chars = 0;
    for (size_t i = 0; i < len;) {
        uint32_t cp; unsigned n = re_utf8_read_scalar(s + i, len - i, &cp);
        if (!n || !cp) { ++i; start = i; units = chars = 0; boundary = false; continue; }
        if (cp == '\n' || cp == '\r') { i += n; start = i; units = chars = 0; boundary = true; continue; }
        if (!chars && (cp <= 32 || cp == 0x3000 || cp == 0x201c || cp == 0x2018 || cp == '"' || cp == '\'')) {
            i += n; start = i; continue;
        }
        units += cp < 128 ? 1 : 2; ++chars;
        // 可见范围可能截在小数点；只前瞻原段落内的一字节，不摘录未显示文字。/ Peek within the source paragraph without quoting unseen text.
        bool end = terminator(cp) || (cp == '.' && (i + n == available || (uint8_t)s[i + n] <= 32));
        i += n;
        if (!end) continue;
        if (boundary && chars >= 8 && units <= 100 && i - start < BOOK_EXCERPT_CAP) {
            char candidate[BOOK_EXCERPT_CAP];
            memcpy(candidate, s + start, i - start); candidate[i - start] = 0;
            unsigned score = units <= 64 ? units : 128 - units;
            if (score >= *best && usable(candidate)) {
                memcpy(out, candidate, i - start + 1); *best = score;
            }
        }
        start = i; units = chars = 0; boundary = true;
    }
}

static const char *borrow_excerpt_window(const void *ctx,size_t begin,size_t end) {
    const html_text_t *text=ctx;
    return text->utf8 && begin<end && end<=text->len?text->utf8+begin:NULL;
}
static bool borrow_excerpt_paragraph(const void *ctx,size_t index,size_t *begin,size_t *end) {
    const html_text_t *text=ctx;
    if (index>=text->count || text->count>HTML_TEXT_MAX_BLOCKS) return false;
    if (!text->slice_blocks) return false;
    const html_slice_block_t *span=&text->slice_blocks[index];
    if (span->end_flags&(HTML_SLICE_IMAGE|HTML_SLICE_SKIP)) return false;
    *begin=span->start;
    *end=html_span_end(span);
    return *begin<*end && *end<=text->len;
}
book_excerpt_source_t book_excerpt_text_source(const html_text_t *text) {
    if (!text) return (book_excerpt_source_t){0};
    return (book_excerpt_source_t){text,text->len,text->count,borrow_excerpt_window,borrow_excerpt_paragraph};
}

static void scan_excerpt_range(const book_excerpt_source_t *text,size_t lo,size_t hi,size_t stop,
    bool paragraph_start,char *out,unsigned *best) {
    // 只前看一个字节判断英文点号，向后最多读一个 UTF-8 标量判句首。
    // Peek one byte for an English period and look back at most one UTF-8 scalar for a sentence start.
    const size_t from=paragraph_start?lo:lo>BOOK_EXCERPT_LOOKBEHIND?lo-BOOK_EXCERPT_LOOKBEHIND:0u;
    const char *bytes=text->window(text->context,from,hi+(hi<stop));
    if (bytes) sentence(bytes+(lo-from),hi-lo,stop-lo,
        paragraph_start || starts_sentence(bytes,lo-from),out,best);
}
static bool select_sentence(const book_excerpt_source_t *text,size_t begin,size_t end,char *out) {
    if (end - begin > BOOK_EXCERPT_SCAN_BYTES) begin = end - BOOK_EXCERPT_SCAN_BYTES;
    unsigned best = 0; out[0] = 0;
    if (!text->paragraphs) scan_excerpt_range(text,begin,end,text->length,!begin,out,&best);
    else if (text->paragraph && text->paragraphs<=HTML_TEXT_MAX_BLOCKS) {
        for (size_t i=0;i<text->paragraphs;++i) {
            size_t start,limit;
            if (!text->paragraph(text->context,i,&start,&limit) || start>=limit || limit>text->length) continue;
            size_t lo=start>begin?start:begin,hi=limit<end?limit:end;
            if (lo<hi) scan_excerpt_range(text,lo,hi,limit,lo==start,out,&best);
        }
    }
    return out[0] != 0;
}

void book_excerpt_observe_source(const book_excerpt_source_t *text,size_t chapter,uint32_t slice,size_t begin,size_t end,
    uint32_t logical_begin,uint32_t logical_end,bool forward) {
    if (!s_path[0] || !text || !text->window || !text->length || text->length>UINT32_MAX || chapter>UINT32_MAX) return;
    if (begin>=end || end>text->length || logical_begin>=logical_end) return;
    bool same = s_value.positioned && chapter == s_value.chapter && logical_begin < s_value.end && logical_end > s_value.begin;
    bool changed = !s_value.positioned || chapter != s_value.chapter || logical_begin != s_value.begin || logical_end != s_value.end;
    bool was_visible = s_visible;
    bool contiguous = was_visible && chapter == s_visible_chapter && slice==s_visible_slice && begin >= s_visible_begin && begin <= s_visible_end;
    if (!contiguous) s_visible_begin = begin;
    s_visible = true; s_visible_chapter = chapter; s_visible_end = end; s_visible_slice=slice;
    bool advanced = s_value.positioned && forward &&
        (chapter > s_value.chapter || (chapter == s_value.chapter && logical_begin >= s_value.end));
    if (!same) {
        if (advanced) { if (s_value.pages < BOOK_EXCERPT_INTERVAL) ++s_value.pages; }
        else s_value.pages = 0;
    }
    // 重排也更新当前边界，避免后续翻页仍与旧大页比较。/ Keep reflowed bounds current for the next real turn.
    s_value.positioned = 1; s_value.chapter = (uint32_t)chapter;
    s_value.begin=logical_begin; s_value.end=logical_end;
    if (changed) s_dirty = true;
    if (same && (s_value.text[0] || (!changed && was_visible))) return;
    if (s_value.text[0] && s_value.pages < BOOK_EXCERPT_INTERVAL) return;
    char candidate[BOOK_EXCERPT_CAP];
    if (!select_sentence(text, s_visible_begin, end, candidate)) return;
    memcpy(s_value.text, candidate, strlen(candidate) + 1);
    memmove(s_value.history + 1, s_value.history, (EXCERPT_HISTORY - 1) * sizeof(s_value.history[0]));
    s_value.history[0] = checksum(candidate); s_value.pages = 0;
    s_dirty = true;
    s_visible_begin = begin;
}

void book_excerpt_observe_slice(const html_text_t *text,size_t chapter,uint32_t slice,size_t begin,size_t end,
    uint32_t logical_begin,uint32_t logical_end,bool forward) {
    if (!text || !text->utf8) return;
    const book_excerpt_source_t source=book_excerpt_text_source(text);
    book_excerpt_observe_source(&source,chapter,slice,begin,end,logical_begin,logical_end,forward);
}

void book_excerpt_observe(const html_text_t *text,size_t chapter,size_t begin,size_t end,bool forward) {
    if (text && end>text->len) end=text->len;
    if (end<=UINT32_MAX && begin<end)
        book_excerpt_observe_slice(text,chapter,0,begin,end,(uint32_t)begin,(uint32_t)end,forward);
}

bool book_excerpt_flush(const char *source) {
    if (!s_dirty) return true;
    unsigned slot = s_slot == 0 ? 1 : 0;
    char path[160], temp[176]; book_index_cache_header_t key;
    if (!current_slot(source, slot, path, &key)) return false;
    excerpt_t value = s_value;
    if (!++value.sequence) ++value.sequence;
    value.checksum = record_checksum(&value);
    // 仅覆写已有的等长备用槽，最新校验副本不动；首次写和短文件仍通过临时文件发布。
    // Overwrite only an equal-sized inactive slot. Keep the latest checked copy intact and stage new or short files.
    struct stat st;
    if (s_slot >= 0 && !stat(path, &st) && S_ISREG(st.st_mode) && st.st_size == (off_t)(sizeof(key) + sizeof(value))) {
        FILE *file = fopen(path, "r+b");
        if (!file) return false;
        book_index_cache_header_t found;
        if (fread(&found, 1, sizeof(found), file) == sizeof(found) && !memcmp(&found, &key, sizeof(key))) {
            bool ok = !fseek(file, sizeof(key), SEEK_SET) &&
                      fwrite(&value, 1, sizeof(value), file) == sizeof(value) && !fflush(file);
            if (fclose(file) || !ok) return false;
            goto saved;
        }
        if (fclose(file)) return false;
    }
    {
        FILE *file = book_index_cache_open_write(path, &key, temp, sizeof(temp));
        if (!file || !book_index_cache_finish_write(file, temp, path, fwrite(&value, 1, sizeof(value), file) == sizeof(value))) return false;
    }
saved:
    s_value = value; s_slot = (int)slot; s_dirty = false;
    return true;
}
