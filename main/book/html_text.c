/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：单遍提取章节文字，折叠空白并保留非空块和标题标记。
 * English: Extract chapter text in one pass, collapsing whitespace and preserving nonempty blocks and headings.
 *
 * 冻结：不执行脚本、不加载资源；输出有界，失败释放全部临时分配。
 * Frozen: Never execute scripts or load resources; bound output and release temporary allocations on failure.
 */
#include "../diagnostics/reader_perf.h"
#include "html_text.h"
#include "../reader_engine/re_legacy_text.h"
#include "../reader_engine/re_css_lex.h"
#include "../reader_engine/re_css_match.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_heap_caps.h"

#define PSRAM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define HTML_IMAGE_MAX RE_LEGACY_IMAGE_MAX
_Static_assert(HTML_TEXT_MAX_BYTES==RE_LEGACY_BODY_BYTES && HTML_TEXT_MAX_BLOCKS==RE_LEGACY_BLOCK_MAX &&
    HTML_LINK_HREF_MAX==RE_LEGACY_HREF_MAX,"legacy coordinate limits must match");
_Static_assert(sizeof(html_slice_block_t)==8 && sizeof(html_flow_change_t)==8,"compact ranges and changes");
_Static_assert(HTML_TEXT_MAX_BLOCKS<=UINT16_MAX && HTML_IMAGE_MAX<=UINT16_MAX,"flow index widths");
#define FONT_TAPE_MAX (128u * 1024u)
// 只在绑定前借用段首空闲位指示候选区间，成功和降级都在返回前清除。段界本身给出绝对位置。
// Borrow a spare start bit until binding; clear on success and fallback. Ranges already carry absolute offsets.
#define FONT_TAPE_PENDING UINT32_C(0x80000000)
enum {
    CSS_ALIGN = 1u << 0,
    CSS_INDENT = 1u << 1,
    CSS_BEFORE = 1u << 2,
    CSS_AFTER = 1u << 3,
    CSS_FAMILY = 1u << 4,
    CSS_BACKGROUND = 1u << 5,
};

typedef struct {
    uint8_t mask, align, indent, before, after;
    uint32_t family;
    const char *background;
    size_t background_len;
} css_style_t;

typedef struct {
    const char *selector;
    size_t length;
    unsigned specificity;
    css_style_t style;
} css_rule_t;

typedef struct {
    html_text_t text;
    size_t text_cap, block_cap, change_cap, start;
    re_legacy_fold_t fold;
    bool heading, block_heading;
    bool block_linked, block_auxiliary;
    uint8_t heading_level, block_heading_level;
    uint8_t heading_candidate;
    size_t heading_first, heading_depth;
    size_t depth,link_depth,auxiliary_depth;
    size_t sup_depth,pending_icon;
    css_style_t current_style, block_style;
    // 规则表是解析器里最大的一块。留在栈上的话，任何从解析回调里往下走的
    // 长操作（解压、建表）都顶着它，主任务栈会不够用；放 PSRAM。
    // The rule table is the parser's largest object. Keeping it on the stack means
    // any long call made from a parse callback -- inflate, table setup -- sits on top of it and
    // overruns the main stack, so it lives in PSRAM.
    css_rule_t* rules;
    size_t rule_count, rule_capacity;
    re_css_legacy_node_t *ancestors;
    bool scoped_rules,rolling;
    const html_font_map_t* fonts;
    re_legacy_sites_t *sites;
    html_body_output_t output;
    uint8_t *font_tape; ///< 待绑定区间压缩成长度与候选链 / Pending runs encoded as lengths and candidate lists
    bool fonts_dropped; ///< 可选字体区间存不下，仍保留正文 / Optional face intervals exhausted; retain body
    // run 表：块内字体一变就切一段，绘制时按段换字体，行宽算法不受影响。
    // run 表存在 text 里，成功时随输出一起交出去，失败时随 free 一起回收。
    // Run table: a new span starts wherever the face changes, so drawing can switch faces
    // without touching the line-width math. It lives in `text` so it is handed over on
    // success and reclaimed by the same free on failure.
    size_t run_cap, run_start;
    uint32_t family, root_family, run_family;
    // 内链在 <a> 打开时记起点和 href，闭合时才落表；锚点在带 id 的标签处直接落表。
    // A link records its start and href when <a> opens and lands in the table on close; an
    // anchor lands as soon as a tag with an id appears.
    html_link_sink_t links;
    size_t anchor_cap;
    const char *anchor;
    size_t anchor_len,source_offset,*landing;
    // 内联标签也会换字体，按开标签深度逐层记下当前槽，闭标签回退上一层。
    // Inline tags switch faces too: record the slot per open depth and fall back on close.
    uint32_t family_at[RE_CSS_LEGACY_DEPTH];
    bool family_rules, has_root_family;
} writer_t;

static bool name_equal(const char* name, const char* expected) {
    return strcmp(name, expected) == 0;
}

static void css_apply(css_style_t* dst, const css_style_t* src) {
    if (src->mask & CSS_ALIGN) dst->align = src->align;
    if (src->mask & CSS_INDENT) dst->indent = src->indent;
    if (src->mask & CSS_BEFORE) dst->before = src->before;
    if (src->mask & CSS_AFTER) dst->after = src->after;
    if (src->mask & CSS_FAMILY) dst->family = src->family;
    if (src->mask & CSS_BACKGROUND) {
        dst->background = src->background;
        dst->background_len = src->background_len;
    }
    dst->mask |= src->mask;
}

// 即时模式取第一个可用槽；收集模式保留匹配顺序，装载失败时可尝试下一套字体。
// Immediate mode takes the first usable slot; collection mode keeps the matching order so a
// failed load can fall through to the next face.
static uint32_t font_family_value(const writer_t* w, const char* value, size_t len) {
    if (w->fonts == NULL || w->fonts->resolve == NULL) return 0;
    uint32_t candidates = 0;
    uint16_t seen = 0;
    unsigned shift = 0;
    for (size_t i = 0; i < len;) {
        while (i < len && (re_legacy_ascii_space((unsigned char)value[i]) || value[i] == ',')) ++i;
        size_t start = i;
        while (i < len && value[i] != ',') ++i;
        size_t stop = i;
        while (stop > start && re_legacy_ascii_space((unsigned char)value[stop - 1])) --stop;
        if (stop > start && (value[start] == '\'' || value[start] == '"')) {
            char quote = value[start++];
            if (stop > start && value[stop - 1] == quote) --stop;
        }
        if (stop <= start) continue;
        uint8_t id = w->fonts->resolve(w->fonts->ctx, value + start, stop - start);
        if (id == 0) continue;
        if (!w->fonts->observe) return id;
        if (id > HTML_FONT_CANDIDATE_MASK || (seen & (1u << id))) continue;
        seen |= (uint16_t)(1u << id);
        candidates |= (uint32_t)id << shift;
        shift += HTML_FONT_CANDIDATE_BITS;
        if (shift == 32) break;
    }
    return candidates;
}

