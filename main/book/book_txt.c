/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：流式 TXT 编码识别、目录与按章转码。
 * English: Streaming TXT encoding detection, indexing and chapter conversion.
 * 冻结：原始偏移用于进度；排版分段上限 2048；长书可另建最多 4096 项目录；不加载整本书。
 * Frozen: Keep source offsets and at most 2048 layout segments. Long books may add up to
 * 4096 independent TOC entries; never load the whole book.
 * 中文：卷章识别仅影响逻辑目录；保留原 UTF-8/GBK 分段以兼容续读与书签。
 * English: Volume and chapter matching affects only navigation, preserving old UTF-8/GBK segments for resume and bookmarks.
 */
#include "../diagnostics/reader_perf.h"
#include "book_source_internal.h"
#include "book_index_cache.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <limits.h>
#define READ_BLOCK (64 * 1024)
#define PART_TARGET (48 * 1024)
#define HEADING_LINE_BYTES 256
#define TXT_CACHE_VERSION 4u
typedef struct {
    uint32_t total;
    uint32_t bom;
    uint32_t count;
    uint8_t encoding;
    uint8_t reserved[3];
    uint32_t nav_count;
} txt_cache_payload_t;
typedef struct {
    FILE *file; ///< 只读句柄 / Read-only handle
    unsigned char bytes[READ_BLOCK + 4]; ///< 跨块字符余量 / Room for a cross-block character
    size_t pos, used; ///< 缓冲游标 / Buffer cursors
    uint32_t offset; ///< 原文件游标 / Source cursor
    book_txt_encoding_t encoding; ///< 编码 / Encoding
} reader_t;

