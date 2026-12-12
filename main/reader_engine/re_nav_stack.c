/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：不依赖视图的结构化返回位置环。
 * English: View-independent ring of structured return locations.
 */
#include "re_nav_stack.h"
#include <string.h>

void re_nav_clear(re_nav_stack_t *h) { if (h) *h = (re_nav_stack_t){0}; }
static unsigned top(const re_nav_stack_t *h) { return (h->next + RE_NAV_HISTORY - 1u) % RE_NAV_HISTORY; }
bool re_nav_push(re_nav_stack_t *h, const re_xpointer_t *p) {
    uint8_t wire[RE_XP_WIRE_BYTES];
    if (!h || !re_xpointer_encode(p, wire)) return false;
    if (h->count && !memcmp(&h->positions[top(h)], p, sizeof(*p))) return true;
    h->positions[h->next] = *p;
    h->next = (uint8_t)((h->next + 1u) % RE_NAV_HISTORY);
    if (h->count < RE_NAV_HISTORY) ++h->count;
    return true;
}
bool re_nav_peek(const re_nav_stack_t *h, re_xpointer_t *p) {
    if (!h || !h->count || !p) return false;
    *p = h->positions[top(h)];
    return true;
}
bool re_nav_consume(re_nav_stack_t *h, const re_xpointer_t *p) {
    if (!h || !h->count || !p || memcmp(p, &h->positions[top(h)], sizeof(*p))) return false;
    h->next = (uint8_t)top(h);
    --h->count;
    return true;
}