static uint8_t css_length_percent(const char* value, size_t len) {
    while (len && re_legacy_ascii_space((unsigned char)*value)) { ++value; --len; }
    char number[20];
    size_t n = 0;
    while (n < len && n + 1 < sizeof(number) &&
           ((value[n] >= '0' && value[n] <= '9') || value[n] == '.')) {
        number[n] = value[n]; ++n;
    }
    number[n] = 0;
    if (!n) return 0;
    double amount = strtod(number, NULL), percent = amount * 100.0;
    const char* unit = value + n;
    size_t units = len - n;
    while (units && re_legacy_ascii_space((unsigned char)*unit)) { ++unit; --units; }
    if (units >= 2 && !strncasecmp(unit, "px", 2)) percent = amount * 100.0 / 16.0;
    else if (units >= 1 && *unit == '%') percent = amount;
    if (percent < 0) percent = 0;
    if (percent > 250) percent = 250;
    return (uint8_t)(percent + 0.5);
}

static void css_declarations(writer_t* w, const char* at, const char* end, css_style_t* style) {
    re_css_property_token_t token;
    while (re_css_decl_next(&at,end,true,&token)) {
        const char *value=token.value.ptr;
        size_t vn=token.value.len;
        const re_css_legacy_property_t property=re_css_legacy_property(token.name);
        if (property==RE_CSS_LEGACY_ALIGN) {
            style->align = vn == 6 && !strncasecmp(value, "center", 6) ? 1 :
                           vn == 5 && !strncasecmp(value, "right", 5) ? 2 : 0;
            style->mask |= CSS_ALIGN;
        } else if (property==RE_CSS_LEGACY_INDENT) {
            style->indent = css_length_percent(value, vn); style->mask |= CSS_INDENT;
        } else if (property==RE_CSS_LEGACY_BEFORE) {
            style->before = css_length_percent(value, vn); style->mask |= CSS_BEFORE;
        } else if (property==RE_CSS_LEGACY_AFTER) {
            style->after = css_length_percent(value, vn); style->mask |= CSS_AFTER;
        } else if (property==RE_CSS_LEGACY_FAMILY) {
            style->family = font_family_value(w, value, vn);
            style->mask |= CSS_FAMILY;
            // 只有真的解析出字体才开 run 表：认得名字才值得逐段记，否则白花内存。
            // Runs start only once a name really resolves; an unmatched family is not worth
            // recording span by span.
            if (style->family != 0) w->family_rules = true;
        } else if (property==RE_CSS_LEGACY_BACKGROUND) {
            style->background = value;
            style->background_len = vn;
            style->mask |= CSS_BACKGROUND;
        }
    }
}

static void css_add_rule(writer_t* w, const char* selector, size_t len, const css_style_t* style) {
    // 旧版布局只取前 64 条；大样式表后部的字体声明仍要参与冷开章节的选槽。
    // Keep the original layout cap, but collect late font declarations for cold chapter opens.
    const bool late=w->rule_count>=RE_CSS_LEGACY_RULES;
    if (!style->mask || (late && (!(style->mask&CSS_FAMILY) || !w->fonts || w->output!=HTML_BODY_FLOW))) return;
    re_css_span_t source={selector,len};
    unsigned specificity;
    bool scoped;
    if (!re_css_legacy_selector(&source,&specificity,&scoped)) return;
    if (w->rule_count==w->rule_capacity) {
        if (w->rule_capacity>=RE_CSS_LEGACY_RULES+128u) return;
        size_t cap=w->rule_capacity+64u;
        css_rule_t *rules=heap_caps_realloc(w->rules,cap*sizeof(*rules),PSRAM_CAPS);
        if (!rules) return;
        w->rules=rules;w->rule_capacity=cap;
    }
    css_rule_t *rule=&w->rules[w->rule_count++];
    rule->selector=source.ptr;
    rule->length=source.len;
    rule->specificity=specificity;
    w->scoped_rules |= scoped;
    rule->style = *style;
    if (late) rule->style.mask=CSS_FAMILY;
}

static void css_parse_rules(void *ctx,const char *at,const char *end) {
    writer_t *w=ctx;
    re_css_rule_token_t rule;
    while (re_css_rule_next(&at,end,true,&rule)) {
        const char *selector=rule.prefix.ptr,*open=selector+rule.prefix.len;
        if (*selector=='@') continue;
        css_style_t style = {0};
        css_declarations(w,rule.body.ptr,rule.body.ptr+rule.body.len,&style);
        while (selector < open) {
            const char* comma = memchr(selector, ',', (size_t)(open - selector));
            const char* selector_end = comma ? comma : open;
            css_add_rule(w, selector, (size_t)(selector_end - selector), &style);
            selector = comma ? comma + 1 : open;
        }
    }
}

static bool attr_value(const char* at, const char* end, const char* wanted,
                       const char** value_out, size_t* length_out) {
    return re_legacy_markup_attr(at, end, RE_MARKUP_XHTML, wanted, value_out, length_out);
}

// 语义目录/版权容器只标记来源，仍保留原文供阅读；不把目录链接当章节。
// Tag navigation/front-matter provenance without hiding its text or treating links as chapters.
static bool auxiliary_tag(const char* name, const char* at, const char* end) {
    if (name_equal(name, "nav")) return true;
    static const char* const attrs[] = {"epub:type", "type", "role", "id", "class"};
    for (size_t a = 0; a < sizeof(attrs) / sizeof(attrs[0]); ++a) {
        const char* value = NULL; size_t length = 0;
        if (attr_value(at, end, attrs[a], &value, &length) && re_legacy_auxiliary_label(value, length)) return true;
    }
    return false;
}

static css_style_t style_for(writer_t* w, const char* tag, const char* attrs, const char* attrs_end) {
    css_style_t out = {0};
    unsigned priorities[6] = {0};
    for (size_t i = 0; i < w->rule_count; ++i) {
        const css_rule_t *rule = &w->rules[i];
        bool body = rule->length == 4 && !strncasecmp(rule->selector, "body", 4);
        if (!body && !re_css_legacy_match(w->ancestors,w->depth,tag,attrs,attrs_end,
            (re_css_span_t){rule->selector,rule->length})) continue;
        css_style_t chosen = rule->style;
        // 保留正文布局的全局缺省值，但字体只能从父元素继承，不能重置子元素。
        // Keep global body layout defaults, but inherit fonts through the parent, not by resetting children.
        if (body && !name_equal(tag, "body")) chosen.mask &= ~CSS_FAMILY;
        unsigned specificity = body ? 0 : rule->specificity;
        for (unsigned bit = 0; bit < 6; ++bit) {
            if (!(chosen.mask & (1u << bit))) continue;
            if (specificity < priorities[bit]) chosen.mask &= ~(1u << bit);
            else priorities[bit] = specificity;
        }
        css_apply(&out, &chosen);
    }
    const char *inline_css = NULL; size_t inline_len = 0;
    if (attr_value(attrs, attrs_end, "style", &inline_css, &inline_len)) {
        css_style_t inline_style = {0};
        css_declarations(w, inline_css, inline_css + inline_len, &inline_style);
        css_apply(&out, &inline_style);
    }
    return out;
}