static bool next(reader_t *r, book_txt_unit_t *unit) {
    if (r->used - r->pos < 4) {
#if CONFIG_READER_PERF
        READER_PERF_SCOPE(READER_PERF_READ);
#endif
        size_t tail = r->used - r->pos;
        memmove(r->bytes, r->bytes + r->pos, tail);
        r->used = tail + fread(r->bytes + tail, 1, READ_BLOCK, r->file); r->pos = 0;
    }
    size_t n = r->used - r->pos;
    if (!n) return false;
    size_t k = book_txt_decode(r->encoding, r->bytes + r->pos, n, unit);
    r->pos += k; r->offset += k; return true;
}
static esp_err_t reset(reader_t *r, book_txt_t *b, uint32_t offset) {
    memset(r, 0, sizeof(*r)); r->file = b->file; r->encoding = b->encoding; r->offset = offset;
    clearerr(b->file);
    return fseek(b->file, (long)offset, SEEK_SET) ? ESP_FAIL : ESP_OK;
}
static bool heading_number(uint32_t cp) {
    return (cp >= '0' && cp <= '9') || (cp >= 0xff10 && cp <= 0xff19) ||
        cp == 0x3007 || cp == 0x96f6 || cp == 0x4e00 || cp == 0x4e8c ||
        cp == 0x4e09 || cp == 0x56db || cp == 0x4e94 || cp == 0x516d ||
        cp == 0x4e03 || cp == 0x516b || cp == 0x4e5d || cp == 0x5341 ||
        cp == 0x767e || cp == 0x5343 || cp == 0x4e07 || cp == 0x4e24;
}
// 只消费编号和单位，卷名、篇名与正文标题不参与重复题头判断。
// Consume only the number and unit; volume names and chapter titles do not identify duplicates.
static size_t heading_marker(const char *s, uint32_t *unit) {
    if (strncmp(s, "第", 3)) return 0;
    const char *begin = s; s += 3; size_t digits = 0;
    while (*s) {
        uint32_t cp; size_t n = book_txt_utf8_one((const unsigned char *)s, strlen(s), &cp);
        if (heading_number(cp) && ++digits <= 16) { s += n; continue; }
        if (digits && (cp == 0x7ae0 || cp == 0x8282 || cp == 0x5377 || cp == 0x56de ||
                       cp == 0x96c6 || cp == 0x90e8 || cp == 0x7bc7)) {
            *unit = cp; return (size_t)(s + n - begin);
        }
        break;
    }
    return 0;
}
static bool heading(const char *s, char key[HEADING_LINE_BYTES + 1]) {
    if (!strncasecmp(s, "Chapter", 7)) {
        const char *number = s + 7;
        while (*number == ' ') ++number;
        const char *end = number;
        while (isdigit((unsigned char)*end)) ++end;
        size_t digits = (size_t)(end - number);
        if (!digits || digits > 16 || (*end && *end != ' ' && *end != '.' && *end != ':')) return false;
        memcpy(key, number, digits); key[digits] = 0; return true;
    }
    uint32_t unit;
    size_t n = heading_marker(s, &unit);
    if (!n || strstr(s, "。")) return false;
    // 无空格的卷/篇前缀必须含后续章号，避免把“第九集团军”等正文当成目录。
    // Unspaced volume prefixes need a later chapter marker, excluding prose such as army names.
    bool boundary = !s[n] || s[n] == ' ';
    bool chapter = unit == 0x7ae0 || unit == 0x56de || unit == 0x8282;
    if (chapter && !boundary && strlen(s + n) > 40) return false;
    if (chapter && !boundary && !strncmp(s + n, "到", 3) &&
        (!s[n + 3] || strchr("!,~", s[n + 3]) || !strncmp(s + n + 3, "！", 3) ||
         !strncmp(s + n + 3, "，", 3) || !strncmp(s + n + 3, "～", 3))) return false;
    memcpy(key, s, n); size_t used = n;
    for (const char *p = strstr(s + n, "第"); p; p = strstr(p + 3, "第")) {
        uint32_t nested; size_t bytes = heading_marker(p, &nested);
        if (!bytes) continue;
        memcpy(key + used, p, bytes); used += bytes;
        if (nested == 0x7ae0 || nested == 0x56de || nested == 0x8282) chapter = true;
    }
    key[used] = 0;
    return boundary || chapter;
}
static bool nav_delimiter(const char *s) {
    return !*s || *s == ' ' || *s == ':' || *s == '.' || !strncmp(s, "：", 3) || !strncmp(s, "、", 3);
}
static bool volume_unit(uint32_t unit) {
    return unit == 0x5377 || unit == 0x90e8 || unit == 0x7bc7 || unit == 0x8f91 || unit == 0x8f2f;
}
// 只接受规范罗马数字，避免将英文单词当编号。/ Accept canonical Roman numerals rather than English words.
static const char *roman_number_end(const char *s) {
    const char *p = s;
    for (unsigned i = 0; i < 3 && (*p == 'M' || *p == 'm'); ++i) ++p;
    static const char symbol[][3] = {{'C','D','M'}, {'X','L','C'}, {'I','V','X'}};
    for (size_t i = 0; i < 3; ++i) {
        int a = toupper((unsigned char)*p);
        int b = a ? toupper((unsigned char)p[1]) : 0;
        if (a == symbol[i][0] && (b == symbol[i][1] || b == symbol[i][2])) { p += 2; continue; }
        if (a == symbol[i][1]) ++p;
        for (unsigned j = 0; j < 3 && toupper((unsigned char)*p) == symbol[i][0]; ++j) ++p;
    }
    return p;
}
static bool nav_heading(const char *s, char key[HEADING_LINE_BYTES + 1], bool *volume) {
    // 句末标点与正文中的常见分隔符不是题头。/ Reject end-of-sentence and common prose punctuation.
    if (strstr(s, "。") || strstr(s, "！") || strstr(s, "？") || strstr(s, "，") ||
        strchr(s, '!') || strchr(s, '?') || strchr(s, ';') || strchr(s, ',')) return false;
    static const struct {
        const char *name;
        bool volume;
        bool numbered;
    } names[] = {
        {"Prologue", false, false}, {"Epilogue", false, false}, {"Preface", false, false},
        {"Afterword", false, false}, {"Chapter", false, true}, {"Part", false, true}, {"Volume", true, true},
        {"序", false, false}, {"序言", false, false}, {"前言", false, false}, {"序章", false, false},
        {"楔子", false, false}, {"尾声", false, false}, {"尾聲", false, false}, {"后记", false, false},
        {"後記", false, false}, {"番外", false, false},
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        size_t n = strlen(names[i].name);
        if (strncasecmp(s, names[i].name, n)) continue;
        const char *end = s + n;
        if (names[i].numbered) {
            while (*end == ' ') ++end;
            size_t digits = strspn(end, "0123456789");
            if (digits && digits <= 16) end += digits;
            else {
                const char *roman = roman_number_end(end);
                if (roman == end) continue;
                end = roman;
            }
        } else if (!strcmp(names[i].name, "番外") && !nav_delimiter(end)) {
            size_t count = 0;
            while (*end && count < 8) {
                uint32_t cp; size_t width = book_txt_utf8_one((const unsigned char *)end, strlen(end), &cp);
                if (!heading_number(cp)) break;
                end += width; ++count;
            }
        }
        if (!nav_delimiter(end)) continue;
        // 旧 Chapter 十进制与卷首重复章沿用旧去重键。/ Reuse the old decimal Chapter deduplication key.
        if (!names[i].numbered || names[i].volume || !heading(s, key)) {
            for (size_t j = 0; j < (size_t)(end - s); ++j)
                key[j] = (char)tolower((unsigned char)s[j]);
            key[end - s] = 0;
        }
        *volume = names[i].volume;
        return true;
    }
    uint32_t unit = 0;
    size_t n = heading_marker(s, &unit);
    if (!n && !strncmp(s, "第", 3)) {
        // 新识别的节、幕及卷字，不改旧排版切章规则。/ Extra units only for navigation, not old layout boundaries.
        const char *p = s + 3; size_t digits = 0;
        while (*p && digits <= 16) {
            uint32_t cp; size_t k = book_txt_utf8_one((const unsigned char *)p, strlen(p), &cp);
            if (heading_number(cp)) { p += k; ++digits; continue; }
            if (digits && (cp == 0x7bc0 || cp == 0x5e55 || cp == 0x8f91 || cp == 0x8f2f)) {
                unit = cp; n = (size_t)(p + k - s);
            }
            break;
        }
    }
    if (!n) return false;
    bool is_volume = volume_unit(unit), compound = false;
    if (is_volume) for (const char *p = strstr(s + n, "第"); p; p = strstr(p + 3, "第")) {
        uint32_t nested;
        if (heading_marker(p, &nested) && !volume_unit(nested) && nested != 0x96c6) { compound = true; break; }
    }
    if (!heading(s, key)) {
        if (is_volume || unit == 0x96c6) {
            if (!nav_delimiter(s + n)) return false;
        } else if (!nav_delimiter(s + n) && strlen(s + n) > 40) return false;
        memcpy(key, s, n); key[n] = 0;
    }
    *volume = (is_volume || unit == 0x96c6) && !compound;
    return true;
}
static void copy_title(char *dst, size_t cap, const char *title) {
    size_t used = 0, bytes = strlen(title);
    while (used < bytes) {
        uint32_t cp;
        size_t n = book_txt_utf8_one((const unsigned char *)title + used, bytes - used, &cp);
        if (used + n >= cap) break;
        used += n;
    }
    memcpy(dst, title, used); dst[used] = 0;
}
static bool add(book_txt_t *b, uint32_t offset, const char *title) {
    if (b->count == BOOK_CHAPTER_MAX) return false;
    book_entry_t *e = &b->entries[b->count++]; e->offset = offset;
    if (title) copy_title(e->title, sizeof(e->title), title);
    else snprintf(e->title, sizeof(e->title), "Part %u", (unsigned)b->count);
    return true;
}
typedef struct {
    char key[HEADING_LINE_BYTES + 1]; ///< 上个题头的编号序列 / Previous heading's numbered markers
    bool before_body; ///< 尚未遇到正文 / No body text encountered yet
} heading_state_t;
typedef struct {
    char text[HEADING_LINE_BYTES + 1];
    size_t len;
    bool overflow;
} heading_line_t;

