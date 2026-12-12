/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：XPointer 的结构路径、文本提示与序列化边界。
 * English: XPointer structural paths, text hints and serialization bounds.
 */
#include "re_xpointer.h"
#include "re_xpointer_wire_internal.h"
#include <stdio.h>
#include <string.h>

static bool write_index(re_xpointer_t *xp, uint32_t index) {
    do {
        if (xp->path_len >= RE_XP_PATH_MAX_BYTES) return false;
        uint8_t b = (uint8_t)(index & 127u);
        index >>= 7u;
        xp->path[xp->path_len++] = (uint8_t)(b | (index ? 128u : 0u));
    } while (index);
    return true;
}
static bool boundary(const re_dom_t *dom, uint32_t id, uint32_t off) {
    const re_node_t *n = re_dom_node(dom, id);
    if (!n) return false;
    if (n->tag != RE_TAG_TEXT) return off == 0;
    return off==n->text_len || (off<n->text_len && ((uint8_t)re_dom_text(dom,id)[off]&0xc0u)!=0x80u);
}
static uint32_t align_offset(const re_dom_t *dom, uint32_t id, uint32_t off) {
    const re_node_t *n = re_dom_node(dom, id);
    if (off > n->text_len) off = n->text_len;
    while (off && !boundary(dom, id, off)) --off;
    return off;
}
static uint32_t element_hint(const re_dom_t *dom, uint32_t id) {
    uint32_t next = re_dom_next_text(dom, id);
    if (next) return re_dom_text_offset(dom, next);
    return re_dom_text_bytes(dom) ? re_dom_text_bytes(dom) : RE_DOM_NO_OFFSET;
}
static bool make_hint(re_xpointer_t *xp) {
    if (xp->text_off_hint == RE_DOM_NO_OFFSET) return false;
    xp->flags = RE_XP_HINT_ONLY;
    xp->offset = xp->path_len = 0;
    memset(xp->path, 0, sizeof(xp->path));
    return true;
}
bool re_xpointer_make(const re_dom_t *dom, uint16_t fragment, uint32_t id, uint32_t off, re_xpointer_t *out) {
    if (!out || !boundary(dom, id, off)) return false;
    const re_node_t *target = re_dom_node(dom, id);
    uint32_t hint = target->tag == RE_TAG_TEXT ? re_dom_text_offset(dom, id) : element_hint(dom, id);
    if (hint != RE_DOM_NO_OFFSET) hint += off;
    re_xpointer_t xp = {.fragment = fragment, .offset = off, .text_off_hint = hint,
                        .flags = target->tag == RE_TAG_TEXT ? 0u : RE_XP_ELEMENT};
    uint32_t body = re_dom_body(dom), steps[RE_DOM_MAX_DEPTH];
    unsigned depth = 0;
    while (id != body && id && depth < RE_DOM_MAX_DEPTH) {
        steps[depth++] = re_dom_ordinal(dom, id);
        id = re_dom_node(dom, id)->parent;
    }
    if (id != body) {
        if (!make_hint(&xp)) return false;
    } else while (depth) {
        if (!write_index(&xp, steps[--depth])) {
            if (!make_hint(&xp)) return false;
            break;
        }
    }
    *out = xp;
    return true;
}
bool re_xpointer_from_text(const re_dom_t *dom, uint16_t fragment, uint32_t logical, re_xpointer_t *out) {
    uint32_t off, id = re_dom_text_seek(dom, logical, &off);
    return id && re_xpointer_make(dom, fragment, id, align_offset(dom, id, off), out);
}
static uint32_t child(const re_dom_t *dom, uint32_t id, uint32_t ord) {
    for (uint32_t at = re_dom_node(dom, id)->first_child; at; at = re_dom_node(dom, at)->next_sibling) {
        uint32_t index = re_dom_ordinal(dom, at);
        if (index == ord) return at;
        if (index > ord) break;
    }
    return 0;
}
static bool below(const re_dom_t *dom, uint32_t id, uint32_t ancestor) {
    for (; id && id != ancestor; id = re_dom_node(dom, id)->parent) {}
    return id == ancestor;
}
static re_xp_target_t by_hint(const re_dom_t *dom, uint32_t logical) {
    re_xp_target_t found = {0};
    if (logical != RE_DOM_NO_OFFSET && (!re_dom_is_slice(dom) ||
        (logical >= re_dom_text_start(dom) && logical <= re_dom_text_bytes(dom)))) found.node = re_dom_text_seek(dom, logical, &found.offset);
    if (found.node) { found.offset = align_offset(dom, found.node, found.offset); found.match = RE_XP_HINT; }
    return found;
}
re_xp_target_t re_xpointer_resolve(const re_dom_t *dom, uint16_t fragment, const re_xpointer_t *xp) {
    // 只有已验证的兼容桥知道该命名空间对应哪个 DOM。/ Only the verified bridge knows which DOM owns this namespace.
    if (!re_dom_count(dom) || !re_xpointer_valid(xp) || (xp->flags & RE_XP_HYBRID_KF8) ||
        fragment != xp->fragment) return (re_xp_target_t){0};
    if (xp->flags == RE_XP_HINT_ONLY) return by_hint(dom, xp->text_off_hint);
    uint32_t body = re_dom_body(dom), id = body;
    bool complete = true;
    for (size_t at = 0; at < xp->path_len;) {
        uint32_t index;
        if (!re_xp_read_index(xp->path, xp->path_len, &at, &index)) return (re_xp_target_t){0};
        uint32_t next = child(dom, id, index);
        if (!next) { complete = false; break; }
        id = next;
    }
    const re_node_t *n = re_dom_node(dom, id);
    if (complete && ((n->tag != RE_TAG_TEXT) == (xp->flags == RE_XP_ELEMENT))) {
        uint32_t off = n->tag == RE_TAG_TEXT ? align_offset(dom, id, xp->offset) : 0;
        return (re_xp_target_t){.node = id, .offset = off, .match = off == xp->offset ? RE_XP_EXACT : RE_XP_NEARBY};
    }
    re_xp_target_t hint = by_hint(dom, xp->text_off_hint);
    if (hint.match != RE_XP_MISSING) return hint;
    if (id && id != body && n->tag != RE_TAG_TEXT && (xp->flags & RE_XP_ELEMENT))
        return (re_xp_target_t){.node = id, .match = RE_XP_NEARBY};
    uint32_t next = id != body ? re_dom_next_text(dom, id) : 0;
    if (next && below(dom, next, id)) return (re_xp_target_t){.node = next, .match = RE_XP_NEARBY};
    return (re_xp_target_t){0};
}
/* ---- 可读路径 / Readable paths ---- */
static const char *type_name(const re_dom_t *dom, uint32_t id) {
    return re_dom_node(dom, id)->tag == RE_TAG_TEXT ? "text()" : re_dom_name(dom, id);
}
static uint32_t typed_ordinal(const re_dom_t *dom, uint32_t id, const char *name) {
    uint32_t i = 1;
    for (uint32_t at = re_dom_node(dom, id)->prev_sibling; at; at = re_dom_node(dom, at)->prev_sibling)
        if (!strcmp(type_name(dom, at), name)) ++i;
    return i;
}
static bool add(char **out, size_t *cap, const char *name, uint32_t n, bool indexed) {
    int i = indexed ? snprintf(*out, *cap, "/%s[%lu]", name, (unsigned long)n) : snprintf(*out, *cap, "/%s", name);
    if (i < 0 || (size_t)i >= *cap) return false;
    *out += i; *cap -= (size_t)i;
    return true;
}
bool re_xpointer_format(const re_dom_t *dom, const re_xpointer_t *xp, char *out, size_t cap) {
    if (!out || !cap) return false;
    char *dst = out;
    if (!re_dom_count(dom) || !re_xpointer_valid(xp) || (xp->flags & RE_XP_HYBRID_KF8) ||
        !add(&dst, &cap, "body", 0, false) ||
        !add(&dst, &cap, "DocFragment", (uint32_t)xp->fragment + 1u, true)) goto fail;
    if (xp->flags == RE_XP_HINT_ONLY) {
        int n = snprintf(dst, cap, "/hint().%lu", (unsigned long)xp->text_off_hint);
        if (n < 0 || (size_t)n >= cap) goto fail;
        return true;
    }
    uint32_t id = re_dom_body(dom);
    for (size_t at = 0; at < xp->path_len;) {
        uint32_t ord;
        if (!re_xp_read_index(xp->path, xp->path_len, &at, &ord) || !(id = child(dom, id, ord))) goto fail;
        bool slice = re_dom_is_slice(dom);
        const char *name = type_name(dom, id);
        uint32_t typed = slice ? ord : typed_ordinal(dom, id, name);
        if (!add(&dst, &cap, slice ? "node()" : name, typed, slice || typed > 1u)) goto fail;
    }
    if (!boundary(dom, id, xp->offset) || ((re_dom_node(dom, id)->tag == RE_TAG_TEXT) == !!(xp->flags & RE_XP_ELEMENT))) goto fail;
    if (!(xp->flags & RE_XP_ELEMENT)) {
        int n = snprintf(dst, cap, ".%lu", (unsigned long)xp->offset);
        if (n < 0 || (size_t)n >= cap) goto fail;
    }
    return true;
fail:
    *out = 0;
    return false;
}
static bool number(const char **p, uint32_t *n) {
    const char *s = *p;
    uint32_t v = 0;
    if (*s < '0' || *s > '9') return false;
    do {
        unsigned digit = (unsigned)(*s++ - '0');
        if (v > (UINT32_MAX - digit) / 10u) return false;
        v = v * 10u + digit;
    } while (*s >= '0' && *s <= '9');
    *p = s; *n = v;
    return true;
}
bool re_xpointer_parse(const re_dom_t *dom, const char *s, re_xpointer_t *out) {
    const char prefix[] = "/body/DocFragment[";
    if (!out || !s || !re_dom_count(dom) || strncmp(s, prefix, sizeof(prefix) - 1u)) return false;
    s += sizeof(prefix) - 1u;
    uint32_t frag;
    if (!number(&s, &frag) || !frag || frag > UINT16_MAX + 1u || *s++ != ']') return false;
    if (!strncmp(s, "/hint().", 8)) {
        uint32_t hint;
        s += 8;
        if (!number(&s, &hint) || *s || hint == RE_DOM_NO_OFFSET) return false;
        *out = (re_xpointer_t){.fragment = (uint16_t)(frag - 1u), .text_off_hint = hint, .flags = RE_XP_HINT_ONLY};
        return true;
    }
    uint32_t id = re_dom_body(dom);
    while (*s == '/') {
        const char *start = ++s;
        if (!strncmp(s, "text()", 6) || !strncmp(s, "node()", 6)) s += 6;
        else while (*s && *s != '/' && *s != '[') ++s;
        size_t len = (size_t)(s - start);
        uint32_t ord = 1;
        if (*s == '[') {
            ++s;
            if (!number(&s, &ord) || !ord || *s++ != ']') return false;
        }
        if (len == 6u && !memcmp(start, "node()", 6u)) {
            id = child(dom, id, ord);
            if (!id) return false;
            continue;
        }
        uint32_t at = re_dom_node(dom, id)->first_child;
        for (; at; at = re_dom_node(dom, at)->next_sibling) {
            const char *name = type_name(dom, at);
            if (strlen(name) == len && !memcmp(name, start, len) && !--ord) break;
        }
        if (!at) return false;
        id = at;
    }
    uint32_t off = 0;
    bool text = re_dom_node(dom, id)->tag == RE_TAG_TEXT;
    if (*s == '.' && text) { ++s; if (!number(&s, &off)) return false; }
    return !*s && re_xpointer_make(dom, (uint16_t)(frag - 1u), id, off, out);
}
