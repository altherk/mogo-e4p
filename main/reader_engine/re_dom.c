/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：用固定页表和只增字符串池实现有界的紧凑 DOM。
 * English: Bounded compact DOM using paged indices and an append-only string pool.
 */
#include "re_dom.h"
#include <string.h>

#define SLOT_BITS 7u
#define SLOTS (1u << SLOT_BITS)
#define NODE_PAGES (RE_DOM_NODE_LIMIT / SLOTS)
#define ATTR_PAGES 1024u
#define STRING_PAGES 512u
#define STRING_BYTES (RE_DOM_STRING_MAX + 1u)

typedef struct {
    re_node_t node;
    uint32_t last_child, source, logical, custom, ordinal, children_seen;
} node_slot_t;
typedef struct { uint32_t next, name, value; } attr_slot_t;
typedef struct { uint32_t node, string; } anchor_t;
struct re_dom {
    re_arena_t *arena;
    node_slot_t **nodes;
    attr_slot_t **attrs;
    char **strings;
    const char *borrowed;
    uint32_t borrowed_len;
    uint32_t count, attrs_used, str_page, str_used, text_bytes, body;
    uint32_t text_start;
    uint32_t *visible_text;
    uint32_t visible_count;
    anchor_t *anchors;
    uint32_t anchor_mask;
    bool sealed, partial;
};

_Static_assert(sizeof(re_node_t) == 28, "compact reader DOM node");
static const char *const tag_names[] = {"", "", "",
#define RE_TAG_NAME(ID, NAME) NAME,
    RE_DOM_TAGS(RE_TAG_NAME)
#undef RE_TAG_NAME
};

re_tag_t re_dom_tag(const char *name, size_t len) {
    if (name && len) for (unsigned i = RE_TAG_OTHER + 1u; i < RE_TAG_COUNT; ++i) {
        if (tag_names[i][0] == name[0] && strlen(tag_names[i]) == len && !memcmp(name, tag_names[i], len)) return (re_tag_t)i;
    }
    return RE_TAG_OTHER;
}

