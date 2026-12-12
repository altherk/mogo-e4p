/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：原生盒布局与兼容字节流的行边规则和断词选择。
 * English: Line-edge rules and hyphen selection for native boxes and compatibility byte streams.
 * 冻结：两个配置的标点差异是既有分页行为，旧书位不得因此迁移。
 * Frozen: The profile differences are existing pagination behavior and must not move legacy positions.
 */
#include "re_line_edge.h"
#include "re_utf8_scalar.h"

re_line_edge_t re_line_edge(uint32_t cp, bool compatibility) {
    if (cp >= 0xff00u && cp <= 0xff61u) {
        if (cp == 0xff61u) return compatibility ? RE_LINE_FREE : RE_LINE_CLOSE;
        if (!compatibility && (cp == 0xff0eu || cp == 0xff5bu || cp == 0xff5du)) return RE_LINE_FREE;
        cp -= 0xff00u - 0x20u;
    }
    if (cp >= 0x20u && cp < 0x40u) {
        if (cp == '(') return RE_LINE_OPEN;
        // 从 U+0020 起的闭标点位图；全角同形标点已归一化。/ Closers indexed from U+0020, including normalized fullwidth equivalents.
        const uint32_t mask = compatibility ? UINT32_C(0x8c005222) : UINT32_C(0x8c005202);
        return mask & (UINT32_C(1) << (cp - 0x20u)) ? RE_LINE_CLOSE : RE_LINE_FREE;
    }
    if (cp >= 0x3000u && cp <= 0x301bu) {
        if (!compatibility && cp >= 0x3016u) return RE_LINE_FREE;
        if (cp == 0x3001u || cp == 0x3002u) return RE_LINE_CLOSE;
        if ((cp >= 0x3008u && cp <= 0x3011u) || cp >= 0x3014u)
            return cp & 1u ? RE_LINE_CLOSE : RE_LINE_OPEN;
        return RE_LINE_FREE;
    }
    switch (cp) {
    case '[': case '{': case 0x2018u: case 0x201cu: return RE_LINE_OPEN;
    case ']': case '}': case 0x2019u: case 0x201du: return RE_LINE_CLOSE;
    case 0x2026u: return compatibility ? RE_LINE_CLOSE : RE_LINE_FREE;
    default: return RE_LINE_FREE;
    }
}

/* ---- 断词选择 / Hyphen selection ---- */

size_t re_line_hyphen_fit(uint64_t mask,size_t first,size_t last,int room,
                          re_line_hyphen_width_fn measure,void *ctx,int *width) {
    if (!mask || first>last || last>RE_LINE_ENGLISH_LIMIT) return 0;
    size_t best=0;
    for (size_t at=first?first:1;at<=last;++at) {
        if (!(mask & (UINT64_C(1) << at))) continue;
        int64_t candidate=measure(ctx,at);
        if (candidate>=0 && candidate<=room) {
            best=at;
            if (width) *width=(int)candidate;
        }
    }
    return best;
}

/* ---- 兼容字节流 / Compatibility byte stream ---- */

static bool wrap_space(uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200a && cp != 0x2007) ||
           cp == 0x205f || cp == 0x3000;
}

static uint32_t peek_codepoint(const char *text,size_t off, size_t limit) {
    if (off >= limit) return 0;
    uint32_t cp=0;
    (void)re_utf8_read_nonzero(text + off,limit - off,&cp);
    return cp;
}

static bool latin_word_char(uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9') ||
           (cp >= 0xc0 && cp <= 0x24f && cp != 0xd7 && cp != 0xf7) ||
           (cp >= 0x300 && cp <= 0x36f) || (cp >= 0x1e00 && cp <= 0x1eff);
}

typedef enum { WRAP_FREE, WRAP_WORD, WRAP_OPEN, WRAP_CLOSE, WRAP_GLUE } wrap_class_t;

