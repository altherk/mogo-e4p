/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 无堆分配的离线书名匹配；字典只读，调用可重入。
 * Allocation-free offline filename matching; immutable dictionary and reentrant calls.
 * 冻结：逐字多音候选，不猜词义；状态集合线性推进，不枚举读音组合。
 * Frozen: per-character polyphonic alternatives without semantic guesses; advance state sets without enumerating pronunciation combinations.
 */
#include "book_search.h"
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "search_table.h"
#include "search_candidates.h"

static unsigned char lower(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}
static bool letter(uint32_t c) { return c >= 'a' && c <= 'z'; }
static bool digit(uint32_t c) { return c >= '0' && c <= '9'; }
static bool space(uint32_t c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static bool bounded_length(const char* s, size_t limit, size_t* length) {
    if (!s) return false;
    size_t n = 0;
    while (n <= limit && s[n]) ++n;
    *length = n;
    return n <= limit;
}
static bool utf8(const char* s, size_t length, size_t* index, uint32_t* out) {
    if (*index >= length) return false;
    unsigned char c = (unsigned char)s[(*index)++];
    if (c < 128) { *out = c; return true; }
    unsigned following;
    uint32_t value, minimum;
    if (c >= 0xc2 && c <= 0xdf) { following = 1; value = c & 31; minimum = 128; }
    else if (c >= 0xe0 && c <= 0xef) { following = 2; value = c & 15; minimum = 2048; }
    else if (c >= 0xf0 && c <= 0xf4) { following = 3; value = c & 7; minimum = 65536; }
    else return false;
    while (following--) {
        if (*index >= length) return false;
        c = (unsigned char)s[(*index)++];
        if ((c & 0xc0) != 0x80) return false;
        value = (value << 6) | (c & 63);
    }
    if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return false;
    *out = value; return true;
}
static bool valid_utf8(const char* s, size_t length) {
    size_t i = 0; uint32_t cp;
    while (i < length) if (!utf8(s, length, &i, &cp)) return false;
    return true;
}
static bool equal_ascii(const char* a, const char* b, size_t n) {
    for (size_t i = 0; i < n; ++i) if (lower((unsigned char)a[i]) != lower((unsigned char)b[i])) return false;
    return true;
}
static size_t stem_length(const char* name, size_t n) {
    if (n >= 4 && equal_ascii(name + n - 4, ".txt", 4)) return n - 4;
    if (n >= 5 && equal_ascii(name + n - 5, ".epub", 5)) return n - 5;
    if (n >= 5 && equal_ascii(name + n - 5, ".mobi", 5)) return n - 5;
    if (n >= 5 && equal_ascii(name + n - 5, ".azw3", 5)) return n - 5;
    return n;
}
static int lookup(uint32_t cp) {
    const size_t pages = sizeof(search_pages) / sizeof(search_pages[0]);
    size_t low = 0, high = pages;
    uint32_t page = cp >> 8;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (search_pages[mid] < page) low = mid + 1;
        else high = mid;
    }
    if (low == pages || search_pages[low] != page) return -1;
    size_t word = low * 8 + ((cp & 255u) >> 5);
    uint32_t bit = UINT32_C(1) << (cp & 31u), mask = search_page_masks[word];
    if (!(mask & bit)) return -1;
    size_t index = search_page_starts[low] + search_page_ranks[word] +
        (unsigned)__builtin_popcount(mask & (bit - 1u));
    return search_groups[index];
}
// 位j表示已匹配查询前j字节；每步允许重新开始子串。/ Bit j means j matched query bytes; every step can start a new substring.
static bool advance(uint64_t* state, unsigned char c, const uint64_t masks[128], uint64_t finish) {
    uint64_t matched = *state & masks[c];
    *state = (matched << 1) | 1;
    return (matched & finish) != 0;
}
bool book_search_match(const char* filename, const char* query) {
    size_t length, query_length;
    if (!bounded_length(filename, 255, &length) || !bounded_length(query, 64, &query_length) ||
        !valid_utf8(filename, length) || !valid_utf8(query, query_length)) return false;
    length = stem_length(filename, length);
    if (!query_length) return true;
    // 原文独立匹配，中文与符号不必有拼音表条目。/ Literal matching also supports Chinese and symbols absent from the table.
    if (query_length <= length) {
        for (size_t i = 0; i <= length - query_length; ++i)
            if (equal_ascii(filename + i, query, query_length)) return true;
    }
    uint64_t masks[128] = {0};
    size_t i = 0, n = 0;
    while (i < query_length) {
        uint32_t cp;
        if (!utf8(query, query_length, &i, &cp)) return false;
        if (space(cp)) continue;
        if (cp == 0xfc || cp == 0xdc) cp = 'v';
        if (cp < 128) cp = lower((unsigned char)cp);
        if (!letter(cp) && !digit(cp)) return false;
        masks[cp] |= UINT64_C(1) << n++;
    }
    if (!n) return true;
    uint64_t finish = UINT64_C(1) << (n - 1);
    uint64_t full = 1, initials = 1;
    bool english_word = false;
    i = 0;
    while (i < length) {
        uint32_t cp;
        if (!utf8(filename, length, &i, &cp)) return false;
        if (cp < 128) {
            cp = lower((unsigned char)cp);
            if (letter(cp) || digit(cp)) {
                if (advance(&full, cp, masks, finish)) return true;
                if ((!english_word || digit(cp)) && advance(&initials, cp, masks, finish)) return true;
                english_word = letter(cp);
            } else {
                english_word = false;
            }
            continue;
        }
        english_word = false;
        int group = lookup(cp);
        if (group < 0) { full = initials = 1; continue; }
        uint64_t next_full = 1, next_initials = 1;
        for (unsigned j = search_group_offsets[group]; j < search_group_offsets[group + 1]; ++j) {
            const char* syllable = search_syllables + search_syllable_offsets[search_readings[j]];
            uint64_t branch = full, initial_branch = initials;
            if (advance(&initial_branch, (unsigned char)syllable[0], masks, finish)) return true;
            next_initials |= initial_branch;
            for (const char* at = syllable; *at; ++at)
                if (advance(&branch, (unsigned char)*at, masks, finish)) return true;
            next_full |= branch;
        }
        full = next_full; initials = next_initials;
    }
    return false;
}