static node_slot_t *slot(const re_dom_t *d, uint32_t id) {
    return d && id < d->count ? &d->nodes[id >> SLOT_BITS][id & (SLOTS - 1u)] : NULL;
}
static attr_slot_t *attr(const re_dom_t *d, uint32_t i) {
    return d && i && i < d->attrs_used ? &d->attrs[i >> SLOT_BITS][i & (SLOTS - 1u)] : NULL;
}
static const char *string(const re_dom_t *d, uint32_t id) {
    return id ? d->strings[id / STRING_BYTES] + id % STRING_BYTES : NULL;
}
static uint32_t store(re_dom_t *d, const char *s, size_t n) {
    if (n > RE_DOM_STRING_MAX) return 0;
    if (n + 1u > STRING_BYTES - d->str_used) {
        if (d->str_page + 1u >= STRING_PAGES) return 0;
        ++d->str_page;
        d->str_used = 0;
    }
    char **page = &d->strings[d->str_page];
    if (!*page && !(*page = re_arena_alloc(d->arena, STRING_BYTES))) return 0;
    uint32_t ref = d->str_page * STRING_BYTES + d->str_used;
    memcpy(*page + d->str_used, s, n);
    (*page)[d->str_used + n] = 0;
    d->str_used += (uint32_t)n + 1u;
    return ref;
}
static node_slot_t *push(re_dom_t *d) {
    if (d->count == NODE_PAGES * SLOTS) return NULL;
    node_slot_t **page = &d->nodes[d->count >> SLOT_BITS];
    if (!*page && !(*page = re_arena_alloc(d->arena, SLOTS * sizeof(**page)))) return NULL;
    node_slot_t *n = &(*page)[d->count++ & (SLOTS - 1u)];
    *n = (node_slot_t){.source = RE_DOM_NO_OFFSET, .logical = RE_DOM_NO_OFFSET};
    return n;
}
re_dom_t *re_dom_create(re_arena_t *arena) {
    re_dom_t *d = re_arena_calloc(arena, 1, sizeof(*d));
    if (!d) return NULL;
    d->arena = arena;
    d->nodes = re_arena_calloc(arena, NODE_PAGES, sizeof(*d->nodes));
    d->attrs = re_arena_calloc(arena, ATTR_PAGES, sizeof(*d->attrs));
    d->strings = re_arena_calloc(arena, STRING_PAGES, sizeof(*d->strings));
    d->str_used = d->attrs_used = 1u;
    if (!d->nodes || !d->attrs || !d->strings || !push(d)) return NULL;
    return d;
}
static node_slot_t *append(re_dom_t *d, node_slot_t *p, uint32_t parent, uint16_t tag, uint16_t flags, uint32_t source) {
    node_slot_t *child = push(d);
    if (!child) return NULL;
    uint32_t id = d->count - 1u;
    if (tag != RE_TAG_TEXT) {
        if (!(flags & RE_NODE_CONTINUED) && !(p->node.flags & RE_NODE_SAW_ELEMENT)) flags |= RE_NODE_FIRST_ELEMENT;
        p->node.flags |= RE_NODE_SAW_ELEMENT;
    }
    child->node = (re_node_t){.parent = parent, .prev_sibling = p->last_child, .tag = tag,
                               .flags = (uint16_t)(flags | (p->node.flags & RE_NODE_HIDDEN))};
    child->source = source;
    child->ordinal = ++p->children_seen;
    if (p->last_child) slot(d, p->last_child)->node.next_sibling = id;
    else p->node.first_child = id;
    p->last_child = id;
    return child;
}
esp_err_t re_dom_add_element(re_dom_t *d, uint32_t parent, re_tag_t tag, const char *name,
                             size_t len, uint16_t flags, uint32_t source, uint32_t *out) {
    node_slot_t *p = slot(d, parent);
    if (!p || d->sealed || !out || tag < RE_TAG_OTHER || tag >= RE_TAG_COUNT || p->node.tag == RE_TAG_TEXT)
        return ESP_ERR_INVALID_ARG;
    uint32_t custom = 0;
    if (tag == RE_TAG_OTHER) {
        if (!name || !len || len > RE_DOM_STRING_MAX) return ESP_ERR_INVALID_ARG;
        if (!(custom = store(d, name, len))) return ESP_ERR_NO_MEM;
    }
    node_slot_t *n = append(d, p, parent, tag, flags, source);
    if (!n) return ESP_ERR_NO_MEM;
    n->custom = custom;
    *out = d->count - 1u;
    if (tag == RE_TAG_BODY && !d->body) d->body = *out;
    return ESP_OK;
}
static esp_err_t add_text_ref(re_dom_t *d,node_slot_t *p,uint32_t parent,uint32_t ref,uint32_t len,
                              uint32_t source,uint16_t flags,uint32_t *out) {
    node_slot_t *n=append(d,p,parent,RE_TAG_TEXT,flags,source);
    if (!n) return ESP_ERR_NO_MEM;
    n->node.text_off=ref;
    n->node.text_len=len;
    if (!(n->node.flags&RE_NODE_HIDDEN)) {
        n->logical=d->text_bytes;
        d->text_bytes+=len;
        ++d->visible_count;
    }
    if (out) *out=d->count-1u;
    return ESP_OK;
}
esp_err_t re_dom_add_text(re_dom_t *d,uint32_t parent,const char *text,size_t len,
                          uint32_t source,uint32_t *out) {
    node_slot_t *p=slot(d,parent);
    if (!p || d->sealed || !text || !len || len>RE_DOM_STRING_MAX || p->node.tag==RE_TAG_TEXT) return ESP_ERR_INVALID_ARG;
    uint32_t ref=store(d,text,len);
    return ref?add_text_ref(d,p,parent,ref,(uint32_t)len,source,0,out):ESP_ERR_NO_MEM;
}
esp_err_t re_dom_bind_text(re_dom_t *d,const char *bytes,size_t len) {
    if (!d || d->sealed || d->borrowed || !bytes || !len || len>=RE_DOM_NO_OFFSET) return ESP_ERR_INVALID_ARG;
    d->borrowed=bytes;d->borrowed_len=(uint32_t)len;
    return ESP_OK;
}
esp_err_t re_dom_add_text_span(re_dom_t *d,uint32_t parent,uint32_t at,size_t len,uint32_t *out) {
    node_slot_t *p=slot(d,parent);
    if (!p || d->sealed || p->node.tag==RE_TAG_TEXT || !len || at>=d->borrowed_len ||
        len>d->borrowed_len-at || len>=RE_DOM_NO_OFFSET-d->text_bytes) return ESP_ERR_INVALID_ARG;
    const uint32_t end=at+(uint32_t)len;
    if (((uint8_t)d->borrowed[at]&0xc0u)==0x80u ||
        (end<d->borrowed_len && ((uint8_t)d->borrowed[end]&0xc0u)==0x80u)) return ESP_ERR_INVALID_ARG;
    return add_text_ref(d,p,parent,at,(uint32_t)len,at,RE_NODE_BORROWED_TEXT,out);
}
esp_err_t re_dom_add_flags(re_dom_t *d, uint32_t id, uint16_t flags) {
    node_slot_t *n = slot(d, id);
    if (!n || !id || d->sealed || n->node.first_child || n->node.tag == RE_TAG_TEXT) return ESP_ERR_INVALID_ARG;
    n->node.flags |= flags;
    return ESP_OK;
}
esp_err_t re_dom_mark_flow_text(re_dom_t *d,uint32_t id) {
    node_slot_t *n=slot(d,id);
    if (!n || d->sealed || n->node.tag!=RE_TAG_TEXT || (n->node.flags&RE_NODE_HIDDEN)) return ESP_ERR_INVALID_ARG;
    n->node.flags|=RE_NODE_FLOW_MARK;
    return ESP_OK;
}
esp_err_t re_dom_set_attr(re_dom_t *d, uint32_t id, const char *name, size_t len,
                          const char *value, size_t n) {
    node_slot_t *s = slot(d, id);
    if (!s || !id || d->sealed || s->node.tag == RE_TAG_TEXT || !name || !len || !value ||
        len > RE_DOM_STRING_MAX || n > RE_DOM_STRING_MAX) return ESP_ERR_INVALID_ARG;
    uint32_t *link = &s->node.text_off;
    for (attr_slot_t *a; (a = attr(d, *link)); link = &a->next) {
        const char *key = string(d, a->name);
        if (strlen(key) == len && !memcmp(key, name, len)) return ESP_OK;
    }
    if (d->attrs_used >= ATTR_PAGES * SLOTS) return ESP_ERR_NO_MEM;
    uint32_t key = store(d, name, len), val = key ? store(d, value, n) : 0;
    if (!val) return ESP_ERR_NO_MEM;
    attr_slot_t **page = &d->attrs[d->attrs_used >> SLOT_BITS];
    if (!*page && !(*page = re_arena_alloc(d->arena, SLOTS * sizeof(**page)))) return ESP_ERR_NO_MEM;
    (*page)[d->attrs_used & (SLOTS - 1u)] = (attr_slot_t){.name = key, .value = val};
    *link = d->attrs_used++;
    ++s->node.text_len;
    if (n && ((len == 2 && !memcmp(name, "id", 2)) ||
              (s->node.tag == RE_TAG_A && len == 4 && !memcmp(name, "name", 4)))) s->node.flags |= RE_NODE_HAS_ID;
    return ESP_OK;
}
static uint32_t anchor_hash(const char *s, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ (uint8_t)s[i]) * 16777619u;
    return h;
}
static bool is_anchor(const re_dom_t *d, const re_node_t *n, const attr_slot_t *a) {
    const char *k = string(d, a->name);
    return string(d, a->value)[0] && (!strcmp(k, "id") || (n->tag == RE_TAG_A && !strcmp(k, "name")));
}
esp_err_t re_dom_seal(re_dom_t *d) {
    if (!d) return ESP_ERR_INVALID_ARG;
    if (d->sealed) return ESP_OK;
    size_t count = 0;
    for (uint32_t i = 1; i < d->count; ++i) if (slot(d, i)->node.flags & RE_NODE_HAS_ID) count += 2;
    if (count) {
        uint32_t cap = 4;
        while (cap < count + count / 2u) cap *= 2u;
        d->anchors = re_arena_calloc(d->arena, cap, sizeof(*d->anchors));
        if (!d->anchors) return ESP_ERR_NO_MEM;
        d->anchor_mask = cap - 1u;
        for (uint32_t i = 1; i < d->count; ++i) {
            const re_node_t *n = &slot(d, i)->node;
            if (!(n->flags & RE_NODE_HAS_ID)) continue;
            for (attr_slot_t *a = attr(d, n->text_off); a; a = attr(d, a->next)) {
                if (!is_anchor(d, n, a)) continue;
                const char *value = string(d, a->value);
                uint32_t pos = anchor_hash(value, strlen(value)) & d->anchor_mask;
                while (d->anchors[pos].node && strcmp(string(d, d->anchors[pos].string), value)) pos = (pos + 1u) & d->anchor_mask;
                if (!d->anchors[pos].node) d->anchors[pos] = (anchor_t){.node = i, .string = a->value};
            }
        }
    }
    if (d->visible_count) {
        d->visible_text = re_arena_alloc(d->arena, d->visible_count * sizeof(*d->visible_text));
        if (!d->visible_text) return ESP_ERR_NO_MEM;
        size_t j = 0;
        for (uint32_t i = 1; i < d->count; ++i) if (slot(d, i)->logical != RE_DOM_NO_OFFSET) d->visible_text[j++] = i;
    }
    d->arena = NULL;
    d->sealed = true;
    return ESP_OK;
}