static wrap_class_t wrap_class(const char *text,uint32_t cp, wrap_class_t previous, size_t after, size_t limit) {
    if (latin_word_char(cp)) return WRAP_WORD;
    if (cp == 0xa0 || cp == 0x2007 || cp == 0x2011 || cp == 0x202f || cp == 0x2060 || cp == 0xfeff)
        return WRAP_GLUE;
    if (cp == '\'' || cp == '"' || cp == 0x2019 || cp == '-' || cp == 0x2010) {
        uint32_t next = peek_codepoint(text,after, limit);
        // 词内撇号与连字符不成断点；直引号仅在有开引号上下文时当作左标点。
        // Keep internal apostrophes and hyphens; treat straight quotes as openers only in opening context.
        if (cp != '"' && previous == WRAP_WORD && latin_word_char(next)) return WRAP_WORD;
        if (cp == '\'' || cp == '"') {
            bool followed_by_text = next && next != '\r' && next != '\n' &&
                                    !wrap_space(next) && re_line_edge(next, true) != RE_LINE_CLOSE;
            return (previous == WRAP_FREE || previous == WRAP_OPEN) && followed_by_text
                ? WRAP_OPEN : WRAP_CLOSE;
        }
    }
    const re_line_edge_t edge = re_line_edge(cp, true);
    if (edge == RE_LINE_CLOSE) return WRAP_CLOSE;
    if (edge == RE_LINE_OPEN) return WRAP_OPEN;
    return WRAP_FREE;
}

typedef struct {
    const char *text;
    const re_line_bytes_t *policy;
    size_t word,start,at;
    int64_t advance;
} byte_hyphen_t;

static int64_t byte_hyphen_width(void *ctx,size_t boundary) {
    byte_hyphen_t *s=ctx;
    const re_line_bytes_t *p=s->policy;
    const size_t end=s->word+boundary;
    while (s->at<end) {
        s->advance += p->measure(p->ctx,s->at,s->text+s->at,1)+(s->at>s->start?p->tracking:0);
        ++s->at;
    }
    int dash=p->measure(p->ctx,end-1,"-",1);
    return dash>0?s->advance+p->tracking+dash:-1;
}

// 仅处理简单英文字词。跨行的词用原词匹配规则，不把上次的折行当成词首。
// Match plain English words only, using the original word even on a continuation line.
static bool english_hyphen_at(const char *text,size_t from,size_t line_start,size_t fitted_end,size_t limit,
                              const re_line_bytes_t *p,int64_t width,size_t *split,int *split_width) {
    if (fitted_end - from < 2 || !re_line_ascii_letter((unsigned char)text[from])) return false;
    size_t start = from;
    if (start == line_start) {
        while (start && re_line_ascii_letter((unsigned char)text[start - 1])) {
            if (from - start >= RE_LINE_ENGLISH_LIMIT) return false;
            --start;
        }
    }
    if (start) {
        size_t prev = start - 1;
        while (prev && ((unsigned char)text[prev] & 0xc0) == 0x80) --prev;
        uint32_t cp = peek_codepoint(text,prev, start);
        if (latin_word_char(cp) || cp == '-' || cp == '@' || cp == '/' || cp == '.' ||
            (cp >= 0x80 && !wrap_space(cp) && re_line_edge(cp, true) == RE_LINE_FREE))
            return false;
    }
    size_t stop = start;
    while (stop < limit && re_line_ascii_letter((unsigned char)text[stop])) {
        if (stop - start >= RE_LINE_ENGLISH_LIMIT) return false;
        ++stop;
    }
    if (stop < fitted_end) return false;
    uint32_t after = peek_codepoint(text,stop, limit);
    size_t after_size = re_utf8_read_nonzero(text + stop, limit - stop, NULL);
    wrap_class_t next = wrap_class(text,after, WRAP_WORD, stop + after_size, limit);
    if (next == WRAP_WORD || next == WRAP_GLUE || after == '@' || after == '/' ||
        (after == '.' && latin_word_char(peek_codepoint(text,stop + after_size, limit)))) return false;
    byte_hyphen_t state={text,p,start,line_start,from,width};
    const size_t best=re_line_hyphen_fit(p->hyphen(text+start,stop-start),from-start+2,fitted_end-start,
                                        p->room,byte_hyphen_width,&state,split_width);
    if (!best) return false;
    *split=start+best;
    return true;
}