void html_text_free(html_text_t* text) {
    if (!text) return;
    free(text->utf8);
    free(text->changes);
    free(text->slice_blocks);
    for (size_t i = 0; i < text->image_count; ++i) free(text->images[i]);
    free(text->images);
    free(text->runs);
    free(text->links);
    free(text->anchors);
    free(text->strings);
    *text = (html_text_t){0};
}

void html_text_prepare_slice_proof(html_text_t *text) {
    free(text->changes); text->changes=NULL; text->change_count=0;
    _Static_assert(HTML_TEXT_MAX_BYTES<=HTML_SLICE_END_MASK,"slice flags must not overlap byte offsets");
    free(text->runs); text->runs=NULL; text->run_count=0;
    free(text->anchors); text->anchors=NULL; text->anchor_count=0;
    text->heading_first=text->heading_end=0;
    if (!text->link_count) { free(text->strings); text->strings=NULL; text->strings_len=0; }
    if (text->slice_blocks) for (size_t i=0;i<text->count;++i)
        text->slice_blocks[i].end_flags&=HTML_SLICE_END_MASK|HTML_SLICE_IMAGE|HTML_SLICE_SKIP;
}

/* ---- 内链与锚点 / Body links and anchors ---- */

// 字符串池只增不减；满了就放弃这条记录，正文本身不受影响。
// The string pool only grows; a full pool drops the entry and leaves the body untouched.
_Static_assert(HTML_STRING_MAX>=512 && !(HTML_STRING_MAX&(HTML_STRING_MAX-1)),"string pool grows in powers of two");
_Static_assert(HTML_LINK_MAX>=16 && !(HTML_LINK_MAX&(HTML_LINK_MAX-1)),"link table grows in powers of two");
static size_t strings_push(html_link_sink_t *s, const char* bytes, size_t len) {
    if (!len || len > HTML_STRING_MAX || s->text->strings_len > HTML_STRING_MAX - len)
        return SIZE_MAX;
    size_t need = s->text->strings_len + len;
    if (need > s->string_cap) {
        size_t cap = s->string_cap ? s->string_cap : 512;
        while (cap < need) cap *= 2;
        char* pool = heap_caps_realloc(s->text->strings, cap, PSRAM_CAPS);
        if (!pool) { s->oom=true; return SIZE_MAX; }
        s->text->strings = pool;
        s->string_cap = cap;
    }
    memcpy(s->text->strings + s->text->strings_len, bytes, len);
    size_t at = s->text->strings_len;
    s->text->strings_len += len;
    return at;
}

esp_err_t html_text_append_link(html_link_sink_t *s,size_t start,size_t end,const char *raw,size_t raw_len,bool icon) {
    if (end <= start || !raw_len ||
        s->text->link_count == HTML_LINK_MAX) return ESP_OK;
    if (s->text->link_count == s->link_cap) {
        size_t cap = s->link_cap ? s->link_cap * 2 : 16;
        html_link_t* links = heap_caps_realloc(s->text->links, cap * sizeof(*links), PSRAM_CAPS);
        if (!links) return ESP_ERR_NO_MEM;
        s->text->links = links;
        s->link_cap = cap;
    }
    size_t href = strings_push(s,raw,raw_len);
    if (href == SIZE_MAX) return ESP_OK;
    s->text->links[s->text->link_count] = (html_link_t){
        .offset = start, .len = end - start, .href = href, .href_len = raw_len,
        .image_noteref = icon,
    };
    ++s->text->link_count;
    return ESP_OK;
}

static int link_record(void *ctx,size_t start,size_t end,const char *raw,size_t len,bool icon) {
    return html_text_append_link(&((writer_t *)ctx)->links,start,end,raw,len,icon);
}

static esp_err_t anchor_record(writer_t* w, const char* id, size_t len, size_t offset) {
    if (!len || len > HTML_ANCHOR_ID_MAX || w->text.anchor_count == HTML_ANCHOR_MAX) return ESP_OK;
    if (w->text.anchor_count == w->anchor_cap) {
        size_t cap = w->anchor_cap ? w->anchor_cap * 2 : 32;
        if (cap > HTML_ANCHOR_MAX) cap = HTML_ANCHOR_MAX;
        html_anchor_t* anchors = heap_caps_realloc(w->text.anchors, cap * sizeof(*anchors), PSRAM_CAPS);
        if (!anchors) return ESP_ERR_NO_MEM;
        w->text.anchors = anchors;
        w->anchor_cap = cap;
    }
    size_t at = strings_push(&w->links, id, len);
    if (at == SIZE_MAX) return ESP_OK;
    w->text.anchors[w->text.anchor_count] =
        (html_anchor_t){.offset = offset, .id = at, .id_len = len};
    ++w->text.anchor_count;
    return ESP_OK;
}

static esp_err_t reserve_text(writer_t* w, size_t extra) {
    if (extra > HTML_TEXT_MAX_BYTES - w->text.len) return ESP_ERR_INVALID_SIZE;
    size_t need = w->text.len + extra + 1;
    if (need <= w->text_cap) return ESP_OK;
    size_t cap = w->text_cap ? w->text_cap : 256;
    while (cap < need) {
        if (cap > (HTML_TEXT_MAX_BYTES + 1) / 2) { cap = HTML_TEXT_MAX_BYTES + 1; break; }
        cap *= 2;
    }
    char* text = heap_caps_realloc(w->text.utf8, cap, PSRAM_CAPS);
    if (!text) return ESP_ERR_NO_MEM;
    w->text.utf8 = text;
    w->text_cap = cap;
    return ESP_OK;
}

static void drop_font_candidates(writer_t *w) {
    free(w->font_tape);
    w->font_tape=NULL;
    w->text.run_count=w->run_cap=0;
    w->fonts_dropped=true;
}