uint32_t re_dom_count(const re_dom_t *d) { return d ? d->count : 0; }
const re_node_t *re_dom_node(const re_dom_t *d, uint32_t id) {
    node_slot_t *n = slot(d, id);
    return n ? &n->node : NULL;
}
uint32_t re_dom_body(const re_dom_t *d) { return d ? d->body : 0; }
bool re_dom_window_valid(const re_dom_t *d,re_dom_window_t w) {
    if (!w.first) return !w.next;
    if (!d || !d->sealed || !d->body || d->partial) return false;
    const re_node_t *first=re_dom_node(d,w.first),*next=re_dom_node(d,w.next);
    if (!first || first->parent!=d->body || (w.next && (w.next<=w.first || !next || next->parent!=d->body))) return false;
    // 区间依赖解析器的先序编号；非先序手工建树不能使用窗口。/ Numeric windows require preorder IDs, not arbitrary manual insertion order.
    uint32_t id=re_dom_node(d,0)->first_child;
    for (uint32_t expect=1;id && expect<d->count;++expect) {
        if (id!=expect) return false;
        const re_node_t *n=re_dom_node(d,id);
        if (n->first_child) { id=n->first_child; continue; }
        while (!n->next_sibling && n->parent) n=re_dom_node(d,n->parent);
        id=n->next_sibling;
        if (!id) return expect+1==d->count;
    }
    return false;
}
const char *re_dom_name(const re_dom_t *d, uint32_t id) {
    node_slot_t *n = slot(d, id);
    return n ? (n->custom ? string(d, n->custom) : tag_names[n->node.tag]) : NULL;
}
const char *re_dom_text(const re_dom_t *d, uint32_t id) {
    const re_node_t *n = re_dom_node(d, id);
    if (!n || n->tag!=RE_TAG_TEXT) return NULL;
    return n->flags&RE_NODE_BORROWED_TEXT?d->borrowed+n->text_off:string(d,n->text_off);
}
const char *re_dom_attr(const re_dom_t *d, uint32_t id, const char *name) {
    const re_node_t *n = re_dom_node(d, id);
    if (!n || n->tag == RE_TAG_TEXT || !name) return NULL;
    for (attr_slot_t *a = attr(d, n->text_off); a; a = attr(d, a->next))
        if (!strcmp(string(d, a->name), name)) return string(d, a->value);
    return NULL;
}
bool re_dom_attr_next(const re_dom_t *d, uint32_t *cursor, re_dom_attr_t *out) {
    if (!cursor || !out) return false;
    const attr_slot_t *a = attr(d, *cursor);
    if (!a) return false;
    *out = (re_dom_attr_t){.name = string(d, a->name), .value = string(d, a->value)};
    *cursor = a->next;
    return true;
}
uint32_t re_dom_find_id(const re_dom_t *d, const char *s, size_t len) {
    if (!d || !d->anchors || !s || !len) return 0;
    uint32_t pos = anchor_hash(s, len) & d->anchor_mask;
    for (anchor_t a; (a = d->anchors[pos]).node; pos = (pos + 1u) & d->anchor_mask) {
        const char *key = string(d, a.string);
        if (strlen(key) == len && !memcmp(key, s, len)) return a.node;
    }
    return 0;
}
uint32_t re_dom_source(const re_dom_t *d, uint32_t id) { node_slot_t *n = slot(d, id); return n ? n->source : RE_DOM_NO_OFFSET; }
uint32_t re_dom_find_source_element(const re_dom_t *d,uint32_t offset) {
    if (offset==RE_DOM_NO_OFFSET) return 0;
    for (uint32_t i=1;i<re_dom_count(d);++i) {
        const re_node_t *n=re_dom_node(d,i);
        if (n->tag!=RE_TAG_TEXT && !(n->flags&RE_NODE_CONTINUED) && re_dom_source(d,i)==offset) return i;
    }
    return 0;
}
uint32_t re_dom_text_offset(const re_dom_t *d, uint32_t id) { node_slot_t *n = slot(d, id); return n ? n->logical : RE_DOM_NO_OFFSET; }
uint32_t re_dom_text_bytes(const re_dom_t *d) { return d ? d->text_bytes : 0; }