static void append_heading_char(heading_line_t *line, uint32_t cp) {
    if (line->overflow) return;
    // 缩进不占题头预算，内部空白折成一个空格；原文件与偏移不变。
    // Indentation uses no heading budget; fold internal whitespace while preserving source offsets.
    if (cp == ' ' || cp == '\t' || cp == 0x3000 || cp == 0xa0) {
        if (!line->len || line->text[line->len - 1] == ' ') return;
        cp = ' ';
    }
    char bytes[4]; size_t n = book_txt_utf8_encode(cp, bytes);
    if (line->len + n <= HEADING_LINE_BYTES) {
        memcpy(line->text + line->len, bytes, n); line->len += n; line->text[line->len] = 0;
    } else line->overflow = true;
}
static void clear_heading_line(heading_line_t *line) {
    line->len = 0; line->text[0] = 0; line->overflow = false;
}

// 只剥离“序号.第N章”中的外层序号；普通编号列表不是章节。
// Strip the outer list number from “N.第N章” only; ordinary numbered lists are not chapters.
static const char *skip_outer_number(const char *line) {
    size_t digits = strspn(line, "0123456789");
    if (!digits || digits > 6 || line[digits] != '.') return line;
    const char *inner = line + digits + 1;
    if (*inner == ' ') ++inner;
    uint32_t unit;
    return heading_marker(inner, &unit) && unit == 0x7ae0 ? inner : line;
}