static uint8_t *write_span_value(uint8_t *out,uint32_t n) {
    while (n>=128u) { *out++=(uint8_t)(n|128u); n>>=7; }
    *out++=(uint8_t)n;
    return out;
}
static void record_candidates(writer_t *w,size_t len) {
    uint8_t span[10];
    const uint8_t *end=write_span_value(write_span_value(span,(uint32_t)len),w->run_family);
    const size_t n=(size_t)(end-span),used=w->text.run_count;
    if (n>FONT_TAPE_MAX-used) { drop_font_candidates(w); return; }
    if (used+n>w->run_cap) {
        size_t cap=w->run_cap?w->run_cap*2u:96u;
        if (cap>FONT_TAPE_MAX) cap=FONT_TAPE_MAX;
        uint8_t *tape=heap_caps_realloc(w->font_tape,cap,PSRAM_CAPS);
        if (!tape) { drop_font_candidates(w); return; }
        w->font_tape=tape;
        w->run_cap=cap;
    }
    memcpy(w->font_tape+used,span,n);
    w->text.run_count=used+n;
}

static bool reserve_run(html_run_t **runs,size_t *capacity,size_t count) {
    if (count<*capacity) return true;
    if (count==HTML_RUN_MAX) return false;
    size_t cap=*capacity?*capacity*2u:64u;
    if (cap>HTML_RUN_MAX) cap=HTML_RUN_MAX;
    html_run_t *grown=heap_caps_realloc(*runs,cap*sizeof(*grown),PSRAM_CAPS);
    if (!grown) return false;
    *runs=grown;
    *capacity=cap;
    return true;
}
// 收一段：从 run_start 到已写入的块尾；无书内字体时不占用内存。
// Close a span from run_start to the written block end; use no storage without book faces.
static esp_err_t run_open(writer_t *w) {
    if (w->output!=HTML_BODY_FLOW || !w->family_rules || w->fonts_dropped) return ESP_OK;
    const size_t len=w->text.len-w->start-w->run_start;
    if (w->fonts->observe) record_candidates(w,len);
    else if (w->text.run_count<HTML_RUN_MAX) {
        if (!reserve_run(&w->text.runs,&w->run_cap,w->text.run_count)) return ESP_ERR_NO_MEM;
        w->text.runs[w->text.run_count++]=(html_run_t){.offset=w->start+w->run_start,.len=len,.slot=(uint8_t)w->run_family};
    }
    return ESP_OK;
}

// 同一段的收尾修正替换最后一个事件，不留重复的样式变化。/ Closing corrections replace the last event rather than leaving duplicate changes.
static esp_err_t flow_change(writer_t *w,size_t index,html_flow_change_t next) {
    html_text_t *t=&w->text;
    size_t n=t->change_count;
    if (n && t->changes[n-1].first==index) --n;
    const html_flow_change_t prior=n?t->changes[n-1]:(html_flow_change_t){0};
    next.first=prior.first;
    if (!memcmp(&next,&prior,sizeof(next))) { t->change_count=n; return ESP_OK; }
    if (n==w->change_cap) {
        const size_t cap=n?n*2:8;
        html_flow_change_t *changes=heap_caps_realloc(t->changes,cap*sizeof(*changes),PSRAM_CAPS);
        if (!changes) return ESP_ERR_NO_MEM;
        t->changes=changes; w->change_cap=cap;
    }
    next.first=(uint16_t)index;
    t->changes[n]=next;
    t->change_count=n+1;
    return ESP_OK;
}

static esp_err_t finish_range(writer_t *w,bool line_break,uint32_t image_flags) {
    w->fold.pending=false;
    html_text_t *t=&w->text;
    if (w->output==HTML_BODY_COORDINATES) {
        if (!w->fold.active) return ESP_OK;
        w->fold.active=false;
        return t->count++<HTML_TEXT_MAX_BLOCKS?ESP_OK:ESP_ERR_INVALID_SIZE;
    }
    if (!w->fold.active) {
        // 段尾 br 后没有文字时恢复段后距。/ Restore the closing margin for a trailing br without following text.
        if (!line_break && t->count && (t->slice_blocks[t->count-1].end_flags&HTML_FLOW_BREAK)) {
            t->slice_blocks[t->count-1].end_flags&=~HTML_FLOW_BREAK;
            html_flow_change_t last=t->change_count?t->changes[t->change_count-1]:(html_flow_change_t){0};
            last.after=w->current_style.after;
            return flow_change(w,t->count-1,last);
        }
        return ESP_OK;
    }
    if (t->count==HTML_TEXT_MAX_BLOCKS) return ESP_ERR_INVALID_SIZE;
    if (t->count==w->block_cap) {
        size_t cap=w->block_cap?w->block_cap*2u:32u;
        if (cap>HTML_TEXT_MAX_BLOCKS) cap=HTML_TEXT_MAX_BLOCKS;
        html_slice_block_t *bounds=heap_caps_realloc(t->slice_blocks,cap*sizeof(*bounds),PSRAM_CAPS);
        if (!bounds) return ESP_ERR_NO_MEM;
        t->slice_blocks=bounds; w->block_cap=cap;
    }
    uint32_t start=(uint32_t)w->start;
    uint32_t flags=w->block_auxiliary?HTML_SLICE_AUX:0;
    html_flow_change_t change={0};
    if (image_flags) {
        flags|=image_flags;
        change.art=(uint16_t)t->image_count;
    } else {
        if (w->block_heading || w->block_auxiliary || w->block_linked) flags|=HTML_SLICE_SKIP;
        if (w->block_linked) flags|=HTML_SLICE_LINKED;
        if (w->output==HTML_BODY_FLOW) {
            if (w->run_family || w->run_start) {
                esp_err_t err=run_open(w);
                if (err!=ESP_OK) return err;
                if (w->font_tape) start|=FONT_TAPE_PENDING;
            }
            flags|=((uint32_t)w->block_heading_level<<HTML_FLOW_LEVEL_SHIFT) |
                (w->block_heading?HTML_FLOW_HEADING:0) | (line_break?HTML_FLOW_BREAK:0);
            change=(html_flow_change_t){.align=w->block_style.align,.indent=w->block_style.indent,
                .before=w->block_style.before,.after=line_break?0:w->block_style.after};
        }
    }
    if (w->output==HTML_BODY_FLOW) {
        esp_err_t err=flow_change(w,t->count,change);
        if (err!=ESP_OK) return err;
    }
    t->slice_blocks[t->count++]=(html_slice_block_t){start,(uint32_t)t->len|flags};
    w->fold.active=false;
    return ESP_OK;
}

static esp_err_t finish_block(writer_t *w,bool line_break) {
    return finish_range(w,line_break,0);
}