size_t book_search_candidates(const char* syllable, uint32_t* out, size_t cap, size_t skip) {
    if (!syllable || !out || !cap) return 0;
    char normalized[9];
    size_t n = strnlen(syllable, sizeof(normalized));
    if (!n || n >= sizeof(normalized)) return 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = lower((unsigned char)syllable[i]);
        if (!letter(c)) return 0;
        normalized[i] = c;
    }
    normalized[n] = 0;
    size_t low = 0, high = sizeof(search_syllable_offsets) / sizeof(search_syllable_offsets[0]);
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        int order = strcmp(search_syllables + search_syllable_offsets[mid], normalized);
        if (order < 0) low = mid + 1; else high = mid;
    }
    if (low >= sizeof(search_syllable_offsets) / sizeof(search_syllable_offsets[0]) ||
        strcmp(search_syllables + search_syllable_offsets[low], normalized)) return 0;
    // 直接定位读音区间，候选翻页不再扫描整张字表。/ Locate the reading range without scanning the character table per page.
    size_t begin = ime_character_offsets[low], count = ime_character_offsets[low + 1] - begin;
    if (skip >= count) return 0;
    count -= skip; if (count > cap) count = cap;
    for (size_t i = 0; i < count; ++i) out[i] = ime_characters[begin + skip + i];
    return count;
}

const char *book_search_syllable(size_t index) {
    return index < sizeof(search_syllable_offsets) / sizeof(search_syllable_offsets[0])
        ? search_syllables + search_syllable_offsets[index] : NULL;
}

static uint32_t normalize_fullwidth_ascii(uint32_t cp) {
    if (cp >= 0xff10u && cp <= 0xff19u) return '0' + (cp - 0xff10u);
    if (cp >= 0xff21u && cp <= 0xff3au) return 'A' + (cp - 0xff21u);
    if (cp >= 0xff41u && cp <= 0xff5au) return 'a' + (cp - 0xff41u);
    return cp;
}

static bool is_ignorable_punct(uint32_t cp) {
    if (cp < 128u) {
        unsigned char c = lower((unsigned char)cp);
        return !letter(c) && !digit(c);
    }
    if (cp == 0x00a0u || cp == 0x00b7u || cp == 0xfeffu) return true;
    if (cp >= 0x2000u && cp <= 0x206fu) return true;
    if (cp >= 0x3000u && cp <= 0x303fu) return true;
    if (cp >= 0xff00u && cp <= 0xff0fu) return true;
    if (cp >= 0xff1au && cp <= 0xff20u) return true;
    if (cp >= 0xff3bu && cp <= 0xff40u) return true;
    if (cp >= 0xff5bu && cp <= 0xff65u) return true;
    return false;
}

static uint32_t group_initials_mask(int group) {
    uint32_t mask = 0;
    for (unsigned j = search_group_offsets[group]; j < search_group_offsets[group + 1]; ++j) {
        const char *syllable = search_syllables + search_syllable_offsets[search_readings[j]];
        unsigned char c = (unsigned char)syllable[0];
        if (letter(c)) mask |= UINT32_C(1) << (c - 'a');
    }
    return mask ? mask : BOOK_SEARCH_INITIAL_OTHER;
}

