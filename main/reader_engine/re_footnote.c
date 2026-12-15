/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：判定注释语义、引用形态和目标结构，并提取只读 DOM 视图。
 * English: Detect semantic and shaped references, validate destination structure, and extract borrowed DOM views.
 */
#include "re_footnote.h"
#include "re_zip.h"
#include "re_legacy_text.h"
#include <string.h>
#include <strings.h>

#define MAX_INSPECT 384u
#define MAX_SHORT_TEXT 384u

typedef struct { const re_dom_t *dom; uint32_t root, next; unsigned left; } walk_t;
static bool space(unsigned char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\f' || c == '\t'; }
static uint32_t after_branch(const walk_t *w,uint32_t id) {
    while (id!=w->root) {
        const re_node_t *n=re_dom_node(w->dom,id);
        if (n->next_sibling) return n->next_sibling;
        id=n->parent;
    }
    return 0;
}
static uint32_t walk(walk_t *w) {
    uint32_t id = w->next;
    if (!id || !w->left) return 0;
    --w->left;
    const re_node_t *n = re_dom_node(w->dom, id);
    w->next=n->first_child?n->first_child:after_branch(w,id);
    return id;
}
static bool has(const char *s, const char *word) {
    size_t len = strlen(word);
    while (s && *s) {
        while (space((unsigned char)*s)) ++s;
        const char *p = s;
        while (*s && !space((unsigned char)*s)) ++s;
        if ((size_t)(s-p) == len && !strncasecmp(p, word, len)) return true;
    }
    return false;
}
static bool in(const char *s, const char *const *terms, size_t n) {
    for (size_t i = 0; i < n; ++i) if (has(s, terms[i])) return true;
    return false;
}
static bool ref_semantics(const re_dom_t *d, uint32_t id) {
    static const char *const classes[] = {"noteref", "footnote", "endnote", "duokan-footnote", "calibre_footnote"};
    const char *role = re_dom_attr(d, id, "role"), *epub = re_dom_attr(d, id, "epub:type");
    return (re_dom_node(d, id)->flags & RE_NODE_NOTEREF) || has(role, "doc-noteref") || has(epub, "noteref") ||
           in(re_dom_attr(d, id, "class"), classes, sizeof(classes) / sizeof(*classes));
}
static bool target_semantics(const re_dom_t *d, uint32_t id) {
    static const char *const epub[] = {"footnote", "endnote", "rearnote"};
    static const char *const roles[] = {"doc-footnote", "doc-endnote", "doc-rearnote"};
    return in(re_dom_attr(d, id, "epub:type"), epub, sizeof(epub) / sizeof(*epub)) ||
           in(re_dom_attr(d, id, "role"), roles, sizeof(roles) / sizeof(*roles));
}
static bool heading(unsigned t) { return t >= RE_TAG_H1 && t <= RE_TAG_H6; }
static bool flow_container(unsigned t) {
    return t == RE_TAG_P || t == RE_TAG_DIV || t == RE_TAG_LI || t == RE_TAG_DD || t == RE_TAG_ASIDE ||
           t == RE_TAG_SECTION || t == RE_TAG_ARTICLE || t == RE_TAG_BLOCKQUOTE || t == RE_TAG_FIGURE;
}
static uint32_t adjacent_content(const re_dom_t *d, uint32_t id) {
    const re_node_t *n = re_dom_node(d, id);
    unsigned limit = 16;
    for (uint32_t next = n->next_sibling; next && limit--; next = re_dom_node(d, next)->next_sibling) {
        const re_node_t *sib = re_dom_node(d, next);
        if (sib->tag == RE_TAG_TEXT) {
            const char *t = re_dom_text(d, next);
            const char *end=t+sib->text_len;
            while (t<end && space((unsigned char)*t)) ++t;
            if (t<end) return next;
        } else if (flow_container(sib->tag) || sib->tag == RE_TAG_IMG || sib->tag == RE_TAG_SVG) return next;
        else if (heading(sib->tag) || sib->flags & RE_NODE_HAS_ID) return 0;
    }
    return 0;
}
static size_t label_text(const re_dom_t *d, uint32_t root, char *dst, size_t cap,bool squeeze) {
    walk_t w = {.dom = d, .root = root, .next = root, .left = MAX_INSPECT};
    size_t count = 0;
    for (uint32_t id; (id = walk(&w));) {
        const char *s = re_dom_text(d, id);
        if (!s) continue;
        for (const char *end=s+re_dom_node(d,id)->text_len;s<end;++s) {
            if (squeeze && space((unsigned char)*s)) continue;
            if (count + 1 == cap) return cap;
            dst[count++] = *s;
        }
    }
    dst[count] = 0;
    return w.next ? cap : count;
}
// 未声明图片脚注时只认数字标记；目录链接和正文超链接不抢占翻页。
// Without a declared image note, accept numeric markers only; ordinary links keep the turn zones.
bool re_footnote_numeric_label(const char *text, size_t len) {
    size_t i = 0;
    while (i < len && (unsigned char)text[i] <= ' ') ++i;
    if (i >= len || text[i] != '[') return false;
    size_t digits = 0;
    ++i;
    while (i < len && text[i] >= '0' && text[i] <= '9' && digits < 4) { ++i; ++digits; }
    return digits && i < len && text[i] == ']';
}

static bool marker(const char *s, size_t n) {
    if (!n || n > 12) return false;
    if ((s[0] == '[' && s[n-1] == ']') || (s[0] == '(' && s[n-1] == ')')) { ++s; n -= 2; }
    if (!n) return false;
    if ((n == 1 && *s == '*') || (n == 2 && !memcmp(s, "**", 2)) ||
        (n == 3 && (!memcmp(s,"†",3) || !memcmp(s,"‡",3) || !memcmp(s,"※",3) ||
                    ((unsigned char)s[0] == 0xe2 && (unsigned char)s[1] == 0x91 &&
                     (unsigned char)s[2] >= 0xa0 && (unsigned char)s[2] <= 0xb3)))) return true;
    if (n > 3 && !memcmp(s, "注", 3)) { s += 3; n -= 3; }
    if (n > 4) return false;
    for (size_t i = 0; i < n; ++i) if (s[i] < '0' || s[i] > '9') return false;
    return true;
}
static bool shaped(const re_dom_t *d, uint32_t link, uint32_t parent) {
    if (parent && (re_dom_node(d, parent)->tag == RE_TAG_SUP || re_dom_node(d,parent)->tag == RE_TAG_SUB)) return true;
    char txt[24];
    size_t n = label_text(d, link, txt, sizeof(txt),true);
    if (marker(txt, n)) return true;
    walk_t w = {.dom = d, .root = link, .next = link, .left = 48};
    for (uint32_t id; (id = walk(&w));) {
        unsigned t = re_dom_node(d, id)->tag;
        re_dom_image_t img;
        if (t == RE_TAG_SUP || t == RE_TAG_SUB || (n == 0 && re_dom_image(d, id, &img))) return true;
    }
    return false;
}
static const char *scheme(const char *href) {
    for (const char *p = href; *p && *p != '/' && *p != '\\' && *p != '#' && *p != '?'; ++p)
        if (*p == ':') return p;
    return NULL;
}
static bool external(const char *href) {
    if (*href == '/' || *href == '\\') return true;
    const char *p = scheme(href);
    return p && strncasecmp(href, "kindle:pos:fid:", 15) && strncasecmp(href, "mobi-pos:", 9) && strncasecmp(href,"kf8-pos:",8);
}
bool re_footnote_anchor(const char *href,char out[RE_NOTE_ID_BYTES]) {
    const char *hash=href?strchr(href,'#'):NULL;
    return hash && out && re_legacy_fragment_id(hash+1,out,RE_NOTE_ID_BYTES,true);
}
uint32_t re_footnote_local_native(const re_doc_t *doc,const re_dom_t *dom,uint16_t fragment,const char *href) {
    size_t dest;
    uint32_t offset;
    return re_doc_link_target(doc,href,&dest,&offset) && dest==fragment?re_dom_find_source_element(dom,offset):0;
}
static bool note_filename(const char *path) {
    static const char *const files[] = {"notes", "note", "footnotes", "endnotes", "rearnotes", "annotations"};
    if (!path) return false;
    const char *base = re_zip_path_basename(path);
    for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i) {
        size_t n = strlen(files[i]);
        if (!strncasecmp(base, files[i], n) && (base[n] == '.' || base[n] == '_' || base[n] == '-' ||
            (base[n] >= '0' && base[n] <= '9'))) return true;
    }
    return false;
}
static const char *link_ref(const re_dom_t *dom,uint32_t node,char uri[24]) {
    const char *href=re_dom_attr(dom,node,"href");
    if (href && *href) {
        if (*href!='#' || !(re_dom_node(dom,node)->flags&RE_NODE_PALM_POSITION)) return href;
        // 旧同片 URI 用于字节比对；原生定位使用同一个绝对记录坐标。/ Match the legacy local URI but resolve its absolute Palm position.
        memcpy(uri,"mobi-pos:",9); strcpy(uri+9,href+6);
        return uri;
    }
    const char *filepos=re_dom_attr(dom,node,"filepos");
    uint32_t absolute;
    if (!filepos || !re_legacy_palm_number(filepos,strlen(filepos),&absolute)) return NULL;
    re_legacy_mobi_link_uri(uri,absolute,false);
    return uri;
}
static bool points_to_source(const re_dom_t *source, uint32_t link, const char *source_path,
                              const re_note_destination_t *target, const char *href) {
    if (!href || external(href)) return false;
    char text[RE_NOTE_ID_BYTES];
    if (!re_footnote_anchor(href,text)) {
        if (!target->points_to_origin) return false;
        for (unsigned i=0;link && i<4;++i,link=re_dom_node(source,link)->parent)
            if (target->points_to_origin(target->position_ctx,href,re_dom_source(source,link))) return true;
        return false;
    }
    if (*href == '#') {
        if (source != target->dom && (!source_path || !target->path || strcmp(source_path, target->path))) return false;
    } else {
        char path[RE_ZIP_PATH_CAP];
        if (!source_path || !target->path || !re_zip_path_resolve(target->path, href, path) || strcmp(path, source_path)) return false;
    }
    for (unsigned i = 0; i < 4 && link; ++i) {
        const char *id = re_dom_attr(source, link, "id"), *name = re_dom_attr(source, link, "name");
        if ((id && !strcmp(id, text)) || (name && !strcmp(name, text))) return true;
        link = re_dom_node(source, link)->parent;
    }
    return false;
}
static bool plain_backlink(const re_dom_t *d, uint32_t id) {
    const char *role = re_dom_attr(d, id, "role");
    if (has(role, "doc-backlink")) return true;
    char text[32];
    size_t n = label_text(d, id, text, sizeof(text),true);
    if (n >= sizeof(text)) return false;
    return !strcmp(text, "↑") || !strcmp(text, "↩") || !strcmp(text, "↵") || !strcmp(text, "返回") ||
           !strcmp(text, "回到正文") || !strcasecmp(text, "back") || !strcasecmp(text, "return") || marker(text, n);
}
static bool target_backlinks(const re_dom_t *source, uint32_t link, const char *source_path,
                             const re_note_destination_t *target, uint32_t root) {
    walk_t w = {.dom = target->dom, .root = root, .next = root, .left = MAX_INSPECT};
    // 自链可能位于目标段内部；它不是从注释返回正文的证据。
    // A self-link can be inside its target paragraph; it is not evidence of a backlink.
    for (uint32_t id; (id=walk(&w));) {
        if ((source==target->dom && id==link) || re_dom_node(target->dom,id)->tag!=RE_TAG_A) continue;
        char uri[24];
        if (points_to_source(source,link,source_path,target,link_ref(target->dom,id,uri))) return true;
    }
    return false;
}
static bool short_trailing_note(const re_dom_t *d, uint32_t root) {
    if (re_dom_node(d, root)->tag != RE_TAG_P) return false;
    char txt[MAX_SHORT_TEXT + 1u];
    size_t n = label_text(d, root, txt, sizeof(txt),true);
    if (n < 3 || n >= sizeof(txt)) return false;
    bool begins = false;
    for (size_t k = 1; k < n && k < 12; ++k) {
        if ((txt[k-1u] == ']' || txt[k-1u] == ')' || txt[k] == '.' || txt[k] == ':') && marker(txt,k)) {
            begins = true; break;
        }
    }
    if (!begins && n > 3 && (txt[0] == '*' || !memcmp(txt, "†", 3) || !memcmp(txt,"注",3))) begins = true;
    if (!begins) return false;
    unsigned steps = 64, following = 0;
    uint32_t p = root;
    for (; p && steps; --steps) {
        const re_node_t *t = re_dom_node(d, p);
        if (t->flags & RE_NODE_TAIL_OPEN) return false;
        if (t->next_sibling) {
            uint32_t after = t->next_sibling;
            if (re_dom_node(d, after)->tag != RE_TAG_TEXT && ++following > 4) return false;
            p = after;
        } else {
            p = t->parent;
            while (p && !re_dom_node(d, p)->next_sibling) p = re_dom_node(d, p)->parent;
            if (p) p = re_dom_node(d, p)->next_sibling;
        }
        if (p && heading(re_dom_node(d,p)->tag)) return false;
    }
    return !p;
}
static void append_hidden(re_note_view_t *v, uint32_t id) {
    if (v->hide_count < RE_NOTE_HIDE_MAX) v->hide[v->hide_count++] = id;
}
static re_note_view_t make_view(const re_dom_t *source, uint32_t link, const char *source_path,
                                const re_note_destination_t *target, uint32_t root, uint32_t hit) {
    const re_dom_t *d = target->dom;
    re_note_view_t v = {.dom = d, .first = root, .last = root};
    char href_buffer[24];
    if (hit!=root && re_dom_node(d,hit)->tag==RE_TAG_A && !link_ref(d,hit,href_buffer)) {
        char text[24];
        size_t len = label_text(d, hit, text, sizeof(text),true);
        if (!len || marker(text, len)) append_hidden(&v, hit);
    }
    // 独立脚注文件可能以一串无包装的段落表示长注；只吸收未命名、非题头的后继段落。
    // Standalone note documents sometimes use unwrapped paragraphs; extend only across unnamed, nonheading paragraphs.
    if (note_filename(target->path) && re_dom_node(d, root)->tag == RE_TAG_P) {
        unsigned blocks = 1, step = 48;
        uint32_t end = root;
        for (uint32_t id = re_dom_node(d, root)->next_sibling; id && blocks < 16 && step--; id = re_dom_node(d, id)->next_sibling) {
            const re_node_t *n = re_dom_node(d, id);
            if (n->tag == RE_TAG_TEXT) {
                const char *s = re_dom_text(d, id);
                const char *end=s+n->text_len;
                while (s<end && space((unsigned char)*s)) ++s;
                if (s<end) break;
            } else {
                if (n->tag != RE_TAG_P || (n->flags & RE_NODE_HAS_ID)) break;
                uint32_t first = n->first_child;
                if (first && re_dom_node(d, first)->tag == RE_TAG_A && re_dom_node(d, first)->flags & RE_NODE_HAS_ID) break;
                end = id; ++blocks;
            }
        }
        v.last = end;
    }
    unsigned remaining = MAX_INSPECT;
    for (uint32_t base = v.first; base && remaining; base = re_dom_node(d,base)->next_sibling) {
        walk_t w = {.dom = d, .root = base, .next = base, .left = remaining};
        for (uint32_t id; (id = walk(&w));) {
            if (re_dom_node(d, id)->tag != RE_TAG_A) continue;
            char uri[24];
            const char *href=link_ref(d,id,uri);
            if (href && (plain_backlink(d, id) || points_to_source(source, link, source_path, target, href)))
                append_hidden(&v, id);
        }
        remaining = w.left;
        if (base == v.last) break;
    }
    return v;
}