static esp_err_t emit(writer_t* w, uint32_t cp) {
    re_legacy_fold_t next=w->fold;
    char bytes[5];
    size_t prefix;
    const size_t n=re_legacy_fold_scalar(&next,w->text.count!=0,cp,bytes,&prefix);
    if (!n) { w->fold=next; return ESP_OK; }
    const esp_err_t err=reserve_text(w,n);
    if (err!=ESP_OK) return err;
    if (w->family && (!w->fold.active || w->family != w->run_family) && w->fonts->observe)
        w->fonts->observe(w->fonts->ctx, w->family);
    if (prefix) w->text.utf8[w->text.len++]=bytes[0];
    if (!w->fold.active) {
        w->start = w->text.len;
        w->block_heading = w->heading;
        w->block_heading_level = w->heading_level;
        w->block_linked = true;
        w->block_auxiliary = false;
        w->block_style = w->current_style;
        w->run_start = 0;
        w->run_family = w->family;
    }
    w->fold=next;
    w->block_linked &= w->link_depth != 0;
    w->block_auxiliary |= w->auxiliary_depth != 0;
    if (w->family != w->run_family) {
        esp_err_t run_err = run_open(w);
        if (run_err != ESP_OK) return run_err;
        w->run_start = w->text.len - w->start;
        w->run_family = w->family;
    }
    memcpy(w->text.utf8 + w->text.len, bytes+prefix, n-prefix);
    w->text.len += n-prefix;
    return ESP_OK;
}

esp_err_t html_text_append_image(html_text_t *text,const char *path,size_t len) {
    char **images=heap_caps_realloc(text->images,(text->image_count+1)*sizeof(*images),PSRAM_CAPS);
    if (!images) return ESP_ERR_NO_MEM;
    text->images=images;
    char *copy=heap_caps_malloc(len+1,PSRAM_CAPS);
    if (!copy) return ESP_ERR_NO_MEM;
    memcpy(copy,path,len);
    copy[len]=0;
    images[text->image_count++]=copy;
    return ESP_OK;
}

static esp_err_t add_image(writer_t* w, const char* path, bool css_background, bool decorative) {
    if (w->text.image_count==HTML_IMAGE_MAX) return ESP_OK;
    esp_err_t err = finish_block(w, false);
    if (err != ESP_OK) return err;
    err=html_text_append_image(&w->text,path,strlen(path));
    if (err!=ESP_OK) return err;
    uint32_t family = w->family;
    w->family = 0;
    err = emit(w, 0xfffc);
    w->family = family;
    if (err != ESP_OK) return err;
    uint32_t flags=HTML_SLICE_IMAGE|(decorative || css_background?HTML_SLICE_SKIP:0);
    if (w->output==HTML_BODY_FLOW)
        flags|=(css_background?HTML_FLOW_BACKGROUND:0)|(decorative?HTML_FLOW_DECORATIVE:0);
    return finish_range(w,false,flags);
}

// 仅把 body 的单图背景当成页首插图；不继承为段落背景，也不改变用户阅读背景。
// Preserve a body's single-image background as an illustration, not an inherited paragraph backdrop.
static esp_err_t body_background(writer_t *w, const char *attrs, const char *end) {
    css_style_t style = style_for(w, "body", attrs, end);
    char path[RE_LEGACY_IMAGE_PATH_MAX+1];
    return re_legacy_background_path(style.background,style.background_len,path)?add_image(w,path,true,false):ESP_OK;
}

// 仅显式闭合的正文标题可用于章名；段内换行和行内图片仍属于同一元素。
// Only an explicitly closed body heading can supply a title; breaks and inline images remain in that element.
static void body_heading_tag(writer_t *w, uint8_t level, bool closing, bool empty, size_t depth) {
    if (w->text.heading_end) return;
    if (!closing) {
        w->heading_candidate = !empty && level <= 3 && !w->auxiliary_depth ? level : 0;
        w->heading_first = w->text.count;
        w->heading_depth = w->depth;
        return;
    }
    if (level != w->heading_candidate || depth != w->heading_depth) return;
    w->heading_candidate = 0;
    size_t first = w->heading_first;
    bool has_text = false;
    for (size_t i = first; i < w->text.count; ++i) {
        if (!w->text.slice_blocks) return;
        const uint32_t flags=w->text.slice_blocks[i].end_flags;
        if (flags&HTML_SLICE_AUX) return;
        if (!(flags&HTML_SLICE_IMAGE)) has_text=true;
    }
    if (has_text) {
        w->text.heading_first = first;
        w->text.heading_end = w->text.count;
    }
}

/* ---- 共享词法事件的旧正文输出端 / Legacy body sink for shared lexical events ---- */