static const char *distinct_heading(heading_line_t *line, heading_state_t *state,
                                    bool *volume) {
    char key[HEADING_LINE_BYTES + 1];
    if (line->len && line->text[line->len - 1] == ' ') line->text[line->len - 1] = 0;
    const char *text = volume ? skip_outer_number(line->text) : line->text;
    if (line->overflow || !(volume ? nav_heading(text, key, volume) : heading(text, key))) {
        if (line->overflow || *text) state->before_body = false;
        return NULL;
    }
    if (state->before_body) {
        if (!strcmp(key, state->key)) return NULL;
        // 重复题头可省略篇卷前缀；两边都带前缀时仍须区分篇卷。
        // Repeated headings may omit a volume prefix; retain distinct volumes when both specify one.
        const char *last = strstr(key, "第"), *previous = strstr(state->key, "第");
        if (last && previous) {
            const char *next;
            while ((next = strstr(last + 3, "第"))) last = next;
            while ((next = strstr(previous + 3, "第"))) previous = next;
            if ((last == key || previous == state->key) && !strcmp(last, previous)) return NULL;
        }
    }
    strcpy(state->key, key); state->before_body = true;
    return text;
}

static void clear_navigation(book_txt_t *b) {
    free(b->nav); b->nav = NULL; b->nav_count = b->nav_capacity = 0;
}
static bool reserve_navigation(book_txt_t *b, size_t capacity) {
    if (capacity <= b->nav_capacity) return true;
    book_txt_nav_t *nav = heap_caps_realloc(b->nav, capacity * sizeof(*nav), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!nav) return false;
    b->nav = nav; b->nav_capacity = capacity;
    return true;
}
static esp_err_t add_navigation(book_txt_t *b, uint32_t part, uint32_t text_offset, uint8_t level, const char *title) {
    if (b->nav_count == BOOK_TXT_NAV_MAX) return ESP_ERR_INVALID_SIZE;
    if (b->nav_count == b->nav_capacity && !reserve_navigation(b, b->nav_capacity ? b->nav_capacity * 2 : 64))
        return ESP_ERR_NO_MEM;
    book_txt_nav_t *entry = &b->nav[b->nav_count++];
    *entry = (book_txt_nav_t){.part = part, .text_offset = text_offset, .level = level};
    copy_title(entry->title, sizeof(entry->title), title);
    return ESP_OK;
}

static esp_err_t index_book(reader_t *r, book_txt_t *b) {
    esp_err_t err = reset(r, b, b->bom); if (err) return err;
    heading_line_t line = {0}; heading_state_t state = {0};
    bool cr = false;
    uint32_t start = b->bom; book_txt_unit_t unit;
    while (next(r, &unit)) {
        uint32_t cp = unit.cp;
        if (cp == '\n' && cr) { start = r->offset; cr = false; continue; }
        cr = cp == '\r';
        if (cp == '\n' || cr) {
            const char *title = distinct_heading(&line, &state, NULL);
            if (title && !add(b, start, title)) { b->count = 0; return ESP_OK; }
            start = r->offset; clear_heading_line(&line);
        } else {
            append_heading_char(&line, cp);
            if (unit.extra) append_heading_char(&line, unit.extra);
        }
    }
    if (ferror(b->file)) return ESP_FAIL;
    const char *title = distinct_heading(&line, &state, NULL);
    if (title && !add(b, start, title)) { b->count = 0; return ESP_OK; }
    bool fallback = !b->count;
    if (b->count) b->entries[0].offset = 0;
    for (size_t i = 0; i < b->count; ++i) {
        uint32_t end = i + 1 < b->count ? b->entries[i + 1].offset : b->total;
        if (end - b->entries[i].offset > BOOK_CHAPTER_BYTES_MAX) fallback = true;
    }
    if (fallback) b->count = 0;
    return ESP_OK;
}