// 旧数字标记仅允许段首锚，不把段中回跳点或题头当注释。/ Accept a legacy numeric marker at a paragraph start only, never a mid-body backlink or heading.
static bool visible_note_start(const re_note_destination_t *to,uint32_t root) {
    const re_node_t *block=re_dom_node(to->dom,root);
    if (block->tag!=RE_TAG_P || (block->flags&(RE_NODE_HIDDEN|RE_NODE_CONTINUED))) return false;
    walk_t w={.dom=to->dom,.root=root,.next=root,.left=MAX_INSPECT};
    for (uint32_t n;(n=walk(&w));) {
        if (n==to->node) return !(re_dom_node(to->dom,n)->flags&RE_NODE_HIDDEN);
        const char *s=re_dom_text(to->dom,n);
        if (s) for (size_t i=0;i<re_dom_node(to->dom,n)->text_len;++i)
            if (!space((unsigned char)s[i])) return false;
    }
    return false;
}

// 缓存只能提名。复核回链本身及最近的正文块，不能借邻段文字、同一列表的其他链接通过。
// A cache entry only nominates a candidate. Require this backlink and its own block, not a neighboring paragraph or link.
static uint32_t reverse_icon_root(const re_dom_t *source,uint32_t link,const char *path,const re_note_destination_t *to) {
    const re_dom_t *d=to->dom;
    const re_node_t *a=re_dom_node(d,to->node);
    char uri[24],label[RE_MOBI_NOTE_PREFIX+1];
    if (a->tag!=RE_TAG_A || (!(a->flags&RE_NODE_PALM_POSITION) &&
        (!re_dom_attr(d,to->node,"filepos") || re_dom_attr(d,to->node,"href"))) ||
        !points_to_source(source,link,path,to,link_ref(d,to->node,uri))) return 0;
    size_t len=label_text(d,to->node,label,sizeof(label),true);
    if (len>=sizeof(label) || !re_legacy_mobi_note_marker(label,len,false)) return 0;
    uint32_t root=0;
    for (uint32_t id=to->node;id;id=re_dom_node(d,id)->parent) {
        const re_node_t *n=re_dom_node(d,id);
        if ((n->flags&RE_NODE_HIDDEN) || n->tag==RE_TAG_NAV || n->tag==RE_TAG_FIGURE || heading(n->tag)) return 0;
        if (!root && flow_container(n->tag)) root=id;
    }
    if (!root || !re_legacy_mobi_note_block(re_dom_name(d,root)) ||
        (re_dom_node(d,root)->flags&(RE_NODE_CONTINUED|RE_NODE_TAIL_OPEN))) return 0;
    walk_t w={.dom=d,.root=root,.next=root,.left=MAX_INSPECT};
    bool found=false,body=false;
    for (uint32_t id;(id=walk(&w));) {
        const re_node_t *n=re_dom_node(d,id);
        if (id==to->node) { found=true; w.next=after_branch(&w,id); continue; }
        if (id!=root && (flow_container(n->tag) || heading(n->tag) || n->tag==RE_TAG_A || n->tag==RE_TAG_IMG ||
                         (n->flags&RE_NODE_HIDDEN))) return 0;
        if (!body && n->tag==RE_TAG_TEXT && re_legacy_mobi_note_content(re_dom_text(d,id),n->text_len,false)) {
            if (!found) return 0;
            body=true;
        }
    }
    return body && !w.next?root:0;
}