bool re_line_break_bytes(const char *text,size_t visible_off,size_t limit,const re_line_bytes_t *p,re_line_cut_t *out) {
    if (!text || visible_off>limit || !p || !p->measure || !out) return false;
    const int available=p->room;
    size_t end = visible_off;
    int64_t width = 0;
    int glyph_count = 0;
    wrap_class_t previous = WRAP_FREE;
    bool in_space = false, emergency_tail = false;
    size_t word_fragment = visible_off;
    int64_t word_prefix_width = 0;
    // 只记最近的合法断点。尾随标点串全部放得下才提交，否则退回正文前的断点。
    // Keep the latest legal break. A closing run must fit in full, or we rewind before its anchor.
    size_t wrap_end = visible_off, wrap_next = visible_off, hyphen_end = visible_off;
    int64_t wrap_width = 0, hyphen_width = 0;
    size_t next;
    bool hyphen=false;
    while (end < limit && text[end] != '\r' && text[end] != '\n') {
        uint32_t cp;
        size_t n = re_utf8_read_nonzero(text + end, limit - end, &cp);
        if (!n) return false;
        bool space = wrap_space(cp);
        wrap_class_t current = wrap_class(text,cp, in_space ? WRAP_FREE : previous, end + n, limit);
        if (current == WRAP_WORD && previous != WRAP_WORD) {
            word_fragment = end;
            word_prefix_width = width;
        }
        if (end > visible_off && !in_space && previous != WRAP_OPEN && previous != WRAP_GLUE) {
            if (space) {
                // 软折行省略分隔空白，显示终点和下行原文偏移分别记录。
                // Omit separators at a soft wrap; track the visible end and next source offset separately.
                size_t after = end + n;
                uint32_t following = peek_codepoint(text,after, limit);
                while (wrap_space(following)) {
                    after += re_utf8_read_nonzero(text + after, limit - after, NULL);
                    following = peek_codepoint(text,after, limit);
                }
                wrap_class_t following_class = wrap_class(text,following, WRAP_FREE,
                    after + re_utf8_read_nonzero(text + after, limit - after, NULL), limit);
                if (following_class != WRAP_CLOSE && following_class != WRAP_GLUE) {
                    wrap_end = end;
                    wrap_next = after;
                    wrap_width = width;
                }
            } else if (!space && current != WRAP_CLOSE && current != WRAP_GLUE &&
                       !(previous == WRAP_WORD && current == WRAP_WORD)) {
                wrap_end = wrap_next = end;
                wrap_width = width;
            }
        }
        // 每字按自己的字体 run 测宽，不因回退重复测量整行前缀。
        // Measure each glyph in its own font run without remeasuring whole prefixes on rewind.
        int64_t candidate = width + p->measure(p->ctx,end,text+end,n) + (end>visible_off?p->tracking:0);
        if (candidate < 0) return false;
        if (candidate > available || width > available) {
            if (end == visible_off) return false;
            // 只在可实际压缩的横排正文使用字距预算。竖排与题头不能依靠它。
            // Only fitted horizontal body lines have a compression budget, not columns or headings.
            int64_t squeeze = p->squeeze && glyph_count >= 2
                ? (int64_t)(glyph_count - 1) * 3 : 0;
            if (current != WRAP_CLOSE || candidate > (int64_t)available + p->hang + squeeze) {
                size_t split;
                int split_width;
                if (p->hyphen && word_fragment >= wrap_end &&
                    previous == WRAP_WORD && (current == WRAP_WORD || current == WRAP_CLOSE) &&
                    english_hyphen_at(text,word_fragment,visible_off,end,limit,p,word_prefix_width,&split,&split_width)) {
                    end = split;
                    width = split_width;
                    hyphen=true;
                    break;
                }
                if (wrap_end > visible_off || hyphen_end > visible_off) {
                    // 整词移不走时，优先在已有连字符后断开，不在词内任意截断。
                    // When a word cannot move intact, prefer its existing hyphen to an arbitrary glyph break.
                    bool legal_break = wrap_end > visible_off;
                    end = legal_break ? wrap_end : hyphen_end;
                    width = legal_break ? wrap_width : hyphen_width;
                    next = legal_break ? wrap_next : end;
                    goto line_ready;
                }
                // 超长词按字兜底；极窄行最多额外容纳少量相连标点，确保可以前进。
                // Fall back to glyph breaks for overlong words; very narrow lines may carry a small punctuation tail.
                if (!(current == WRAP_CLOSE && (glyph_count == 1 || emergency_tail)) &&
                    !(previous == WRAP_OPEN && glyph_count == 1 && !space)) break;
                if (candidate > (int64_t)available + (int64_t)p->px * 2) break;
                emergency_tail = true;
            }
        }
        width = candidate;
        ++glyph_count;
        previous = current;
        in_space = space;
        end += n;
        if (current == WRAP_WORD && (cp == '-' || cp == 0x2010)) {
            hyphen_end = end;
            hyphen_width = width;
        }
    }
    next = end;
line_ready:
    *out=(re_line_cut_t){.end=end,.next=next,.width=(int)width,.hyphen=hyphen};
    return true;
}