// 扫描到实际可跳转的 UTF-8 行首，不改动原始分段或复用目录行号作坐标。
// Resolve TOC rows to real UTF-8 line starts without changing layout segments or using row indices as coordinates.
static bool navigation_matches_layout(const book_txt_t *b) {
    if (b->nav_count != b->count) return false;
    for (size_t i = 0; i < b->count; ++i) {
        const book_txt_nav_t *entry = &b->nav[i];
        if (entry->level || entry->part != i || entry->text_offset || strcmp(entry->title, b->entries[i].title)) return false;
    }
    return true;
}

static esp_err_t index_navigation(reader_t *r, book_txt_t *b, bool *cacheable) {
    esp_err_t err = reset(r, b, b->bom);
    if (err) return err;
    bool make_parts = !b->count;
    if (make_parts) add(b, 0, NULL);
    heading_line_t line = {0}; heading_state_t state = {0};
    bool cr = false, in_volume = false;
    esp_err_t nav_err = ESP_OK;
    uint32_t part = 0, part_text = 0, line_part = 0, line_text = 0;
    book_txt_unit_t unit = {0};
    while (true) {
        bool more = next(r, &unit);
        uint32_t cp = unit.cp;
        bool followed_cr = more && cp == '\n' && cr;
        cr = more && cp == '\r';
        if (!nav_err && !followed_cr && (!more || cr || cp == '\n')) {
            bool volume = false;
            const char *title = distinct_heading(&line, &state, &volume);
            if (title) {
                nav_err = add_navigation(b, line_part, line_text, in_volume && !volume, title);
                if (nav_err && !make_parts) break;
                if (volume) in_volume = true;
            }
            clear_heading_line(&line);
        } else if (!nav_err && !followed_cr) {
            append_heading_char(&line, cp);
            if (unit.extra) append_heading_char(&line, unit.extra);
        }
        if (!more) break;
        // 与旧版 Part 切分一致；回退时切分和建逻辑目录只进行一遍流扫描。
        // Keep legacy Part boundaries and build the fallback segments and TOC in one streaming pass.
        if (make_parts) {
            uint32_t consumed = r->offset - b->entries[part].offset;
            if (r->offset < b->total && ((consumed >= PART_TARGET && cp == '\n') || consumed >= BOOK_CHAPTER_BYTES_MAX - 4)) {
                if (!add(b, r->offset, NULL)) return ESP_ERR_INVALID_SIZE;
                ++part; part_text = 0;
                if (cr || cp == '\n') { line_part = part; line_text = 0; }
                continue;
            }
        }
        if (!make_parts && part + 1 < b->count && r->offset == b->entries[part + 1].offset) {
            ++part;
            part_text = 0;
        } else {
            char bytes[4]; part_text += (uint32_t)book_txt_utf8_encode(cp, bytes);
            if (unit.extra) part_text += (uint32_t)book_txt_utf8_encode(unit.extra, bytes);
        }
        if (cr || cp == '\n') { line_part = part; line_text = part_text; }
    }
    if (ferror(b->file)) return ESP_FAIL;
    if (nav_err == ESP_ERR_NO_MEM) { clear_navigation(b); *cacheable = false; }
    else if (navigation_matches_layout(b)) clear_navigation(b);
    return ESP_OK;
}