esp_err_t re_footnote_resolve(const re_dom_t *source, uint16_t fragment, const char *source_path,
                              uint32_t hit, re_note_load_fn load, void *ctx, re_note_result_t *out) {
    if (!source || !out || !re_dom_node(source, hit)) return ESP_ERR_INVALID_ARG;
    re_note_result_t r = {0};
    uint32_t link = hit;
    while (link && re_dom_node(source, link)->tag != RE_TAG_A) link = re_dom_node(source, link)->parent;
    char uri[24];
    const char *href=link_ref(source,link,uri);
    if (!link || !href || !*href) { *out = r; return ESP_OK; }
    if (external(href)) { r.kind = RE_LINK_EXTERNAL; *out = r; return ESP_OK; }
    const char *hash = strchr(href, '#');
    char anchor[RE_NOTE_ID_BYTES];
    bool id_ok=re_footnote_anchor(href,anchor);
    uint32_t parent = re_dom_node(source, link)->parent;
    bool semantic = ref_semantics(source, link) || (parent && ref_semantics(source, parent));
    bool shape = shaped(source, link, parent);
    re_note_destination_t to = {.dom = source, .path = source_path, .fragment = fragment};
    if (*href == '#' && id_ok) to.node = re_dom_find_id(source, anchor, strlen(anchor));
    if (!to.node && load) {
        to = (re_note_destination_t){0};
        esp_err_t err = load(ctx, fragment, href, &to);
        if (err == ESP_ERR_NOT_FOUND || err == ESP_ERR_NOT_SUPPORTED) { *out = r; return ESP_OK; }
        if (err != ESP_OK) return err;
        if (!to.node && id_ok) to.node = re_dom_find_id(to.dom, anchor, strlen(anchor));
        if (!to.node && !hash) {
            to.node = re_dom_body(to.dom);
            if (!to.node && re_dom_count(to.dom) > 1) to.node = 1;
        }
    }
    if (re_dom_node(source,link)->flags&RE_NODE_PALM_POSITION) to.legacy_marker=true;
    if (!to.node || !re_dom_node(to.dom,to.node) ||
        (!to.resource_only && !re_xpointer_make(to.dom,to.fragment,to.node,0,&r.landing))) {
        *out = r; return ESP_OK;
    }
    // 脚注仍可展示，但深路径缺失的元素不能改用文字提示猜测跳转。 / A rich note can still open; a missing deep element cannot use an approximate text jump.
    r.has_landing=!to.resource_only && r.landing.flags!=RE_XP_HINT_ONLY;
    if (to.reverse_icon) {
        const uint32_t block=reverse_icon_root(source,link,source_path,&to);
        if (!block) { *out=(re_note_result_t){0}; return ESP_OK; }
        r.kind=RE_LINK_NOTE; r.tier=RE_NOTE_TARGET;
        r.view=make_view(source,link,source_path,&to,block,to.node);
        *out=r;
        return ESP_OK;
    }
    uint32_t root = 0, semantic_target = 0, list_item = 0, aside = 0;
    bool heading_target = heading(re_dom_node(to.dom, to.node)->tag);
    for (uint32_t id = to.node; id; id = re_dom_node(to.dom, id)->parent) {
        const re_node_t *n = re_dom_node(to.dom, id);
        if (n->tag == RE_TAG_BODY || n->tag == RE_TAG_HTML) break;
        if (!root && flow_container(n->tag)) root = id;
        if (target_semantics(to.dom,id)) { semantic_target = id; break; }
        if (!list_item && (n->tag == RE_TAG_LI || n->tag == RE_TAG_DD)) list_item = id;
        if (!aside && n->tag == RE_TAG_ASIDE) aside = id;
    }
    if (!root) root = to.node;
    if (semantic_target) root = semantic_target;
    else if (list_item) root = list_item;
    else if (aside) root = aside;
    else if (root == to.node && re_dom_node(to.dom, root)->tag == RE_TAG_A && !re_dom_node(to.dom, root)->first_child) {
        uint32_t next = adjacent_content(to.dom, root);
        if (next && !re_dom_attr(to.dom, next, "id")) root = next;
    }
    // 兼容数字热区不能打开无脚注语义的隐藏目标；语义脚注仍可从正文显式唤起。
    // A legacy numeric hit cannot reveal an arbitrary hidden target; semantic notes can still open on request.
    if (to.legacy_marker && !semantic && !semantic_target &&
        ((re_dom_node(to.dom,to.node)->flags|re_dom_node(to.dom,root)->flags)&RE_NODE_HIDDEN)) {
        *out=(re_note_result_t){0};
        return ESP_OK;
    }
    bool note_path = id_ok && note_filename(to.path);
    bool backed = root != 0 && target_backlinks(source, link, source_path, &to, root);
    bool confirmed = semantic_target || list_item || aside || backed || note_path ||
        (shape && (short_trailing_note(to.dom,root) || (to.legacy_marker && visible_note_start(&to,root))));
    // 非书脊目标不能跳转。保留旧数字注释预览，不再为此依赖旧热区表或重读同一资源。
    // A non-spine target cannot jump. Keep numeric previews without the old hit table or a second resource read.
    if (!semantic && !confirmed && to.resource_only && shape && visible_note_start(&to,root)) {
        char text[24];
        const size_t n=label_text(source,link,text,sizeof(text),false);
        r.preview_marker=n<sizeof(text) && re_footnote_numeric_label(text,n);
    }
    // 角标或数字形态只能提出候选，不能把指向题头/正文的普通交叉引用变成脚注。
    // A short label only nominates a candidate; it is not enough to turn an ordinary chapter jump into a note.
    if (semantic || r.preview_marker || (confirmed && (!heading_target || semantic_target || backed))) {
        r.kind = RE_LINK_NOTE;
        r.tier = semantic ? RE_NOTE_SEMANTIC : shape ? RE_NOTE_SHAPE : RE_NOTE_TARGET;
        r.view = make_view(source, link, source_path, &to, root, to.node);
    } else if (r.has_landing) r.kind=RE_LINK_JUMP;
    *out = r;
    return ESP_OK;
}
bool re_footnote_excluded(const re_note_view_t *view, uint32_t node) {
    if (!view || !re_dom_node(view->dom, node)) return false;
    for (uint32_t id = node; id; id = re_dom_node(view->dom, id)->parent) {
        for (unsigned i = 0; i < view->hide_count; ++i) if (view->hide[i] == id) return true;
    }
    return false;
}