static size_t body_position(void *ctx,bool next_block) {
    const writer_t *w=ctx;
    return w->text.len+(next_block && !w->fold.active && w->text.count?1u:0u);
}
static int body_scalar(void *ctx,uint32_t cp) {
    writer_t *w=ctx;
    int err=emit(w,cp);
    if (w->pending_icon && w->fold.active) {
        w->text.links[w->pending_icon-1].inline_tail=true;
        w->pending_icon=0;
    }
    return err;
}
static int body_image(void *ctx,const char *path,bool decorative) {
    writer_t *w=ctx;
    w->pending_icon=0;
    const uint32_t raw=w->sites && w->sites->icon_note?w->sites->image_source:0;
    const bool candidate=raw && w->sup_depth && w->fold.active && !w->heading && !w->auxiliary_depth &&
        w->output==HTML_BODY_FLOW && w->text.image_count<HTML_IMAGE_MAX;
    int err=add_image(w,path,false,decorative);
    if (err || !candidate) return err;
    const uint32_t target=w->sites->icon_note(w->sites->icon_ctx,raw);
    if (!target) return ESP_OK;
    // 只给原有的三字节 U+FFFC 增加链接，不改历史正文、换行或图片序号。
    // Attach a link to the existing three-byte U+FFFC without changing text, breaks or asset numbers.
    char uri[RE_LEGACY_MOBI_LINK_CAP];
    const size_t len=re_legacy_mobi_link_uri(uri,target,false),before=w->text.link_count;
    err=html_text_append_link(&w->links,w->text.len-3,w->text.len,uri,len,true);
    if (w->text.link_count>before) {
        w->text.links[before].icon_source=raw;
        w->pending_icon=before+1;
    }
    return err;
}
static void body_open_link(void *ctx,size_t depth) { ((writer_t *)ctx)->link_depth=depth; }
static void body_leave(void *ctx,size_t depth) {
    writer_t *w=ctx;
    if (w->rolling && w->scoped_rules) {
        for (size_t d=w->depth<RE_CSS_LEGACY_DEPTH?w->depth:RE_CSS_LEGACY_DEPTH;d>depth;--d) {
            free((void *)w->ancestors[d-1].attrs);
            w->ancestors[d-1].attrs=NULL;
        }
    }
    w->depth=depth;
    if (w->sup_depth>depth) w->sup_depth=0;
    if (w->link_depth>depth) w->link_depth=0;
    if (w->auxiliary_depth>depth) w->auxiliary_depth=0;
    if (w->family_rules && depth<=RE_CSS_LEGACY_DEPTH)
        w->family=depth?w->family_at[depth-1]:w->root_family;
}
static int body_enter(void *ctx,const re_legacy_tag_event_t *tag) {
    writer_t *w=ctx;
    w->depth=tag->depth;
    if (w->sites && w->sites->icon_note && !strcmp(tag->name,"sup")) w->sup_depth=tag->depth;
    // 行内字体从父节点继承；没有字体规则时仅检测显式 style。/ Inline faces inherit, and only a style probe is needed without family rules.
    bool want_family=w->family_rules;
    if (!want_family && w->fonts && w->fonts->resolve) {
        const char *probe;
        size_t length;
        want_family=attr_value(tag->attrs,tag->end,"style",&probe,&length);
    }
    if (want_family && w->depth<=RE_CSS_LEGACY_DEPTH) {
        const uint32_t parent=w->depth>=2?w->family_at[w->depth-2]:w->root_family;
        const css_style_t level=style_for(w,tag->name,tag->attrs,tag->end);
        w->family=(level.mask&CSS_FAMILY)?level.family:parent;
        // 省略 body 时仍采用正文预设。/ Keep the body default when the tag is omitted.
        if (w->depth==1 && w->has_root_family && name_equal(tag->name,"html")) w->family=w->root_family;
        w->family_at[w->depth-1]=w->family;
    }
    if (!w->auxiliary_depth && auxiliary_tag(tag->name,tag->attrs,tag->end)) w->auxiliary_depth=w->depth;
    if (w->rolling && w->scoped_rules && w->depth<=RE_CSS_LEGACY_DEPTH) {
        re_css_legacy_node_t *parent=&w->ancestors[w->depth-1];
        const size_t n=(size_t)(tag->end-tag->attrs);
        char *copy=heap_caps_malloc(n+1u,PSRAM_CAPS);
        if (!copy) { parent->attrs=NULL; return ESP_ERR_NO_MEM; }
        memcpy(copy,tag->attrs,n);
        parent->attrs=copy;
        parent->end=copy+n;
    }
    return ESP_OK;
}
static int body_anchor(writer_t *w,const char *value,size_t length,size_t source) {
    const size_t offset=body_position(w,true);
    if (value) {
        const esp_err_t err=anchor_record(w,value,length,offset);
        if (err!=ESP_OK) return err;
    }
    if (w->landing && (source==w->source_offset || (value && w->anchor_len &&
        length==w->anchor_len && !memcmp(value,w->anchor,length)))) *w->landing=offset;
    return ESP_OK;
}
static int body_site(void *ctx,const char *family,uint32_t raw) {
    char id[16];
    const size_t n=(size_t)snprintf(id,sizeof(id),"%s-%u",family,(unsigned)raw);
    return body_anchor(ctx,id,n,SIZE_MAX-1u);
}
static int body_tag(void *ctx,const re_legacy_tag_event_t *tag) {
    writer_t *w=ctx;
    const char *name=tag->name;
    const bool opening=!tag->closing && !tag->empty;
    if (!tag->closing && name_equal(name,"body")) {
        const esp_err_t err=body_background(w,tag->attrs,tag->end);
        if (err!=ESP_OK) return err;
    }
    if (tag->block) {
        w->pending_icon=0;
        w->sup_depth=0;
        const esp_err_t err=finish_block(w,tag->line_break);
        if (err!=ESP_OK) return err;
        // br 保留对齐和段后距，但不重复段前距与缩进。/ Keep alignment/trailing margin across br; do not repeat indent or leading margin.
        if (tag->line_break) w->current_style=(css_style_t){.mask=w->current_style.mask&(CSS_ALIGN|CSS_AFTER),
            .align=w->current_style.align,.after=w->current_style.after};
        else w->current_style=opening?style_for(w,name,tag->attrs,tag->end):(css_style_t){0};
        if (name[0]=='h' && name[1]>='1' && name[1]<='6' && !name[2] && w->output!=HTML_BODY_COORDINATES) {
            const uint8_t level=(uint8_t)(name[1]-'0');
            if (level<=3) w->heading=opening;
            body_heading_tag(w,level,tag->closing,tag->empty,tag->closed_depth);
            w->heading_level=opening?level:0;
        }
    }
    if (!tag->closing) {
        const char *value=NULL;
        size_t length=0;
        const bool has_id=attr_value(tag->attrs,tag->end,"id",&value,&length) ||
            attr_value(tag->attrs,tag->end,"xml:id",&value,&length) || attr_value(tag->attrs,tag->end,"name",&value,&length);
        return body_anchor(w,has_id?value:NULL,length,tag->source);
    }
    return ESP_OK;
}

static re_legacy_scan_ops_t body_ops(writer_t *w) {
    return (re_legacy_scan_ops_t){.context=w,.frames=w->ancestors,.borrow_ancestor_attrs=!w->rolling,.position=body_position,.scalar=body_scalar,
        .enter=body_enter,.leave=body_leave,.open_link=body_open_link,.close_link=link_record,
        .image=body_image,.sites=w->sites,.site=body_site,.tag=body_tag};
}

esp_err_t html_window_push(html_window_t *w,const uint8_t *data,size_t len,size_t limit,html_consume_fn consume,void *ctx) {
    do {
        if (len && w->used==w->cap) {
            if (w->cap==limit) return ESP_ERR_INVALID_SIZE;
            size_t cap=w->cap?w->cap*2u:4096u;
            if (cap>limit) cap=limit;
            char *next=heap_caps_realloc(w->data,cap,PSRAM_CAPS);
            if (!next) return ESP_ERR_NO_MEM;
            w->data=next; w->cap=cap;
        }
        size_t n=w->cap-w->used;
        if (n>len) n=len;
        if (n) { memcpy(w->data+w->used,data,n); data+=n; }
        len-=n; w->used+=n;
        size_t used=0;
        esp_err_t err=consume(ctx,w->data?w->data:"",w->used,!data,&used);
        if (err!=ESP_OK) return err;
        w->used-=used;
        if (w->used && used) memmove(w->data,w->data+used,w->used);
    } while (len);
    return ESP_OK;
}

#define HTML_STYLE_BYTES (256u*1024u)
static esp_err_t remember_style(html_styles_t *s,const char *at,size_t n) {
    if (n>HTML_STYLE_BYTES-s->len) return ESP_ERR_INVALID_SIZE;
    if (s->len+n>s->capacity) {
        size_t cap=s->capacity?s->capacity*2u:1024u;
        if (cap<s->len+n) cap=s->len+n;
        if (cap>HTML_STYLE_BYTES) cap=HTML_STYLE_BYTES;
        char *next=heap_caps_realloc(s->saved,cap,PSRAM_CAPS);
        if (!next) return ESP_ERR_NO_MEM;
        s->saved=next; s->capacity=cap;
    }
    if (n) memcpy(s->saved+s->len,at,n);
    s->len+=n;
    return ESP_OK;
}