uint32_t re_dom_text_seek(const re_dom_t *d, uint32_t logical, uint32_t *offset) {
    if (offset) *offset = 0;
    if (!d || !d->sealed || !d->visible_count) return 0;
    if (logical < d->text_start) logical = d->text_start;
    if (logical >= d->text_bytes) {
        uint32_t id = d->visible_text[d->visible_count - 1u];
        if (offset) *offset = slot(d, id)->node.text_len;
        return id;
    }
    uint32_t lo = 0, hi = d->visible_count;
    while (lo + 1u < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (slot(d, d->visible_text[mid])->logical <= logical) lo = mid;
        else hi = mid;
    }
    uint32_t id = d->visible_text[lo];
    if (offset) *offset = logical - slot(d, id)->logical;
    return id;
}
uint32_t re_dom_next_text(const re_dom_t *d, uint32_t from) {
    if (!d || !d->sealed) return 0;
    uint32_t lo = 0, hi = d->visible_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        if (d->visible_text[mid] < from) lo = mid + 1u;
        else hi = mid;
    }
    return lo < d->visible_count ? d->visible_text[lo] : 0;
}

uint32_t re_dom_ordinal(const re_dom_t *d, uint32_t id) { node_slot_t *n = slot(d, id); return n ? n->ordinal : 0; }
uint32_t re_dom_children_seen(const re_dom_t *d, uint32_t id) { node_slot_t *n = slot(d, id); return n ? n->children_seen : 0; }
bool re_dom_set_children_seen(re_dom_t *d, uint32_t id, uint32_t count, bool saw_element) {
    node_slot_t *n = slot(d, id);
    if (!n || d->sealed || n->node.tag == RE_TAG_TEXT || count < n->children_seen || count >= UINT32_MAX / 2u) return false;
    n->children_seen = count;
    if (saw_element) n->node.flags |= RE_NODE_SAW_ELEMENT;
    return true;
}
bool re_dom_mark_open_tail(re_dom_t *d, uint32_t id) {
    node_slot_t *n = slot(d, id);
    if (!n || d->sealed || !d->partial || n->node.tag == RE_TAG_TEXT) return false;
    n->node.flags |= RE_NODE_TAIL_OPEN;
    return true;
}
bool re_dom_set_slice(re_dom_t *d, uint32_t start) {
    if (!d || d->sealed || d->count != 1u || start == RE_DOM_NO_OFFSET) return false;
    d->text_bytes = d->text_start = start;
    d->partial = true;
    return true;
}
bool re_dom_is_slice(const re_dom_t *d) { return d && d->partial; }
uint32_t re_dom_text_start(const re_dom_t *d) { return d ? d->text_start : 0; }

bool re_dom_image(const re_dom_t *d, uint32_t id, re_dom_image_t *out) {
    const re_node_t *n = re_dom_node(d, id);
    if (!out || !n || (n->tag != RE_TAG_IMG && n->tag != RE_TAG_IMAGE)) return false;
    re_dom_image_t image = {
        .src = re_dom_attr(d, id, n->tag == RE_TAG_IMG ? "src" : "href"),
        .width = re_dom_attr(d, id, "width"), .height = re_dom_attr(d, id, "height"),
    };
    if (n->tag == RE_TAG_IMAGE) {
        if (!image.src || !*image.src) image.src = re_dom_attr(d, id, "xlink:href");
        for (uint32_t parent = n->parent; parent; parent = re_dom_node(d, parent)->parent) {
            if (re_dom_node(d, parent)->tag != RE_TAG_SVG) continue;
            image.view_box = re_dom_attr(d, parent, "viewbox");
            if (!image.width) image.width = re_dom_attr(d, parent, "width");
            if (!image.height) image.height = re_dom_attr(d, parent, "height");
            break;
        }
    }
    if (!image.src || !*image.src) return false;
    *out = image;
    return true;
}
