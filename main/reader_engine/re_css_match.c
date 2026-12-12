/*
 * 中文：有界遍历选择器的父代、祖先和相邻关系；工作预算跨回溯共享。
 * English: Bound selector traversal across parents, ancestors and adjacency, sharing a budget across backtracking.
 */
#include "re_css_match.h"
#include "re_legacy_text.h"
#include <string.h>
#include <strings.h>

static bool walk(const re_css_match_ops_t *ops,uint32_t node,size_t cursor,unsigned depth,unsigned *work) {
    while (node && depth && *work) {
        re_css_match_next_t next={0};
        if (!ops->compound(ops->context,node,cursor,work,&next)) return false;
        if (next.relation==RE_CSS_MATCH_END) return true;
        --depth;
        cursor=next.cursor;
        if (next.relation==RE_CSS_MATCH_ANCESTOR) {
            for (uint32_t p=ops->parent(ops->context,node);p && *work;p=ops->parent(ops->context,p))
                if (walk(ops,p,cursor,depth,work)) return true;
            return false;
        }
        node=next.relation==RE_CSS_MATCH_PARENT?ops->parent(ops->context,node):
            ops->previous?ops->previous(ops->context,node,work):0;
    }
    return false;
}

bool re_css_match_chain(const re_css_match_ops_t *ops,uint32_t node,size_t cursor,unsigned depth,unsigned work) {
    return walk(ops,node,cursor,depth,&work);
}

bool re_css_match_word(const char *text,size_t length,re_css_span_t wanted,bool fold) {
    if (!wanted.len) return false;
    size_t i=0;
    while (i<length) {
        while (i<length && re_css_space(text[i])) ++i;
        const size_t start=i;
        while (i<length && !re_css_space(text[i])) ++i;
        if (i-start==wanted.len && (fold?!strncasecmp(text+start,wanted.ptr,wanted.len):
                                         !memcmp(text+start,wanted.ptr,wanted.len))) return true;
    }
    return false;
}

static const char* bounded_case_find(const char* at, const char* end, const char* needle) {
    size_t n = strlen(needle);
    if (!n || (size_t)(end - at) < n) return NULL;
    for (; at + n <= end; ++at) if (!strncasecmp(at, needle, n)) return at;
    return NULL;
}

void re_css_legacy_style_sheets(const char *html,size_t len,re_css_legacy_sheet_fn visit,void *ctx) {
    const char* at = html;
    const char* end = html + len;
    // 只从源元素取样式，不借被资源／链接适配丢弃的属性文字。/ Read styles from elements, never from discarded record/link attributes.
    while (at<end) {
        re_markup_token_t t;
        at+=re_markup_palm_next(at,(size_t)(end-at),true,&t);
        if (t.comment || t.closing || strcmp(t.name,"style")) continue;
        const char *close=bounded_case_find(at,end,"</style");
        if (!close) break;
        visit(ctx,at,close);
        at=close+7;
    }
}

// 原始标签链仅适配字面匹配；祖先查找与回溯由共用执行器完成。
// The raw tag chain adapts literal matching; the shared executor owns ancestor traversal and backtracking.
typedef struct {
    const re_css_legacy_node_t *ancestors;
    uint32_t top;
    const char *source,*tag,*attrs,*end;
} raw_selector_view_t;

static uint32_t raw_parent(const void *context,uint32_t node) {
    const raw_selector_view_t *view=context;
    return view->ancestors && node>1 && node<=RE_CSS_LEGACY_DEPTH+1u?node-1u:0;
}

static bool raw_compound(const void *context,uint32_t id,size_t len,unsigned *work,re_css_match_next_t *next) {
    if (!len) return false;
    --*work;
    const raw_selector_view_t *view=context;
    const re_css_legacy_node_t *node=id==view->top?NULL:&view->ancestors[id-1u];
    const char *tag=node?node->tag:view->tag;
    const char *attrs=node?node->attrs:view->attrs,*end=node?node->end:view->end;
    const char *selector=view->source;
    size_t begin=len;
    while (begin && !re_legacy_ascii_space((unsigned char)selector[begin-1]) && selector[begin-1]!='>') --begin;
    size_t i=begin;
    while (i<len && selector[i]!='.' && selector[i]!='#') ++i;
    const size_t name=i-begin;
    if (name && !(name==1 && selector[begin]=='*') &&
        (strlen(tag)!=name || strncasecmp(selector+begin,tag,name))) return false;
    while (i<len) {
        const bool id_attr=selector[i++]=='#';
        const size_t start=i;
        while (i<len && selector[i]!='.' && selector[i]!='#') ++i;
        const char *value=NULL;
        size_t count=0;
        if (i==start || !re_legacy_markup_attr(attrs,end,RE_MARKUP_XHTML,id_attr?"id":"class",&value,&count)) return false;
        if (id_attr ? (count!=i-start || memcmp(value,selector+start,count)) :
            !re_css_match_word(value,count,(re_css_span_t){selector+start,i-start},true)) return false;
    }
    size_t remaining=begin;
    while (remaining && re_legacy_ascii_space((unsigned char)selector[remaining-1])) --remaining;
    const bool child=remaining && selector[remaining-1]=='>';
    if (child) --remaining;
    while (remaining && re_legacy_ascii_space((unsigned char)selector[remaining-1])) --remaining;
    if (!remaining) return !child;
    *next=(re_css_match_next_t){.cursor=remaining,.relation=child?RE_CSS_MATCH_PARENT:RE_CSS_MATCH_ANCESTOR};
    return true;
}

bool re_css_legacy_match(const re_css_legacy_node_t *ancestors,size_t depth,const char *tag,
                        const char *attrs,const char *end,re_css_span_t selector) {
    const raw_selector_view_t view={.ancestors=ancestors,.top=depth?(uint32_t)depth:1u,
        .source=selector.ptr,.tag=tag,.attrs=attrs,.end=end};
    const re_css_match_ops_t ops={.context=&view,.compound=raw_compound,.parent=raw_parent};
    return re_css_match_chain(&ops,view.top,selector.len,8,1024);
}

bool re_css_legacy_selector(re_css_span_t *selector,unsigned *priority,bool *with_ancestors) {
    const char *start=selector->ptr;
    size_t len=selector->len;
    while (len && re_legacy_ascii_space((unsigned char)*start)) { ++start; --len; }
    while (len && re_legacy_ascii_space((unsigned char)start[len-1])) --len;
    if (!len || len>95) return false;
    unsigned specificity=0,parts=1;
    bool scoped=false,token=true;
    for (size_t i=0;i<len;++i) {
        const unsigned char c=(unsigned char)start[i];
        if (re_legacy_ascii_space(c) || c=='>') { scoped=true; token=true; continue; }
        // 整体拒绝不支持的选择器，不将局部规则扩大为全局。/ Reject the whole unsupported selector; never broaden a scoped rule.
        if (!(re_legacy_ascii_name(c) && c!=':') && c!='.' && c!='#' && c!='*') return false;
        if (token) { if (++parts>9) return false; token=false; if (c!='.' && c!='#' && c!='*') ++specificity; }
        if (c=='.') specificity+=16;
        if (c=='#') specificity+=256;
    }
    *selector=(re_css_span_t){start,len}; *priority=specificity; *with_ancestors=scoped;
    return true;
}