static esp_err_t style_window(void *ctx,const char *data,size_t len,bool final,size_t *used) {
    html_styles_t *s=ctx;
    const char *at=data,*end=at+len;
    while (at<end) {
        if (s->comment) {
            unsigned tail=s->comment-1u;
            s->comment=re_markup_comment_feed(&tail,(uint8_t)*at++,false)?0u:tail+1u;
            continue;
        }
        const char *p=memchr(at,'<',(size_t)(end-at));
        size_t n;
        if (s->style) {
            if (!p) p=end;
            if (p!=at) {
                const esp_err_t err=remember_style(s,at,(size_t)(p-at));
                if (err!=ESP_OK) return err;
                at=p;
                continue;
            }
            if (end-at<7 && !final) break;
            n=1;
            if (end-at>=7 && !strncasecmp(at,"</style",7)) {
                // 独立保留每张表的结束边界，避免拼接时吞掉下一张表。/ Keep separate sheet boundaries so a replay cannot swallow the next sheet.
                const esp_err_t err=remember_style(s,"</style>",8);
                if (err!=ESP_OK) return err;
                s->style=false;
                at+=7;
                continue;
            }
        } else {
            if (!p) { at=end; break; }
            at=p;
            if (end-at<4 && !final) break;
            if (!s->palm && end-at>=4 && !memcmp(at,"<!--",4)) {
                at+=4;
                s->comment=3;
                continue;
            }
            re_markup_token_t token;
            n=re_markup_palm_next(at,(size_t)(end-at),final,&token);
            if (!n) break;
            if (token.comment || token.closing || strcmp(token.name,"style")) { at+=n; continue; }
            s->style=true;
        }
        const esp_err_t err=remember_style(s,at,n);
        if (err!=ESP_OK) return err;
        at+=n;
    }
    *used=(size_t)(at-data);
    return ESP_OK;
}

esp_err_t html_styles_feed(html_styles_t *s,const uint8_t *data,size_t len) {
    return html_window_push(&s->window,data,len,64u*1024u,style_window,s);
}

typedef struct {
    re_legacy_scan_ops_t ops;
    re_legacy_scan_t scan;
    html_window_t window;
    esp_err_t rejected;
} rolling_body_t;

static esp_err_t consume_body(void *ctx,const char *data,size_t len,bool final,size_t *used) {
    rolling_body_t *r=ctx;
    size_t base=r->scan.consumed;
    const esp_err_t err=re_legacy_scan_push(&r->scan,data,len,final,&r->ops);
    *used=r->scan.consumed-base;
    return r->scan.malformed?ESP_ERR_INVALID_RESPONSE:err;
}

static esp_err_t feed_body(void *ctx,const uint8_t *data,size_t len) {
    rolling_body_t *r=ctx;
    // 源校验优先于解析错误；出错后停止解析但继续读流。/ Give source validation priority: stop parsing on error but drain the stream.
    if (r->rejected==ESP_OK) r->rejected=html_window_push(&r->window,data,len,64u*1024u,consume_body,r);
    return ESP_OK;
}

static esp_err_t write_body(writer_t *w,const char *html,size_t len,html_read_fn read,void *source) {
    const re_legacy_scan_ops_t ops=body_ops(w);
    esp_err_t err;
    if (read) {
        rolling_body_t rolling={.ops=ops};
        err=read(source,feed_body,&rolling);
        if (err==ESP_OK) { feed_body(&rolling,NULL,0); err=rolling.rejected; }
        free(rolling.window.data);
        body_leave(w,0);
    } else {
        bool malformed;
        err=re_legacy_scan(html?html:"",len,&ops,&malformed);
        if (malformed) err=ESP_ERR_INVALID_RESPONSE;
    }
    if (err==ESP_OK && w->rolling && w->links.oom) err=ESP_ERR_NO_MEM;
    if (err==ESP_OK) err=finish_block(w,false);
    if (err==ESP_OK) err=reserve_text(w,0);
    if (err==ESP_OK) w->text.utf8[w->text.len]=0;
    return err;
}

static esp_err_t html_parse(const char* html, size_t len, const char* css, size_t css_len,
                            const html_font_map_t* fonts, const char* anchor,
                            size_t source_offset, size_t* anchor_offset, html_text_t* out,
                            uint8_t **font_tape,re_legacy_sites_t *sites,html_read_fn read,void *source,html_body_output_t output) {
#if CONFIG_READER_PERF
    READER_PERF_SCOPE(READER_PERF_PARSE);
#endif
    *out = (html_text_t){0};
    *font_tape=NULL;
    if (anchor_offset) *anchor_offset = 0;
    if ((!html && len) || (!css && css_len)) return ESP_ERR_INVALID_ARG;
    if (len > HTML_TEXT_MAX_BYTES) return ESP_ERR_INVALID_SIZE;
    writer_t w={.fonts=fonts,.anchor=anchor,.anchor_len=anchor?strlen(anchor):0,.source_offset=source_offset,.landing=anchor_offset,
        .sites=sites,.rolling=read!=NULL,.output=output};
    w.links.text=&w.text;
    w.rule_capacity=RE_CSS_LEGACY_RULES;
    w.rules = heap_caps_malloc(w.rule_capacity * sizeof(*w.rules), PSRAM_CAPS);
    if (w.rules == NULL) return ESP_ERR_NO_MEM;
    if (css_len) css_parse_rules(&w, css, css + css_len);
    if (len) re_css_legacy_style_sheets(html,len,css_parse_rules,&w);
    // text/html 可以省略 body 标签：根层提供字体缺省值，显式 body 或子元素仍可覆写。
    // text/html may omit the body tag: seed the root face, but keep explicit body/child overrides.
    if (w.family_rules) {
        for (size_t i = 0; i < w.rule_count; ++i) {
            const css_rule_t* rule = &w.rules[i];
            if ((rule->style.mask & CSS_FAMILY) && rule->length == 4 &&
                !strncasecmp(rule->selector, "body", 4)) {
                w.root_family = rule->style.family;
                w.has_root_family = true;
            }
        }
        w.family = w.root_family;
    }
    // 字体继承在省略 </p> 时也需要父标签，哪怕 CSS 不含组合选择器。
    // Font inheritance needs parent names for an omitted </p> even without scoped selectors.
    if (w.scoped_rules || (fonts && fonts->resolve)) {
        w.ancestors = heap_caps_malloc(RE_CSS_LEGACY_DEPTH * sizeof(*w.ancestors), PSRAM_CAPS);
        if (!w.ancestors) { free(w.rules); return ESP_ERR_NO_MEM; }
    }
    const esp_err_t err=write_body(&w,html,len,read,source);
    if (err==ESP_OK) {
        *out=w.text;
        *font_tape=w.font_tape;
    } else {
        free(w.font_tape);
        html_text_free(&w.text);
    }
    free(w.ancestors);
    free(w.rules);
    return err;
}