static bool txt_cache_load(const char* source, book_txt_t* b) {
    char path[112]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, "txt", TXT_CACHE_VERSION, path, sizeof(path), &key)) return false;
    FILE* cache = book_index_cache_open_read(path, &key);
    if (!cache) return false;
    txt_cache_payload_t payload = {0};
    bool ok = fread(&payload, 1, sizeof(payload), cache) == sizeof(payload) &&
        payload.total == b->total && payload.bom <= payload.total &&
        payload.encoding <= BOOK_TXT_BIG5 &&
        (!payload.bom || (book_txt_is_utf16(payload.encoding) ? payload.bom == 2 :
            payload.encoding == BOOK_TXT_UTF8 && payload.bom == 3)) &&
        payload.reserved[0] == 0 && payload.reserved[1] == 0 && payload.reserved[2] == 0 &&
        payload.count > 0 && payload.count <= BOOK_CHAPTER_MAX &&
        payload.nav_count <= BOOK_TXT_NAV_MAX &&
        fread(b->entries, sizeof(b->entries[0]), payload.count, cache) == payload.count &&
        (!payload.nav_count || (reserve_navigation(b, payload.nav_count) &&
            fread(b->nav, sizeof(b->nav[0]), payload.nav_count, cache) == payload.nav_count)) &&
        fgetc(cache) == EOF;
    fclose(cache);
    uint32_t previous = 0;
    for (size_t i = 0; ok && i < payload.count; ++i) {
        const book_entry_t* entry = &b->entries[i];
        ok = (i ? entry->offset > previous && entry->offset < payload.total && entry->offset > payload.bom :
                   entry->offset == 0) && (!book_txt_is_utf16(payload.encoding) || !(entry->offset & 1)) &&
            memchr(entry->title, 0, sizeof(entry->title)) != NULL;
        previous = entry->offset;
    }
    for (size_t i = 0; ok && i < payload.nav_count; ++i) {
        const book_txt_nav_t *entry = &b->nav[i];
        if (entry->part >= payload.count || entry->level > 1 || (!i && entry->level) ||
            entry->reserved[0] || entry->reserved[1] || entry->reserved[2] || !entry->title[0] ||
            !memchr(entry->title, 0, sizeof(entry->title))) { ok = false; break; }
        uint32_t start = b->entries[entry->part].offset;
        uint32_t end = entry->part + 1 < payload.count ? b->entries[entry->part + 1].offset : b->total;
        ok = entry->text_offset < (uint64_t)(end - start) * 3 &&
            (!i || b->nav[i - 1].part < entry->part || (b->nav[i - 1].part == entry->part &&
                b->nav[i - 1].text_offset < entry->text_offset));
    }
    if (!ok) { clear_navigation(b); return false; }
    b->bom = payload.bom; b->encoding = payload.encoding;
    b->count = payload.count; b->nav_count = payload.nav_count;
    return true;
}

static void txt_cache_save(const char* source, const book_txt_t* b) {
    char path[112], temp[120]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, "txt", TXT_CACHE_VERSION, path, sizeof(path), &key)) return;
    FILE* cache = book_index_cache_open_write(path, &key, temp, sizeof(temp));
    if (!cache) return;
    txt_cache_payload_t payload = {
        .total = b->total, .bom = b->bom, .count = (uint32_t)b->count, .encoding = b->encoding,
        .nav_count = (uint32_t)b->nav_count,
    };
    bool ok = fwrite(&payload, 1, sizeof(payload), cache) == sizeof(payload) &&
        fwrite(b->entries, sizeof(b->entries[0]), b->count, cache) == b->count &&
        (!b->nav_count || fwrite(b->nav, sizeof(b->nav[0]), b->nav_count, cache) == b->nav_count);
    (void)book_index_cache_finish_write(cache, temp, path, ok);
}

