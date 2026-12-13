/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：按页存储可重放指令与触控热区；不执行字体或图像 I/O。
 * English: Store replayable commands and touch targets per page; performs no font or image I/O.
 */
#include "re_paint.h"
#include <limits.h>
#include <string.h>

#define CMD_CHUNK 48u
#define HIT_CHUNK 24u
struct re_paint_cmd_block {
    re_paint_cmd_block_t *next;
    uint32_t used;
    re_paint_cmd_t cmd[];
};
typedef struct { re_rect_t visual; uint32_t node; bool icon; } hit_t;
typedef struct hit_block { struct hit_block *next; uint32_t used; hit_t hit[]; } hit_block_t;
struct re_page {
    re_arena_t *arena;
    const re_dom_t *dom;
    const re_css_styles_t *styles;
    re_paint_cmd_block_t *first, *last;
    hit_block_t *hits, *hits_last;
    uint32_t commands, hit_count, start_node, start_offset;
    uint16_t fragment, width, height;
};
_Static_assert(sizeof(re_paint_cmd_t) == 28, "bounded page command record");
static int max(int a, int b) { return a > b ? a : b; }
static int min(int a, int b) { return a < b ? a : b; }
re_page_t *re_page_create(re_arena_t *a, const re_dom_t *d, const re_css_styles_t *s,
                           uint16_t frag, uint16_t width, uint16_t height) {
    if (!a || !d || !width || !height || width > RE_PAINT_EDGE_MAX || height > RE_PAINT_EDGE_MAX) return NULL;
    re_page_t *p = re_arena_calloc(a, 1, sizeof(*p));
    if (p) *p = (re_page_t){.arena = a, .dom = d, .styles = s, .fragment = frag, .width = width, .height = height};
    return p;
}
static bool starts(unsigned kind) {
    return kind == RE_PAINT_TEXT_RUN || kind == RE_PAINT_INLINE_IMG || kind == RE_PAINT_BLOCK_IMG;
}
esp_err_t re_page_append_placeholder(re_page_t *p, const re_paint_cmd_t *c, re_rect_t **box) {
    if (!p || !p->arena || !c || c->kind > RE_PAINT_READING_GUIDE || c->gray > 15 || c->box.w < 0 || c->box.h < 0)
        return ESP_ERR_INVALID_ARG;
    if (c->kind==RE_PAINT_READING_GUIDE && (c->offset>c->length || c->length>RE_PAINT_EDGE_MAX)) return ESP_ERR_INVALID_ARG;
    const re_node_t *n = re_dom_node(p->dom, c->node);
    if (!n || (starts(c->kind) && !c->node)) return ESP_ERR_INVALID_ARG;
    if (c->kind == RE_PAINT_TEXT_RUN || c->kind == RE_PAINT_RUBY) {
        if (n->tag != RE_TAG_TEXT || c->offset > n->text_len || c->length > n->text_len - c->offset) return ESP_ERR_INVALID_ARG;
        const char *text = re_dom_text(p->dom, c->node);
        const uint32_t end=c->offset+c->length;
        if ((c->offset<n->text_len && ((uint8_t)text[c->offset]&0xc0u)==0x80u) ||
            (end<n->text_len && ((uint8_t)text[end]&0xc0u)==0x80u)) return ESP_ERR_INVALID_ARG;
    }
    if (p->commands == RE_PAINT_COMMAND_LIMIT) return ESP_ERR_INVALID_SIZE;
    if (!p->last || p->last->used == CMD_CHUNK) {
        re_paint_cmd_block_t *b = re_arena_alloc(p->arena, offsetof(re_paint_cmd_block_t,cmd)+CMD_CHUNK*sizeof(b->cmd[0]));
        if (!b) return ESP_ERR_NO_MEM;
        b->next = NULL; b->used = 0;
        if (p->last) p->last->next = b;
        else p->first = b;
        p->last = b;
    }
    re_paint_cmd_t *record = &p->last->cmd[p->last->used++];
    *record = *c;
    if (box) *box = &record->box;
    ++p->commands;
    if (!p->start_node && (starts(c->kind) || (c->kind==RE_PAINT_LIST_MARKER && (c->flags&RE_PAINT_NOTE_FALLBACK)))) { p->start_node = c->node; p->start_offset = c->offset; }
    return ESP_OK;
}
esp_err_t re_page_append(re_page_t *p, const re_paint_cmd_t *c) { return re_page_append_placeholder(p, c, NULL); }
static re_rect_t clipped(const re_page_t *p, re_rect_t a) {
    int l = max(0, a.x), t = max(0, a.y), r = min(p->width, a.x + a.w), b = min(p->height, a.y + a.h);
    return r <= l || b <= t ? (re_rect_t){0} : (re_rect_t){(int16_t)l, (int16_t)t, (int16_t)(r-l), (int16_t)(b-t)};
}
esp_err_t re_page_add_hit(re_page_t *p, uint32_t link, re_rect_t box, bool icon) {
    if (!p || !p->arena) return ESP_ERR_INVALID_ARG;
    const re_node_t *n = re_dom_node(p->dom, link);
    if (!n || n->tag != RE_TAG_A || (!re_dom_attr(p->dom,link,"href") && !re_dom_attr(p->dom,link,"filepos"))) return ESP_ERR_INVALID_ARG;
    box = clipped(p, box);
    if (!box.w || !box.h) return ESP_OK;
    if (p->hits_last && p->hits_last->used) {
        hit_t *last = &p->hits_last->hit[p->hits_last->used - 1u];
        if (last->node == link && last->visual.y == box.y && last->visual.h == box.h &&
            box.x >= last->visual.x && box.x <= last->visual.x + last->visual.w + 2) {
            last->visual.w = (int16_t)(max(last->visual.x + last->visual.w, box.x + box.w) - last->visual.x);
            last->icon |= icon;
            return ESP_OK;
        }
    }
    if (p->hit_count == RE_PAINT_HIT_LIMIT) return ESP_ERR_INVALID_SIZE;
    if (!p->hits_last || p->hits_last->used == HIT_CHUNK) {
        hit_block_t *b = re_arena_alloc(p->arena, offsetof(hit_block_t,hit)+HIT_CHUNK*sizeof(b->hit[0]));
        if (!b) return ESP_ERR_NO_MEM;
        b->next = NULL; b->used = 0;
        if (p->hits_last) p->hits_last->next = b;
        else p->hits = b;
        p->hits_last = b;
    }
    p->hits_last->hit[p->hits_last->used++] = (hit_t){.visual = box, .node = link, .icon = icon};
    ++p->hit_count;
    return ESP_OK;
}
void re_page_seal(re_page_t *p) { if (p) p->arena = NULL; }
esp_err_t re_page_clone(re_arena_t *arena, const re_page_t *source, const re_page_t **out) {
    if (!arena || !source || source->arena || !out) return ESP_ERR_INVALID_ARG;
    re_arena_mark_t mark = re_arena_mark(arena);
    re_page_t *page = re_arena_alloc(arena, sizeof(*page));
    if (!page) return ESP_ERR_NO_MEM;
    *page = *source;
    page->first = page->last = NULL; page->hits = page->hits_last = NULL;
    // 封页副本无需可写尾部的空槽；按已用容量驻留，不改变分块重放。
    // Sealed copies need no append slack; retain only used entries without changing chunked replay.
    for (const re_paint_cmd_block_t *at = source->first; at; at = at->next) {
        const size_t bytes=at->used*sizeof(at->cmd[0]);
        re_paint_cmd_block_t *copy = re_arena_alloc(arena, offsetof(re_paint_cmd_block_t,cmd)+bytes);
        if (!copy) goto nomem;
        copy->next = NULL; copy->used = at->used;
        memcpy(copy->cmd,at->cmd,bytes);
        if (page->last) page->last->next = copy;
        else page->first = copy;
        page->last = copy;
    }
    for (const hit_block_t *at = source->hits; at; at = at->next) {
        const size_t bytes=at->used*sizeof(at->hit[0]);
        hit_block_t *copy = re_arena_alloc(arena, offsetof(hit_block_t,hit)+bytes);
        if (!copy) goto nomem;
        copy->next = NULL; copy->used = at->used;
        memcpy(copy->hit,at->hit,bytes);
        if (page->hits_last) page->hits_last->next = copy;
        else page->hits = copy;
        page->hits_last = copy;
    }
    *out = page;
    return ESP_OK;
nomem:
    re_arena_rewind(arena,mark);
    return ESP_ERR_NO_MEM;
}
const re_dom_t *re_page_dom(const re_page_t *p) { return p ? p->dom : NULL; }
const re_css_styles_t *re_page_styles(const re_page_t *p) { return p ? p->styles : NULL; }
uint32_t re_page_command_count(const re_page_t *p) { return p ? p->commands : 0; }
uint32_t re_page_hit_count(const re_page_t *p) { return p ? p->hit_count : 0; }
static bool includes(re_rect_t a, int x, int y) { return x >= a.x && x < a.x+a.w && y >= a.y && y < a.y+a.h; }
uint32_t re_page_hit(const re_page_t *p, int x, int y) {
    if (!p || x < -(int)RE_PAINT_EDGE_MAX || y < -(int)RE_PAINT_EDGE_MAX ||
        x > (int)p->width + (int)RE_PAINT_EDGE_MAX || y > (int)p->height + (int)RE_PAINT_EDGE_MAX) return 0;
    uint32_t found = 0; int best = INT_MAX;
    for (const hit_block_t *b = p->hits; b; b = b->next) for (unsigned i = 0; i < b->used; ++i) {
        const hit_t *h = &b->hit[i];
        re_rect_t v = h->visual;
        if (includes(v, x, y)) return h->node;
        if (!h->icon) continue;
        // 脚注和行内小图标按中心对称扩充热区，并保证四边最小留白，避免边缘角标点偏翻页。
        // Expand note markers and small icons symmetrically with minimum edge padding so corner taps still land.
        int w = max(v.w + 2 * RE_PAINT_TOUCH_PAD, RE_PAINT_MIN_TOUCH);
        int height = max(v.h + 2 * RE_PAINT_TOUCH_PAD, RE_PAINT_MIN_TOUCH);
        int l = v.x - (w - v.w) / 2;
        int t = v.y - (height - v.h) / 2;
        if (x < l || x >= l + w || y < t || y >= t + height) continue;
        int dx = max(v.x - x, max(0, x - v.x - v.w + 1)), dy = max(v.y - y, max(0, y - v.y - v.h + 1));
        int nearest = dx * dx + dy * dy;
        if (nearest < best) { best = nearest; found = h->node; }
    }
    return found;
}
uint32_t re_page_start_node(const re_page_t *p,uint32_t *offset) {
    if (!p || !p->start_node) return 0;
    if (offset) *offset=p->start_offset;
    return p->start_node;
}
bool re_page_start(const re_page_t *p, re_xpointer_t *out) {
    return p && p->start_node && re_xpointer_make(p->dom, p->fragment, p->start_node, p->start_offset, out);
}
void re_paint_begin(const re_page_t *p, re_paint_cursor_t *c) {
    if (c) *c = (re_paint_cursor_t){.page = p, .block = p ? p->first : NULL};
}
esp_err_t re_paint_replay(re_paint_cursor_t *c, uint32_t budget, re_paint_emit_fn fn, void *ctx, bool *done) {
    if (!c || !fn || !done || !c->page || c->page->arena) return ESP_ERR_INVALID_ARG;
    *done = false;
    const re_paint_cmd_block_t *b = c->block;
    for (; b && budget; --budget) {
        if (c->index >= b->used) return ESP_ERR_INVALID_ARG;
        esp_err_t err = fn(ctx, c->page, &b->cmd[c->index]);
        if (err != ESP_OK) return err;
        if (++c->index == b->used) { b = c->block = b->next; c->index = 0; }
    }
    *done = b == NULL;
    return ESP_OK;
}