// 字节流只由 record_candidates 产生；每个整数最多五字节，不信任书源中的任何二进制值。
// This byte tape is internal to record_candidates; each integer takes at most five bytes, never supplied by the book.
static bool read_span_value(const uint8_t **at,const uint8_t *end,uint32_t *out) {
    uint32_t n=0;
    for (unsigned shift=0;shift<32u && *at<end;shift+=7u) {
        const unsigned byte=*(*at)++;
        if (shift==28u && byte>15u) return false;
        n|=(uint32_t)(byte&127u)<<shift;
        if (byte<128u) { *out=n; return true; }
    }
    return false;
}
static bool commit_font_runs(html_text_t *text,const html_font_map_t *fonts,const uint8_t *tape) {
    uint8_t slots[HTML_FONT_CANDIDATE_MASK+1u]={0};
    fonts->bind(fonts->ctx,slots);
    const uint8_t *at=tape,*end=tape+text->run_count;
    size_t used=0,cap=0;
    for (size_t i=0;i<text->count;++i) {
        html_slice_block_t *span=&text->slice_blocks[i];
        if (!(span->start&FONT_TAPE_PENDING)) continue;
        span->start&=~FONT_TAPE_PENDING;
        const uint32_t limit=html_span_end(span);
        bool nondefault=false;
        for (uint32_t offset=span->start;offset<limit;) {
            uint32_t len,ids;
            if (!read_span_value(&at,end,&len) || !len || len>limit-offset || !read_span_value(&at,end,&ids)) return false;
            uint8_t slot=0;
            while (ids && !(slot=slots[ids&HTML_FONT_CANDIDATE_MASK])) ids>>=HTML_FONT_CANDIDATE_BITS;
            // 纯默认字体段不分配区间；首个嵌字出现时才补前导文字。/ Materialize default text only when the paragraph uses an embedded face.
            if (!nondefault && offset>span->start && slot) {
                if (!reserve_run(&text->runs,&cap,used)) return false;
                text->runs[used++]=(html_run_t){.offset=span->start,.len=offset-span->start};
            }
            if (nondefault && text->runs[used-1].slot==slot) text->runs[used-1].len+=len;
            else if (nondefault || slot) {
                if (!reserve_run(&text->runs,&cap,used)) return false;
                text->runs[used++]=(html_run_t){.offset=offset,.len=len,.slot=slot};
                nondefault=true;
            }
            offset+=len;
        }
    }
    if (at!=end) return false;
    text->run_count=used;
    return true;
}

static esp_err_t parse_and_bind(const char* html, size_t len,
                                        const char* css, size_t css_len,
                                        const html_font_map_t* fonts,
                                        const char* anchor, size_t source_offset,
                                        size_t* anchor_offset, html_text_t* out,html_read_fn read,void *source,html_body_output_t output) {
    if (!out) return ESP_ERR_INVALID_ARG;
    if (fonts && (!!fonts->observe!=!!fonts->bind || (fonts->observe && !fonts->resolve))) {
        *out=(html_text_t){0};
        if (anchor_offset) *anchor_offset=0;
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t *tape;
    esp_err_t err=html_parse(html,len,css,css_len,fonts,anchor,source_offset,anchor_offset,out,&tape,NULL,read,source,output);
    if (err==ESP_OK && fonts && fonts->observe && output==HTML_BODY_PROOF) {
        // 原生切片仍需实际字体槽，兼容行内区间不再生成。/ Native slices need the admitted face slots, not legacy run rows.
        uint8_t slots[HTML_FONT_CANDIDATE_MASK+1u]={0};
        fonts->bind(fonts->ctx,slots);
    } else if (err==ESP_OK && fonts && fonts->observe && (!tape || !commit_font_runs(out,fonts,tape))) {
        free(out->runs);
        out->runs=NULL;out->run_count=0;
        if (out->slice_blocks) for (size_t i=0;i<out->count;++i) out->slice_blocks[i].start&=~FONT_TAPE_PENDING;
    }
    free(tape);
    return err;
}

esp_err_t html_to_flow_with_css_target(const char *html,size_t len,const char *css,size_t css_len,
    const html_font_map_t *fonts,const char *anchor,size_t raw,size_t *landing,html_text_t *out) {
    return parse_and_bind(html,len,css,css_len,fonts,anchor,raw,landing,out,NULL,NULL,HTML_BODY_FLOW);
}

esp_err_t html_read_flow(html_read_fn read,void *source,const char *sheets,size_t sheet_len,
    const char *css,size_t css_len,const html_font_map_t *fonts,const char *anchor,size_t raw,size_t *landing,html_text_t *out,html_body_output_t output) {
    size_t pending=0;
    const esp_err_t err=parse_and_bind(sheets,sheet_len,css,css_len,fonts,anchor,raw,&pending,out,read,source,output);
    if (landing) *landing=err==ESP_OK?pending:0;
    return err;
}

esp_err_t html_read_palm(html_read_fn read,void *source,const char *sheets,size_t sheet_len,
    const char *css,size_t css_len,const char *anchor,size_t raw,size_t *landing,html_text_t *out,re_legacy_sites_t *sites,html_body_output_t output) {
    char id[16];
    if (raw!=SIZE_MAX) {
        snprintf(id,sizeof(id),"%s-%u",sites->family,(unsigned)(sites->origin+raw));
        anchor=id;
    }
    uint8_t *tape;
    size_t pending;
    const esp_err_t err=html_parse(sheets,sheet_len,css,css_len,NULL,anchor,SIZE_MAX,&pending,out,&tape,sites,read,source,output);
    if (landing) *landing=err==ESP_OK?pending:0;
    free(tape);
    return err;
}

esp_err_t html_to_flow_with_css(const char* html, size_t len,
                                   const char* css, size_t css_len, html_text_t* out) {
    return html_to_flow_with_css_target(html, len, css, css_len, NULL, NULL, SIZE_MAX, NULL, out);
}

esp_err_t html_to_flow(const char* html, size_t len, html_text_t* out) {
    return html_to_flow_with_css(html, len, NULL, 0, out);
}

bool html_text_find_anchor(const html_text_t* text, const char* fragment, size_t fragment_len, size_t* offset) {
    if (!text || !text->anchors || !text->strings || !fragment || !fragment_len || !offset) return false;
    for (size_t i = 0; i < text->anchor_count; ++i) {
        const html_anchor_t* anchor = &text->anchors[i];
        if (anchor->id_len == fragment_len &&
            !memcmp(text->strings + anchor->id, fragment, fragment_len)) {
            *offset = anchor->offset;
            return true;
        }
    }
    return false;
}