bool book_search_initials_prefix(const char* filename, const char* prefix, uint32_t* next_mask) {
    if (next_mask) *next_mask = 0;
    size_t length = 0, prefix_length = 0;
    if (!bounded_length(filename, 255, &length) || !valid_utf8(filename, length)) return false;
    if (!prefix) prefix = "";
    if (!bounded_length(prefix, 64, &prefix_length) || !valid_utf8(prefix, prefix_length)) return false;
    uint8_t ptok[64];
    size_t plen = 0;
    for (size_t i = 0; i < prefix_length; ++i) {
        unsigned char c = (unsigned char)prefix[i];
        if (space(c)) continue;
        c = lower(c);
        if (letter(c)) ptok[plen++] = (uint8_t)(c - 'a');
        else if (c == '#') ptok[plen++] = 26u;
        else return false;
    }
    length = stem_length(filename, length);
    size_t i = 0, tok_idx = 0;
    bool in_word = false, in_digits = false;
    while (i < length) {
        uint32_t cp = 0;
        if (!utf8(filename, length, &i, &cp)) return false;
        cp = normalize_fullwidth_ascii(cp);
        if (is_ignorable_punct(cp)) {
            in_word = false;
            in_digits = false;
            continue;
        }
        uint32_t tok_mask = 0;
        if (cp < 128u) {
            unsigned char c = lower((unsigned char)cp);
            if (letter(c)) {
                in_digits = false;
                if (in_word) continue;
                in_word = true;
                tok_mask = UINT32_C(1) << (c - 'a');
            } else if (digit(c)) {
                in_word = false;
                if (in_digits) continue;
                in_digits = true;
                tok_mask = BOOK_SEARCH_INITIAL_OTHER;
            } else {
                in_word = false;
                in_digits = false;
                continue;
            }
        } else {
            in_word = false;
            in_digits = false;
            int group = lookup(cp);
            tok_mask = group >= 0 ? group_initials_mask(group) : BOOK_SEARCH_INITIAL_OTHER;
        }
        if (tok_idx < plen) {
            if (!(tok_mask & (UINT32_C(1) << ptok[tok_idx]))) return false;
            ++tok_idx;
        } else {
            if (next_mask) *next_mask = tok_mask;
            return true;
        }
    }
    if (tok_idx == 0) {
        if (plen == 0) {
            if (next_mask) *next_mask = BOOK_SEARCH_INITIAL_OTHER;
            return true;
        }
        return plen == 1 && ptok[0] == 26u;
    }
    return tok_idx == plen;
}

typedef struct {
    const char *s;
    size_t len, pos;
    const char *syl;
    bool in_word;
} name_sort_cursor_t;

static void name_sort_init(name_sort_cursor_t *cur, const char *s) {
    cur->s = s;
    cur->len = stem_length(s, strlen(s));
    cur->pos = 0;
    cur->syl = NULL;
    cur->in_word = false;
}

static uint32_t name_sort_next(name_sort_cursor_t *cur) {
    if (cur->syl) {
        if (*cur->syl) return (unsigned char)*cur->syl++;
        cur->syl = NULL;
        return 0x20u;
    }
    while (cur->pos < cur->len) {
        size_t saved = cur->pos;
        uint32_t cp = 0;
        if (!utf8(cur->s, cur->len, &cur->pos, &cp)) {
            if (cur->in_word) { cur->in_word = false; cur->pos = saved; return 0x20u; }
            cur->pos = saved + 1;
            return 0x200u + (unsigned char)cur->s[saved];
        }
        cp = normalize_fullwidth_ascii(cp);
        if (is_ignorable_punct(cp)) {
            if (cur->in_word) { cur->in_word = false; return 0x20u; }
            continue;
        }
        if (cp < 128u) {
            unsigned char c = lower((unsigned char)cp);
            if (letter(c)) {
                cur->in_word = true;
                return c;
            }
            if (digit(c)) {
                if (cur->in_word) { cur->in_word = false; cur->pos = saved; return 0x20u; }
                return 0x100u + c;
            }
        }
        int group = lookup(cp);
        if (group >= 0) {
            if (cur->in_word) { cur->in_word = false; cur->pos = saved; return 0x20u; }
            cur->syl = search_syllables + search_syllable_offsets[search_readings[search_group_offsets[group]]];
            return (unsigned char)*cur->syl++;
        }
        if (cur->in_word) { cur->in_word = false; cur->pos = saved; return 0x20u; }
        return 0x200u + cp;
    }
    if (cur->in_word) { cur->in_word = false; return 0x20u; }
    return 0;
}

int book_search_compare_name(const char* a, const char* b) {
    if (a == b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    name_sort_cursor_t ca, cb;
    name_sort_init(&ca, a);
    name_sort_init(&cb, b);
    for (;;) {
        uint32_t ka = name_sort_next(&ca), kb = name_sort_next(&cb);
        if (ka != kb) return ka < kb ? -1 : 1;
        if (!ka) break;
    }
    int raw = strcmp(a, b);
    return raw < 0 ? -1 : raw > 0 ? 1 : 0;
}