esp_err_t book_txt_open(book_txt_t *b, const char *path) {
    b->file = fopen(path, "rb"); if (!b->file) return ESP_ERR_NOT_FOUND;
    if (fseek(b->file, 0, SEEK_END)) return ESP_FAIL;
    long size = ftell(b->file);
    if (size < 0 || (unsigned long)size > UINT32_MAX || size > LONG_MAX - 4) return ESP_ERR_INVALID_SIZE;
    b->total = (uint32_t)size;
    b->entries = heap_caps_malloc(sizeof(book_entry_t) * BOOK_CHAPTER_MAX, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!b->entries) return ESP_ERR_NO_MEM;
    if (txt_cache_load(path, b)) return ESP_OK;
    reader_t *r = heap_caps_malloc(sizeof(*r), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!r) return ESP_ERR_NO_MEM;
    esp_err_t err = reset(r, b, 0);
    if (!err) {
        size_t n = fread(r->bytes, 1, READ_BLOCK + 3, b->file);
        if (ferror(b->file)) err = ESP_FAIL;
        else b->encoding = book_txt_detect_encoding(r->bytes, n, READ_BLOCK, &b->bom);
    }
    bool cacheable = true;
    if (!err) err = index_book(r, b);
    if (!err) err = index_navigation(r, b, &cacheable);
    if (!err && cacheable) txt_cache_save(path, b);
    free(r); return err;
}
static uint32_t part_end(const book_txt_t *b, size_t i) {
    return i + 1 < b->count ? b->entries[i + 1].offset : b->total;
}

// 完整缓冲与原生片段流共用同一次转码步进；接收方不得在片段完成前提交候选。
// Owned text and native streaming use one decoder loop; the sink must not commit a partial fragment.
static esp_err_t decode_part(book_txt_t *b, reader_t *r, uint32_t start, uint32_t end,
                             char *dst, size_t cap, re_doc_sink_fn sink, void *ctx,
                             size_t *written) {
    esp_err_t err = reset(r, b, start);
    size_t used = 0;
    book_txt_unit_t unit;
    while (err == ESP_OK && r->offset < end && next(r, &unit)) {
        // 文件被外部改写时拒绝越过已索引边界。/ Reject crossing indexed bounds if the file changed externally.
        if (r->offset > end) return sink ? ESP_ERR_INVALID_SIZE : ESP_FAIL;
        char bytes[8];
        size_t n = book_txt_utf8_encode(unit.cp, bytes);
        if (unit.extra) n += book_txt_utf8_encode(unit.extra, bytes + n);
        if (n >= cap - used) return r->offset == end ? ESP_ERR_INVALID_SIZE : ESP_FAIL;
        memcpy(dst + used, bytes, n);
        used += n;
        if (sink && used >= cap - sizeof(bytes)) {
            err = sink(ctx, (const uint8_t *)dst, used);
            used = 0;
        }
    }
    if (err != ESP_OK) return err;
    if (ferror(b->file) || r->offset != end) return ESP_FAIL;
    if (sink) return used ? sink(ctx, (const uint8_t *)dst, used) : ESP_OK;
    dst[used] = 0;
    *written = used;
    return ESP_OK;
}

esp_err_t book_txt_load(book_txt_t *b, size_t i, char **utf8, size_t *len) {
    if (!b || i >= b->count || !utf8 || !len) return ESP_ERR_INVALID_ARG;
    const uint32_t start = i ? b->entries[i].offset : b->bom, end = part_end(b, i);
    size_t cap;
    if (end < start || __builtin_mul_overflow((size_t)(end - start), 3u, &cap) || cap == SIZE_MAX)
        return ESP_ERR_INVALID_SIZE;
    ++cap;
    char *out = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    reader_t *r = heap_caps_malloc(sizeof(*r), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!out || !r) { free(out); free(r); return ESP_ERR_NO_MEM; }
    esp_err_t err = decode_part(b, r, start, end, out, cap, NULL, NULL, len);
    free(r);
    if (err != ESP_OK) { free(out); return err; }
    *utf8 = out;
    return ESP_OK;
}

esp_err_t book_txt_stream(book_txt_t *b, size_t i, re_doc_sink_fn sink, void *ctx) {
    if (!b || i >= b->count || !sink) return ESP_ERR_INVALID_ARG;
    const uint32_t start = i ? b->entries[i].offset : b->bom, end = part_end(b, i);
    if (end < start) return ESP_ERR_INVALID_SIZE;
    const size_t cap = 4096u;
    reader_t *r = heap_caps_malloc(sizeof(*r) + cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!r) return ESP_ERR_NO_MEM;
    esp_err_t err = decode_part(b, r, start, end, (char *)(r + 1), cap, sink, ctx, NULL);
    free(r);
    return err;
}
