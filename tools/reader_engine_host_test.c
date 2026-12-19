/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：自有片段、字符引用、错误注入与流式解析一致性。
 * English: Original fragment fixtures, entity vectors, fault injection and streaming equivalence.
 */
#include "re_css.h"
#include "re_css_lex.h"
#include "re_css_selector.h"
#include "re_css_match.h"
#include "re_chapter.h"
#include "re_footnote.h"
#include "re_nav_stack.h"
#include "re_img_cache.h"
#include "re_paint.h"
#include "re_position_map.h"
#include "re_layout_h.h"
#include "re_line_edge.h"
#include "re_utf8_scalar.h"
#include "re_layout_v.h"
#include "re_html.h"
#include "re_html_entity.h"
#include "re_legacy_text.h"
#include "re_xpointer.h"
#include "re_woff1.h"
#include <zlib.h>
#include "../main/services/memory_manager.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t blocks, calls, fail_after = SIZE_MAX, live_bytes, peak_bytes;
static struct { void *ptr; size_t n; } owned[256];
void *mm_alloc(mm_owner_t owner, mm_pool_t pool, size_t n, size_t align, size_t reserve) {
    assert(owner == MM_OWNER_READER && pool == MM_POOL_PSRAM && align == _Alignof(max_align_t));
    (void)reserve;
    if (calls++ == fail_after) return NULL;
    void *p = malloc(n);
    if (p) {
        size_t i = 0;
        while (i < sizeof(owned) / sizeof(*owned) && owned[i].ptr) ++i;
        assert(i < sizeof(owned) / sizeof(*owned));
        owned[i].ptr = p; owned[i].n = n;
        ++blocks; live_bytes += n;
        if (peak_bytes < live_bytes) peak_bytes = live_bytes;
    }
    return p;
}
void *mm_alloc_reader_block(size_t preferred,size_t minimum,size_t align,size_t reserve,size_t *actual) {
    assert(minimum<=preferred);
    void *p=mm_alloc(MM_OWNER_READER,MM_POOL_PSRAM,preferred,align,reserve);
    if (p) *actual=preferred;
    return p;
}

bool mm_free(void *p) {
    size_t i = 0;
    while (i < sizeof(owned) / sizeof(*owned) && owned[i].ptr != p) ++i;
    assert(p && blocks && i < sizeof(owned) / sizeof(*owned));
    live_bytes -= owned[i].n; owned[i].ptr = NULL;
    --blocks; free(p); return true;
}

static void reset(re_arena_t *arena) { re_arena_reset(arena); }
static void init(re_arena_t *arena) {
    re_arena_init(arena, RE_ARENA_BLOCK_SMALL, RE_ARENA_CHAPTER_BUDGET, RE_ARENA_READER_RESERVE);
}
static esp_err_t parse(re_arena_t *arena, const void *input, size_t n, re_fragment_kind_t kind,
                        size_t step, re_dom_t **out) {
    *out = NULL;
    re_html_t *p = re_html_begin(arena, kind);
    if (!p) return ESP_ERR_NO_MEM;
    const uint8_t *bytes = input;
    for (size_t off = 0; off < n;) {
        size_t len = n - off < step ? n - off : step;
        esp_err_t err = re_html_feed(p, bytes + off, len);
        if (err != ESP_OK) return err;
        off += len;
    }
    return re_html_finish(p, out);
}
static uint32_t anchor(const re_dom_t *d, const char *s) { return re_dom_find_id(d, s, strlen(s)); }
static const re_node_t *node(const re_dom_t *d, uint32_t id) {
    const re_node_t *n = re_dom_node(d, id);
    assert(n);
    return n;
}
static const char *direct(const re_dom_t *d, uint32_t id) {
    const char *s = re_dom_text(d, node(d, id)->first_child);
    assert(s);
    return s;
}
static void logical(const re_dom_t *d, char *out, size_t cap) {
    size_t used = 0;
    for (uint32_t i = 1; i < re_dom_count(d); ++i) {
        const re_node_t *n = node(d, i);
        if (n->tag != RE_TAG_TEXT || n->flags & RE_NODE_HIDDEN) continue;
        assert(re_dom_text_offset(d, i) == used);
        assert(n->text_len < cap - used);
        memcpy(out + used, re_dom_text(d, i), n->text_len);
        used += n->text_len;
    }
    assert(re_dom_text_bytes(d) == used);
    out[used] = 0;
}

static void entities(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    char name[40], byte_hex[24], out[8]; size_t n, total = 0;
    while (fscanf(f, "%39s %23s", name, byte_hex) == 2) {
        size_t len = strlen(name);
        assert(re_html_entity(name, len, false, out, &n) == len && n * 2 == strlen(byte_hex));
        for (size_t i = 0; i < n; ++i) {
            char s[3] = {byte_hex[2 * i], byte_hex[2 * i + 1u], 0};
            assert((uint8_t)out[i] == strtoul(s, NULL, 16));
        }
        ++total;
    }
    assert(total == 2231u && feof(f) && !ferror(f));
    fclose(f);
    assert(!re_html_entity("amp=1", 5, true, out, &n));
    assert(re_html_entity("amp=1", 5, false, out, &n) == 3 && n == 1 && out[0] == '&');
    assert(!re_html_entity("notin", 5, true, out, &n) && !n);
    assert(re_html_entity("notin", 5, false, out, &n) == 3 && n == strlen("¬") && !memcmp(out, "¬", n));
    assert(re_html_entity("notin;", 6, true, out, &n) == 6 && n == strlen("∉") && !memcmp(out, "∉", n));
    assert(re_html_entity("ampabcdefghijklmnopqrstuvwxyz;", 30, false, out, &n) == 3 && n == 1 && out[0] == '&');
    assert(!re_html_entity("ampabcdefghijklmnopqrstuvwxyz;", 30, true, out, &n) && !n);
    assert(!re_html_entity("zz123abcd123abcd123abcd123abcdz;", 31, false, out, &n) && !n);
    assert(re_html_entity("#x80;", 5, false, out, &n) == 5 && n == strlen("€") && !memcmp(out, "€", n));
    assert(re_html_entity("#xD800;", 7, false, out, &n) == 7 && n == strlen("�") && !memcmp(out, "�", n));
    puts("PASS: all 2231 HTML named references, legacy attribute boundary and numeric replacements");
}

static const char content[] =
    "<?xml version='1.0'?><!DOCTYPE x [<!ENTITY xx SYSTEM 'file:///no-access'>]>"
    "<HTML><head><script>var secret = '<p id=evil>';</script>"
    "<STYLE>span::before { content:'> & <p>' }</STYLE></head><body>"
    "<!-- ignore <p id=ghost> --><p id='a' data-q='a&amp;b' data-l='&amp=value' ID=duplicate>A&mdash;"
    "<p id=b>B &#x1f600; &xx; &unknown; 1 < 2"
    "<div id=wrap><p id=c>C</div><ul><li id=x>X<li id=y>Y<ul><li id=nested>N</ul><li id=z>Z</ul>"
    "<table id=table><tr id=row1><td id=cell1>one<th id=cell2>two<tr id=row2><td>three</table>"
    "<a name=link id=also></a><p id=also>duplicate</p>"
    "<aside hidden><p id=hidden>secret</aside>"
    "<span class='foo noteref bar'><a id=note epub:type='noteref' href='notes.xhtml#first' />[1]</span>"
    "<svg viewBox='0 0 120 88' width=120><image id=svg xlink:href='images/cover.png'/><![CDATA[<literal>&]]></svg>"
    "<img id=art src=images/ alt=children's><custom-node id=last>End</custom-node>"
    "</body></html>";

static void structure(const re_dom_t *d) {
    uint32_t body = re_dom_body(d), a = anchor(d, "a"), b = anchor(d, "b");
    assert(body && node(d, body)->tag == RE_TAG_BODY);
    assert(a && b && node(d, a)->parent == body && node(d, b)->prev_sibling == a);
    assert(node(d, a)->next_sibling == b && node(d, a)->text_len == 3);
    assert(!strcmp(direct(d, a), "A—") && !strcmp(direct(d, b), "B 😀 &xx; &unknown; 1 < 2"));
    assert(!strcmp(re_dom_attr(d, a, "data-q"), "a&b"));
    assert(!strcmp(re_dom_attr(d, a, "data-l"), "&amp=value"));
    assert(!anchor(d, "evil") && !anchor(d, "ghost") && !anchor(d, "duplicate"));
    assert(node(d, anchor(d, "c"))->parent == anchor(d, "wrap"));
    uint32_t x = anchor(d, "x"), y = anchor(d, "y"), z = anchor(d, "z");
    assert(x && y && z && node(d, x)->next_sibling == y && node(d, y)->next_sibling == z);
    const re_node_t *row = node(d, anchor(d, "row1"));
    assert(node(d, row->parent)->tag == RE_TAG_TBODY && node(d, row->parent)->flags & RE_NODE_SYNTHETIC);
    assert(row->next_sibling == anchor(d, "row2"));
    assert(node(d, anchor(d, "cell1"))->next_sibling == anchor(d, "cell2"));
    assert(anchor(d, "link") && anchor(d, "link") == anchor(d, "also"));
    assert(node(d, anchor(d, "hidden"))->flags & RE_NODE_HIDDEN);
    uint32_t ref = anchor(d, "note");
    assert(node(d, ref)->flags & RE_NODE_NOTEREF && node(d, node(d, ref)->parent)->flags & RE_NODE_NOTEREF);
    uint32_t img = anchor(d, "svg"), svg = node(d, img)->parent;
    assert(node(d, svg)->tag == RE_TAG_SVG && node(d, img)->tag == RE_TAG_IMAGE);
    assert(!strcmp(re_dom_attr(d, svg, "viewbox"), "0 0 120 88"));
    assert(!strcmp(re_dom_attr(d, img, "xlink:href"), "images/cover.png"));
    re_dom_image_t resource;
    assert(re_dom_image(d, img, &resource) && !strcmp(resource.src, "images/cover.png"));
    assert(!strcmp(resource.width, "120") && !strcmp(resource.view_box, "0 0 120 88"));
    assert(!strcmp(re_dom_attr(d, anchor(d, "art"), "src"), "images/"));
    assert(!strcmp(re_dom_attr(d, anchor(d, "art"), "alt"), "children's"));
    assert(!strcmp(re_dom_name(d, anchor(d, "last")), "custom-node"));
    assert(re_dom_source(d, a) == (uint32_t)(strstr(content, "<p id='a'") - content));
    char text[512]; logical(d, text, sizeof(text));
    assert(strstr(text, "<literal>&") && !strstr(text, "secret") && !strstr(text, "content:"));
}
static void equivalent(const re_dom_t *a, const re_dom_t *b) {
    assert(re_dom_count(a) == re_dom_count(b));
    assert(re_dom_text_bytes(a) == re_dom_text_bytes(b));
    for (uint32_t i = 0; i < re_dom_count(a); ++i) {
        const re_node_t *x = node(a, i), *y = node(b, i);
        assert(x->tag == y->tag && x->flags == y->flags && x->text_len == y->text_len);
        assert(x->first_child == y->first_child && x->next_sibling == y->next_sibling &&
               x->prev_sibling == y->prev_sibling && x->parent == y->parent);
        assert(re_dom_source(a, i) == re_dom_source(b, i));
        assert(re_dom_text_offset(a, i) == re_dom_text_offset(b, i));
        if (x->tag == RE_TAG_TEXT) assert(!memcmp(re_dom_text(a, i), re_dom_text(b, i), x->text_len + 1u));
        else {
            assert(!strcmp(re_dom_name(a, i), re_dom_name(b, i)));
            uint32_t j = x->text_off, k = y->text_off;
            re_dom_attr_t u, v;
            while (re_dom_attr_next(a, &j, &u)) {
                assert(re_dom_attr_next(b, &k, &v));
                assert(!strcmp(u.name, v.name) && !strcmp(u.value, v.value));
            }
            assert(!re_dom_attr_next(b, &k, &v));
        }
        if (i) {
            assert(x->parent < i);
            if (x->next_sibling) assert(node(a, x->next_sibling)->prev_sibling == i);
            if (x->first_child) assert(node(a, x->first_child)->parent == i);
        }
    }
}
static void fixtures(void) {
    re_arena_t a, b; re_dom_t *d, *other;
    init(&a); init(&b);
    assert(parse(&a, content, strlen(content), RE_FRAGMENT_HTML_DETECT, 4096, &d) == ESP_OK);
    structure(d);
    for (size_t step = 1; step <= 63; ++step) {
        assert(parse(&b, content, strlen(content), RE_FRAGMENT_HTML_DETECT, step, &other) == ESP_OK);
        equivalent(d, other); reset(&b);
    }
    reset(&a); assert(!blocks);
    const uint8_t cp[] = "literal <p>&amp; Caf\xe9 \x80\r\n";
    char text[512];
    assert(parse(&a, cp, sizeof(cp) - 1, RE_FRAGMENT_TEXT_CP1252, 1, &d) == ESP_OK);
    logical(d, text, sizeof(text));
    assert(re_dom_count(d) == 2 && !strcmp(text, "literal <p>&amp; Café €\r\n"));
    reset(&a);
    const uint16_t u16[] = {0xfeff,'<','p','>','A',0xd83d,0xde00,'\r','\n',0xd800,'B',0xdc00};
    for (unsigned le = 0; le <= 1; ++le) {
        uint8_t raw[sizeof(u16)];
        for (size_t i = 0; i < sizeof(u16) / sizeof(*u16); ++i) {
            raw[i * 2u + le] = (uint8_t)(u16[i] >> 8);
            raw[i * 2u + !le] = (uint8_t)u16[i];
        }
        assert(parse(&a, raw, sizeof(raw), RE_FRAGMENT_HTML_DETECT, 1, &d) == ESP_OK);
        logical(d, text, sizeof(text)); assert(!strcmp(text, "A😀\n�B�"));
        assert(re_dom_source(d, 1) == 2u && re_dom_source(d, 2) == 8u);
        reset(&a);
    }
    assert(!blocks);
    puts("PASS: malformed HTML tree, implicit closures, SVG attributes, UTF-16 input and 63 chunkings");
}

static const char fake[] = "<p id='start'>text</p><p>&#0000000000000000000000000000000000000000000000000000065; end</p>";
static size_t fake_count(const void *state) { assert(state); return 1; }
static re_fragment_kind_t fake_kind(const void *state) { assert(state); return RE_FRAGMENT_HTML_UTF8; }
static esp_err_t fake_stream(void *state, size_t i, re_doc_sink_fn fn, void *ctx) {
    assert(i == 0 && state);
    esp_err_t e = fn(ctx, (const uint8_t *)fake, sizeof(fake) - 1u);
    return e == ESP_OK && *(bool *)state ? ESP_ERR_INVALID_RESPONSE : e;
}
static void failures(void) {
    re_arena_t a; re_dom_t *d; init(&a);
    bool late_fail = false;
    const re_doc_ops_t ops = {.count = fake_count, .kind = fake_kind, .stream = fake_stream};
    re_doc_t doc = {.ops = &ops, .state = &late_fail};
    assert(re_html_load(&a, &doc, 0, &d) == ESP_OK && anchor(d, "start"));
    char text[32]; logical(d, text, sizeof(text)); assert(!strcmp(text, "textA end"));
    reset(&a);
    late_fail = true;
    assert(re_html_load(&a, &doc, 0, &d) == ESP_ERR_INVALID_RESPONSE && !d);
    reset(&a);
    char buf[32 * 1024];
    const char row[] = "<div id=x><p>tile &amp; cell</p></div>";
    for (size_t pos = 0; pos + sizeof(row) <= sizeof(buf); pos += sizeof(row) - 1u) memcpy(buf + pos, row, sizeof(row) - 1u);
    buf[sizeof(buf) / (sizeof(row) - 1u) * (sizeof(row) - 1u) - (sizeof(row) - 1u)] = 0;
    calls = 0;
    assert(parse(&a, buf, strlen(buf), RE_FRAGMENT_HTML_UTF8, 79, &d) == ESP_OK); reset(&a);
    size_t used = calls;
    assert(used >= 4);
    for (size_t f = 0; f < used; ++f) {
        fail_after = f; calls = 0;
        assert(parse(&a, buf, strlen(buf), RE_FRAGMENT_HTML_UTF8, 79, &d) == ESP_ERR_NO_MEM && !d);
        reset(&a); assert(!blocks);
    }
    fail_after = SIZE_MAX;
    printf("PASS: verified stream publication and %zu arena allocation failure points\n", used);
}
static uint32_t random_state = 0x5d137u;
static uint32_t rng(void) { random_state ^= random_state << 13; random_state ^= random_state >> 17; random_state ^= random_state << 5; return random_state; }
static void fuzz(void) {
    re_arena_t a,b; init(&a); init(&b);
    uint8_t raw[2048];
    const char alphabet[] = "pplih13r<>&;'\"\t\n<!DOCTYPE[x::p?/>Axyz= ]00";
    for (unsigned trial = 0; trial < 1800; ++trial) {
        size_t n = rng() % sizeof(raw);
        for (size_t i = 0; i < n; ++i) raw[i] = rng() & 1 ? (uint8_t)rng() : (uint8_t)alphabet[rng() % (sizeof(alphabet) - 1u)];
        re_dom_t *d, *e;
        re_fragment_kind_t kind = (re_fragment_kind_t)(rng() % 5u);
        assert(parse(&a, raw, n, kind, 1u + rng() % 73u, &d) == ESP_OK);
        assert(parse(&b, raw, n, kind, 4096, &e) == ESP_OK);
        equivalent(d, e); reset(&a); reset(&b);
        assert(!blocks);
    }
    puts("PASS: 1800 deterministic malformed-byte and chunk-boundary cases, no live arenas");
}
static void pointers(void) {
    re_arena_t a,b; init(&a); init(&b);
    const char sample[] = "<body><p>前言</p><p id=hit><b>甲</b>é😀 Tail</p><img id=img src=cover/><x.y id=dot>Q</x.y></body>";
    re_dom_t *d, *e;
    assert(parse(&a, sample, sizeof(sample) - 1u, RE_FRAGMENT_HTML_UTF8, 1, &d) == ESP_OK);
    uint32_t text = node(d, node(d, anchor(d, "hit"))->first_child)->next_sibling;
    assert(!strcmp(re_dom_text(d, text), "é😀 Tail"));
    re_xpointer_t xp, other;
    assert(!re_xpointer_make(d, 2, text, 1, &xp));
    assert(re_xpointer_make(d, 2, text, 2, &xp));
    char path[512];
    assert(re_xpointer_format(d, &xp, path, sizeof(path)) && !strcmp(path, "/body/DocFragment[3]/p[2]/text().2"));
    assert(re_xpointer_parse(d, path, &other) && !memcmp(&xp, &other, sizeof(xp)));
    assert(!re_xpointer_parse(d, "/body/DocFragment[3]/p[2]/text().3", &other));
    assert(!re_xpointer_parse(d, "/body/DocFragment[3]/p[0]", &other));
    assert(!re_xpointer_parse(d, "/body/DocFragment[65537]/p[2]", &other));
    assert(!re_xpointer_parse(d, "/body/DocFragment[3]/p[2]/text().999999999999999999", &other));
    assert(re_xpointer_resolve(d, 3, &xp).match == RE_XP_MISSING);
    assert(!re_xpointer_format(d, &xp, path, 3) && !path[0]);
    assert(re_xpointer_from_text(d, 2, xp.text_off_hint + 1u, &other) && !memcmp(&xp, &other, sizeof(xp)));
    uint8_t wire[RE_XP_WIRE_BYTES];
    assert(re_xpointer_encode(&xp, wire) && wire[0] == 2 && wire[1] == 0 && wire[4] == 2);
    assert(re_xpointer_decode(wire, sizeof(wire), &other) && !memcmp(&xp, &other, sizeof(xp)));
    re_xpointer_t displaced=xp;
    assert(re_xpointer_pack_hybrid(&displaced,7) && displaced.fragment==7);
    assert(re_xpointer_encode(&displaced,wire) && wire[58]==2 && wire[59]==0);
    assert(re_xpointer_decode(wire,sizeof(wire),&other) && re_xpointer_same_origin(&other,&displaced));
    assert(re_xpointer_resolve(d,7,&other).match==RE_XP_MISSING && !re_xpointer_format(d,&other,path,sizeof(path)));
    assert(!re_xpointer_unpack_hybrid(&other,7,1,&displaced) && !re_xpointer_unpack_hybrid(&other,6,2,&displaced));
    assert(re_xpointer_unpack_hybrid(&other,7,2,&displaced) && !memcmp(&xp,&displaced,sizeof(xp)));
    wire[3]=RE_XP_KF8_SPINE;
    assert(!re_xpointer_decode(wire,sizeof(wire),&other));
    wire[3]|=RE_XP_HYBRID_KF8; wire[58]=wire[0]; wire[59]=wire[1];
    assert(!re_xpointer_decode(wire,sizeof(wire),&other));
    re_xpointer_t deeply={.fragment=42,.path_len=48,.text_off_hint=52}; memset(deeply.path,1,sizeof(deeply.path));
    re_xpointer_t element=deeply; element.flags=RE_XP_ELEMENT;
    assert(!re_xpointer_pack_hybrid(&element,7) && re_xpointer_pack_hybrid(&deeply,7));
    assert(re_xpointer_unpack_hybrid(&deeply,7,42,&other) && other.flags==RE_XP_HINT_ONLY && other.text_off_hint==52);
    assert(re_xpointer_encode(&xp,wire));
    assert(!re_xpointer_decode(wire, sizeof(wire) - 1u, &other));
    wire[59] = 1; assert(!re_xpointer_decode(wire, sizeof(wire), &other)); wire[59] = 0;
    wire[12] = 0; assert(!re_xpointer_decode(wire, sizeof(wire), &other));
    wire[12] = 0x81; wire[13] = 0; assert(!re_xpointer_decode(wire, sizeof(wire), &other));
    assert(parse(&b, sample, sizeof(sample) - 1u, RE_FRAGMENT_HTML_UTF8, 79, &e) == ESP_OK);
    re_xp_target_t at = re_xpointer_resolve(e, 2, &xp);
    assert(at.match == RE_XP_EXACT && at.node == text && at.offset == 2);
    reset(&b);
    const char moved[] = "<body><section><p>前言甲é😀 Tail</p></section></body>";
    assert(parse(&b, moved, sizeof(moved) - 1u, RE_FRAGMENT_HTML_UTF8, 7, &e) == ESP_OK);
    at = re_xpointer_resolve(e, 2, &xp);
    assert(at.match == RE_XP_HINT && !strcmp(re_dom_text(e, at.node) + at.offset, "😀 Tail"));
    reset(&b);
    assert(re_xpointer_make(d, 2, anchor(d, "img"), 0, &xp) && xp.flags == RE_XP_ELEMENT);
    at = re_xpointer_resolve(d, 2, &xp); assert(at.match == RE_XP_EXACT && at.node == anchor(d, "img"));
    assert(re_xpointer_make(d, 2, anchor(d, "dot"), 0, &xp));
    assert(re_xpointer_format(d, &xp, path, sizeof(path)) && re_xpointer_parse(d, path, &other));
    assert(!memcmp(&xp, &other, sizeof(xp)));
    reset(&a);
    char longdoc[8192]; size_t used = 0;
    for (unsigned i = 0; i < 300u; ++i) { memcpy(longdoc + used, "<p>x</p>", 8); used += 8; }
    for (unsigned i = 0; i < 55u; ++i) { memcpy(longdoc + used, "<b>", 3); used += 3; }
    memcpy(longdoc + used, "Deep end", 8); used += 8;
    assert(parse(&a, longdoc, used, RE_FRAGMENT_HTML_UTF8, 1, &d) == ESP_OK);
    assert(re_xpointer_from_text(d, UINT16_MAX, 304, &xp));
    assert(xp.flags == RE_XP_HINT_ONLY && !xp.path_len && xp.text_off_hint == 304);
    at = re_xpointer_resolve(d, UINT16_MAX, &xp);
    assert(at.match == RE_XP_HINT && !strcmp(re_dom_text(d, at.node) + at.offset, " end"));
    assert(re_xpointer_format(d, &xp, path, sizeof(path)) && re_xpointer_parse(d, path, &other));
    assert(!memcmp(&xp, &other, sizeof(xp)));
    assert(re_xpointer_from_text(d, 0, 299, &xp) && xp.path[0] == (uint8_t)(128u | (300u & 127u)) && xp.path[1] == 2);
    assert(re_xpointer_encode(&xp, wire) && re_xpointer_decode(wire, sizeof(wire), &other));
    uint8_t noise[RE_XP_WIRE_BYTES];
    for (unsigned t = 0; t < 4000; ++t) {
        memcpy(noise, wire, sizeof(noise));
        for (unsigned k = 0, n = rng() % 8u; k < n; ++k) noise[rng() % sizeof(noise)] = (uint8_t)rng();
        if (re_xpointer_decode(noise, sizeof(noise), &other)) {
            uint8_t back[sizeof(noise)];
            assert(re_xpointer_encode(&other, back) && !memcmp(back, noise, sizeof(back)));
            (void)re_xpointer_resolve(d, other.fragment, &other);
        }
    }
    reset(&a); assert(!blocks);
    puts("PASS: UTF-8 structural and fallback coordinates, readable/wire round trips, 4000 mutated XPointer payloads");
}
typedef struct {
    const char *head, *row, *tail;
    size_t count, step, streams;
    bool reject;
} large_book_t;
static esp_err_t scatter(re_doc_sink_fn fn, void *ctx, const char *value, size_t step) {
    size_t len = strlen(value);
    for (size_t off = 0; off < len;) {
        size_t n = len - off < step ? len - off : step;
        esp_err_t err = fn(ctx, (const uint8_t *)value + off, n);
        if (err != ESP_OK) return err;
        off += n;
    }
    return ESP_OK;
}
static esp_err_t huge_stream(void *state, size_t i, re_doc_sink_fn fn, void *ctx) {
    large_book_t *book = state;
    ++book->streams;
    assert(i == 0);
    esp_err_t err = scatter(fn, ctx, book->head, book->step);
    for (size_t n = 0; n < book->count && err == ESP_OK; ++n) err = scatter(fn, ctx, book->row, book->step);
    if (err == ESP_OK) err = scatter(fn, ctx, book->tail, book->step);
    return err == ESP_OK && book->reject ? ESP_ERR_INVALID_CRC : err;
}
typedef struct {
    uint32_t end, text_end, slices, last_seen, tail_at;
    bool cancel, spans, final_found, memory_cut;
    re_xpointer_t tail;
} slices_test_t;
static esp_err_t sliced(void *ctx, const re_html_slice_t *slice) {
    slices_test_t *state = ctx;
    const re_dom_t *d = slice->dom;
    assert(re_dom_is_slice(d));
    assert(slice->index == state->slices && slice->source_start == state->end && slice->source_end > state->end);
    assert(re_dom_text_start(d) == state->text_end);
    if (slice->index == 0 && slice->source_end < 256 * 1024) state->memory_cut = true;
    state->end = slice->source_end;
    state->text_end = re_dom_text_bytes(d);
    ++state->slices;
    uint32_t wrap = anchor(d, "pinned"), tail = anchor(d, "tail");
    // 跨切片元素仍用全章兄弟序号；延续标记不冒充新节点。
    // Across cuts, elements retain their fragment-wide ordinals; carried nodes are not new handles.
    if (wrap) {
        assert(!strcmp(re_dom_attr(d, wrap, "class"), "preserve"));
        if (slice->index) { assert(node(d, wrap)->flags & RE_NODE_CONTINUED); state->spans = true; }
        for (uint32_t e = node(d, wrap)->first_child; e; e = node(d, e)->next_sibling) {
            uint32_t ord = re_dom_ordinal(d, e);
            if (node(d, e)->flags & RE_NODE_CONTINUED) assert(ord == state->last_seen);
            else { assert(ord > state->last_seen); state->last_seen = ord; }
        }
    }
    if (tail) {
        uint32_t content = node(d, tail)->first_child;
        assert(re_xpointer_make(d, 7, content, 0, &state->tail));
        assert(re_xpointer_resolve(d, 7, &state->tail).match == RE_XP_EXACT);
        char path[256]; re_xpointer_t copy;
        assert(re_xpointer_format(d, &state->tail, path, sizeof(path)) && strstr(path, "/node()["));
        assert(re_xpointer_parse(d, path, &copy) && !memcmp(&state->tail, &copy, sizeof(copy)));
        state->tail_at = re_dom_source(d, tail);
        state->final_found = true;
    }
    return state->cancel ? ESP_ERR_NOT_SUPPORTED : ESP_OK;
}
static void large_fragments(void) {
    char row[656]; memset(row, 'q', sizeof(row) - 1u); row[sizeof(row) - 1u] = 0;
    const char intro[] = "<html><body><div id=pinned class=preserve>";
    const char tail[] = "<a id=tail href='#pinned'>End</a></div></body></html>";
    large_book_t book = {.head = intro, .row = row, .tail = tail, .count = 8575u, .step = 37u};
    const re_doc_ops_t ops = {.count = fake_count, .kind = fake_kind, .stream = huge_stream};
    re_doc_t doc = {.ops = &ops, .state = &book};
    const uint32_t text_size = (uint32_t)(strlen(row) * book.count);
    assert(text_size > 5 * 1024 * 1024);
    slices_test_t a = {0};
    peak_bytes = 0;
    assert(re_html_walk_slices(&doc, 0, sliced, &a) == ESP_OK && a.slices >= 20 && a.spans && a.final_found);
    assert(a.end == strlen(intro) + text_size + strlen(tail) && a.tail_at == strlen(intro) + text_size);
    assert(a.tail.text_off_hint == text_size && a.text_end == text_size + 3u);
    assert(!blocks);
    book.step = 65536;
    slices_test_t b = {0};
    assert(re_html_walk_slices(&doc, 0, sliced, &b) == ESP_OK && b.slices == a.slices && b.end == a.end);
    assert(!memcmp(&a.tail, &b.tail, sizeof(a.tail)) && !blocks);
    book.row = "<b>x</b>"; book.count = 40200u;
    b = (slices_test_t){0};
    assert(re_html_walk_slices(&doc, 0, sliced, &b) == ESP_OK && b.memory_cut && b.slices > 2);
    assert(b.last_seen == book.count + 1u && b.tail.text_off_hint == book.count && !blocks);
    re_arena_t retained = {0};
    re_html_slice_t selection = {0};
    assert(re_html_read_slice(&doc, 0, b.slices - 1u, &retained, &selection) == ESP_OK);
    assert(anchor(selection.dom, "tail") && re_xpointer_resolve(selection.dom, 7, &b.tail).match == RE_XP_EXACT);
    unsigned keep = selection.index;
    const re_dom_t *old = selection.dom;
    assert(re_html_read_slice(&doc, 0, 0xfffffffu, &retained, &selection) == ESP_ERR_NOT_FOUND && selection.dom == old);
    book.reject = true;
    assert(re_html_read_slice(&doc, 0, keep, &retained, &selection) == ESP_ERR_INVALID_CRC && selection.dom == old);
    assert(anchor(selection.dom, "tail"));
    reset(&retained);
    assert(!blocks && !live_bytes && peak_bytes < RE_ARENA_CHAPTER_BUDGET);
    b = (slices_test_t){0};
    assert(re_html_walk_slices(&doc, 0, sliced, &b) == ESP_ERR_INVALID_CRC && b.slices > 1 && !blocks);
    b = (slices_test_t){.cancel = true};
    assert(re_html_walk_slices(&doc, 0, sliced, &b) == ESP_ERR_NOT_SUPPORTED && b.slices == 1 && !blocks);
    printf("PASS: 5 MiB+ chapter slices, dense-tree soft limit, absolute paths, rollback and cancellation; peak arena %zu B\n", peak_bytes);
}
static const char test_good_css[]=".link{color:#333}.order{color:#111}";
static const char test_bad_css[]=".link,.order{display:none!important}";
static size_t fake_css_size(void *state,size_t i,const char *href) {
    (void)state;assert(i==0);
    if (!strcmp(href,"valid.css")) return sizeof(test_good_css)-1;
    if (!strcmp(href,"corrupt.css")) return sizeof(test_bad_css)-1;
    if (!strcmp(href,"short-hint.css")) return sizeof(test_bad_css)-2;
    if (!strcmp(href,"long-hint.css")) return sizeof(test_bad_css);
    return SIZE_MAX;
}
static esp_err_t fake_css_resource(void *state, size_t i, const char *href, size_t limit, re_doc_sink_fn sink, void *ctx) {
    assert(i == 0 && limit == RE_CSS_SHEET_LIMIT);
    size_t *calls = state;
    ++*calls;
    if (!strcmp(href, "../lost.css")) return ESP_ERR_NOT_FOUND;
    const char *source=!strcmp(href,"valid.css")?test_good_css:test_bad_css;
    for (size_t off = 0; off < strlen(source); off += 3) {
        size_t bytes = strlen(source) - off;
        esp_err_t err = sink(ctx, (const uint8_t *)source + off, bytes < 3 ? bytes : 3);
        if (err != ESP_OK) return err;
    }
    return !strcmp(href,"corrupt.css")?ESP_ERR_INVALID_CRC:ESP_OK;
}
static int32_t prop(const re_css_styles_t *styles, const re_dom_t *dom, const char *id, unsigned property) {
    uint32_t n = anchor(dom, id);
    assert(n && property < RE_CSS_PROP_COUNT);
    return re_css_style(styles, n)->value[property];
}
#define CV_PX(n) RE_CSS_LENGTH(n, RE_CSS_PX)
static void cascade(void) {
    const char html[] =
        "<!doctype html><html><head><style>.order{color:#000}p {color:#888; margin:1em 2px .5rem;}</style>"
        "<link rel='StyleSheet' href='valid.css'><link rel='stylesheet' href='../lost.css'>"
        "<link rel='stylesheet' href='corrupt.css'><link rel='alternate stylesheet' href='unused.css'>"
        "<link rel='stylesheet' href='short-hint.css'><link rel='stylesheet' href='long-hint.css'>"
        "<link rel='stylesheet' media=print href='unused.css'>"
        "<style>.order{color:#fff}html{font-size:125%}</style></head><body>"
        "<div class=o><div class=a><div class=b><div class=a><span id=chain class=target>matched</span></div></div></div></div>"
        "<div id=scope> whitespace <p id=first class='one special'>一 <a id=note epub:type='link noteref' href='#fn'>[1]</a></p>"
        "  <p id=next class='order special' style='color:#222; margin-left: 5px'>二</p>"
        "  <p id=final class='link special' style='color:#555!important; color:white; line-height: 120%'>三</p> </div>"
        "<div class=escaping><p id=esc class='x:y 中文'>escaped</p></div>"
        "<p id=uniq1>same</p><p id=uniq2>styles</p>"
        "<p id=off aria-hidden=true><img id=pic src='cover.png' width=36 height=24></p>"
        "<aside id=fn role='doc-footnote' hidden>note</aside>"
        "<p id=override style='color:black;font-size:2em;text-align:end; text-indent:2em; all:initial; font-weight:400;"
        "margin:2px 4px;color:rgb(128, 128, 128)'>Reset</p>"
        "<p id=duplicate style='font-weight:700; font-weight:400!important; font-weight:900'>weight</p>"
        "<p id=many style='font-size:10px!important'>Inline specificity</p>"
        "<div style='font-size:20px;line-height:1.4;color:#333;text-align:right'><span id=inherit style='font-size:50%;"
        "background-color:currentColor;color:inherit;'>inn</span></div>"
        "<p id=link class=link>external</p></body></html>";
    const char authored[] =
        "/* ignored { } */ #scope > p:first-child { padding:2px 4px; border:solid 1px #333; }"
        "#scope > p + .special { text-align: justify }"
        "#scope > p:last-child { clear:both; float:left; max-width:70%; break-inside: avoid; }"
        "[epub|type~='noteref'][href='#fn'] { font-size:.75em; vertical-align:super; text-decoration:underline line-through; }"
        "[id=off]{display:none} #pic {height:2em; width:50%; display:block} #final {color:white ! important}"
        ".target, .xyz {font-style:normal}.o .a > .b .target {font-style:italic}"
        ".escaping > .x\\:y.\\4e2d 文/*test*/{font-weight:bold}"
        "@media print { .special{display:none!important} } @media all, screen { a:not-supported, a { color:#666 } }"
        ".special {color:black!important;border-top:1px dashed rgba(255,255,255,0.8)}"
        "#next{margin-left:22px} #first{text-indent:-.5em} #override{display: block}"
        "#many#many#many#many#many#many#many#many#many#many#many#many#many#many#many#many"
        "#many#many#many#many#many#many#many#many#many#many#many#many#many#many#many#many{font-size:3rem!important}"
        "p:unhandled(.special){color:red} p[broken!]{display:none} .unknown{width: -10px;color:rgb(1,2)}";
    re_arena_t a, rules, computed; init(&a); init(&rules); init(&computed);
    re_dom_t *dom;
    assert(parse(&a, html, sizeof(html) - 1, RE_FRAGMENT_HTML_DETECT, 17, &dom) == ESP_OK);
    re_css_t *css = re_css_create(&rules); assert(css);
    size_t loads = 0;
    const re_doc_ops_t ops = {.count = fake_count, .resource = fake_css_resource,.resource_size=fake_css_size};
    re_doc_t doc = {.ops = &ops, .state = &loads};
    assert(re_css_add_dom(css, &doc, 0, dom) == ESP_OK && loads == 5 && re_css_rule_count(css) == 6);
    assert(re_css_add_sheet(css, authored, sizeof(authored) - 1) == ESP_OK);
    re_css_styles_t *s = NULL;
    re_css_prefs_t prefs = {.book_style = true, .antialias = true, .font_px = 20, .heading_theme = 3, .margin_left = 17};
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK && s && re_css_prefs(s)->margin_left == 17);
    assert(re_css_unique_styles(s) < re_dom_count(dom) - 10);
    assert(re_css_style(s, anchor(dom, "uniq1")) == re_css_style(s, anchor(dom, "uniq2")));
    assert(re_css_style(s, UINT32_MAX) == NULL);
    assert(prop(s, dom, "first", RE_CSS_FONT_SIZE) == CV_PX(25));
    assert(prop(s, dom, "first", RE_CSS_PADDING_L) == CV_PX(4));
    assert(prop(s, dom, "first", RE_CSS_MARGIN_R) == CV_PX(2));
    assert(re_css_pixels(prop(s, dom,"first", RE_CSS_MARGIN_B),25,25,0,0) == 13);
    assert(re_css_pixels(prop(s, dom,"first", RE_CSS_TEXT_INDENT),25,25,0,0) == -13);
    assert(prop(s, dom, "first", RE_CSS_BORDER_STYLE_T) == RE_CSS_SOLID);
    assert(prop(s, dom, "first", RE_CSS_BORDER_COLOR_T) == 3);
    assert(prop(s, dom, "next", RE_CSS_BORDER_STYLE_T) == RE_CSS_DASHED);
    assert(prop(s, dom, "next", RE_CSS_TEXT_ALIGN) == RE_CSS_JUSTIFY);
    assert(prop(s, dom, "next", RE_CSS_MARGIN_L) == CV_PX(5));
    assert(prop(s, dom, "next", RE_CSS_COLOR) == 0);
    assert(prop(s, dom, "final", RE_CSS_COLOR) == 5);
    assert(prop(s, dom, "final", RE_CSS_LINE_HEIGHT) == CV_PX(30));
    assert(prop(s, dom, "final", RE_CSS_CLEAR) == 3);
    assert(prop(s, dom, "final", RE_CSS_FLOAT) == RE_CSS_FLOAT_LEFT);
    assert(prop(s, dom, "final", RE_CSS_MAX_WIDTH) == RE_CSS_LENGTH(70, RE_CSS_PERCENT));
    assert(prop(s, dom, "final", RE_CSS_BREAK_INSIDE) == RE_CSS_BREAK_AVOID);
    assert(prop(s, dom, "link", RE_CSS_COLOR) == 3 && prop(s, dom,"link", RE_CSS_DISPLAY) == RE_CSS_BLOCK);
    assert(prop(s, dom, "note", RE_CSS_VERTICAL_ALIGN) == RE_CSS_SUPER);
    assert(prop(s, dom, "note", RE_CSS_TEXT_DECORATION) == (RE_CSS_UNDERLINE | RE_CSS_STRIKE));
    assert(prop(s, dom, "note", RE_CSS_COLOR) == 6);
    assert(prop(s, dom, "esc", RE_CSS_FONT_WEIGHT) == 700);
    assert(prop(s, dom, "chain", RE_CSS_FONT_ITALIC) == 1);
    assert(prop(s, dom, "duplicate", RE_CSS_FONT_WEIGHT) == 400);
    assert(prop(s, dom, "many", RE_CSS_FONT_SIZE) == CV_PX(10));
    assert(prop(s, dom, "override", RE_CSS_DISPLAY) == RE_CSS_INLINE);
    assert(prop(s, dom, "override", RE_CSS_MARGIN_L) == CV_PX(4));
    assert(prop(s, dom, "override", RE_CSS_COLOR) == 8);
    assert(prop(s, dom, "inherit", RE_CSS_FONT_SIZE) == CV_PX(10));
    assert(re_css_pixels(prop(s, dom, "inherit", RE_CSS_LINE_HEIGHT),10,25,0,0) == 14);
    assert(prop(s, dom, "inherit", RE_CSS_BACKGROUND) == 3);
    assert(prop(s, dom, "off", RE_CSS_DISPLAY) == RE_CSS_NONE);
    assert(prop(s, dom, "pic", RE_CSS_WIDTH) == RE_CSS_LENGTH(50, RE_CSS_PERCENT));
    assert(prop(s, dom, "fn", RE_CSS_DISPLAY) == RE_CSS_NONE);
    reset(&computed);
    prefs.book_style = false; prefs.force_align = prefs.force_indent = prefs.force_space = prefs.night = true;
    prefs.paragraph_align = RE_CSS_CENTER; prefs.paragraph_indent = RE_CSS_LENGTH(2, RE_CSS_EM);
    prefs.paragraph_space = CV_PX(6); prefs.line_percent = 150;
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    assert(!re_css_prefs(s)->antialias && re_css_prefs(s)->night && re_css_prefs(s)->heading_theme == 3);
    assert(prop(s, dom, "next", RE_CSS_FONT_SIZE) == CV_PX(20));
    assert(prop(s, dom, "next", RE_CSS_COLOR) == 0);
    assert(prop(s, dom, "next", RE_CSS_TEXT_ALIGN) == RE_CSS_CENTER);
    assert(prop(s, dom, "next", RE_CSS_TEXT_INDENT) == CV_PX(40));
    assert(prop(s, dom, "next", RE_CSS_MARGIN_B) == CV_PX(6));
    assert(re_css_pixels(prop(s, dom,"next", RE_CSS_LINE_HEIGHT),20,20,0,0) == 30);
    assert(prop(s, dom, "note", RE_CSS_VERTICAL_ALIGN) == RE_CSS_SUPER);
    assert(prop(s, dom, "note", RE_CSS_FONT_SIZE) == CV_PX(15));
    assert(prop(s, dom, "note", RE_CSS_TEXT_DECORATION) == 0);
    assert(node(dom, anchor(dom, "note"))->flags & RE_NODE_NOTEREF);
    assert(prop(s, dom, "pic", RE_CSS_DISPLAY) == RE_CSS_INLINE_BLOCK);
    assert(!strcmp(re_dom_attr(dom, anchor(dom, "pic"), "src"), "cover.png"));
    assert(prop(s, dom, "fn", RE_CSS_DISPLAY) == RE_CSS_NONE);
    reset(&computed); reset(&rules); reset(&a);
    assert(!blocks);
    puts("PASS: UA/linked/embedded/inline/user layers, important and specificity, typed box/style values and shared instances");
}
static void reader_margins(void) {
    static const char html[]=
        "<html id=root><head><style>html,body{margin:4%;padding:1em!important}"
        "section,div,p{margin:8px 5px;padding:3px 2px}p{text-indent:2em;text-align:justify}"
        "</style></head><body id=page><section id=chapter><h2 style='margin-left:1em'>Title</h2>"
        "<div id=wrap><p id=plain style='font-weight:bold;margin-left:1em!important'>Text</p></div>"
        "<blockquote><div><p id=quote>Quote</p></div></blockquote>"
        "<ul><li><p id=item>Item</p></li></ul><table><tr><td><p id=cell>Cell</p></td></tr></table>"
        "<div epub:type='z3998:fiction poem'><p id=verse>Verse</p></div><p class=stanza id=stanz>Verse</p>"
        "<div style='border:1px solid black'><p id=panel>Box</p></div>"
        "<div id=art> <a href='#plain'><img src='art.png'></a> </div><p id=hanging style='text-indent:-1em'>Note</p>"
        "</section></body></html>";
    re_arena_t a,rules,computed;init(&a);init(&rules);init(&computed);
    re_dom_t *dom;assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,19,&dom)==ESP_OK);
    re_css_t *css=re_css_create(&rules);re_css_styles_t *s=NULL;
    re_css_prefs_t prefs={.font_px=20,.book_style=true,.reader_margins=true};
    assert(css && re_css_add_dom(css,NULL,0,dom)==ESP_OK && re_css_compute(&computed,css,dom,&prefs,&s)==ESP_OK);
    const char *plain[]={"root","page","chapter","wrap","plain"};
    for (unsigned i=0;i<sizeof(plain)/sizeof(*plain);++i) {
        for (unsigned side=0;side<4;++side) {
            assert(prop(s,dom,plain[i],RE_CSS_MARGIN_T+side)==CV_PX(i>=2 && !(side%2)?8:0));
            assert(prop(s,dom,plain[i],RE_CSS_PADDING_T+side)==CV_PX(i>=2 && !(side%2)?3:0));
        }
    }
    assert(prop(s,dom,"plain",RE_CSS_TEXT_INDENT)==CV_PX(40) && prop(s,dom,"plain",RE_CSS_TEXT_ALIGN)==RE_CSS_JUSTIFY);
    assert(prop(s,dom,"plain",RE_CSS_FONT_WEIGHT)==700);
    const char *local[]={"quote","item","cell","verse","stanz","panel","art","hanging"};
    for (unsigned i=0;i<sizeof(local)/sizeof(*local);++i) {
        assert(prop(s,dom,local[i],RE_CSS_MARGIN_L)==CV_PX(5));
        assert(prop(s,dom,local[i],RE_CSS_PADDING_R)==CV_PX(2));
    }
    reset(&computed);reset(&rules);reset(&a);assert(!blocks);
}
static void prose_ink(void) {
    // 同灰阶不代表同用途；普通段落与注释可能共用计算样式。
    // Equal tones need not mean equal roles: prose and notes can share an interned style.
    static const char html[]=
        "<body style='color:#34434a'><section><div><p id=body>Text<span id=wrap>more</span>"
        "<small id=small>small</small><span id=accent style='color:#555'>accent</span>"
        "<a id=link href='#note'>ref</a></p></div><p id=note epub:type='footnote'>Note</p>"
        "<div role='doc-endnote'><p id=end>End</p></div><p id=caption class='a caption'>Caption</p>"
        "<figure><figcaption id=fig>Fig</figcaption></figure><h2 id=head>Title</h2>"
        "<div style='border:1px solid'><p id=panel>Panel</p></div><p id=center style='text-align:center'>Mid</p>"
        "<p id=tiny style='font-size:80%'>Tiny</p><div id=plain>Text</div></section></body>";
    re_arena_t a,computed;init(&a);init(&computed);
    re_dom_t *dom;assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,19,&dom)==ESP_OK);
    re_css_styles_t *s=NULL;
    assert(re_css_compute(&computed,NULL,dom,NULL,&s)==ESP_OK);
    assert(re_css_style(s,anchor(dom,"body"))==re_css_style(s,anchor(dom,"note")));
    const char *ids[]={"body","wrap","plain","small","accent","link","note","end","caption","fig","head","panel","center","tiny"};
    for(size_t i=0;i<sizeof(ids)/sizeof(*ids);++i){
        uint32_t leaf=node(dom,anchor(dom,ids[i]))->first_child;
        assert(node(dom,leaf)->tag==RE_TAG_TEXT && re_css_prose_text(s,dom,leaf)==(i<3));
    }
    reset(&computed);reset(&a);assert(!blocks);
}
static void typographic_em_lengths(void) {
    // 正文字号是栅格高度，开启字身基准时 em/rem 缩进与盒尺寸按 body_em 等比换算，不改变字号本身。
    // With body_em active, em/rem indents and box lengths scale by body_em/font_px while font-size stays in raster px.
    static const char html[] =
        "<html id=root><head><style>"
        "p{text-indent:2em;margin-top:1em;padding-left:1rem}"
        "</style></head><body>"
        "<p id=body>正文</p>"
        "<p id=hang style='text-indent:-1em'>悬挂</p>"
        "<p id=small style='font-size:0.75em'>小字</p>"
        "<p id=remp style='text-indent:2rem'>根缩进</p>"
        "<div id=zero style='font-size:0;text-indent:2em;margin-left:1em'></div>"
        "</body></html>";
    re_arena_t a, rules, computed;
    init(&a); init(&rules); init(&computed);
    re_dom_t *dom = NULL;
    assert(parse(&a, html, sizeof(html) - 1, RE_FRAGMENT_HTML_UTF8, 21, &dom) == ESP_OK);
    re_css_t *css = re_css_create(&rules);
    assert(css && re_css_add_dom(css, NULL, 0, dom) == ESP_OK);
    re_css_styles_t *s = NULL;
    re_css_prefs_t prefs = {.font_px = 40, .body_em = 28, .body_ascent = 22, .book_style = true};
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    assert(prop(s, dom, "body", RE_CSS_FONT_SIZE) == CV_PX(40));
    assert(re_css_pixels(prop(s, dom, "body", RE_CSS_TEXT_INDENT), 40, 40, 0, 0) == 56);
    assert(re_css_pixels(prop(s, dom, "body", RE_CSS_MARGIN_T), 40, 40, 0, 0) == 28);
    assert(re_css_pixels(prop(s, dom, "body", RE_CSS_PADDING_L), 40, 40, 0, 0) == 28);
    assert(re_css_pixels(prop(s, dom, "hang", RE_CSS_TEXT_INDENT), 40, 40, 0, 0) == -28);
    assert(prop(s, dom, "small", RE_CSS_FONT_SIZE) == CV_PX(30));
    assert(re_css_pixels(prop(s, dom, "small", RE_CSS_TEXT_INDENT), 30, 40, 0, 0) == 42);
    assert(re_css_pixels(prop(s, dom, "small", RE_CSS_MARGIN_T), 30, 40, 0, 0) == 21);
    assert(re_css_pixels(prop(s, dom, "small", RE_CSS_PADDING_L), 30, 40, 0, 0) == 28);
    assert(re_css_pixels(prop(s, dom, "remp", RE_CSS_TEXT_INDENT), 40, 40, 0, 0) == 56);
    assert(re_css_pixels(prop(s, dom, "zero", RE_CSS_TEXT_INDENT), 0, 40, 0, 0) == 0);
    assert(re_css_pixels(prop(s, dom, "zero", RE_CSS_MARGIN_L), 0, 40, 0, 0) == 0);
    // 根元素缩放字号时，rem 长度仍按根字身等比换算。/ Root font-size scaling propagates to rem lengths via body_em ratio.
    static const char scaled_root[] = "html{font-size:1.25em}";
    assert(re_css_add_sheet(css, scaled_root, sizeof(scaled_root) - 1) == ESP_OK);
    reset(&computed);
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    assert(prop(s, dom, "root", RE_CSS_FONT_SIZE) == CV_PX(50));
    assert(re_css_pixels(prop(s, dom, "remp", RE_CSS_TEXT_INDENT), 50, 50, 0, 0) == 70);
    // body_em 为 0 时退回栅格字号，保持兼容。/ Zero body_em opts out and keeps raster-height em resolution.
    reset(&computed);
    prefs.body_em = 0; prefs.body_ascent = 0;
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    assert(re_css_pixels(prop(s, dom, "remp", RE_CSS_TEXT_INDENT), 50, 50, 0, 0) == 100);
    // 竖排只缩放缩进，不连带压缩盒边距。/ Vertical indent scaling leaves box margins alone.
    reset(&computed);
    prefs.vertical_indent_em = 28;
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    assert(re_css_pixels(prop(s, dom, "remp", RE_CSS_TEXT_INDENT), 50, 50, 0, 0) == 70);
    assert(re_css_pixels(prop(s, dom, "body", RE_CSS_MARGIN_T), 50, 50, 0, 0) == 50);
    reset(&computed); reset(&rules); reset(&a);
    assert(!blocks);
    puts("PASS: typographic body_em baseline for CSS em/rem indent and box lengths");
}
static void css_shorthands_and_borders(void) {
    // 验证 font 简写、多词 background 简写、double/groove 等边框退化以及装饰题头前景归黑。
    // Verify font shorthand, multi-token background shorthand, border-style fallbacks and decorated-heading ink reset.
    static const char html[] =
        "<html><head><style>"
        "div.num3{font:bold 0.85em/1.4 \"Courier New\", \"宋体\", monospace;background:#ddd url(../Images/bg.png) no-repeat top center;}"
        "p.fancy{font:italic small-caps 600 12pt / 20px Georgia, serif;background:url(../Images/vol.jpg) no-repeat center;}"
        "p.bad1{font:12px;background:bogus;} p.bad2{font:bold bold 12px serif;background:red blue;}"
        "td.dbl{border-style:none double none none;border-width:0px 3px 0px 0px;border-color:#000;}"
        "td.mix{border-style:hidden groove ridge inset;} td.out{border-style:outset;}"
        "h2.vol{background:rgba(0,0,0,0.4);color:#fff;}"
        "</style></head><body>"
        "<h2 id=vol class=vol>第一卷 萌芽</h2>"
        "<div id=num3 class=num3><p>任务</p></div>"
        "<p id=fancy class=fancy>Fancy</p>"
        "<p id=bad1 class=bad1>Bad1</p><p id=bad2 class=bad2>Bad2</p>"
        "<table><tr><td id=dbl class=dbl>A</td><td id=mix class=mix>B</td><td id=out class=out>C</td></tr></table>"
        "</body></html>";
    re_arena_t a, rules, computed;
    init(&a); init(&rules); init(&computed);
    re_dom_t *dom = NULL;
    assert(parse(&a, html, sizeof(html) - 1, RE_FRAGMENT_HTML_UTF8, 22, &dom) == ESP_OK);
    re_css_t *css = re_css_create(&rules);
    assert(css && re_css_add_dom(css, NULL, 0, dom) == ESP_OK);
    re_css_styles_t *s = NULL;
    re_css_prefs_t prefs = {.font_px = 40, .book_style = true, .heading_theme = RE_HEADING_DIAMOND};
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    assert(prop(s, dom, "num3", RE_CSS_FONT_WEIGHT) == 700);
    assert(prop(s, dom, "num3", RE_CSS_FONT_ITALIC) == 0);
    assert(re_css_pixels(prop(s, dom, "num3", RE_CSS_FONT_SIZE), 40, 40, 0, 0) == 34);
    assert(re_css_pixels(prop(s, dom, "num3", RE_CSS_LINE_HEIGHT), 34, 40, 34, 0) == 48);
    assert(prop(s, dom, "num3", RE_CSS_FONT_FAMILY) == (int32_t)re_css_family_key("Courier New", 11));
    assert(prop(s, dom, "num3", RE_CSS_BACKGROUND) == 13);
    assert(prop(s, dom, "fancy", RE_CSS_FONT_ITALIC) == 1);
    assert(prop(s, dom, "fancy", RE_CSS_FONT_WEIGHT) == 600);
    assert(re_css_pixels(prop(s, dom, "fancy", RE_CSS_FONT_SIZE), 40, 40, 0, 0) == 16);
    assert(re_css_pixels(prop(s, dom, "fancy", RE_CSS_LINE_HEIGHT), 16, 40, 16, 0) == 20);
    assert(prop(s, dom, "fancy", RE_CSS_FONT_FAMILY) == (int32_t)re_css_family_key("Georgia", 7));
    assert(prop(s, dom, "fancy", RE_CSS_BACKGROUND) == RE_CSS_GRAY_TRANSPARENT);
    assert(prop(s, dom, "bad1", RE_CSS_FONT_SIZE) == CV_PX(40) && prop(s, dom, "bad1", RE_CSS_BACKGROUND) == RE_CSS_GRAY_TRANSPARENT);
    assert(prop(s, dom, "bad2", RE_CSS_FONT_WEIGHT) == 400 && prop(s, dom, "bad2", RE_CSS_BACKGROUND) == RE_CSS_GRAY_TRANSPARENT);
    assert(prop(s, dom, "dbl", RE_CSS_BORDER_STYLE_T) == RE_CSS_BORDER_NONE &&
           prop(s, dom, "dbl", RE_CSS_BORDER_STYLE_R) == RE_CSS_SOLID &&
           prop(s, dom, "dbl", RE_CSS_BORDER_STYLE_B) == RE_CSS_BORDER_NONE &&
           prop(s, dom, "dbl", RE_CSS_BORDER_STYLE_L) == RE_CSS_BORDER_NONE);
    assert(prop(s, dom, "mix", RE_CSS_BORDER_STYLE_T) == RE_CSS_BORDER_NONE &&
           prop(s, dom, "mix", RE_CSS_BORDER_STYLE_R) == RE_CSS_SOLID &&
           prop(s, dom, "mix", RE_CSS_BORDER_STYLE_B) == RE_CSS_SOLID &&
           prop(s, dom, "mix", RE_CSS_BORDER_STYLE_L) == RE_CSS_SOLID);
    assert(prop(s, dom, "out", RE_CSS_BORDER_STYLE_T) == RE_CSS_SOLID);
    // 装饰题头清除原底色后同步将白字归黑，避免在白底隐身。
    // Decorated heading clears its backdrop and resets white text to black.
    assert(re_css_heading(s) == anchor(dom, "vol"));
    assert(prop(s, dom, "vol", RE_CSS_BACKGROUND) == RE_CSS_GRAY_TRANSPARENT && prop(s, dom, "vol", RE_CSS_COLOR) == 0);
    reset(&computed); reset(&rules); reset(&a);
    assert(!blocks);
    puts("PASS: font/background shorthands, border-style fallbacks and decorated-heading contrast");
}
static void css_torture(void) {
    re_arena_t arena, style, rules;
    init(&arena); init(&style); init(&rules);
    const char x[] = "<p id=one style='width:50%'><b>A</b><span class=one>B</span><span>C</span>";
    re_dom_t *dom;
    assert(parse(&arena, x, sizeof(x)-1, RE_FRAGMENT_HTML_UTF8, 1, &dom) == ESP_OK);
    char raw[40960] = {0};
    static const char pattern[] = "p,#one,.one {font-size:1em; color:#111} ";
    for (size_t off = 0; off + sizeof(pattern) < sizeof(raw); off += sizeof(pattern) - 1) {
        memcpy(raw + off, pattern, sizeof(pattern));
    }
    size_t len = strlen(raw);
    calls = 0;
    re_css_t *css = re_css_create(&rules);
    assert(css && re_css_add_sheet(css, raw, len) == ESP_OK);
    size_t used = calls;
    assert(used > 3);
    reset(&rules);
    for (size_t f = 1; f < used; ++f) {
        calls = 0; fail_after = f; css = re_css_create(&rules);
        assert(css && re_css_add_sheet(css,"p{color:#000}",13) == ESP_OK);
        size_t baseline = live_bytes;
        assert(re_css_add_sheet(css, raw, len) == ESP_ERR_NO_MEM && re_css_rule_count(css) == 1);
        assert(live_bytes == baseline);
        fail_after = SIZE_MAX;
        assert(re_css_add_sheet(css,"p{color:red}",12) == ESP_OK && re_css_rule_count(css) == 2);
        reset(&rules);
    }
    re_css_styles_t *old = NULL;
    fail_after = 0; calls = 0;
    assert(re_css_compute(&style, NULL, dom, NULL, &old) == ESP_ERR_NO_MEM && !old);
    fail_after = SIZE_MAX;
    css = re_css_create(&rules); assert(css);
    assert(re_css_add_sheet(css, raw, RE_CSS_SHEET_LIMIT + 1) == ESP_ERR_INVALID_SIZE);
    assert(re_css_add_sheet(css, raw, len) == ESP_OK);
    unsigned old_n = re_css_rule_count(css);
    size_t baseline = live_bytes;
    assert(re_css_add_sheet(css, raw, len) == ESP_ERR_INVALID_SIZE && re_css_rule_count(css) == old_n);
    assert(live_bytes == baseline);
    reset(&rules);
    const char alphabet[] = "p#one,span.one + .x:before:-0%{};\\/*[]\r\\\"' @media!rgb()==~<1more\x80";
    for (unsigned i = 0; i < 2000; ++i) {
        size_t n = rng() % 1200;
        css = re_css_create(&rules); assert(css);
        for (size_t j = 0; j < n; ++j) raw[j] = alphabet[rng() % (sizeof(alphabet) - 1u)];
        assert(re_css_add_sheet(css, raw, n) == ESP_OK);
        re_css_styles_t *s = NULL;
        assert(re_css_compute(&style, css, dom, NULL, &s) == ESP_OK && re_css_unique_styles(s));
        reset(&style); reset(&rules);
    }
    reset(&arena);
    assert(!blocks);
    puts("PASS: damaged/missing author sheets, atomic rule and style publication, bounded rules, 2000 deterministic CSS mutations");
}

typedef struct { re_css_t *css; unsigned seen, early, late; } css_slices_t;
static esp_err_t css_on_slice(void *ctx, const re_html_slice_t *slice) {
    css_slices_t *s = ctx;
    re_arena_t arena; init(&arena);
    assert(re_css_add_dom(s->css, NULL, 0, slice->dom) == ESP_OK);
    re_css_styles_t *styles = NULL;
    assert(re_css_compute(&arena, s->css, slice->dom, NULL, &styles) == ESP_OK);
    uint32_t a = anchor(slice->dom, "early"), b = anchor(slice->dom, "late");
    if (a) {
        ++s->early;
        assert(prop(styles, slice->dom, "early", RE_CSS_COLOR) == 3);
        assert(prop(styles, slice->dom, "early", RE_CSS_FONT_WEIGHT) == 700);
    }
    if (b) {
        ++s->late;
        assert(prop(styles, slice->dom, "late", RE_CSS_COLOR) == 5);
        assert(prop(styles, slice->dom, "late", RE_CSS_FONT_WEIGHT) == 700);
    }
    ++s->seen;
    reset(&arena);
    return ESP_OK;
}
static void css_slices(void) {
    // 让 <style> 横跨软切片边界，再在正文父节点内切一刀，验证没有错误的首尾匹配。
    // Put <style> across a soft boundary, then cut inside the body parent to check edge selectors.
    const char sheet[] = "<style>p{font-weight:bold} p:first-child{color:#333} p:last-child{color:#555}/*";
    size_t head_n = 262100 + strlen(sheet) + 2500;
    char *head = malloc(head_n + 64);
    assert(head);
    memset(head, 'x', head_n);
    const char start[] = "<html><head><!--";
    memcpy(head, start, sizeof(start) - 1);
    memcpy(head + 262097, "-->", 3);
    memcpy(head + 262100, sheet, strlen(sheet));
    strcpy(head + head_n, "*/</style></head><body><div><p id=early>First</p>");
    char row[1025]; memset(row, 'x', sizeof(row) - 1); row[sizeof(row)-1] = 0;
    large_book_t book = {.head = head, .row = row, .tail = "<p id=late>Last</p></div></body></html>", .count = 260, .step = 31};
    const re_doc_ops_t ops = {.count = fake_count, .kind = fake_kind, .stream = huge_stream};
    re_doc_t d = {.ops = &ops, .state = &book};
    re_arena_t rules; init(&rules);
    css_slices_t probe = {.css = re_css_create(&rules)};
    assert(probe.css && re_html_walk_slices(&d, 0, css_on_slice, &probe) == ESP_OK);
    // 密集文本预算可提前切片；规则条数和首尾各一次仍是固定契约。
    // Dense text may cut early; rule count and exactly one early/late target remain the contract.
    assert(probe.seen >= 3 && probe.early == 1 && probe.late == 1 && re_css_rule_count(probe.css) == 3);
    reset(&rules); free(head);
    assert(!blocks);
    puts("PASS: embedded style sheet survives a soft slice boundary; no false first/last element matches");
}
static void woff_set(uint8_t *p, uint32_t n) {
    p[0] = (uint8_t)(n >> 24); p[1] = (uint8_t)(n >> 16); p[2] = (uint8_t)(n >> 8); p[3] = (uint8_t)n;
}
static uint32_t woff_sum(const uint8_t *p, size_t n) {
    uint32_t sum = 0;
    for (size_t i = 0; i < n; ++i) sum += (uint32_t)p[i] << ((3 - i % 4) * 8);
    return sum;
}
static void woff(void) {
    // 两表按非字母顺序存储；头表未压缩，另一表由宿主 zlib 写入。
    // Physical order differs from tag order; head is raw and a second table is compressed by host zlib.
    uint8_t payload[999] = {0}, head[54] = {0}, buf[288] = {0}, sfnt[1100] = {0};
    woff_set(head, 0x10000u); memcpy(head + 12, "\x5f\x0f\x3c\xf5", 4); woff_set(head + 8, 12345u);
    for (size_t i = 0; i < sizeof(payload); ++i) payload[i] = (uint8_t)(i / 75);
    uLongf csize = 127;
    assert(compress2(buf + 84, &csize, payload, sizeof(payload), 6) == Z_OK && csize < 127);
    uint32_t head_at = (84 + (uint32_t)csize + 3u) & ~3u, end = head_at + 56;
    uint32_t raw_size = 44 + 1000 + 56;
    memcpy(buf, "wOFF", 4); woff_set(buf + 4, 0x10000u); woff_set(buf + 8, end); buf[13] = 2;
    woff_set(buf + 16, raw_size);
    memcpy(buf + 44, "head", 4); woff_set(buf + 48, head_at); woff_set(buf + 52, sizeof(head));
    woff_set(buf + 56, sizeof(head)); woff_set(buf + 60, woff_sum(head, sizeof(head)) - 12345u);
    memcpy(buf + 64, "name", 4); woff_set(buf + 68, 84); woff_set(buf + 72, (uint32_t)csize);
    woff_set(buf + 76, sizeof(payload)); woff_set(buf + 80, woff_sum(payload, sizeof(payload)));
    memcpy(buf + head_at, head, sizeof(head));
    size_t size = 0;
    assert(re_woff1_size(buf, end, 4096, &size) == ESP_OK && size == raw_size);
    assert(re_woff1_size(buf, end, size - 1, &size) == ESP_ERR_INVALID_SIZE && size == raw_size);
    assert(re_woff1_size(buf, end - 1, 4096, &size) == ESP_ERR_INVALID_SIZE);
    assert(re_woff1_unpack(buf, end, sfnt, size - 1, 0) == ESP_ERR_INVALID_SIZE);
    assert(re_woff1_unpack(buf, end, sfnt, size, 0) == ESP_OK && !blocks);
    assert(!memcmp(sfnt, "\0\1\0\0\0\2\0\x20\0\1\0\0head", 16));
    assert(!memcmp(sfnt + 44, payload, sizeof(payload)) && !sfnt[1043]);
    assert(woff_sum(sfnt, size) == 0xb1b0afbAu);
    uint32_t overlap = head_at - 4;
    woff_set(buf + 48, overlap);
    assert(re_woff1_size(buf, end, 4096, &size) == ESP_ERR_INVALID_RESPONSE);
    woff_set(buf + 48, head_at);
    buf[84] ^= 0xff;
    assert(re_woff1_unpack(buf, end, sfnt, size, 0) == ESP_ERR_INVALID_CRC && !blocks);
    buf[84] ^= 0xff;
    buf[60] ^= 0x01;
    assert(re_woff1_unpack(buf, end, sfnt, size, 0) == ESP_ERR_INVALID_CRC && !blocks);
    buf[60] ^= 0x01;
    calls = 0; fail_after = 0;
    assert(re_woff1_unpack(buf, end, sfnt, size, 0) == ESP_ERR_NO_MEM && !blocks);
    fail_after = SIZE_MAX;
    for (unsigned i = 0; i < 1800; ++i) {
        unsigned pos = rng() % end;
        uint8_t old = buf[pos]; buf[pos] ^= (uint8_t)rng();
        size_t output;
        if (re_woff1_size(buf, end, sizeof(sfnt), &output) == ESP_OK) (void)re_woff1_unpack(buf, end, sfnt, output, 0);
        buf[pos] = old;
        assert(!blocks);
    }
    puts("PASS: WOFF1 raw and deflate tables, SFNT checksum, limits, faults and 1800 envelope mutations");
}

typedef struct { re_dom_t *notes; unsigned calls; esp_err_t fail; } note_loader_t;
static esp_err_t notes_load(void *ctx, uint16_t origin, const char *href, re_note_destination_t *out) {
    note_loader_t *l = ctx;
    assert(origin == 7);
    ++l->calls;
    if (l->fail) return l->fail;
    if (strncmp(href, "../notes/notes.xhtml#", 21)) return ESP_ERR_NOT_FOUND;
    *out = (re_note_destination_t){.dom = l->notes, .fragment = 12, .path = "OPS/notes/notes.xhtml"};
    return ESP_OK;
}
static void notes_and_history(void) {
    static const char src[] = "<html><body><p id=paragraph>Test <span role=doc-noteref><a id=from href='#one'>注1</a></span> "
        "<a id=image href='#two'><img id=icon src='star.png' width=18 height=18></a> "
        "<a id=away href='../notes/notes.xhtml#%E8%A8%BB'>See note</a> <a id=jump href='#title'><sup>[4]</sup></a> "
        "<a id=plain href='#heading-foot'>ordinary</a> <a id=empty href='#bare'>*</a> "
        "<a id=bad href='../missing.xhtml#404'>404</a> <a id=http href='https://example.org/n#one'>web</a>"
        "<a id=note-text href='#tail'>†</a></p><h2 id=title>Part Four</h2>"
        "<p id=heading-foot>not a note</p><aside epub:type=footnote id=one><p>First <b>bold</b></p>"
        "<p>Second <a id=back href='#from'>↑</a></p></aside>"
        "<ol><li id=two><a id=number>[2]</a>Second note <img src=p.png></li></ol>"
        "<a id=bare></a><p>[3] Lift this paragraph <a href='#title'>related chapter</a>.</p>"
        "<p id=tail>† Last short note.</p></body></html>";
    static const char notes[] = "<html><body><p><a id='註'></a>First paragraph of a cross-document note.</p>"
        "<p idless>Continuing paragraph <a id=return href='../main/ch.xhtml#from'>return</a>"
        "<a id=related href='../main/ch.xhtml#title'>a related chapter</a>.</p>"
        "<p><a id=other></a>Next distinct note.</p></body></html>";
    re_arena_t a,b; init(&a); init(&b);
    re_dom_t *s,*t;
    assert(parse(&a, src, sizeof(src)-1, RE_FRAGMENT_HTML_UTF8, 7, &s) == ESP_OK);
    assert(parse(&b, notes, sizeof(notes)-1, RE_FRAGMENT_HTML_UTF8, 5, &t) == ESP_OK);
    note_loader_t l = {.notes = t};
    re_note_result_t r;
    const char *path = "OPS/main/ch.xhtml";
    assert(re_footnote_resolve(s, 7, path, anchor(s,"from"), notes_load, &l, &r) == ESP_OK);
    assert(r.kind == RE_LINK_NOTE && r.tier == RE_NOTE_SEMANTIC && !l.calls && r.view.first == anchor(s,"one"));
    assert(re_footnote_excluded(&r.view, anchor(s,"back")) && re_footnote_excluded(&r.view,node(s,anchor(s,"back"))->first_child));
    assert(re_xpointer_resolve(s,7,&r.landing).node == anchor(s,"one"));
    assert(re_footnote_resolve(s, 7, path, anchor(s,"icon"), notes_load, &l, &r) == ESP_OK);
    assert(r.kind == RE_LINK_NOTE && r.tier == RE_NOTE_SHAPE && r.view.first == anchor(s,"two") && !l.calls);
    assert(re_footnote_resolve(s, 7, path, anchor(s,"jump"), notes_load, &l, &r) == ESP_OK);
    assert(r.kind == RE_LINK_JUMP && re_xpointer_resolve(s, 7, &r.landing).node == anchor(s,"title"));
    assert(re_footnote_resolve(s, 7, path, anchor(s,"plain"), notes_load, &l, &r) == ESP_OK && r.kind == RE_LINK_JUMP);
    assert(re_footnote_resolve(s, 7, path, anchor(s,"empty"), notes_load, &l, &r) == ESP_OK);
    assert(r.kind == RE_LINK_NOTE && r.view.first != anchor(s,"bare") && node(s,r.view.first)->tag == RE_TAG_P);
    assert(re_footnote_resolve(s, 7, path, anchor(s,"note-text"), notes_load, &l, &r) == ESP_OK && r.kind == RE_LINK_NOTE);
    assert(re_footnote_resolve(s, 7, path, anchor(s,"http"), notes_load, &l, &r) == ESP_OK && r.kind == RE_LINK_EXTERNAL && !l.calls);
    assert(re_footnote_resolve(s, 7, path, anchor(s,"away"), notes_load, &l, &r) == ESP_OK && l.calls == 1);
    assert(r.kind == RE_LINK_NOTE && r.tier == RE_NOTE_TARGET && r.view.dom == t && r.view.first != r.view.last);
    assert(re_footnote_excluded(&r.view, anchor(t,"return")) && !re_footnote_excluded(&r.view,anchor(t,"related")));
    assert(re_xpointer_resolve(t,12,&r.landing).node == anchor(t,"註"));
    assert(r.view.last != node(t,anchor(t,"other"))->parent);
    assert(re_footnote_resolve(s, 7, path, anchor(s,"bad"), notes_load, &l, &r) == ESP_OK && r.kind == RE_LINK_MISSING && l.calls == 2);
    l.fail = ESP_ERR_NO_MEM;
    assert(re_footnote_resolve(s, 7, path, anchor(s,"away"), notes_load, &l, &r) == ESP_ERR_NO_MEM && r.kind == RE_LINK_MISSING);
    re_nav_stack_t history = {0};
    re_xpointer_t x, peek, wrong = {.path_len = 58};
    assert(!re_nav_peek(&history, &peek) && !re_nav_push(&history, &wrong));
    for (unsigned i = 0; i < 20; ++i) {
        assert(re_xpointer_make(s,(uint16_t)i,anchor(s,"title"),0,&x));
        assert(re_nav_push(&history,&x) && re_nav_push(&history,&x));
    }
    assert(history.count == RE_NAV_HISTORY);
    for (unsigned n = 20; n > 4; --n) {
        assert(re_nav_peek(&history,&peek) && !re_nav_consume(&history,&wrong) && peek.fragment == n-1);
        assert(re_nav_consume(&history,&peek));
    }
    assert(!re_nav_peek(&history,&peek));
    re_nav_clear(&history);
    reset(&a); reset(&b); assert(!blocks);
    puts("PASS: explicit, shaped and target-side notes; multi-paragraph borrowed view, actual backlinks only, external/missing links and 16-step return history");
}

typedef struct { uint32_t n, fail; bool failed; } replay_test_t;
static esp_err_t draw_test(void *ctx, const re_page_t *p, const re_paint_cmd_t *c) {
    assert(re_page_styles(p) == NULL && re_page_dom(p));
    replay_test_t *r = ctx;
    if (r->n == r->fail && !r->failed) { r->failed = true; return ESP_ERR_NOT_SUPPORTED; }
    assert(c->aux == r->n++);
    return ESP_OK;
}
static void commands(void) {
    const char src[] = "<html><body><p id=main>始<a id=small href='#note'><img id=image src=icon.png></a><a id=large href='#note'>B</a></p><p id=note>Note</p></body></html>";
    re_arena_t dom, render; init(&dom); init(&render);
    re_dom_t *d;
    assert(parse(&dom, src, sizeof(src)-1, RE_FRAGMENT_HTML_UTF8, 3, &d) == ESP_OK);
    re_page_t *page = re_page_create(&render, d, NULL, 112, 684, 1216);
    assert(page && re_page_command_count(page) == 0 && !re_page_hit(page,0,0));
    const uint32_t text = node(d,anchor(d,"main"))->first_child, small = anchor(d,"small"), large = anchor(d,"large");
    re_paint_cmd_t c = {.kind = RE_PAINT_RECT_FILL, .gray = 15, .box = {0,0,684,1216}};
    assert(re_page_append(page,&c) == ESP_OK);
    c = (re_paint_cmd_t){.kind = RE_PAINT_TEXT_RUN,.gray = 0,.box = {45,45,20,24},.node=text,.length=1,.aux=1,.baseline=64};
    assert(re_page_append(page,&c) == ESP_ERR_INVALID_ARG);
    c.length=3;
    assert(re_page_append(page,&c) == ESP_OK);
    for (uint32_t i = 2; i < 200; ++i) { c.aux = (uint16_t)i; assert(re_page_append(page,&c) == ESP_OK); }
    re_xpointer_t start;
    assert(re_page_start(page,&start) && start.fragment==112 && re_xpointer_resolve(d,112,&start).node==text);
    assert(re_page_add_hit(page,small,(re_rect_t){1,5,18,18},true) == ESP_OK);
    assert(re_page_add_hit(page,large,(re_rect_t){21,5,18,18},false) == ESP_OK);
    assert(re_page_add_hit(page,large,(re_rect_t){39,5,9,18},false) == ESP_OK);
    assert(re_page_hit_count(page)==2);
    assert(re_page_hit(page,0,0) == small && re_page_hit(page,-20,10) == small && re_page_hit(page,3,24) == small && re_page_hit(page,57,61) == small);
    assert(re_page_hit(page,21,10) == large && re_page_hit(page,47,10) == large);
    assert(!re_page_hit(page,58,61) && !re_page_hit(page,57,62) && !re_page_hit(page,684,0));
    re_paint_cursor_t cursor;
    re_paint_begin(page,&cursor);
    bool done=false;
    replay_test_t test = {.fail=77};
    assert(re_paint_replay(&cursor,10,draw_test,&test,&done) == ESP_ERR_INVALID_ARG);
    re_page_seal(page);
    assert(re_page_append(page,&c) == ESP_ERR_INVALID_ARG);
    size_t old_calls = calls, old_blocks = blocks;
    assert(re_paint_replay(&cursor,0,draw_test,&test,&done) == ESP_OK && !done && !test.n);
    assert(re_paint_replay(&cursor,199,draw_test,&test,&done) == ESP_ERR_NOT_SUPPORTED && !done && test.n == 77);
    while (!done) assert(re_paint_replay(&cursor,5,draw_test,&test,&done) == ESP_OK);
    assert(test.n == re_page_command_count(page) && test.n==200 && calls==old_calls && blocks==old_blocks);
    // 单命令与热区在 512 字节内驻留；更小的配额失败时完整回卷。
    // A small retained page fits within 512 bytes; a smaller budget rolls back on failure.
    re_page_t *short_page=re_page_create(&render,d,NULL,112,684,1216);
    assert(short_page);
    c.aux=0;
    assert(re_page_append(short_page,&c)==ESP_OK);
    assert(re_page_add_hit(short_page,small,(re_rect_t){1,5,18,18},true)==ESP_OK);
    re_page_seal(short_page);
    re_arena_t small_storage;
    const re_page_t *copy=page;
    re_arena_init(&small_storage,RE_ARENA_BLOCK_SMALL,512,0);
    assert(re_page_clone(&small_storage,page,&copy)==ESP_ERR_NO_MEM && copy==page && !small_storage.committed);
    assert(re_page_clone(&small_storage,short_page,&copy)==ESP_OK && copy!=short_page);
    reset(&render);
    assert(re_page_hit(copy,3,24)==small && re_page_hit_count(copy)==1);
    assert(re_page_start(copy,&start) && re_xpointer_resolve(d,112,&start).node==text);
    re_paint_begin(copy,&cursor);test=(replay_test_t){.fail=UINT32_MAX};
    assert(re_paint_replay(&cursor,1,draw_test,&test,&done)==ESP_OK && done && test.n==1);
    reset(&small_storage); reset(&dom); assert(!blocks);
    puts("PASS: compact page commands, UTF-8 boundaries, expanded symmetric hits and cost-free replay slices with retry");
}
typedef struct { size_t decoded; bool fail; } cache_test_t;
static esp_err_t small_decode(void *ctx, re_img_key_t key, uint8_t *dst, size_t bytes, uint16_t stride) {
    cache_test_t *t=ctx;
    assert(stride==(key.width+1)/2 && bytes==stride*(unsigned)key.height);
    ++t->decoded;
    if (t->fail) return ESP_ERR_INVALID_CRC;
    memset(dst,(uint8_t)key.resource,bytes);
    return ESP_OK;
}
static void small_cache(void) {
    re_img_cache_t c={0};
    cache_test_t test={0};
    re_img_key_t k={.resource=100,.width=19,.height=18};
    re_img_view_t v;
    assert(!re_img_cache_find(&c,k,&v));
    for (unsigned i=0;i<200;++i) assert(re_img_cache_prepare(&c,k,small_decode,&test)==ESP_OK);
    assert(re_img_cache_find(&c,k,&v) && test.decoded==1 && v.stride==10 && c.used==180 && v.data[0]==100);
    uint32_t age=c.counter;
    assert(re_img_cache_find(&c,k,&v) && c.counter==age);
    for (unsigned i=1;i<RE_IMG_CACHE_COUNT;++i) {
        k.resource=100+i;
        assert(re_img_cache_prepare(&c,k,small_decode,&test)==ESP_OK);
    }
    k.resource=100; c.counter=UINT32_MAX;
    assert(re_img_cache_prepare(&c,k,small_decode,&test)==ESP_OK && c.counter < 50);
    k.resource=200;
    assert(re_img_cache_prepare(&c,k,small_decode,&test)==ESP_OK && test.decoded==17);
    k.resource=101; assert(!re_img_cache_find(&c,k,&v));
    k.resource=100; assert(re_img_cache_find(&c,k,&v));
    re_img_cache_reset(&c);
    assert(!c.used && !blocks);
    k.width=k.height=256;
    for (unsigned i=1;i<=16;++i) { k.resource=i; assert(re_img_cache_prepare(&c,k,small_decode,&test)==ESP_OK); }
    assert(c.used==RE_IMG_CACHE_BYTES && blocks==8);
    k.resource=16; assert(re_img_cache_find(&c,k,&v));
    k.resource=8; assert(!re_img_cache_find(&c,k,&v));
    test.fail=true; k.resource=555;
    assert(re_img_cache_prepare(&c,k,small_decode,&test)==ESP_ERR_INVALID_CRC && !re_img_cache_find(&c,k,&v));
    calls=0; fail_after=0;
    assert(re_img_cache_prepare(&c,k,small_decode,&test)==ESP_ERR_NO_MEM && !re_img_cache_find(&c,k,&v));
    fail_after=SIZE_MAX;
    re_img_cache_reset(&c); assert(!blocks);
    puts("PASS: 200 uses decode once, immutable replay lookups, 16-entry/256 KiB LRU, wraparound and faults");
}

typedef struct {
    re_paint_cmd_t cmd[1024]; uint32_t page[1024];
    unsigned used, pages, hit;
    uint32_t icon, link;
    re_xpointer_t position[64];
    bool cancel;
} geometry_test_t;
static esp_err_t capture_box(void *ctx, const re_page_t *page, const re_paint_cmd_t *c) {
    geometry_test_t *p=ctx;
    assert(p->used<sizeof(p->cmd)/sizeof(*p->cmd));
    p->page[p->used]=p->pages;p->cmd[p->used++]=*c;
    if(c->kind==RE_PAINT_INLINE_IMG && c->node==p->icon){
        assert(re_page_hit(page,c->box.x,c->box.y)==p->link);
        assert(re_page_hit(page,c->box.x,c->box.y+c->box.h+4)==p->link);
        ++p->hit;
    }
    return ESP_OK;
}
static esp_err_t page_capture(void *ctx, uint32_t page, const re_page_t *output) {
    geometry_test_t *p=ctx;
    assert(page==p->pages&&p->pages<sizeof(p->position)/sizeof(*p->position));
    assert(re_page_start(output,&p->position[p->pages]));
    re_paint_cursor_t c;
    re_paint_begin(output,&c);
    bool done=false;
    while(!done)assert(re_paint_replay(&c,17,capture_box,p,&done)==ESP_OK);
    ++p->pages;
    return p->cancel?ESP_ERR_NOT_SUPPORTED:ESP_OK;
}
static const re_paint_cmd_t *find_cmd(const geometry_test_t *p,unsigned kind,uint32_t node,unsigned *where) {
    for(unsigned i=0;i<p->used;++i) if(p->cmd[i].kind==kind&&p->cmd[i].node==node){if(where)*where=i;return &p->cmd[i];}
    return NULL;
}
static re_glyph_metrics_t fixed_justify_glyph(void *ctx,const re_style_t *style,uint32_t cp) {
    (void)ctx;(void)style;(void)cp;
    return (re_glyph_metrics_t){.advance=12,.ascent=12,.descent=2};
}
static bool fixed_ink(void *ctx,const re_style_t *style,uint32_t cp,int edges[2]) {
    (void)ctx;(void)style;
    bool closer=cp==0xff1f || cp==0xff01;
    edges[0]=closer?5:0;edges[1]=closer?7:10;
    return true;
}
// 只在段首去掉文字缩进，跨标签保留坐标，段中与特殊段落不动。
// Trim only leading prose indentation across tags, keeping source offsets, interior spaces and special blocks.
static void prose_indent(void) {
    static const char html[]="<body><p style='text-indent:4em'><span id=pad> \t&nbsp;　</span>"
        "<b id=body>　甲　乙</b><br><span id=br>　丙</span></p><p id=second>　　丁</p>"
        "<p id=center style='text-align:center'>　中</p><p id=right style='text-align:right'>　右</p>"
        "<div class=poem><p id=verse>　诗</p></div><p id=pre style='white-space:pre-wrap'>　留</p>"
        "<blockquote><p id=quote>　引</p></blockquote><p><span id=fixed style='white-space:pre'>　格</span></p></body>";
    re_arena_t a,b;init(&a);init(&b);
    re_dom_t *d=NULL;re_css_styles_t *s=NULL;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,1,&d)==ESP_OK);
    const re_layout_geometry_t g={.width=600,.height=600,.left=7,.top=11};
    geometry_test_t *seen=calloc(1,sizeof(*seen));assert(seen);
    for(int indent=0;indent<=32;indent+=32)for(int vertical=0;vertical<2;++vertical){
        re_css_prefs_t prefs={.book_style=true,.reader_margins=true,.font_px=16,.force_indent=true,
                              .paragraph_indent=RE_CSS_LENGTH(indent,RE_CSS_PX)};
        reset(&b);assert(re_css_compute(&b,NULL,d,&prefs,&s)==ESP_OK);
        memset(seen,0,sizeof(*seen));
        assert((vertical?re_layout_v(d,s,0,&g,NULL,page_capture,seen):
                re_layout_h(d,s,0,NULL,&g,NULL,page_capture,seen))==ESP_OK && seen->pages==1);
        assert(!find_cmd(seen,RE_PAINT_TEXT_RUN,node(d,anchor(d,"pad"))->first_child,NULL));
        const char *ids[]={"body","second","br","center","right","verse","pre","quote","fixed"};
        for(unsigned i=0;i<sizeof(ids)/sizeof(*ids);++i){
            uint32_t leaf=node(d,anchor(d,ids[i]))->first_child;
            const re_paint_cmd_t *c=find_cmd(seen,RE_PAINT_TEXT_RUN,leaf,NULL);assert(c);
            assert(c->offset==(i==0?3u:i==1?6u:0u));
            assert(c->length==node(d,leaf)->text_len-c->offset);
            if(i<3)assert((vertical?c->box.y-g.top:c->box.x-g.left)==(i==2?0:indent));
            if(!i){
                re_xp_target_t target=re_xpointer_resolve(d,0,&seen->position[0]);
                assert(target.match==RE_XP_EXACT && target.node==leaf && target.offset==3);
            }
        }
    }
    // 书内样式下区分未声明、继承、显式清零和印刷空格，换行不重复缩进。
    // Distinguish missing, inherited and zero indents from printed spaces; a line break never repeats the indent.
    static const char authored[]="<body><p id=none>甲</p><div style='text-indent:2em'>"
        "<p id=css>乙<br><span id=next>丙</span></p><p id=zero style='text-indent:0'>　　丁</p></div></body>";
    reset(&b);reset(&a);
    assert(parse(&a,authored,sizeof(authored)-1,RE_FRAGMENT_HTML_UTF8,1,&d)==ESP_OK);
    re_css_prefs_t book={.font_px=16,.book_style=true,.reader_margins=true,.paragraph_indent=RE_CSS_LENGTH(48,RE_CSS_PX)};
    assert(re_css_compute(&b,NULL,d,&book,&s)==ESP_OK);
    for(int vertical=0;vertical<2;++vertical){
        memset(seen,0,sizeof(*seen));
        assert((vertical?re_layout_v(d,s,0,&g,NULL,page_capture,seen):
                re_layout_h(d,s,0,NULL,&g,NULL,page_capture,seen))==ESP_OK && seen->pages==1);
        const char *ids[]={"none","css","next","zero"};
        for(unsigned i=0;i<sizeof(ids)/sizeof(*ids);++i){
            uint32_t leaf=node(d,anchor(d,ids[i]))->first_child;
            const re_paint_cmd_t *c=find_cmd(seen,RE_PAINT_TEXT_RUN,leaf,NULL);
            assert(c && !c->offset && (vertical?c->box.y-g.top:c->box.x-g.left)==(i==1?32:0));
        }
    }
    // 切片开头的续段不是新段，既不删空格也不重新缩进。
    // A continued paragraph at a slice boundary retains its spaces and never re-indents.
    reset(&b);reset(&a);d=re_dom_create(&a);
    uint32_t p,leaf;
    assert(d && re_dom_add_element(d,0,RE_TAG_P,NULL,0,RE_NODE_CONTINUED,0,&p)==ESP_OK);
    assert(re_dom_set_attr(d,p,"style",5,"text-indent:2em",15)==ESP_OK);
    assert(re_dom_add_text(d,p,"　续",6,0,&leaf)==ESP_OK && re_dom_seal(d)==ESP_OK);
    re_css_prefs_t prefs={.font_px=16,.force_indent=true,.paragraph_indent=RE_CSS_LENGTH(32,RE_CSS_PX)};
    for(int styled=0;styled<2;++styled){
        reset(&b);
        assert(re_css_compute(&b,NULL,d,styled?&book:&prefs,&s)==ESP_OK);
        for(int vertical=0;vertical<2;++vertical){
            memset(seen,0,sizeof(*seen));
            assert((vertical?re_layout_v(d,s,0,&g,NULL,page_capture,seen):
                    re_layout_h(d,s,0,NULL,&g,NULL,page_capture,seen))==ESP_OK);
            const re_paint_cmd_t *c=find_cmd(seen,RE_PAINT_TEXT_RUN,leaf,NULL);
            assert(c && !c->offset && c->length==6 && (vertical?c->box.y==g.top:c->box.x==g.left));
        }
    }
    free(seen);reset(&b);reset(&a);assert(!blocks);
    puts("PASS: horizontal/vertical prose indentation replaces authored blanks without moving source coordinates");
}
static void body_closers(void) {
    // 连标跨节点；回退、只裁白、微收字距和借用真实右边距分别覆盖。
    // Exercise retreat, side bearings, tracking and real margin slack across adjacent text nodes.
    static const char html[]="<p>甲乙丙丁？<span>！</span></p>";
    re_arena_t a,b;init(&a);init(&b);
    re_dom_t *d=NULL;re_css_styles_t *s=NULL;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,1,&d)==ESP_OK);
    re_layout_metrics_t m={.glyph=fixed_justify_glyph,.horizontal_ink=fixed_ink};
    geometry_test_t *seen=calloc(1,sizeof(*seen));assert(seen);
    for(int margin=0;margin<=1;++margin){
        re_css_prefs_t pref={.font_px=24,.body_em=16,.body_ascent=13,.line_percent=150,.force_space=true,.margin_right=margin};
        assert(re_css_compute(&b,NULL,d,&pref,&s)==ESP_OK);
        for(int cap=55;cap<=72;++cap){
            re_layout_geometry_t g={.width=cap,.height=160};
            memset(seen,0,sizeof(*seen));
            assert(re_layout_h(d,s,0,NULL,&g,&m,page_capture,seen)==ESP_OK && seen->pages==1);
            const re_paint_cmd_t *last=&seen->cmd[seen->used-1];
            bool fit=cap+margin>=57;
            assert((last->baseline==seen->cmd[0].baseline)==fit && last->length==3);
            unsigned bytes=0;
            for(unsigned i=0;i<seen->used;++i){
                const re_paint_cmd_t *c=&seen->cmd[i];
                bytes+=c->length;
                if(bytes>9)assert(c->baseline==last->baseline);
                assert(c->box.x+c->box.w<=cap+margin);
                if(!fit)assert(!c->aux);
            }
            assert(bytes==18 && (!fit || last->box.x+last->box.w==(cap<57?57:cap)));
        }
    }
    free(seen);reset(&b);reset(&a);assert(!blocks);
}
static void body_last_line(void) {
    // 24 px 行高，基线 17，下伸 2，安全区 2。最后一行只可省下 3 px。
    // Pitch 24, baseline 17, descent 2, safety 2. Only 3 px can be omitted from the last line.
    static const char html[]="<p>甲</p><p>乙</p><p>丙</p><p>丁</p>";
    re_arena_t a,b;init(&a);init(&b);
    re_dom_t *d=NULL;re_css_styles_t *s=NULL;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,1,&d)==ESP_OK);
    re_css_prefs_t pref={.font_px=24,.body_em=16,.body_ascent=13,.line_percent=150,.force_space=true};
    assert(re_css_compute(&b,NULL,d,&pref,&s)==ESP_OK);
    re_layout_metrics_t m={.glyph=fixed_justify_glyph};
    geometry_test_t *seen=calloc(1,sizeof(*seen));assert(seen);
    for(unsigned available=68;available<=72;++available){
        re_layout_geometry_t g={.width=160,.height=available+10,.top=4,.bottom=6};
        memset(seen,0,sizeof(*seen));
        assert(re_layout_h(d,s,0,NULL,&g,&m,page_capture,seen)==ESP_OK);
        assert(seen->pages==2 && seen->used==4 && seen->page[2]==(available<69) && seen->page[3]==1);
        for(unsigned i=0;i<4;++i){
            const re_paint_cmd_t *c=&seen->cmd[i];
            assert(c->box.y>=g.top && c->box.y+c->box.h+2<=g.height-g.bottom);
            if(!i || seen->page[i]!=seen->page[i-1])assert(c->baseline==21);
            else assert(c->baseline==seen->cmd[i-1].baseline+24);
        }
    }
    free(seen);reset(&b);reset(&a);assert(!blocks);
}
static void justify_mixed_without_spaces(void) {
    static const char input[]="A-甲乙丙丁";
    re_arena_t a,b;init(&a);init(&b);
    re_dom_t *d=NULL;re_css_styles_t *s=NULL;
    assert(parse(&a,input,sizeof(input)-1,RE_FRAGMENT_TEXT_UTF8,1,&d)==ESP_OK);
    re_css_prefs_t pref={.plain_text=true,.font_px=18,.force_align=true,.paragraph_align=RE_CSS_JUSTIFY};
    assert(re_css_compute(&b,NULL,d,&pref,&s)==ESP_OK);
    re_layout_geometry_t g={.width=66,.height=160,.left=7,.right=4};
    re_layout_metrics_t m={.glyph=fixed_justify_glyph};
    geometry_test_t *seen=calloc(1,sizeof(*seen));assert(seen);
    assert(re_layout_h(d,s,0,NULL,&g,&m,page_capture,seen)==ESP_OK && seen->pages==1);
    assert(seen->used>=3);
    const re_paint_cmd_t *first=&seen->cmd[0],*second=&seen->cmd[1];
    // 混排连字符虽可断行，但不是 CJK 分散边界；折行末字精确落在版心边缘。
    // The Latin hyphen is a wrap point, not a CJK expansion point; the last glyph ends at the inset.
    assert(first->kind==RE_PAINT_TEXT_RUN && second->kind==RE_PAINT_TEXT_RUN &&
        first->length==strlen("A-甲") && second->length==strlen("乙") && first->baseline==second->baseline);
    assert(first->box.x==g.left && second->box.x+second->box.w==g.width-g.right);
    free(seen);reset(&b);reset(&a);assert(!blocks);
}
static void inline_bg_auto_margin_and_mixed_justify(void) {
    // 1) 行内背景块先于文字绘制并包含左右/上下留白；普通行内 padding 正常占宽。
    // 2) 块与表格水平 margin:auto 正确居中/靠右，默认 0px 仍靠左。
    // 3) 混排两端对齐含少量西文空格时与汉字协同分摊，避免单空格拉裂。
    // 1) Inline backgrounds paint before text with padding; inline padding advances x.
    // 2) Horizontal margin:auto centers/right-aligns blocks and tables while default 0px stays left.
    // 3) Mixed CJK + sparse ASCII spaces share justify slack instead of stretching one space into a river.
    static const char html[] =
        "<html><head><style>"
        "span.num{background-color:#004d4d;color:#fff;padding:2px 4px}"
        "span.pad{padding:0 5px}"
        "div.ctr{width:100px;margin:0 auto;background:#ccc}"
        "div.rgt{width:100px;margin:0 0 0 auto;background:#ccc}"
        "div.lft{width:100px;background:#ccc}"
        "table.rt{margin:0 0 0 auto} table.rt td{width:30px;padding:0;border:1px solid #000}"
        "p.mix{text-align:justify}"
        "</style></head><body>"
        "<h3><span id=num class=num>第001章</span><br/>初生</h3>"
        "<p id=padp>甲<span id=pads class=pad>乙</span>丙</p>"
        "<div id=ctr class=ctr>中</div>"
        "<div id=rgt class=rgt>右</div>"
        "<div id=lft class=lft>左</div>"
        "<table id=rt class=rt><tr><td id=c1>韩</td><td id=c2>萧</td></tr></table>"
        "</body></html>";
    re_arena_t a, rules, b;
    init(&a); init(&rules); init(&b);
    re_dom_t *d = NULL;
    assert(parse(&a, html, sizeof(html) - 1, RE_FRAGMENT_HTML_UTF8, 23, &d) == ESP_OK);
    re_css_t *css = re_css_create(&rules);
    assert(css && re_css_add_dom(css, NULL, 0, d) == ESP_OK);
    re_css_styles_t *s = NULL;
    re_css_prefs_t pref = {.font_px = 16, .book_style = true};
    assert(re_css_compute(&b, css, d, &pref, &s) == ESP_OK);
    re_layout_geometry_t g = {.width = 300, .height = 600};
    re_layout_metrics_t m = {.glyph = fixed_justify_glyph};
    geometry_test_t *seen = calloc(1, sizeof(*seen));
    assert(seen);
    assert(re_layout_h(d, s, 0, NULL, &g, &m, page_capture, seen) == ESP_OK && seen->pages == 1);
    const uint32_t num_el = anchor(d, "num"), num_txt = node(d, num_el)->first_child;
    int bg_idx = -1, txt_idx = -1;
    int ctr_x = -1, rgt_x = -1, lft_x = -1, c1_x = -1, c2_end = -1;
    int pad_a = -1, pad_b = -1, pad_c = -1;
    const uint32_t pads_txt = node(d, anchor(d, "pads"))->first_child;
    const uint32_t padp_first = node(d, anchor(d, "padp"))->first_child;
    const uint32_t padp_last = node(d, anchor(d, "pads"))->next_sibling;
    for (unsigned i = 0; i < seen->used; ++i) {
        const re_paint_cmd_t *c = &seen->cmd[i];
        if (c->kind == RE_PAINT_RECT_FILL && c->node == num_el) bg_idx = (int)i;
        if (c->kind == RE_PAINT_TEXT_RUN && c->node == num_txt) txt_idx = (int)i;
        if (c->kind == RE_PAINT_RECT_FILL && c->node == anchor(d, "ctr")) ctr_x = c->box.x;
        if (c->kind == RE_PAINT_RECT_FILL && c->node == anchor(d, "rgt")) rgt_x = c->box.x;
        if (c->kind == RE_PAINT_RECT_FILL && c->node == anchor(d, "lft")) lft_x = c->box.x;
        if (c->kind == RE_PAINT_LINE_RULE && c->node == anchor(d, "c1") && (c1_x < 0 || c->box.x < c1_x)) c1_x = c->box.x;
        if (c->kind == RE_PAINT_LINE_RULE && c->node == anchor(d, "c2") && c->box.x + c->box.w > c2_end) c2_end = c->box.x + c->box.w;
        if (c->kind == RE_PAINT_TEXT_RUN && c->node == padp_first) pad_a = c->box.x + c->box.w;
        if (c->kind == RE_PAINT_TEXT_RUN && c->node == pads_txt) pad_b = c->box.x;
        if (c->kind == RE_PAINT_TEXT_RUN && c->node == padp_last) pad_c = c->box.x;
    }
    assert(bg_idx >= 0 && txt_idx > bg_idx);
    assert(seen->cmd[bg_idx].gray == 3 && seen->cmd[txt_idx].gray == 15);
    assert(seen->cmd[bg_idx].box.x == seen->cmd[txt_idx].box.x - 4);
    assert(seen->cmd[bg_idx].box.w == seen->cmd[txt_idx].box.w + 8);
    assert(seen->cmd[bg_idx].box.y <= seen->cmd[txt_idx].box.y &&
           seen->cmd[bg_idx].box.y + seen->cmd[bg_idx].box.h >= seen->cmd[txt_idx].box.y + seen->cmd[txt_idx].box.h + 2);
    assert(pad_a >= 0 && pad_b == pad_a + 5 && pad_c == pad_b + 12 + 5);
    assert(ctr_x == 100 && rgt_x == 200 && lft_x == 0);
    assert(c1_x > 200 && c2_end == 300);
    // 混排仅含 1 个西文空格且余白超半字宽时，西文空格与汉字间隙共同分摊。
    // With one ASCII space and spare > half em, share slack across both the space and CJK gaps.
    static const char mix1[] = "<p style='text-align:justify'>甲乙丙丁戊己 A-B 庚辛壬</p>";
    reset(&b); reset(&rules); reset(&a);
    assert(parse(&a, mix1, sizeof(mix1) - 1, RE_FRAGMENT_HTML_UTF8, 25, &d) == ESP_OK);
    re_css_prefs_t mpref = {.font_px = 24, .body_em = 16, .body_ascent = 13, .line_percent = 150, .book_style = true};
    assert(re_css_compute(&b, NULL, d, &mpref, &s) == ESP_OK);
    // "甲乙丙丁戊己"(72) + " "(12) + "A-B"(36) = 120；加 " "(12) + "庚"(12) = 144 > 136 -> 第一行宽 120，余白 16 px > 1 * 8。
    re_layout_geometry_t mg = {.width = 136, .height = 200};
    memset(seen, 0, sizeof(*seen));
    assert(re_layout_h(d, s, 0, NULL, &mg, &m, page_capture, seen) == ESP_OK && seen->pages == 1);
    int first_base = seen->cmd[0].baseline, cjk_runs = 0, space_gap = -1;
    for (unsigned i = 0; i < seen->used; ++i) {
        if (seen->cmd[i].kind != RE_PAINT_TEXT_RUN || seen->cmd[i].baseline != first_base) continue;
        ++cjk_runs;
        if (i + 1 < seen->used && seen->cmd[i + 1].baseline == first_base) {
            int gap = seen->cmd[i + 1].box.x - (seen->cmd[i].box.x + seen->cmd[i].box.w);
            if (gap > space_gap) space_gap = gap;
        }
    }
    // 若未协同分摊，单空格会吃掉全部 16 px（gap >= 16）；协同分摊后各间隙远小于 16 且整行拆成多个汉字 run。
    // Without mixed sharing, the single space would absorb all 16 px; with sharing, runs split across CJK gaps and no single gap blows up.
    assert(cjk_runs >= 6 && space_gap >= 0 && space_gap <= 12);
    free(seen); reset(&b); reset(&rules); reset(&a);
    assert(!blocks);
    puts("PASS: inline background/padding, block/table margin:auto and mixed CJK/ASCII justify");
}
static uint64_t hyphen(const char *word,size_t n){return n==13&&!memcmp(word,"international",13)?UINT64_C(1)<<5:0;}
static void classic_heading_case(const char *html,bool classic){
    re_arena_t a,b;init(&a);init(&b);
    re_dom_t *d=NULL;
    assert(parse(&a,html,strlen(html),RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    const uint32_t title=anchor(d,"t"),label=node(d,anchor(d,"no"))->first_child;
    const uint32_t name=node(d,anchor(d,"name"))->first_child,body=node(d,anchor(d,"p"))->first_child;
    geometry_test_t *v=calloc(1,sizeof(*v));assert(v);
    for(unsigned theme=0;theme<=RE_HEADING_DIAMOND;++theme){
        for(unsigned px=36;px<=108;px+=6){
            re_css_styles_t *styles=NULL;
            re_css_prefs_t prefs={.book_style=true,.font_px=36,.heading_px=px,.heading_theme=theme};
            assert(re_css_compute(&b,NULL,d,&prefs,&styles)==ESP_OK);
            re_layout_geometry_t g={.width=612,.height=1024};
            memset(v,0,sizeof(*v));
            assert(re_layout_h(d,styles,0,NULL,&g,NULL,page_capture,v)==ESP_OK && v->pages==1);
            const re_paint_cmd_t *orn=find_cmd(v,RE_PAINT_DECORATED_HEADING,title,NULL);
            const re_paint_cmd_t *num=find_cmd(v,RE_PAINT_TEXT_RUN,label,NULL),*text=find_cmd(v,RE_PAINT_TEXT_RUN,name,NULL);
            const re_paint_cmd_t *after=find_cmd(v,RE_PAINT_TEXT_RUN,body,NULL);
            assert(num && text && after);
            unsigned number_bytes=0,title_bytes=0;
            for(unsigned i=0;i<v->used;++i){
                const re_paint_cmd_t *cmd=&v->cmd[i];
                if(cmd->kind!=RE_PAINT_TEXT_RUN)continue;
                if(cmd->node==label){assert(cmd->offset==number_bytes);number_bytes+=cmd->length;}
                if(cmd->node==name){assert(cmd->offset==title_bytes);title_bytes+=cmd->length;}
            }
            assert(number_bytes==strlen("第十二章") && title_bytes==strlen("远方来信"));
            if(!theme)assert(!orn);
            else if(!classic || theme==RE_HEADING_DIAMOND)assert(orn && orn->aux==theme && !(orn->flags&RE_PAINT_CLASSIC_HEADING));
            else {
                assert(orn && orn->aux==theme && (orn->flags&RE_PAINT_CLASSIC_HEADING));
                assert(num->aux==px/2 && text->aux==px && num->box.y+num->box.h<=text->box.y);
                const int band=px<=78?294:294+(int)(px-78)/6*22;
                assert(orn->box.y>=0 && orn->box.y+orn->box.h<=band && num->box.y>=0);
                assert(text->box.y+text->box.h<=band && after->box.y>=band);
                if(theme==RE_HEADING_EMBLEM)assert(num->gray==15 && orn->box.w>num->box.w && orn->box.x<num->box.x);
                if(theme==RE_HEADING_FRAME)assert(orn->box.w==564 && text->box.x==58);
                if(theme==RE_HEADING_MARK)assert(orn->box.w==8 && text->box.x==44);
                if(theme==RE_HEADING_PLAIN)assert(orn->box.h==1 && orn->box.y>=text->box.y+text->box.h);
                // 最大档窄版心必折成两行；保留全部原文，末行不能碰到正文。
                // Force a two-line title at the largest size. Keep all bytes and clear the body.
                if(px==108){
                    g.width=360;
                    memset(v,0,sizeof(*v));
                    assert(re_layout_h(d,styles,0,NULL,&g,NULL,page_capture,v)==ESP_OK && v->pages==1);
                    after=find_cmd(v,RE_PAINT_TEXT_RUN,body,NULL);
                    assert(after && after->box.y>=band);
                    unsigned runs=0,bytes=0;
                    int last=0;
                    for(unsigned i=0;i<v->used;++i){
                        const re_paint_cmd_t *cmd=&v->cmd[i];
                        if(cmd->kind!=RE_PAINT_TEXT_RUN || cmd->node!=name)continue;
                        assert((cmd->flags&RE_PAINT_CLASSIC_HEADING) && cmd->aux==px && cmd->offset==bytes);
                        assert(cmd->box.y>=last && cmd->box.x>=0 && cmd->box.x+cmd->box.w<=g.width);
                        last=cmd->box.y+cmd->box.h;
                        bytes+=cmd->length;
                        ++runs;
                    }
                    assert(runs==2 && bytes==title_bytes && last<=band);
                }
            }
            reset(&b);init(&b);
        }
    }
    free(v);reset(&b);reset(&a);assert(!blocks);
}
static void classic_headings(void){
    classic_heading_case("<h1 id=t style='white-space:pre-wrap'><span id=no>第十二章</span>"
                         "<span id=name>远方来信</span></h1><p id=p>正文</p>",true);
    classic_heading_case("<h3 id=t><span id=no>第十二章</span><br/><span id=name>远方来信</span></h3><p id=p>正文</p>",true);
    classic_heading_case("<h3 id=t><span id=no>第十二章</span> \n<br/>　<span id=name>远方来信</span></h3><p id=p>正文</p>",true);
    classic_heading_case("<h3 id=t><span id=no>第十二章</span><br/><br/><span id=name>远方来信</span></h3><p id=p>正文</p>",false);
    classic_heading_case("<h3 id=t><span id=no>第十二章</span><span id=name>远方来信</span><br/>副题</h3><p id=p>正文</p>",false);
    puts("PASS: classic headings accept label separators but preserve authored breaks elsewhere at every size");
}

static void horizontal_boxes(void) {
    static const char markup[]="<html><body><img id=cover src=cover.png width=210 height=60 style='display:block'>"
       "<h1 id=title>Heading</h1><p id=subtitle>subtitle</p>"
       "<blockquote id=quote style='background:#ddd; border:2px dashed #222;padding:4px;margin:3px 5px 20px'>"
       "<p id=text style='text-indent:8px'>Café <a id=mark href='#n' epub:type=noteref><img id=i style='width:1em;height:18px;vertical-align:middle' src=note.png></a> "
       "next <ruby id=pron>漢<rt id=furi>kan</rt></ruby><sup id=sup>2</sup>。 End</p></blockquote>"
       "<p id=second style='margin-top:12px'>Next section should start after collapsed gap.</p>"
       "<img id=float src=initial.png width=45 height=58 style='float:left'><p id=wrapped>文字続く文字続く文字続く文字続く文字続く文字続く文字続く。</p>"
       "<p id=forced style='page-break-before:always'>Start new page.</p><pre id=code>x  y\n    z</pre>"
       "<aside id=n hidden epub:type=footnote><p>Hidden note <a href='#mark' id=back>↑</a></p><p>Second paragraph</p></aside>"
       "</body></html>";
    re_arena_t dom, rules, styles;init(&dom);init(&rules);init(&styles);
    re_dom_t *d;
    assert(parse(&dom,markup,sizeof(markup)-1,RE_FRAGMENT_HTML_UTF8,19,&d)==ESP_OK);
    re_css_t *r=re_css_create(&rules);re_css_styles_t *s=NULL;
    re_css_prefs_t prefs={.book_style=true,.font_px=20,.heading_theme=2};
    assert(r && re_css_add_dom(r,NULL,0,d)==ESP_OK && re_css_compute(&styles,r,d,&prefs,&s)==ESP_OK);
    geometry_test_t *v=calloc(1,sizeof(*v));assert(v);
    v->icon=anchor(d,"i");v->link=anchor(d,"mark");
    re_layout_geometry_t g={.width=320,.height=600,.left=18,.right=18,.top=18,.bottom=18,.english_hyphen=true};
    re_layout_metrics_t m={.hyphen=hyphen};
    size_t baseline=live_bytes;
    esp_err_t laid_out = re_layout_h(d,s,12,NULL,&g,&m,page_capture,v);
    if (laid_out != ESP_OK || v->pages != 2 || live_bytes != baseline || v->hit != 1)
        fprintf(stderr, "horizontal geometry: error %d, %u pages, memory %zu/%zu, %u inline hits\n",
                (int)laid_out, v->pages, live_bytes, baseline, v->hit);
    assert(laid_out==ESP_OK&&v->pages==2&&live_bytes==baseline&&v->hit==1);
    unsigned cover,head,bg,body,img,rt,after,fp;
    uint32_t quote=anchor(d,"quote"),body_id=node(d,anchor(d,"text"))->first_child;
    const re_paint_cmd_t *fill=find_cmd(v,RE_PAINT_RECT_FILL,quote,&bg);
    const re_paint_cmd_t *base=find_cmd(v,RE_PAINT_TEXT_RUN,body_id,&body);
    const re_paint_cmd_t *box=find_cmd(v,RE_PAINT_INLINE_IMG,v->icon,&img);
    const re_paint_cmd_t *annot=find_cmd(v,RE_PAINT_RUBY,node(d,anchor(d,"furi"))->first_child,&rt);
    const re_paint_cmd_t *decor=find_cmd(v,RE_PAINT_DECORATED_HEADING,anchor(d,"title"),&head);
    const re_paint_cmd_t *lead=find_cmd(v,RE_PAINT_BLOCK_IMG,anchor(d,"cover"),&cover);
    assert(lead && lead->box.w==210 && lead->box.h==60 && cover==0);
    assert(decor && decor->aux==2 && cover<head && head<bg);
    assert(fill && fill->gray==13 && fill->box.h>0 && base && box && annot && bg<body && body<img && img<rt);
    assert(box->box.w==20&&box->box.h==18&&box->baseline==base->baseline&&annot->baseline<base->baseline);
    assert(find_cmd(v,RE_PAINT_LINE_RULE,quote,NULL)->pattern==RE_CSS_DASHED);
    const re_paint_cmd_t *next=find_cmd(v,RE_PAINT_TEXT_RUN,node(d,anchor(d,"second"))->first_child,&after);
    assert(next && v->page[after]==v->page[bg] && next->box.y>=fill->box.y+fill->box.h+20);
    const re_paint_cmd_t *floating=find_cmd(v,RE_PAINT_BLOCK_IMG,anchor(d,"float"),NULL);
    const re_paint_cmd_t *wrap=find_cmd(v,RE_PAINT_TEXT_RUN,node(d,anchor(d,"wrapped"))->first_child,NULL);
    assert(floating&&wrap&&wrap->box.x>=floating->box.x+floating->box.w);
    assert(find_cmd(v,RE_PAINT_TEXT_RUN,node(d,anchor(d,"forced"))->first_child,&fp) && v->page[fp]>v->page[after]);
    assert(re_xpointer_resolve(d,12,&v->position[0]).node==anchor(d,"cover"));
    re_note_result_t note;
    assert(re_footnote_resolve(d,12,NULL,v->link,NULL,NULL,&note)==ESP_OK && note.kind==RE_LINK_NOTE);
    memset(v,0,sizeof(*v));
    g.width=150;g.height=95;g.top=g.bottom=5;
    assert(re_layout_h(d,s,12,&note.view,&g,&m,page_capture,v)==ESP_OK && v->pages>0 && live_bytes==baseline);
    assert(!find_cmd(v,RE_PAINT_TEXT_RUN,node(d,anchor(d,"back"))->first_child,NULL));
    memset(v,0,sizeof(*v));v->cancel=true;
    assert(re_layout_h(d,s,12,NULL,&g,&m,page_capture,v)==ESP_ERR_NOT_SUPPORTED&&v->pages==1&&live_bytes==baseline);
    reset(&dom); reset(&rules);reset(&styles);free(v);assert(!blocks);
    puts("PASS: horizontal boxes, cover-before-title, ruby, inline image/baseline/hit, float, borders/background, margin collapse and note popup layout");
}

static void flex_rows(void){
    static const char html[]="<body><div style='display:flex;justify-content:space-between;align-items:center;gap:.5em'>"
        "<span id=a>A</span> <strong id=b style='font-size:32px'>B</strong></div>"
        "<div style='display:flex;gap:.5em'><span id=c style='flex:1;background:#aaa'>C</span>"
        "<span id=d style='flex:1;background:#aaa'>D</span><span style='flex:1'>E</span>"
        "<span style='flex:1'>F</span><span id=g style='flex:1;background:#aaa'>G</span></div>"
        "<div style='display:flex;padding:4px 0;border-top:1px solid'>"
        "<div style='width:50%'><p id=h style='margin:0 0 4px'>H</p><p id=i style='margin:0'>I</p></div>"
        "<div style='width:50%;border-left:1px solid;padding-left:6px'><p id=j style='margin:0'>J</p></div></div>"
        "<div style='display:flex;flex-direction:column'><span id=k>K</span><span id=l>L</span></div>"
        "<div style='display:flex;gap:100%'><span id=m>M</span><span id=n>N</span></div>"
        "<div style='display:flex;justify-content:space-around'><span id=o>O</span><span id=p>P</span></div></body>";
    re_arena_t a,b;init(&a);init(&b);re_dom_t *dom;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,5,&dom)==ESP_OK);
    re_css_styles_t *styles=NULL;re_css_prefs_t prefs={.book_style=true,.font_px=16};
    assert(re_css_compute(&b,NULL,dom,&prefs,&styles)==ESP_OK);
    geometry_test_t *seen=calloc(1,sizeof(*seen));assert(seen);
    re_layout_geometry_t g={.width=312,.height=110,.left=10,.right=10,.top=5,.bottom=5};
    assert(re_layout_h(dom,styles,0,NULL,&g,NULL,page_capture,seen)==ESP_OK);
    const char *ids[]={"a","b","c","d","g","h","i","j","k","l","m","n","o","p"};
    re_rect_t r[14];unsigned pg[14];
    for(unsigned i=0;i<14;++i){
        unsigned at;uint32_t id=anchor(dom,ids[i]);bool fill=i>=2 && i<=4;
        const re_paint_cmd_t *cmd=find_cmd(seen,fill?RE_PAINT_RECT_FILL:RE_PAINT_TEXT_RUN,fill?id:node(dom,id)->first_child,&at);
        assert(cmd);r[i]=cmd->box;pg[i]=seen->page[at];
    }
    assert(r[0].x==10 && r[1].x+r[1].w==302 && r[0].y>r[1].y);
    assert(r[2].w==52 && r[3].w==52 && r[3].x-r[2].x==60 && r[4].x+r[4].w==302);
    assert(pg[5]>pg[4] && pg[5]==pg[6] && pg[6]==pg[7] && r[5].y==r[7].y && r[6].y>r[5].y && r[7].x==163);
    for(unsigned i=8;i<=10;i+=2)assert(r[i].x==r[i+1].x && (pg[i]<pg[i+1] || r[i].y<r[i+1].y));
    assert(r[12].x==79 && r[13].x==225 && r[12].y==r[13].y);
    free(seen);reset(&a);reset(&b);assert(!blocks);
    puts("PASS: flex row distribution, equal labels, atomic two-column paragraphs and source-order fallback");
}

static void narrow_dividers(void){
    static const char html[]="<div style='display:table;margin:0 auto;width:30%'>"
        "<span style='display:table-cell;width:40%;vertical-align:middle'><span id=l style='display:block;height:0;border-top:1px solid'></span></span>"
        "<span id=g style='display:table-cell;width:20%;text-align:center'>◇</span>"
        "<span style='display:table-cell;width:40%;vertical-align:middle'><span id=r style='display:block;height:0;border-top:1px solid'></span></span></div>"
        "<div id=bar style='text-align:center'> ◆　────　◇　────　◆ </div>"
        "<div id=prose style='text-align:center'>◆　────　文　────　◆</div>";
    re_arena_t a,b;init(&a);init(&b);re_dom_t *d;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    re_css_styles_t *styles=NULL;
    re_css_prefs_t prefs={.book_style=true,.font_px=18};
    assert(re_css_compute(&b,NULL,d,&prefs,&styles)==ESP_OK);
    re_layout_metrics_t m={.glyph=fixed_justify_glyph};
    geometry_test_t *test=calloc(1,sizeof(*test));assert(test);
    for(int width=114;width<=162;width+=24){
        re_layout_geometry_t g={.width=width,.height=480};
        memset(test,0,sizeof(*test));
        assert(re_layout_h(d,styles,0,NULL,&g,&m,page_capture,test)==ESP_OK && test->pages==1);
        const re_paint_cmd_t *left=find_cmd(test,RE_PAINT_LINE_RULE,anchor(d,"l"),NULL);
        const re_paint_cmd_t *gem=find_cmd(test,RE_PAINT_TEXT_RUN,node(d,anchor(d,"g"))->first_child,NULL);
        const re_paint_cmd_t *right=find_cmd(test,RE_PAINT_LINE_RULE,anchor(d,"r"),NULL);
        assert(left && right && gem && abs(gem->box.x*2+gem->box.w-width)<=2);
        assert(left->box.y==right->box.y && left->box.w==right->box.w && left->box.w>=4);
        uint32_t bar=node(d,anchor(d,"bar"))->first_child,prose=node(d,anchor(d,"prose"))->first_child;
        int base=-1,end=0,rows=0,last=-1;
        unsigned offset=1;
        for(unsigned j=0;j<test->used;++j){
            const re_paint_cmd_t *c=&test->cmd[j];
            if(c->kind!=RE_PAINT_TEXT_RUN)continue;
            if(c->node==prose && c->baseline!=last){++rows;last=c->baseline;}
            if(c->node!=bar)continue;
            if(base<0)base=c->baseline;
            assert(c->baseline==base && c->offset==offset && c->box.x==end);
            end=c->box.x+c->box.w;offset+=c->length;
        }
        assert(offset==node(d,bar)->text_len-1 && end==width && rows>=2);
    }
    free(test);reset(&a);reset(&b);assert(!blocks);
}

// 不同符号、跨标签装饰、保留空白及行内卡片共享模拟字宽，不依赖样书资源。
// Exercise varied split ornaments, preserved spaces and inline badges without a sample book or font.
static void authored_rows(void){
    static const char html[]=
        "<div style='text-align:center'><span id=a>☆ </span><b>━━━ ✧ ━━━</b><span id=b> ☆</span></div>"
        "<div style='text-align:center'><span id=c>✿　</span>★　✿　★　<span id=d>✿</span></div>"
        "<div style='text-align:center;white-space:pre-wrap'><span id=e>✿　</span>★　✿　★　<span id=f>✿</span></div>"
        "<div style='background:#eee;border:1px solid #888' id=panel>"
        "<span id=key style='background:#ddd;border-bottom:1px solid #555'>K</span> "
        "<span id=tag style='display:inline-block;float:right;background:#aaa;padding:0 3px'>XY</span></div>"
        "<div><span id=prefix>中中</span><span id=badge style='display:inline-block;background:#ddd;padding:0 3px'>甲乙</span></div>";
    re_arena_t a,b;init(&a);init(&b);re_dom_t *d;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    re_css_styles_t *styles=NULL;
    re_css_prefs_t prefs={.book_style=true,.font_px=18};
    assert(re_css_compute(&b,NULL,d,&prefs,&styles)==ESP_OK);
    re_layout_metrics_t m={.glyph=fixed_justify_glyph};
    geometry_test_t *test=calloc(1,sizeof(*test));assert(test);
    for(int width=48;width<=96;width+=48){
        re_layout_geometry_t g={.width=width,.height=640};
        memset(test,0,sizeof(*test));
        assert(re_layout_h(d,styles,0,NULL,&g,&m,page_capture,test)==ESP_OK && test->pages==1);
        int baselines[6];
        for(unsigned i=0;i<6;++i){
            char id[]={(char)('a'+i),0};
            const re_paint_cmd_t *t=find_cmd(test,RE_PAINT_TEXT_RUN,node(d,anchor(d,id))->first_child,NULL);
            assert(t && t->box.x>=0 && t->box.x+t->box.w<=width);
            baselines[i]=t->baseline;
        }
        assert((baselines[0]==baselines[1])==(width==96));
        assert((baselines[2]==baselines[3])==(width==96));
        assert(baselines[4]<baselines[5]);
        const re_paint_cmd_t *panel=find_cmd(test,RE_PAINT_RECT_FILL,anchor(d,"panel"),NULL);
        const re_paint_cmd_t *key=find_cmd(test,RE_PAINT_RECT_FILL,anchor(d,"key"),NULL);
        const re_paint_cmd_t *rule=find_cmd(test,RE_PAINT_LINE_RULE,anchor(d,"key"),NULL);
        assert(panel && key && rule && rule->box.w==key->box.w && rule->box.h==1);
        assert(rule->box.y+1==key->box.y+key->box.h);
        const re_paint_cmd_t *bg=find_cmd(test,RE_PAINT_RECT_FILL,anchor(d,"tag"),NULL);
        const re_paint_cmd_t *xy=find_cmd(test,RE_PAINT_TEXT_RUN,node(d,anchor(d,"tag"))->first_child,NULL);
        assert(bg && xy && bg->box.w==30 && bg->box.x+bg->box.w==width-1 && xy->box.x==bg->box.x+3);
        const re_paint_cmd_t *prefix=find_cmd(test,RE_PAINT_TEXT_RUN,node(d,anchor(d,"prefix"))->first_child,NULL);
        const re_paint_cmd_t *badge=find_cmd(test,RE_PAINT_RECT_FILL,anchor(d,"badge"),NULL);
        const re_paint_cmd_t *pair=find_cmd(test,RE_PAINT_TEXT_RUN,node(d,anchor(d,"badge"))->first_child,NULL);
        assert(prefix && badge && pair && badge->box.w==30 && pair->box.w==24);
        assert((pair->baseline>prefix->baseline)==(width==48));
    }
    reset(&a);reset(&b);init(&a);init(&b);
    static const char moved[]="<div>first</div><div id=frame style='border:1px solid'>"
        "<div style='padding-top:14px'>next</div></div>";
    assert(parse(&a,moved,sizeof(moved)-1,RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    assert(re_css_compute(&b,NULL,d,&prefs,&styles)==ESP_OK);
    re_layout_geometry_t g={.width=160,.height=54};
    memset(test,0,sizeof(*test));
    assert(re_layout_h(d,styles,0,NULL,&g,&m,page_capture,test)==ESP_OK && test->pages==2);
    unsigned edges=0;
    for(unsigned i=0;i<test->used;++i){
        const re_paint_cmd_t *c=&test->cmd[i];
        if(c->node!=anchor(d,"frame") || c->kind!=RE_PAINT_LINE_RULE || !c->box.h)continue;
        assert(test->page[i]==1);
        ++edges;
    }
    assert(edges==4);
    free(test);reset(&a);reset(&b);assert(!blocks);
}

static void table_grid(void){
    static const char markup[] = "<html><body><p style='margin:0'>Before</p>"
        "<table id=good><caption>Summary</caption><tbody><tr><th id=a>标题甲</th><th id=b>Header B</th><th id=c>列丙</th></tr>"
        "<tr><td id=d style='border:1px dotted gray;padding:3px'>Many CJK word 甲乙丙丁戊己庚辛壬癸甲乙丙丁戊己庚辛壬癸</td>"
        "<td id=e style='background:#eee'><b>Bold</b> with whitespace to wrap if needed.</td><td id=f>1</td></tr>"
        "<tr><td id=g>Final 1</td><td id=h>Final 2</td><td id=i3>Final 3</td></tr></tbody></table>"
        "<table id=wide><tr><td id=fallbackA>first fallback</td><td id=fallbackB>second fallback</td>"
        "<td>C</td><td>D</td><td>E</td><td>F</td><td>G</td></tr></table>"
        "<div style='display:table;width:80%;margin:0 auto'>"
        "<span style='display:table-cell;width:40%;vertical-align:middle'><span id=left style='display:block;height:0;border-top:1px solid'></span></span> "
        "<span id=gem style='display:table-cell;width:20%;text-align:center'>◇</span> "
        "<span style='display:table-cell;width:40%;vertical-align:middle'><span id=right style='display:block;height:0;border-top:1px solid'></span></span></div></body></html>";
    re_arena_t a,b;init(&a);init(&b);re_dom_t *d;
    assert(parse(&a,markup,sizeof(markup)-1,RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    re_css_styles_t *style=NULL;
    re_css_prefs_t prefs={.book_style=true,.font_px=18};
    assert(re_css_compute(&b,NULL,d,&prefs,&style)==ESP_OK);
    geometry_test_t *test=calloc(1,sizeof(*test));assert(test);
    re_layout_geometry_t g={.width=320,.height=208,.left=14,.right=14,.top=10,.bottom=10};
    assert(re_layout_h(d,style,9,NULL,&g,NULL,page_capture,test)==ESP_OK && test->pages>=2);
    const char *const ids[]={"a","b","c","d","e","f","g","h","i3","fallbackA","fallbackB"};
    unsigned pi[11];const re_paint_cmd_t *txt[11];
    for(unsigned j=0;j<11;++j){
        uint32_t id=node(d,anchor(d,ids[j]))->first_child;
        if(node(d,id)->tag!=RE_TAG_TEXT)id=node(d,id)->first_child;
        unsigned where;
        txt[j]=find_cmd(test,RE_PAINT_TEXT_RUN,id,&where);assert(txt[j]);pi[j]=test->page[where];
    }
    for(unsigned j=0;j<3;++j){
        const re_paint_cmd_t *left=txt[j*3], *middle=txt[j*3+1],*right=txt[j*3+2];
        assert(pi[j*3]==pi[j*3+1]&&pi[j*3]==pi[j*3+2]);
        assert(left->box.x<middle->box.x&&middle->box.x<right->box.x);
    }
    assert(find_cmd(test,RE_PAINT_LINE_RULE,anchor(d,"d"),NULL)->pattern==RE_CSS_DOTTED);
    assert(find_cmd(test,RE_PAINT_RECT_FILL,anchor(d,"e"),NULL)->box.h>=txt[3]->box.h);
    assert(txt[9]->box.x==txt[10]->box.x&&(pi[10]>pi[9]||txt[10]->box.y>txt[9]->box.y));
    unsigned li,gi,ri;
    const re_paint_cmd_t *left=find_cmd(test,RE_PAINT_LINE_RULE,anchor(d,"left"),&li);
    const re_paint_cmd_t *gem=find_cmd(test,RE_PAINT_TEXT_RUN,node(d,anchor(d,"gem"))->first_child,&gi);
    const re_paint_cmd_t *right=find_cmd(test,RE_PAINT_LINE_RULE,anchor(d,"right"),&ri);
    assert(left && gem && right && test->page[li]==test->page[gi] && test->page[gi]==test->page[ri]);
    assert(left->box.y==right->box.y && left->box.h==1 && abs(left->box.w-right->box.w)<=1);
    assert(left->box.x+left->box.w<gem->box.x && gem->box.x+gem->box.w<right->box.x);
    assert(abs(gem->box.x*2+gem->box.w-g.width)<=2 && left->box.y>=gem->box.y && left->box.y<=gem->box.y+gem->box.h);
    free(test);reset(&a);reset(&b);assert(!blocks);
    puts("PASS: three-column measured grid, row-atomic pagination, styled cells and seven-column card fallback");
}

static void vertical_decorated_heading(void){
    const char html[]="<img id=cover src=cover.png width=50 height=90><h1 id=title>"
        "春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山春山</h1>"
        "<p id=body>正文<a epub:type=noteref href='#n'><img id=icon src=icon.png></a>仍然可见。</p>"
        "<aside id=n hidden epub:type=footnote><p>完整脚注</p></aside>";
    re_arena_t a,b;init(&a);init(&b);
    re_dom_t *d;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    const uint32_t title=anchor(d,"title"),text=node(d,title)->first_child;
    const uint32_t body=node(d,anchor(d,"body"))->first_child;
    const re_layout_geometry_t g={.width=136,.height=156,.top=7,.bottom=9,.left=11,.right=13};
    geometry_test_t *v=calloc(1,sizeof(*v));assert(v);
    for (unsigned mode=0;mode<=RE_HEADING_DIAMOND;++mode) {
        re_css_prefs_t opts={.book_style=mode!=3,.font_px=20,.heading_theme=(uint8_t)mode,.heading_px=34};
        re_css_styles_t *styles;
        assert(re_css_compute(&b,NULL,d,&opts,&styles)==ESP_OK);
        assert(re_css_heading(styles)==(mode?title:0));
        size_t used=live_bytes;
        memset(v,0,sizeof(*v));
        assert(re_layout_v(d,styles,17,&g,NULL,page_capture,v)==ESP_OK&&live_bytes==used);
        assert(re_xpointer_resolve(d,17,&v->position[0]).node==anchor(d,"cover"));
        assert(re_xpointer_resolve(d,17,&v->position[1]).node==text);
        unsigned offset=0,boxes=0,body_page=0,last_title=0;
        const re_paint_cmd_t *box=NULL;
        for(unsigned i=0;i<v->used;++i){
            const re_paint_cmd_t *c=&v->cmd[i];const unsigned page=v->page[i];
            if(c->kind==RE_PAINT_DECORATED_HEADING){
                assert(c->node==title && page>last_title && c->aux==mode && (c->flags&RE_PAINT_VERTICAL));
                assert(c->box.x>=g.left && c->box.x+c->box.w<=g.width-g.right);
                assert(c->box.y==g.top && c->box.y+c->box.h==g.height-g.bottom);
                box=c;last_title=page;++boxes;
            }
            if(c->kind!=RE_PAINT_TEXT_RUN)continue;
            if(c->node==body){body_page=page;if(mode&&page==last_title)assert(c->box.x+c->box.w<=box->box.x);}
            if(c->node!=text)continue;
            assert(c->offset==offset);offset+=c->length;
            if(!mode)continue;
            assert(box && page==last_title && c->box.x>box->box.x && c->box.y>box->box.y);
            assert(c->box.x+c->box.w<box->box.x+box->box.w && c->box.y+c->box.h<box->box.y+box->box.h);
        }
        assert(offset==node(d,text)->text_len && body_page>=last_title && (mode?boxes>1:boxes==0));
        assert(find_cmd(v,RE_PAINT_LIST_MARKER,anchor(d,"icon"),NULL));
        reset(&b);init(&b);
    }
    reset(&a);init(&a);
    const char note[]="<h2 id=first>章<a epub:type=noteref href='#n'><img id=icon src=icon.png></a>首</h2>"
        "<h3 id=next>副题</h3><aside id=n hidden epub:type=footnote><p>原书脚注。</p></aside>";
    assert(parse(&a,note,sizeof(note)-1,RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    const re_css_prefs_t opts={.book_style=true,.font_px=20,.heading_theme=2};re_css_styles_t *styles;
    assert(re_css_compute(&b,NULL,d,&opts,&styles)==ESP_OK && !re_css_heading(styles));
    memset(v,0,sizeof(*v));
    assert(re_layout_v(d,styles,17,&g,NULL,page_capture,v)==ESP_OK);
    assert(find_cmd(v,RE_PAINT_LIST_MARKER,anchor(d,"icon"),NULL));
    for(unsigned i=0;i<v->used;++i)assert(v->cmd[i].kind!=RE_PAINT_DECORATED_HEADING);
    free(v);reset(&a);reset(&b);assert(!blocks);
    puts("PASS: vertical authored heading boxes paginate with exact source bytes, respect opener art and keep title notes");
}

static void vertical_columns(void){
    const char html[]="<html><body><img id=cover src=cover.png width=50 height=90><p id=a>中文（ABCD）カナコレ東洋中文句読。</p>"
        "<p id=b>下一列<a epub:type=noteref id=noteref href='#n'><img id=icon width=18 height=18 src=icon.png></a>"
        "連續文字1234、後續真文</p><aside id=n hidden epub:type=footnote><p>footnote</p></aside></body></html>";
    re_arena_t a,b;init(&a);init(&b);
    re_dom_t *d;
    assert(parse(&a,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,5,&d)==ESP_OK);
    re_css_prefs_t prefs={.book_style=true,.font_px=24};re_css_styles_t *s=NULL;
    assert(re_css_compute(&b,NULL,d,&prefs,&s)==ESP_OK);
    geometry_test_t *p=calloc(1,sizeof(*p));assert(p);
    re_layout_geometry_t g={.width=220,.height=148,.top=8,.bottom=8,.left=10,.right=10};
    size_t original=live_bytes;
    assert(re_layout_v(d,s,33,&g,NULL,page_capture,p)==ESP_OK&&p->pages>=2&&live_bytes==original);
    assert(re_xpointer_resolve(d,33,&p->position[0]).node==anchor(d,"cover"));
    const re_paint_cmd_t *cover=find_cmd(p,RE_PAINT_BLOCK_IMG,anchor(d,"cover"),NULL);
    assert(cover && cover->box.w==50 && cover->box.h==90 && cover->box.y==29);
    uint32_t txt=node(d,anchor(d,"a"))->first_child;
    int last_x=220;unsigned cols=0;
    for(unsigned i=0;i<p->used;++i){
        const re_paint_cmd_t *c=&p->cmd[i];
        if(c->kind==RE_PAINT_TEXT_RUN&&c->node==txt){
            assert(c->flags&RE_PAINT_VERTICAL);assert(c->box.x<last_x);last_x=c->box.x;++cols;
        }
    }
    assert(cols>=3);
    const re_paint_cmd_t *mark=find_cmd(p,RE_PAINT_LIST_MARKER,anchor(d,"icon"),NULL);
    assert(mark && (mark->flags & (RE_PAINT_NOTE_FALLBACK|RE_PAINT_VERTICAL))==(RE_PAINT_NOTE_FALLBACK|RE_PAINT_VERTICAL));
    assert(!find_cmd(p,RE_PAINT_BLOCK_IMG,anchor(d,"icon"),NULL));
    const re_xp_target_t first=re_xpointer_resolve(d,33,&p->position[1]);
    assert(first.match==RE_XP_EXACT&&first.node==txt&&!first.offset);
    memset(p,0,sizeof(*p));g.width=140;g.height=190;g.hide_images=true;
    assert(re_layout_v(d,s,33,&g,NULL,page_capture,p)==ESP_OK&&p->pages>0);
    assert(re_xpointer_resolve(d,33,&p->position[0]).node==txt);
    assert(!find_cmd(p,RE_PAINT_BLOCK_IMG,anchor(d,"cover"),NULL));
    memset(p,0,sizeof(*p));p->cancel=true;
    assert(re_layout_v(d,s,33,&g,NULL,page_capture,p)==ESP_ERR_NOT_SUPPORTED&&live_bytes==original);
    free(p);reset(&a);reset(&b);assert(!blocks);
    puts("PASS: right-to-left vertical columns, separate upright illustration, note marker and stable XPointer after geometry change");
}

static bool cancelled_after(void *ctx) {
    unsigned *remaining=ctx;
    if(!*remaining)return true;
    --*remaining;
    return false;
}
static void chapter_transactions(void) {
    large_book_t src={.head="<style>.lead{color:#555}</style><body><p class=lead id=first>Start</p>",
        .row="<p>This is a longer paragraph containing Japanese 文字と文字。</p>",
        .tail="<p id=last>End of chapter</p></body>",.count=40,.step=21};
    static const re_doc_ops_t ops={.count=fake_count,.kind=fake_kind,.stream=huge_stream};
    re_doc_t doc={.ops=&ops,.state=&src,.format=RE_DOC_EPUB};
    re_chapter_options_t options={.style={.book_style=true,.font_px=20},
        .geometry={.width=190,.height=240,.left=12,.top=12,.right=12,.bottom=12}};
    re_chapter_t owner={0};
    assert(re_chapter_load(&owner,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_OK);
    const re_dom_t *d=re_chapter_dom(&owner);
    uint32_t first=anchor(d,"first"),last=anchor(d,"last"),page=UINT32_MAX;
    assert(re_css_style(re_chapter_styles(&owner),first)->value[RE_CSS_COLOR]==5);
    assert(re_chapter_page_count(&owner)>5 && !re_chapter_page(&owner,UINT32_MAX));
    re_xpointer_t position;
    assert(re_xpointer_make(d,0,node(d,last)->first_child,4,&position));
    assert(re_chapter_locate(&owner,&position,&page)&&page>0);
    const re_page_t *old=re_chapter_page(&owner,page);
    assert(old&&re_page_command_count(old)&&re_page_dom(old)==d);
    size_t prior=live_bytes;
    src.reject=true;
    assert(re_chapter_load(&owner,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_ERR_INVALID_CRC);
    assert(re_chapter_page(&owner,page)==old&&prior==live_bytes);
    src.reject=false;
    unsigned remaining=2;options.cancel_ctx=&remaining;options.cancelled=cancelled_after;
    assert(re_chapter_load(&owner,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_ERR_NOT_FINISHED);
    assert(re_chapter_page(&owner,page)==old&&prior==live_bytes);
    options.cancelled=NULL;
    for(size_t injection=0;injection<20;++injection){
        calls=0;fail_after=injection;
        esp_err_t err=re_chapter_load(&owner,&doc,0,RE_CHAPTER_WHOLE,&options);
        fail_after=SIZE_MAX;
        if(err==ESP_OK){prior=live_bytes;old=re_chapter_page(&owner,page);}
        else assert(re_chapter_page(&owner,page)==old&&prior==live_bytes);
    }
    options.vertical=true;options.style.book_style=false;options.style.font_px=24;
    assert(re_chapter_load(&owner,&doc,0,0,&options)==ESP_OK);
    assert(re_chapter_locate(&owner,&position,&page)&&page>0);
    d=re_chapter_dom(&owner);first=anchor(d,"first");
    assert(re_css_style(re_chapter_styles(&owner),first)->value[RE_CSS_COLOR]==0);
    assert(re_xpointer_resolve(d,0,&position).match==RE_XP_EXACT);
    re_chapter_reset(&owner);assert(!blocks);
    puts("PASS: immutable chapter/page borrows, CRC/OOM/cancel rollback, cross-orientation XPointer and styles");
}

typedef struct { unsigned calls; bool reject, partial; } projection_fixture_t;
static esp_err_t populate_fixture(void *ctx,re_dom_t *dom) {
    projection_fixture_t *f=ctx;
    ++f->calls;
    if (f->partial) assert(re_dom_set_slice(dom,24));
    uint32_t p;
    esp_err_t err=re_dom_add_element(dom,0,RE_TAG_P,NULL,0,0,0,&p);
    if (err==ESP_OK) err=re_dom_set_attr(dom,p,"style",5,"color:#555",10);
    if (err==ESP_OK) err=re_dom_add_text(dom,p,"桥接文字 Projected text",strlen("桥接文字 Projected text"),0,NULL);
    return err==ESP_OK && f->reject?ESP_ERR_INVALID_RESPONSE:err;
}
static void index_pressure_keeps_source(void) {
    large_book_t src={.head="<body>",
        .row="<p>A harbor letter arrives with punctuation. 书页正文继续阅读。</p>",
        .tail="<p id=tail>Last line.</p></body>",.count=260,.step=240};
    static const re_doc_ops_t ops={.count=fake_count,.kind=fake_kind,.stream=huge_stream};
    re_doc_t doc={.ops=&ops,.state=&src,.format=RE_DOC_EPUB};
    re_chapter_options_t options={.style={.font_px=20},.geometry={.width=158,.height=220}};
    re_chapter_t full={0},ref={0},candidate={0};
    assert(re_chapter_load(&full,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_OK && src.streams==1);
    const size_t complete=full.storage.committed;
    const uint32_t end=re_chapter_page_count(&full)-1;
    re_xpointer_t expected;
    assert(end>40 && re_chapter_page_start(&full,end,&expected));
    options.index_only=true;
    assert(re_chapter_load(&ref,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_OK && src.streams==2);
    const size_t compact=ref.storage.committed;
    assert(complete>=compact+RE_ARENA_BLOCK_SMALL);
    options.index_only=false;options.arena_budget=compact;
    assert(re_chapter_load(&candidate,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_ERR_NO_MEM && src.streams==3);
    options.index_on_pressure=true;
    assert(re_chapter_load(&candidate,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_OK && src.streams==4);
    assert(re_chapter_page_count(&candidate)==end+1 && !re_chapter_page(&candidate,end));
    re_xpointer_t actual;
    uint8_t a[RE_XP_WIRE_BYTES],b[RE_XP_WIRE_BYTES];
    assert(re_chapter_page_start(&candidate,end,&actual) && re_xpointer_encode(&expected,a) &&
        re_xpointer_encode(&actual,b) && !memcmp(a,b,sizeof(a)));
    const re_dom_t *retained=re_chapter_dom(&candidate);
    src.reject=true;
    assert(re_chapter_load(&candidate,&doc,0,RE_CHAPTER_WHOLE,&options)==ESP_ERR_INVALID_CRC && src.streams==5);
    assert(re_chapter_dom(&candidate)==retained);
    re_chapter_reset(&candidate);re_chapter_reset(&ref);re_chapter_reset(&full);assert(!blocks);
    puts("PASS: pressure reuses one validated stream and DOM, CRC does not retry or replace it");
}

static esp_err_t malformed_projection(void *ctx,re_dom_t *dom) {
    const unsigned mode=*(const unsigned *)ctx;
    static const char invalid[]="start \xed\xa0\x80 next";
    static const char nul[]="start \0next";
    uint32_t parent=0;
    if (mode==2) {
        uint32_t ruby;
        esp_err_t err=re_dom_add_element(dom,0,RE_TAG_RUBY,NULL,0,0,0,&ruby);
        if (err==ESP_OK) err=re_dom_add_text(dom,ruby,"字",3,0,NULL);
        if (err==ESP_OK) err=re_dom_add_element(dom,ruby,RE_TAG_RT,NULL,0,0,0,&parent);
        if (err!=ESP_OK) return err;
    } else if (mode==3) {
        uint32_t table,row;
        esp_err_t err=re_dom_add_element(dom,0,RE_TAG_TABLE,NULL,0,0,0,&table);
        if (err==ESP_OK) err=re_dom_add_element(dom,table,RE_TAG_TR,NULL,0,0,0,&row);
        if (err==ESP_OK) err=re_dom_add_element(dom,row,RE_TAG_TD,NULL,0,0,0,&parent);
        if (err!=ESP_OK) return err;
    }
    return re_dom_add_text(dom,parent,mode==1?nul:invalid,mode==1?sizeof(nul)-1:sizeof(invalid)-1,0,NULL);
}

static void projected_chapter(void) {
    re_chapter_options_t o={.style={.book_style=true,.font_px=20},.geometry={.width=200,.height=240}};
    re_chapter_t owner={0};
    projection_fixture_t fixture={0};
    assert(re_chapter_build(&owner,7,&o,populate_fixture,&fixture)==ESP_OK && fixture.calls==1);
    const re_dom_t *d=re_chapter_dom(&owner);
    const re_page_t *p=re_chapter_page(&owner,0);
    re_xpointer_t first;
    assert(p && re_page_start(p,&first) && first.fragment==7 && first.text_off_hint==0);
    assert(re_dom_text_bytes(d)==strlen("桥接文字 Projected text") && re_chapter_slice_count(&owner)==1);
    assert(re_css_style(re_chapter_styles(&owner),1)->value[RE_CSS_COLOR]==5);
    const size_t before=live_bytes;
    // 出错的直接投影不得成为可重放的页；流式 HTML 的替换规则由解析层单独验证。
    // Malformed direct projections must not become replayable pages; streaming HTML repairs bytes separately.
    for (unsigned vertical=0;vertical<2;++vertical) {
        o.vertical=vertical;
        for (unsigned mode=0;mode<4;++mode) {
            if (vertical && mode==2) continue;
            assert(re_chapter_build(&owner,7,&o,malformed_projection,&mode)==ESP_ERR_INVALID_RESPONSE);
            assert(re_chapter_dom(&owner)==d && re_chapter_page(&owner,0)==p && live_bytes==before);
        }
    }
    o.vertical=false;
    fixture.reject=true;
    assert(re_chapter_build(&owner,7,&o,populate_fixture,&fixture)==ESP_ERR_INVALID_RESPONSE);
    assert(re_chapter_page(&owner,0)==p && live_bytes==before);
    fixture.reject=false;fixture.partial=true;
    assert(re_chapter_build(&owner,7,&o,populate_fixture,&fixture)==ESP_ERR_INVALID_ARG);
    assert(re_chapter_page(&owner,0)==p && live_bytes==before);
    fixture.partial=false;
    unsigned remaining=1;
    o.cancelled=cancelled_after;o.cancel_ctx=&remaining;
    assert(re_chapter_build(&owner,7,&o,populate_fixture,&fixture)==ESP_ERR_NOT_FINISHED);
    assert(re_chapter_page(&owner,0)==p && live_bytes==before);
    o.cancelled=NULL;
    unsigned no_mem=0;
    for (size_t i=0;i<28;++i) {
        re_chapter_t candidate={0};
        calls=0;fail_after=i;
        const esp_err_t err=re_chapter_build(&candidate,7,&o,populate_fixture,&fixture);
        fail_after=SIZE_MAX;
        if (err==ESP_OK) assert(re_chapter_page(&candidate,0));
        else { assert(err==ESP_ERR_NO_MEM && !re_chapter_dom(&candidate));++no_mem; }
        re_chapter_reset(&candidate);
        assert(re_chapter_page(&owner,0)==p && live_bytes==before);
    }
    assert(no_mem>2);
    re_chapter_reset(&owner);assert(!blocks);
    puts("PASS: verified projection uses the same style/page owner and keeps earlier borrows on rejection, cancellation or OOM");
}
static unsigned choose_last_fixture(void *ctx,const re_html_slice_t *slice) {
    (void)ctx;
    return slice->index+1;
}
static esp_err_t reject_last_fixture(void *ctx,const re_html_slice_t *slice) {
    assert(slice->index>0);
    ++*(unsigned *)ctx;
    return ESP_ERR_INVALID_RESPONSE;
}
static esp_err_t index_fixture(void *ctx,re_dom_t *dom) {
    const char *text=ctx;
    size_t len=strlen(text);
    esp_err_t err=re_dom_bind_text(dom,text,len);
    for(unsigned i=0;err==ESP_OK && i<len;i+=512)
        err=re_dom_add_text_span(dom,0,i,512,NULL);
    return err;
}
static esp_err_t hash_page(void *ctx,const re_page_t *page,const re_paint_cmd_t *c) {
    (void)page;
    uint32_t *hash=ctx;
    const uint32_t words[]={c->node,c->offset,c->length,c->baseline,c->aux,c->kind,c->flags,c->gray,
        c->pattern,c->box.x,c->box.y,c->box.w,c->box.h};
    for (size_t i=0;i<sizeof(words)/sizeof(*words);++i) *hash=(*hash^words[i])*16777619u;
    return ESP_OK;
}
static uint32_t paint_digest(const re_page_t *page) {
    uint32_t digest=2166136261u;
    re_paint_cursor_t c;
    bool done=false;
    re_paint_begin(page,&c);
    assert(re_paint_replay(&c,UINT32_MAX,hash_page,&digest,&done)==ESP_OK && done);
    return digest;
}
typedef struct { const re_chapter_t *full; uint32_t seen; } replay_fixture_t;
static esp_err_t verify_replay_page(void *ctx,uint32_t page,const re_page_t *source) {
    replay_fixture_t *test=ctx;
    assert(page==test->seen++);
    if (test->full) assert(paint_digest(source)==paint_digest(re_chapter_page(test->full,page)));
    return ESP_OK;
}
static re_glyph_metrics_t drift_glyph(void *ctx,const re_style_t *style,uint32_t cp) {
    (void)ctx;(void)style;(void)cp;
    return (re_glyph_metrics_t){44,24,8};
}
static uint16_t drift_advance(void *ctx,const re_style_t *style,uint32_t cp) {
    (void)ctx;(void)style;(void)cp;
    return 44;
}
static void bounded_page_index(void) {
    static char text[16u*1024u+1];
    static const char prose[]="Thirty-seven letters were found under the old bridge. ";
    for (size_t i=0;i<sizeof(text)-1;++i) text[i]=i%217==0?'\n':prose[i%(sizeof(prose)-1)];
    for (unsigned vertical=0;vertical<2;++vertical) {
        re_chapter_t full={0},indexed={0};
        re_chapter_view_t view={0};
        re_chapter_options_t options={.vertical=vertical,.style={.plain_text=true,.font_px=22,.force_align=true,
            .paragraph_align=RE_CSS_JUSTIFY,.plain_line_px=30},.geometry={.width=240,.height=320,.reading_guides=true}};
        assert(re_chapter_build(&full,7,&options,index_fixture,text)==ESP_OK);
        const uint32_t count=re_chapter_page_count(&full);
        assert(count>24);
        options.index_only=true;
        options.arena_budget=3u*RE_ARENA_BLOCK_SMALL;
        assert(re_chapter_build(&indexed,7,&options,index_fixture,text)==ESP_OK);
        assert(re_chapter_page_count(&indexed)==count && indexed.storage.committed<=options.arena_budget &&
            full.storage.committed>indexed.storage.committed);
        assert(!re_chapter_page(&indexed,0));
        assert(re_chapter_page_byte(&indexed,count)==RE_DOM_NO_OFFSET && !re_chapter_set_page_byte(&indexed,count,0));
        for (uint32_t i=0;i<count;++i) {
            assert(re_chapter_page_byte(&indexed,i)==RE_DOM_NO_OFFSET);
            assert(re_chapter_set_page_byte(&indexed,i,i+4096u) && re_chapter_page_byte(&indexed,i)==i+4096u);
            re_xpointer_t a,b;
            uint8_t wx[RE_XP_WIRE_BYTES],wy[RE_XP_WIRE_BYTES];
            assert(re_page_start(re_chapter_page(&full,i),&a) && re_chapter_page_start(&indexed,i,&b));
            assert(re_xpointer_encode(&a,wx) && re_xpointer_encode(&b,wy) && !memcmp(wx,wy,sizeof(wx)));
            uint32_t found=UINT32_MAX;
            assert(re_chapter_locate(&indexed,&b,&found) && found==i);
        }
        assert(full.storage.committed>=indexed.storage.committed+RE_ARENA_BLOCK_SMALL);
        options.arena_budget=RE_ARENA_BLOCK_SMALL;
        options.geometry.width=0;options.vertical=!vertical;
        const uint32_t requests[]={count-1,0,count/2,1,count-2};
        for (size_t i=0;i<sizeof(requests)/sizeof(*requests);++i) {
            const uint32_t n=requests[i];
            assert(re_chapter_materialize(&indexed,n,&options,&view)==ESP_OK);
            assert(view.storage.committed<=options.arena_budget &&
                re_page_command_count(view.page)==re_page_command_count(re_chapter_page(&full,n)) &&
                paint_digest(view.page)==paint_digest(re_chapter_page(&full,n)));
        }
        replay_fixture_t replay={.full=&full};
        const size_t before_replay=live_bytes;
        assert(re_chapter_replay_index(&indexed,&options.metrics,verify_replay_page,&replay)==ESP_OK && replay.seen==count);
        replay=(replay_fixture_t){0};
        const re_layout_metrics_t drift={.glyph=drift_glyph,.vertical_advance=drift_advance};
        assert(re_chapter_replay_index(&indexed,&drift,verify_replay_page,&replay)==ESP_ERR_INVALID_STATE && replay.seen<count);
        assert(live_bytes==before_replay);
        const re_page_t *prior=view.page;
        const size_t live=live_bytes;
        const uint32_t digest=paint_digest(prior);
        options.arena_budget=8;
        assert(re_chapter_materialize(&indexed,0,&options,&view)==ESP_ERR_NO_MEM && view.page==prior);
        options.arena_budget=RE_ARENA_BLOCK_SMALL;
        unsigned remaining=2;
        options.cancelled=cancelled_after;options.cancel_ctx=&remaining;
        assert(re_chapter_materialize(&indexed,count-1,&options,&view)==ESP_ERR_NOT_FINISHED && view.page==prior);
        assert(live==live_bytes && digest==paint_digest(prior));
        reset(&view.storage);re_chapter_reset(&indexed);re_chapter_reset(&full);
        assert(!blocks);
    }
    puts("PASS: bounded chapter index, exact horizontal and vertical page starts, checked metadata replay, one-page paint materialization and rollback");
}
static void replay_bank_transactions(void) {
    static char text[4097];
    memset(text,'a',sizeof(text)-1);
    for (size_t i=20;i<sizeof(text)-1;i+=21) text[i]=' ';
    re_arena_bank_t bank={0};
    fail_after=calls;
    assert(!re_arena_bank_prepare(&bank) && !bank.base && !blocks);
    assert(re_arena_bank_prepare(&bank) && re_arena_bank_prepare(&bank));
    const size_t one_grant=calls;
    re_chapter_options_t options={.index_only=true,.style={.plain_text=true,.font_px=22,.plain_line_px=30},
        .geometry={.width=240,.height=320,.bounded_recovery=true,.replay_bank=&bank}};
    re_chapter_t index={0}; re_chapter_view_t view={0};
    assert(re_chapter_build(&index,1,&options,index_fixture,text)==ESP_OK);
    assert(re_chapter_page_count(&index)>2 && re_chapter_materialize(&index,1,&options,&view)==ESP_OK);
    const re_page_t *old=view.page;
    const uint32_t digest=paint_digest(old),used=bank.used;
    re_arena_bank_release(&bank);
    assert(bank.base && blocks==1);

    re_arena_t hold;
    re_arena_init(&hold,RE_ARENA_BLOCK_SMALL,RE_ARENA_REPLAY_BANK_BYTES,RE_ARENA_REPLAY_RESERVE);
    hold.bank=&bank;
    const re_arena_mark_t mark=re_arena_mark(&hold);
    while (re_arena_alloc(&hold,4096)) {}
    assert(bank.used==UINT32_MAX);
    assert(re_chapter_materialize(&index,2,&options,&view)==ESP_ERR_NO_MEM);
    assert(view.page==old && paint_digest(view.page)==digest && bank.used==UINT32_MAX);
    re_arena_rewind(&hold,mark);
    assert(bank.used==used && !hold.committed);
    assert(re_chapter_materialize(&index,2,&options,&view)==ESP_OK && calls==one_grant);
    re_arena_reset(&view.storage); re_chapter_reset(&index);
    assert(!bank.used && live_bytes==RE_ARENA_REPLAY_BANK_BYTES);
    re_arena_bank_release(&bank);
    assert(!bank.base && !blocks);
    puts("PASS: admitted replay bank rolls back exhausted page preparation and returns every loan without a fresh grant");
}
static esp_err_t whole_borrowed_leaf(void *ctx,re_dom_t *dom) {
    const char *text=ctx;
    const size_t len=strlen(text);
    const esp_err_t err=re_dom_bind_text(dom,text,len);
    return err==ESP_OK?re_dom_add_text_span(dom,0,0,len,NULL):err;
}
static void full_page_index_limit(void) {
    static char full[4096u*2u+3u];
    for (unsigned i=0;i<4096u*2u;i+=2) { full[i]='a'; full[i+1]='\n'; }
    const re_chapter_options_t options={.index_only=true,.style={.plain_text=true,.font_px=12,.plain_line_px=16},
        .geometry={.width=40,.height=16}};
    re_chapter_t index={0};
    re_chapter_view_t view={0};
    assert(re_chapter_build(&index,0,&options,whole_borrowed_leaf,full)==ESP_OK);
    assert(re_chapter_page_count(&index)==4096u);
    assert(re_chapter_materialize(&index,4095u,&options,&view)==ESP_OK);
    uint32_t from;
    assert(re_page_start_node(view.page,&from) && from==8190u);
    const re_dom_t *before=re_chapter_dom(&index);
    // 借用旧树的文本仍只读；使用独立超限输入验证事务。/ Borrowed origin text stays immutable; use independent overflow input for rollback.
    char excess[sizeof(full)];
    memcpy(excess,full,sizeof(full));
    excess[8192]='z';
    assert(re_chapter_build(&index,0,&options,whole_borrowed_leaf,excess)==ESP_ERR_INVALID_SIZE);
    assert(re_chapter_dom(&index)==before && re_chapter_page_count(&index)==4096u);
    re_arena_reset(&view.storage); re_chapter_reset(&index);
    assert(!blocks);
    puts("PASS: native paging retains the full historical 4096-page limit and rejects the next page transactionally");
}
static void extended_page_origin(void) {
    static char text[40u*1024u+1];
    for (size_t i=0;i<sizeof(text)-1u;++i) text[i]=i%8?'a':' ';
    const re_chapter_options_t options={.index_only=true,.style={.plain_text=true,.font_px=22,.plain_line_px=30},
        .geometry={.width=400,.height=600}};
    re_chapter_t index={0}; re_chapter_view_t view={0};
    assert(re_chapter_build(&index,2,&options,whole_borrowed_leaf,text)==ESP_OK);
    const uint32_t page=re_chapter_page_count(&index)-1;
    uint32_t local=0,located=0;
    const uint32_t origin=re_chapter_page_origin(&index,page,&local);
    assert(origin && local>=32767u);
    assert(!re_chapter_set_page_byte(&index,page,999) && re_chapter_page_byte(&index,page)==RE_DOM_NO_OFFSET);
    re_xpointer_t xp;
    assert(re_chapter_page_start(&index,page,&xp) && xp.offset==local && xp.text_off_hint==local);
    assert(re_chapter_locate(&index,&xp,&located) && located==page);
    assert(re_chapter_materialize(&index,page,&options,&view)==ESP_OK);
    uint32_t replay_offset=0;
    assert(re_page_start_node(view.page,&replay_offset)==origin && replay_offset==local);
    reset(&view.storage);re_chapter_reset(&index);
    assert(!blocks);
    puts("PASS: a page starting beyond bit-packed local range preserves the complete borrowed-leaf offset through locate and replay");
}
static void borrowed_dom_text(void) {
    char *raw=malloc(4);assert(raw);memcpy(raw,"A章",4);
    re_arena_t arena;init(&arena);
    re_dom_t *dom=re_dom_create(&arena);assert(dom);
    uint32_t first=0,last=0;
    assert(re_dom_add_text_span(dom,0,0,1,&first)==ESP_ERR_INVALID_ARG);
    assert(re_dom_bind_text(dom,raw,4)==ESP_OK && re_dom_bind_text(dom,raw,4)==ESP_ERR_INVALID_ARG);
    assert(re_dom_add_text_span(dom,0,0,2,NULL)==ESP_ERR_INVALID_ARG);
    assert(re_dom_add_text_span(dom,0,2,2,NULL)==ESP_ERR_INVALID_ARG);
    assert(re_dom_add_text_span(dom,0,1,4,NULL)==ESP_ERR_INVALID_ARG);
    assert(re_dom_add_text_span(dom,0,0,1,&first)==ESP_OK && re_dom_add_text_span(dom,0,1,3,&last)==ESP_OK);
    assert(re_dom_seal(dom)==ESP_OK && re_dom_text_bytes(dom)==4);
    assert(re_dom_text(dom,first)==raw && re_dom_text(dom,last)==raw+1 && re_dom_source(dom,last)==1);
    assert(re_dom_add_text_span(dom,0,0,1,NULL)==ESP_ERR_INVALID_ARG);
    // 精确长度的分配后无可读字节：封页和末端定位都不得读 source[len]。
    // The exact-size allocation has no trailing byte; page sealing and EOF positions must not read source[len].
    re_xpointer_t xp;
    assert(re_xpointer_make(dom,7,last,3,&xp) && xp.text_off_hint==4);
    const re_xp_target_t tail=re_xpointer_resolve(dom,7,&xp);
    assert(tail.match==RE_XP_EXACT && tail.node==last && tail.offset==3);
    re_page_t *page=re_page_create(&arena,dom,NULL,7,300,300);assert(page);
    re_paint_cmd_t line={.kind=RE_PAINT_TEXT_RUN,.node=last,.length=3};
    assert(re_page_append(page,&line)==ESP_OK);
    line.offset=1;line.length=2;
    assert(re_page_append(page,&line)==ESP_ERR_INVALID_ARG);
    re_page_seal(page);reset(&arena);assert(!blocks && !memcmp(raw,"A章",4));free(raw);
    puts("PASS: non-terminated borrowed DOM spans expose exact in-bounds bytes, scalar guards and EOF paint; no ownership transfer");
}
static void positioned_slices(void) {
    char row[633];memset(row,'x',sizeof(row)-1);row[sizeof(row)-1]=0;
    large_book_t src={.head="<style>p{color:#777}</style><body><div id=wrap><p id=first>First</p><!--",
        .row=row,.tail="--><p id=last>Exact end position</p></div></body>",.count=1800,.step=41};
    static const re_doc_ops_t ops={.count=fake_count,.kind=fake_kind,.stream=huge_stream};
    re_doc_t doc={.ops=&ops,.state=&src,.format=RE_DOC_EPUB};
    re_chapter_options_t o={.style={.book_style=true,.font_px=20},
        .geometry={.width=200,.height=220,.left=10,.top=10,.right=10,.bottom=10}};
    re_chapter_t ch={0};
    assert(re_chapter_load(&ch,&doc,0,0,&o)==ESP_OK);
    assert(re_chapter_slice(&ch)==0 && re_chapter_slice_count(&ch)>1);
    const re_dom_t *d=re_chapter_dom(&ch);
    re_xpointer_t start;
    assert(re_xpointer_make(d,0,node(d,anchor(d,"first"))->first_child,0,&start));
    uint32_t last=re_chapter_slice_count(&ch)-1;
    assert(re_chapter_load(&ch,&doc,0,last,&o)==ESP_OK);
    assert(last==re_chapter_slice(&ch));
    d=re_chapter_dom(&ch);
    const size_t before=live_bytes;
    unsigned rejections=0;
    re_chapter_slice_choice_t bad={.choose=choose_last_fixture,.complete=reject_last_fixture,.ctx=&rejections};
    assert(re_chapter_load_chosen(&ch,&doc,0,&o,&bad)==ESP_ERR_INVALID_RESPONSE && rejections==1);
    assert(d==re_chapter_dom(&ch) && live_bytes==before);
    uint32_t end=anchor(d,"last");
    assert(re_css_style(re_chapter_styles(&ch),end)->value[RE_CSS_COLOR]==7);
    re_xpointer_t xp;
    assert(re_xpointer_make(d,0,node(d,end)->first_child,6,&xp));
    assert(re_chapter_load(&ch,&doc,0,last+1,&o)==ESP_ERR_NOT_FOUND&&d==re_chapter_dom(&ch));
    o.vertical=true;
    uint32_t p=UINT32_MAX;
    src.reject=true;
    assert(re_chapter_load_position(&ch,&doc,&start,&o,&p)==ESP_ERR_INVALID_CRC&&p==UINT32_MAX&&d==re_chapter_dom(&ch));
    src.reject=false;
    assert(re_chapter_load_position(&ch,&doc,&start,&o,&p)==ESP_OK&&p==0&&re_chapter_slice(&ch)==0);
    assert(re_chapter_load_position(&ch,&doc,&xp,&o,&p)==ESP_OK&&p==0&&re_chapter_slice(&ch)==last);
    assert(re_xpointer_resolve(re_chapter_dom(&ch),0,&xp).match==RE_XP_EXACT);
    re_xpointer_t hint={.text_off_hint=xp.text_off_hint,.flags=RE_XP_HINT_ONLY};
    assert(re_chapter_load_position(&ch,&doc,&hint,&o,&p)==ESP_OK&&re_chapter_slice(&ch)==last);
    re_chapter_reset(&ch);assert(!blocks);
    puts("PASS: locate structural and hinted targets across slices, transactional CRC and head stylesheet reuse");
}

static uint32_t skip_fixture(void *ctx, uint32_t at) {
    return at == *(const uint32_t *)ctx ? at + 3 : at;
}

static void legacy_coordinates(void) {
    re_arena_t dom, temp;
    init(&dom); init(&temp);
    const char *source="<p>向日葵 <b>章</b><img src='pic.png'></p><p id=second>正文&nbsp;&nbsp;  测试</p>";
    const char *old="向日葵　章\nIMG\n正文 测试\n";
    const uint32_t placeholder=(uint32_t)strlen("向日葵　章\n");
    re_dom_t *d;
    assert(parse(&dom,source,strlen(source),RE_FRAGMENT_HTML_UTF8,7,&d)==ESP_OK);
    size_t shadow_len=0;
    char shadow[128];
    assert(re_position_slice_text(d,NULL,0,&shadow_len)==ESP_OK && shadow_len<sizeof(shadow));
    assert(re_position_slice_text(d,shadow,sizeof(shadow),&shadow_len)==ESP_OK);
    assert(strstr(shadow,"向日葵 章\n正文"));
    shadow[0]='x';
    assert(re_position_slice_text(d,shadow,2,&shadow_len)==ESP_ERR_INVALID_SIZE&&shadow[0]=='x');
    re_position_map_t m={0};
    assert(re_position_map_build(&m,&temp,d,old,(uint32_t)strlen(old),NULL,NULL)==ESP_ERR_NOT_FOUND);
    assert(!temp.committed && !m.count);
    size_t living=live_bytes; calls=0; fail_after=0;
    assert(re_position_map_build(&m,&temp,d,old,(uint32_t)strlen(old),skip_fixture,(void *)&placeholder)==ESP_ERR_NO_MEM);
    assert(living==live_bytes && !temp.committed && !m.count);
    fail_after=SIZE_MAX;
    assert(re_position_map_build(&m,&temp,d,old,(uint32_t)strlen(old),skip_fixture,(void *)&placeholder)==ESP_OK);
    uint32_t end_before=re_dom_text_offset(d,node(d,anchor(d,"second"))->first_child), logical=0, legacy=0;
    assert(re_position_to_dom(&m,placeholder,&logical)&&logical==end_before&&logical!=placeholder);
    assert(re_position_to_old(&m,logical,&legacy)&&legacy==placeholder+4);
    assert(re_position_to_old(&m,re_dom_text_bytes(d),&legacy)&&legacy==strlen(old));
    assert(!re_position_to_old(&m,re_dom_text_bytes(d)+1,&legacy));
    assert(re_position_map_build(&m,&temp,d,"different",9,NULL,NULL)==ESP_ERR_NOT_FOUND);
    assert(re_position_to_dom(&m,placeholder+4,&logical)&&logical==end_before);
    re_xpointer_t a={0}, b={0};
    const char *quote="章\n正文　测试";
    assert(re_position_find_quote(&temp,d,5,end_before,24,NULL,quote,strlen(quote),&a,&b)==ESP_OK);
    re_xp_target_t first=re_xpointer_resolve(d,5,&a),last=re_xpointer_resolve(d,5,&b);
    assert(first.match==RE_XP_EXACT && last.match==RE_XP_EXACT && !strcmp(re_dom_text(d,first.node),"章"));
    assert(last.offset==node(d,last.node)->text_len && last.node==node(d,anchor(d,"second"))->first_child);
    assert(re_position_find_quote(&temp,d,5,end_before,24,NULL,"正文测试",strlen("正文测试"),&a,&b)==ESP_ERR_NOT_FOUND);
    assert(a.fragment==5 && b.fragment==5);
    reset(&dom);
    const char *repeat="<p><b>he</b>llo hello</p>";
    assert(parse(&dom,repeat,strlen(repeat),RE_FRAGMENT_HTML_UTF8,1,&d)==ESP_OK);
    assert(re_position_find_quote(&temp,d,3,3,15,NULL,"hello",5,&a,&b)==ESP_ERR_NOT_FOUND);
    assert(a.fragment==5 && b.fragment==5);
    assert(re_position_find_quote(&temp,d,3,5,15,NULL,"hello",5,&a,&b)==ESP_OK);
    assert(a.text_off_hint==6 && b.text_off_hint==11);
    assert(re_position_find_quote(&temp,d,3,2,2,NULL,"hello",5,&a,&b)==ESP_OK);
    assert(a.text_off_hint==0 && b.text_off_hint==5);
    assert(re_position_find_quote(&temp,d,3,99,2,NULL,"hello",5,&a,&b)==ESP_ERR_NOT_FOUND);
    reset(&dom); reset(&temp); assert(!blocks);
    puts("PASS: legacy whitespace/image bridge, UTF-8 quote, overlapping inline text, nearest/tied quote and OOM rollback");
}

static void legacy_fragment_parts(void) {
    re_arena_t source,temp;
    init(&source); init(&temp);
    const char *q="<p>向日葵 <strong>chapter</strong></p>";
    const char *old="向日葵 chapter\n　正文 测试\n";
    uint32_t next=999,second=(uint32_t)strlen("向日葵 chapter\n　"),old_len=(uint32_t)strlen(old);
    uint32_t at=0;
    re_dom_t *dom;
    assert(parse(&source,q,strlen(q),RE_FRAGMENT_HTML_UTF8,2,&dom)==ESP_OK);
    assert(re_position_map_match_part(NULL,NULL,dom,old,old_len,0,&next)==ESP_OK && next==second);
    assert(!re_position_equivalent(dom,old,old_len,NULL,NULL));
    const char *bad[]={"向日葵 chapter正文", "向日葵 chapter 正文", "向日葵 chapter　正文", "向日葵chapter\n正文"};
    for (size_t i=0;i<sizeof(bad)/sizeof(*bad);++i)
        assert(re_position_map_match_part(NULL,NULL,dom,bad[i],(uint32_t)strlen(bad[i]),0,&next)==ESP_ERR_NOT_FOUND && next==second);
    reset(&source);
    q="<p>正文 <em>测试</em></p>";
    assert(parse(&source,q,strlen(q),RE_FRAGMENT_HTML_UTF8,3,&dom)==ESP_OK);
    re_position_map_t map={0};
    assert(re_position_map_match_part(&map,&temp,dom,old,old_len,second,&next)==ESP_OK && next==old_len);
    assert(map.old_start==second && map.old_end==old_len);
    assert(!re_position_to_dom(&map,second-1,&at));
    assert(re_position_to_dom(&map,second,&at) && at==0);
    assert(re_position_to_old(&map,at,&at) && at==second);
    assert(re_position_to_old(&map,re_dom_text_bytes(dom),&at) && at==old_len);
    const char *not_seam="向日葵 正文 测试";
    assert(re_position_map_match_part(NULL,NULL,dom,not_seam,(uint32_t)strlen(not_seam),
        (uint32_t)strlen("向日葵 "),&next)==ESP_ERR_NOT_FOUND && next==old_len);
    assert(re_position_map_match_part(NULL,NULL,dom,old,old_len,second+1,&next)==ESP_ERR_NOT_FOUND && next==old_len);
    reset(&temp); map=(re_position_map_t){0};
    size_t living=live_bytes;
    calls=0; fail_after=0;
    assert(re_position_map_match_part(&map,&temp,dom,old,old_len,second,&next)==ESP_ERR_NO_MEM);
    assert(living==live_bytes && !temp.committed && !map.count && next==old_len);
    fail_after=SIZE_MAX;
    reset(&source); reset(&temp); assert(!blocks);
    puts("PASS: physical fragment proof accepts whole legacy paragraphs and preserves their absolute bounds, never a partial word or inline seam");
}


typedef struct {
    re_position_slice_proof_t proof;
    const char *old;
    uint32_t bytes,first_end;
    bool checked_oom,checked_window;
} legacy_slice_test_t;
typedef struct { const char *bytes; uint32_t start,end; } memory_projection_t;
static esp_err_t memory_projection(void *ctx,uint32_t at,size_t needed,const char **bytes,size_t *available) {
    const memory_projection_t *mem=ctx;
    if (at<mem->start || at>mem->end || needed>mem->end-at) return ESP_ERR_INVALID_ARG;
    *bytes=mem->bytes+(at-mem->start);*available=mem->end-at;
    return ESP_OK;
}

static esp_err_t fixture_match_window(re_position_slice_proof_t *proof,uint32_t index,const re_dom_t *dom,
    const char *old,uint32_t size,re_position_map_t *map,re_arena_t *arena,bool images,re_position_slice_event_fn observe,void *ctx) {
    if (!proof || !old || size>UINT32_MAX-proof->old_at) return ESP_ERR_INVALID_ARG;
    memory_projection_t mem={old,proof->old_at,proof->old_at+size};
    const re_position_source_t source={memory_projection,&mem,mem.end};
    return re_position_slice_match_source(proof,index,dom,&source,map,arena,images,observe,ctx);
}

static esp_err_t fixture_match(re_position_slice_proof_t *proof,uint32_t index,const re_dom_t *dom,
    const char *old,uint32_t size,re_position_map_t *map,re_arena_t *arena) {
    if (!proof || !old || proof->old_at>size) return ESP_ERR_INVALID_ARG;
    return fixture_match_window(proof,index,dom,old+proof->old_at,size-proof->old_at,map,arena,false,NULL,NULL);
}

static bool fixture_complete(const re_position_slice_proof_t *proof,const char *old,uint32_t size) {
    if (!old) return false;
    memory_projection_t mem={old,0,size};
    const re_position_source_t source={memory_projection,&mem,size};
    return re_position_slice_end(proof,&source)==ESP_OK;
}

typedef struct {
    const char *bytes;
    uint32_t start,end,last;
    unsigned calls,passes;
    esp_err_t replay_error;
    bool oversized;
    char page[17];
} legacy_window_test_t;

static esp_err_t tiny_legacy_window(void *ctx,uint32_t at,size_t need,const char **bytes,size_t *available) {
    legacy_window_test_t *w=ctx;
    assert(at>=w->start && at<w->end && need && need<=3u && need<=w->end-at);
    if (!w->calls++ || at<w->last) ++w->passes;
    if (w->passes>1 && w->replay_error!=ESP_OK) return w->replay_error;
    w->last=at;
    size_t n=w->end-at;
    if (n>sizeof(w->page)) n=sizeof(w->page);
    memcpy(w->page,w->bytes+(at-w->start),n);
    *bytes=w->page;
    *available=w->oversized?w->end-at+1u:n;
    return ESP_OK;
}

static esp_err_t legacy_slice_visit(void *ctx,const re_html_slice_t *slice) {
    legacy_slice_test_t *test=ctx;
    re_arena_t scratch;
    init(&scratch);
    re_position_map_t map={0};
    if (!test->checked_oom) {
        re_position_slice_proof_t next=test->proof;
        calls=0;fail_after=0;
        assert(fixture_match(&test->proof,slice->index,slice->dom,test->old,test->bytes,&map,&scratch)==ESP_ERR_NO_MEM);
        fail_after=SIZE_MAX;
        assert(!memcmp(&next,&test->proof,sizeof(next)) && !map.count && !scratch.committed);
        test->checked_oom=true;
    }
    const re_position_slice_proof_t start=test->proof;
    esp_err_t err=fixture_match(&test->proof,slice->index,slice->dom,test->old,test->bytes,&map,&scratch);
    if (err==ESP_OK && map.count) {
        uint32_t logical,offset;
        assert(map.old_end==test->proof.old_at && map.dom_end==test->proof.logical);
        assert(re_position_to_dom(&map,map.old_start,&logical));
        assert(re_position_to_old(&map,logical,&offset) && offset>=map.old_start && offset<map.old_end);
        if (!slice->index) test->first_end=map.old_end;
        else {
            assert(!re_position_to_dom(&map,map.old_start-1,&logical));
            if (!test->checked_window) {
                uint32_t bytes=map.old_end-map.old_start;
                char *window=malloc(bytes); assert(window);
                memcpy(window,test->old+start.old_at,bytes);
                re_position_slice_proof_t replay=start;
                re_position_map_t bounded={0};
                assert(fixture_match_window(&replay,slice->index,slice->dom,window,bytes-1,&bounded,&scratch,
                    false,NULL,NULL)==ESP_ERR_NOT_FOUND && !bounded.count && replay.old_at==start.old_at);
                assert(fixture_match_window(&replay,slice->index,slice->dom,window,UINT32_MAX,&bounded,&scratch,
                    false,NULL,NULL)==ESP_ERR_INVALID_ARG && !bounded.count);
                assert(fixture_match_window(&replay,slice->index,slice->dom,window,bytes,&bounded,&scratch,
                    false,NULL,NULL)==ESP_OK);
                assert(replay.old_at==map.old_end && replay.logical==map.dom_end && bounded.count==map.count);
                for (uint32_t at=map.old_start;at<map.old_end;++at) {
                    uint32_t a,b;
                    bool found=re_position_to_dom(&map,at,&a);
                    assert(re_position_to_dom(&bounded,at,&b)==found && (!found || a==b));
                }
                legacy_window_test_t tiny={.bytes=window,.start=map.old_start,.end=map.old_end};
                const re_position_source_t source={tiny_legacy_window,&tiny,tiny.end};
                replay=start;
                re_position_map_t streamed={0};
                assert(re_position_slice_match_source(&replay,slice->index,slice->dom,&source,&streamed,&scratch,
                    false,NULL,NULL)==ESP_OK && tiny.passes==2 && tiny.calls>2);
                assert(replay.old_at==map.old_end && streamed.count==map.count);
                for (uint32_t at=map.old_start;at<map.old_end;++at) {
                    uint32_t a,b;
                    bool found=re_position_to_dom(&map,at,&a);
                    assert(re_position_to_dom(&streamed,at,&b)==found && (!found || a==b));
                }
                const re_position_map_t intact=streamed;
                replay=start;tiny.calls=tiny.passes=0;tiny.replay_error=ESP_ERR_INVALID_CRC;
                const size_t used=scratch.committed;
                assert(re_position_slice_match_source(&replay,slice->index,slice->dom,&source,&streamed,&scratch,
                    false,NULL,NULL)==ESP_ERR_INVALID_CRC && tiny.passes==2 && scratch.committed==used);
                assert(!memcmp(&replay,&start,sizeof(start)) && !memcmp(&streamed,&intact,sizeof(streamed)));
                tiny.calls=tiny.passes=0;tiny.oversized=true;tiny.replay_error=ESP_OK;
                assert(re_position_slice_match_source(&replay,slice->index,slice->dom,&source,&streamed,&scratch,
                    false,NULL,NULL)==ESP_ERR_INVALID_RESPONSE && !memcmp(&streamed,&intact,sizeof(streamed)));
                free(window);
                test->checked_window=true;
            }
        }
    }
    reset(&scratch);
    return err;
}
static void legacy_sliced_coordinates(void) {
    const char row[]="in<em>ter</em>word雪XYZ";
    const char flat[]="interword雪XYZ";
    const char tail[]="<br>tail</p><p>last</p></body></html>";
    large_book_t book={.head="<html><body><p>",.row=row,.tail=tail,.count=22000,.step=37};
    uint32_t n=(sizeof(flat)-1)*book.count;
    char *old=malloc((size_t)n+32); assert(old);
    for (size_t i=0;i<book.count;++i) memcpy(old+i*(sizeof(flat)-1),flat,sizeof(flat)-1);
    memcpy(old+n,"\ntail\nlast\n",sizeof("\ntail\nlast\n"));
    const re_doc_ops_t ops={.count=fake_count,.kind=fake_kind,.stream=huge_stream};
    re_doc_t doc={.ops=&ops,.state=&book};
    legacy_slice_test_t test={.old=old,.bytes=n+11};
    assert(re_html_walk_slices(&doc,0,legacy_slice_visit,&test)==ESP_OK && test.proof.index>3 && test.checked_window);
    assert(fixture_complete(&test.proof,test.old,test.bytes) && !blocks);
    const char spaces[]=" \xc2\xa0\xe3\x80\x80\n";
    legacy_window_test_t tail_window={.bytes=spaces,.start=test.proof.old_at,.end=test.proof.old_at+sizeof(spaces)-1u};
    const re_position_source_t tail_source={tiny_legacy_window,&tail_window,tail_window.end};
    assert(re_position_slice_end(&test.proof,&tail_source)==ESP_OK && tail_window.calls);
    tail_window.oversized=true;
    assert(re_position_slice_end(&test.proof,&tail_source)==ESP_ERR_INVALID_RESPONSE);
    uint32_t at=test.first_end;
    assert(at<n);
    memmove(old+at+1,old+at,test.bytes-at);
    old[at]=' ';
    test=(legacy_slice_test_t){.old=old,.bytes=n+12,.checked_oom=true};
    assert(re_html_walk_slices(&doc,0,legacy_slice_visit,&test)==ESP_ERR_NOT_FOUND && test.proof.index==1 && !blocks);
    memmove(old+at,old+at+1,n+11-at);
    old[n+10]='!';
    test=(legacy_slice_test_t){.old=old,.bytes=n+11,.checked_oom=true};
    assert(re_html_walk_slices(&doc,0,legacy_slice_visit,&test)==ESP_OK && test.proof.index>3);
    assert(!fixture_complete(&test.proof,test.old,test.bytes) && !blocks);
    old[n+10]='\n';
    book.reject=true;
    test=(legacy_slice_test_t){.old=old,.bytes=n+11,.checked_oom=true};
    assert(re_html_walk_slices(&doc,0,legacy_slice_visit,&test)==ESP_ERR_INVALID_CRC && !blocks);
    free(old);
    puts("PASS: streamed legacy coordinate proof preserves UTF-8 and word seams, rejects tails, window read failures, CRC failure, and OOM publication");
}
static void heading_prefix(void) {
    static const struct { const char *html, *want; } cases[] = {
        {"<head><title>Metadata</title></head><nav><h1>TOC</h1></nav><aside><h2>Note</h2></aside>"
         "<div epub:type='FOOTNOTE'><h1>Another note</h1></div><h1 hidden>Hidden</h1>"
         "<h2><b> East </b><br>Gate<img src='cover.png'>今日&nbsp;开门</h2><h1>Later</h1>", "East Gate 今日 开门"},
        {"<h1>cut off</h1", ""},
        {"<h1>open</h2>", ""},
        {"<h1>implicit<h2>Complete</h2>", "Complete"},
        {"<h1><img src='cover.png'></h1><h4>Fourth</h4><h3>A&NotEqualTilde;B</h3>", "A≂̸B"},
        {"<h2 data-quote='</h2>'>One<!-- </h2> --><script>'</h2>'</script>Two</h2>", "OneTwo"},
    };
    char title[160];
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        assert(re_html_heading_prefix((const uint8_t *)cases[i].html, strlen(cases[i].html), title, sizeof(title)) == ESP_OK);
        assert(!strcmp(title, cases[i].want));
    }
    static const char wide[] = "<h1>中文书</h1>";
    assert(re_html_heading_prefix((const uint8_t *)wide, sizeof(wide) - 1u, title, 8) == ESP_OK);
    assert(!strcmp(title, "中文"));
    static const uint8_t utf16[] = {0xff,0xfe, '<',0,'h',0,'1',0,'>',0, 0x66,0x4e, '<',0,'/',0,'h',0,'1',0,'>',0};
    assert(re_html_heading_prefix(utf16, sizeof(utf16), title, sizeof(title)) == ESP_OK && !strcmp(title, "书"));
    size_t live = blocks;
    fail_after = calls;
    assert(re_html_heading_prefix((const uint8_t *)wide, sizeof(wide) - 1u, title, sizeof(title)) == ESP_ERR_NO_MEM);
    assert(!title[0] && blocks == live);
    fail_after = SIZE_MAX;
}

static void markup_lexing(void) {
    const char html[]=" &name='a>b' URi=one'two bool /";
    const char *at=html,*end=html+sizeof(html)-1;
    re_markup_attr_t attr;
    assert(re_markup_attr_next(&at,end,RE_MARKUP_HTML,&attr)==RE_MARKUP_ATTR);
    assert(attr.name_len==5 && !memcmp(attr.name,"&name",5) && attr.value_len==3 && !memcmp(attr.value,"a>b",3));
    assert(re_markup_attr_next(&at,end,RE_MARKUP_HTML,&attr)==RE_MARKUP_ATTR);
    assert(attr.name_len==3 && !memcmp(attr.name,"URi",3) && attr.value_len==7 && !memcmp(attr.value,"one'two",7));
    assert(re_markup_attr_next(&at,end,RE_MARKUP_HTML,&attr)==RE_MARKUP_ATTR);
    assert(attr.name_len==4 && !memcmp(attr.name,"bool",4) && !attr.value_len);
    assert(re_markup_attr_next(&at,end,RE_MARKUP_HTML,&attr)==RE_MARKUP_SELF_CLOSE && at==end);
    static const char slash[]="src=abc/";at=slash;end=slash+sizeof(slash)-1;
    assert(re_markup_attr_next(&at,end,RE_MARKUP_HTML,&attr)==RE_MARKUP_ATTR && attr.value_len==4);
    assert(re_markup_attr_next(&at,end,RE_MARKUP_HTML,&attr)==RE_MARKUP_END);

    static const char loose[]="bool Id='yes'";
    const char *value=NULL;
    size_t len=0;
    assert(!re_legacy_markup_attr(loose,loose+sizeof(loose)-1,RE_MARKUP_XHTML,"id",&value,&len));
    assert(!value && !len);
    assert(re_legacy_markup_attr(loose,loose+sizeof(loose)-1,RE_MARKUP_PALM,"id",&value,&len));
    assert(len==3 && !memcmp(value,"yes",3));

    static const char strict[]="N='a>b' X=\"c\"";at=strict;end=strict+sizeof(strict)-1;
    assert(re_markup_attr_next(&at,end,RE_MARKUP_XML,&attr)==RE_MARKUP_ATTR);
    assert(attr.name_len==1 && *attr.name=='N' && attr.value_len==3 && !memcmp(attr.value,"a>b",3));
    assert(re_markup_attr_next(&at,end,RE_MARKUP_XML,&attr)==RE_MARKUP_ATTR && attr.value_len==1 && *attr.value=='c');
    assert(re_markup_attr_next(&at,end,RE_MARKUP_XML,&attr)==RE_MARKUP_END);
    static const char *const bad[]={"bool X='yes'","x=unquoted","x='a<b'","x='open","x=","/","=\"a\""};
    for (size_t i=0;i<sizeof(bad)/sizeof(*bad);++i) {
        at=bad[i];end=at+strlen(at);
        assert(re_markup_attr_next(&at,end,RE_MARKUP_XML,&attr)==RE_MARKUP_INVALID);
    }

    // HTML 裸值中的引号不吞掉后续标签；旧正文仍按历史引号规则取边界。
    // Quotes in a bare HTML value do not swallow following tags; legacy byte boundaries keep the historical rule.
    static const char boundary[]="p id=x'y> a <b> ';x>";
    assert(re_markup_find_end(boundary,boundary+sizeof(boundary)-1,false)==strrchr(boundary,'>'));
    re_markup_tag_scan_t state={0};
    for (at=boundary;*at!='>';++at) assert(re_markup_tag_feed(&state,(uint8_t)*at,true)==RE_MARKUP_TAG_BODY);
    assert(re_markup_tag_feed(&state,'>',true)==RE_MARKUP_TAG_END);
    assert(re_markup_tag_feed(&state,'<',true)==RE_MARKUP_TAG_RESTART);
    static const char comment[]="one --!>still comment -->body";
    assert(re_markup_find_end(comment,comment+sizeof(comment)-1,true)==strrchr(comment,'>'));
    unsigned tail=0;
    for (at=comment;*at!='>';++at) assert(!re_markup_comment_feed(&tail,(uint8_t)*at,true));
    assert(re_markup_comment_feed(&tail,'>',true));
}

static void css_selector_walk(void) {
    const char html[]="<div class=outer><section class=section><div><section class=section>"
        "<i class=before>A</i>space<span id=hit class=Target>B</span></section></div></section></div>";
    re_arena_t arena;init(&arena);
    re_dom_t *dom=NULL;
    assert(parse(&arena,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,1,&dom)==ESP_OK);
    const uint32_t hit=anchor(dom,"hit");assert(hit);
    const struct {const char *query;bool found;} cases[]={
        {".outer > .section .Target",true},
        {".outer > .section .before + span.Target:last-child",true},
        {".outer > .section .section > .before + span[id=hit]",true},
        {".outer > .section > .before + span.Target",false},
        {".outer > .section .target",false},
        {".outer > .section .Before + span.Target",false},
        {".outer > .section .before + span.Target:first-child",false},
        {".outer > .section > :first-child > .section > :first-child + span.Target",true},
    };
    for (size_t i=0;i<sizeof(cases)/sizeof(*cases);++i) {
        re_sel_build_t rule;
        assert(re_sel_compile((re_css_span_t){cases[i].query,strlen(cases[i].query)},&rule));
        assert(re_sel_match(rule.terms,rule.count,rule.strings,dom,hit)==cases[i].found);
    }
    const char borrowed[]={'q','\f','F','O','O','\r','z'};
    assert(re_css_match_word(borrowed,sizeof(borrowed),(re_css_span_t){"foo",3},true));
    assert(!re_css_match_word(borrowed,sizeof(borrowed),(re_css_span_t){"foo",3},false));
    assert(!re_css_match_word(borrowed,sizeof(borrowed),(re_css_span_t){"FO",2},false));
    reset(&arena);
}

static void css_lexing(void) {
    static const char props[]="/* lead; */ font-family:'A;B' !important; bad:1 !skip; margin-top:1em";
    const char *p=props,*end=props+sizeof(props)-1;
    re_css_property_token_t prop;
    assert(re_css_decl_next(&p,end,false,&prop) && re_css_eq(prop.name,"font-family") && prop.important);
    assert(prop.value.len==5 && !memcmp(prop.value.ptr,"'A;B'",5));
    assert(re_css_decl_next(&p,end,false,&prop) && re_css_eq(prop.name,"margin-top") && !prop.important);
    assert(!re_css_decl_next(&p,end,false,&prop) && p==end);
    p=props;
    assert(re_css_decl_next(&p,end,true,&prop) && re_css_eq(prop.name,"font-family") && !prop.important);
    assert(prop.value.len==2 && !memcmp(prop.value.ptr,"'A",2));
    assert(re_css_decl_next(&p,end,true,&prop) && re_css_eq(prop.name,"bad") && !prop.important);
    assert(prop.value.len==7 && !memcmp(prop.value.ptr,"1 !skip",7));
    assert(re_css_decl_next(&p,end,true,&prop) && re_css_eq(prop.name,"margin-top"));
    assert(!re_css_decl_next(&p,end,true,&prop) && p==end);

    static const char nested[]="@import 'a;b'; @media screen{p{x:'}'} b{y:2}} a[title='}']{z:3} missing{";
    p=nested;end=nested+sizeof(nested)-1;
    re_css_rule_token_t rule;
    assert(re_css_rule_next(&p,end,false,&rule) && re_css_eq(re_css_trim(rule.prefix),"@media screen"));
    assert(rule.body.len==strlen("p{x:'}'} b{y:2}") && *p==' ');
    assert(re_css_rule_next(&p,end,false,&rule) && re_css_eq(re_css_trim(rule.prefix),"a[title='}']"));
    assert(re_css_eq(rule.body,"z:3") && !re_css_rule_next(&p,end,false,&rule) && p==end);
    static const char old[]="@import 'x'; /* {a} */ @media screen{p{x:1} b{y:2}} final{no-close";
    p=old;end=old+sizeof(old)-1;
    assert(re_css_rule_next(&p,end,true,&rule) && rule.prefix.ptr==strstr(old,"@media"));
    assert(rule.body.len==strlen("p{x:1") && !memcmp(rule.body.ptr,"p{x:1",rule.body.len));
    assert(re_css_rule_next(&p,end,true,&rule) && re_css_eq(rule.prefix,"b") && re_css_eq(rule.body,"y:2"));
    assert(!re_css_rule_next(&p,end,true,&rule) && p==end);
}

static void markup_buffers(void) {
    static const char page[]="<?xml?><head><style>skip <x></style><script>var x='<head>';</script>"
                             "<!-- <p> --><title>title</title></head>正文<a id='a>b'>one</a><3tail";
    re_markup_xhtml_t walk={.cursor=page,.end=page+sizeof(page)-1};
    re_markup_token_t token;
    const char *attrs=NULL;
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TEXT);
    assert(!token.tag && token.len==strlen("正文") && token.bytes==strstr(page,"正文"));
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TAG);
    assert(token.tag && !token.closing && !strcmp(token.name,"a") && token.bytes==strstr(page,"<a "));
    assert(attrs==token.bytes+2 && token.len==strlen("<a id='a>b'>"));
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TEXT && token.len==3);
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TAG && token.closing);
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TEXT && *token.bytes=='<' && token.len==1);
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TEXT && token.len==5);
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_END);

    static const char broken[]="<abcdefghijklmnop><script id='ok'/><p id='cut>";
    walk=(re_markup_xhtml_t){.cursor=broken,.end=broken+sizeof(broken)-1};
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TAG && !token.name[0]);
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TAG && !strcmp(token.name,"script"));
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_TRUNCATED);

    static const char comment[]="<!--><p>remaining";
    walk=(re_markup_xhtml_t){.cursor=comment,.end=comment+sizeof(comment)-1};
    assert(re_markup_xhtml_next(&walk,&token,&attrs)==RE_MARKUP_BUFFER_END);
    assert(re_markup_palm_next(comment,sizeof(comment)-1,false,&token)==5 && token.comment && token.tag);
    assert(re_markup_palm_next(comment+5,2,false,&token)==0 && token.tag && !token.comment);
    assert(re_markup_palm_next(comment+5,2,true,&token)==2 && token.tag && token.comment);
    static const char close[]="< /B>";
    assert(re_markup_palm_next(close,sizeof(close)-1,false,&token)==sizeof(close)-1);
    assert(!token.comment && token.closing && !strcmp(token.name,"b"));
}

// 独立保留两套基线的标点语料；枚举全部 Unicode 值也能检出误识别。/ Independent baseline fixtures; checking all Unicode values catches false positives.
typedef struct {
    char text[512];
    size_t used,links,images,tag_position;
    uint64_t trace;
    bool cancel;
} legacy_stream_fixture_t;

static void legacy_trace(legacy_stream_fixture_t *f,size_t n) {
    f->trace=(f->trace^n)*UINT64_C(1099511628211);
}
static size_t legacy_fixture_position(void *ctx,bool next_block) {
    (void)next_block;
    return ((legacy_stream_fixture_t *)ctx)->used;
}
static int legacy_fixture_scalar(void *ctx,uint32_t cp) {
    legacy_stream_fixture_t *f=ctx;
    if (f->cancel) return -17;
    assert(f->used+4<sizeof(f->text));
    f->used+=re_utf8_encode_scalar(cp,f->text+f->used);
    legacy_trace(f,cp);
    return 0;
}
static int legacy_fixture_link(void *ctx,size_t from,size_t to,const char *href,size_t len,bool icon) {
    legacy_stream_fixture_t *f=ctx;
    assert(icon && len==6 && !memcmp(href,"#note7",len));
    assert(to==from+3 && to==f->used && !memcmp(f->text+from,"[7]",3));
    ++f->links;legacy_trace(f,from);legacy_trace(f,to);
    return 0;
}
static int legacy_fixture_image(void *ctx,const char *path,bool decorative) {
    legacy_stream_fixture_t *f=ctx;
    assert(decorative && !strcmp(path,"real.png"));
    ++f->images;
    return 0;
}
static int legacy_fixture_tag(void *ctx,const re_legacy_tag_event_t *tag) {
    legacy_stream_fixture_t *f=ctx;
    if (!tag->closing && !strcmp(tag->name,"a")) f->tag_position=tag->source;
    legacy_trace(f,tag->source);legacy_trace(f,tag->depth);legacy_trace(f,tag->closed_depth);
    legacy_trace(f,tag->closing+2u*tag->empty+4u*tag->block+8u*tag->line_break);
    for (const char *p=tag->name;*p;++p) legacy_trace(f,(uint8_t)*p);
    for (const char *p=tag->attrs;p<tag->end;++p) legacy_trace(f,(uint8_t)*p);
    return 0;
}
static re_legacy_scan_ops_t legacy_fixture_ops(legacy_stream_fixture_t *f,re_legacy_tag_frame_t *frames) {
    return (re_legacy_scan_ops_t){.context=f,.frames=frames,.position=legacy_fixture_position,
        .scalar=legacy_fixture_scalar,.close_link=legacy_fixture_link,.image=legacy_fixture_image,.tag=legacy_fixture_tag};
}
static legacy_stream_fixture_t legacy_fixture_run(const char *doc,size_t len,bool bad) {
    legacy_stream_fixture_t expected={0};
    re_legacy_tag_frame_t frames[RE_LEGACY_TAG_DEPTH]={0};
    re_legacy_scan_ops_t ops=legacy_fixture_ops(&expected,frames);
    bool malformed;
    assert(!re_legacy_scan(doc,len,&ops,&malformed) && malformed==bad);
    for (size_t step=1;step<=len;++step) {
        legacy_stream_fixture_t actual={0};
        ops=legacy_fixture_ops(&actual,frames);
        re_legacy_scan_t scan={0};
        char window[512];
        size_t read=0,held=0;
        while (read<len && !scan.malformed) {
            const size_t add=len-read<step?len-read:step;
            assert(held+add<=sizeof(window) && scan.consumed==read-held);
            memcpy(window+held,doc+read,add);
            held+=add;read+=add;
            const size_t old=scan.consumed;
            assert(!re_legacy_scan_push(&scan,window,held,read==len,&ops));
            assert(scan.consumed>=old && scan.consumed<=read);
            const size_t discard=scan.consumed-old;
            held-=discard;memmove(window,window+discard,held);
            memset(window+held,0xa5,sizeof(window)-held);
        }
        assert(scan.malformed==bad && (bad || scan.consumed==len));
        assert(actual.used==expected.used && !memcmp(actual.text,expected.text,expected.used));
        assert(actual.trace==expected.trace && actual.links==expected.links &&
               actual.images==expected.images && actual.tag_position==expected.tag_position);
        for (size_t i=0;i<RE_LEGACY_TAG_DEPTH;++i) assert(!frames[i].attrs && !frames[i].end);
    }
    return expected;
}
static void legacy_window_stream(void) {
    static const char doc[]="\xef\xbb\xbf<?xml?><head><style>skip <x></style><script>var x='<head>';</script>"
        "<!-- head tail ---><title>hidden</title></head><body><p id='x>y'>正文😀 &amp; &unknown; &#x1F642;"
        "<div>A<3B <a href='#note7' epub:type='noteref'><img src='icon.png'/></a>"
        "<img src='real.png' role='none'/></div></body><!-- unfinished";
    const legacy_stream_fixture_t t=legacy_fixture_run(doc,sizeof(doc)-1,false);
    assert(!strcmp(t.text,"正文😀 & &unknown; 🙂A<3B [7]") && t.links==1 && t.images==1);
    assert(t.tag_position==(size_t)(strstr(doc,"<a href")-doc));
    static const char broken[]="<div>valid &amp; then <p id='cut>";
    assert(!strcmp(legacy_fixture_run(broken,sizeof(broken)-1,true).text,"valid & then "));
    static const char invalid[]="a\xf0\x90x";
    assert(!strcmp(legacy_fixture_run(invalid,sizeof(invalid)-1,true).text,"a"));
    legacy_stream_fixture_t cancelled={.cancel=true};
    const re_legacy_scan_ops_t ops=legacy_fixture_ops(&cancelled,NULL);
    re_legacy_scan_t scan={0};
    assert(re_legacy_scan_push(&scan,"xyz",3,false,&ops)==-17 && !scan.malformed);
}

static void line_edges(void) {
    static const uint_least32_t *const opens[] = {U"([{‘“〈《「『【〔［（",U"([{‘“〈《「『【〔〖〘〚（［｛"};
    static const uint_least32_t *const closes[] = {
        U"!),.:;?]}’”、。〉》」』】〕！），：；？］｡",
        U"!%),.:;?]}’”…、。〉》」』】〕〗〙〛！％），．：；？］｝"
    };
    for (unsigned legacy=0;legacy<2;++legacy) {
        static uint8_t expected[0x110000];
        memset(expected,RE_LINE_FREE,sizeof(expected));
        for (const uint_least32_t *p=opens[legacy];*p;++p) expected[*p]=RE_LINE_OPEN;
        for (const uint_least32_t *p=closes[legacy];*p;++p) expected[*p]=RE_LINE_CLOSE;
        for (uint32_t cp=0;cp<sizeof(expected);++cp) assert(re_line_edge(cp,legacy)==expected[cp]);
        assert(re_line_edge(UINT32_MAX,legacy)==RE_LINE_FREE);
    }
}

static uint64_t test_break_mask(const char *word,size_t bytes) {
    assert(bytes==10 && !memcmp(word,"abcdefghij",bytes));
    return (UINT64_C(1)<<3)|(UINT64_C(1)<<6)|(UINT64_C(1)<<8);
}

static int test_break_advance(void *ctx,size_t at,const char *utf8,size_t bytes) {
    const char *source=ctx;
    if (*utf8=='-') {
        assert(bytes==1 && (source[at]=='c' || source[at]=='f' || source[at]=='h'));
        return 2;
    }
    assert(source+at==utf8);
    return bytes==1?5:10;
}

static int64_t test_fit_advance(void *ctx,size_t boundary) {
    size_t *seen=ctx;
    assert(boundary>*seen);
    *seen=boundary;
    return boundary==2?19:boundary==4?23:boundary==7?20:-1;
}

static void line_breaks(void) {
    // 较靠右的断点可因字距和连字符字宽而更窄；不能在第一个超宽点停下。
    // Tracking and dash metrics can make a later split narrower; do not quit at the first over-wide point.
    const uint64_t mask=UINT64_C(0x194);
    size_t seen=0;
    int width=-1;
    assert(re_line_hyphen_fit(mask,1,48,20,test_fit_advance,&seen,&width)==7);
    assert(width==20 && seen==8);
    seen=0;
    assert(re_line_hyphen_fit(mask,3,6,20,test_fit_advance,&seen,&width)==0 && width==20 && seen==4);
    assert(re_line_hyphen_fit(UINT64_MAX,1,64,20,test_fit_advance,&seen,&width)==0);

    char text[]="abcdefghij";
    re_line_bytes_t policy={.room=39,.px=10,.tracking=1,.measure=test_break_advance,
                            .hyphen=test_break_mask,.ctx=text};
    re_line_cut_t cut;
    assert(re_line_break_bytes(text,0,10,&policy,&cut));
    assert(cut.hyphen && cut.end==6 && cut.next==6 && cut.width==38);
    policy.room=16;
    assert(re_line_break_bytes(text,6,10,&policy,&cut));
    assert(cut.hyphen && cut.end==8 && cut.next==8 && cut.width==14);
    policy.hyphen=NULL;
    assert(re_line_break_bytes(text,0,10,&policy,&cut));
    assert(!cut.hyphen && cut.end==2 && cut.next==2 && cut.width==11);

    char mixed[]="甲  乙";
    policy=(re_line_bytes_t){.room=16,.px=10,.measure=test_break_advance,.ctx=mixed};
    assert(re_line_break_bytes(mixed,0,sizeof(mixed)-1,&policy,&cut));
    assert(cut.end==3 && cut.next==5 && cut.width==10);
    char cjk[]="甲乙。丙";
    policy.ctx=cjk;policy.room=20;
    assert(re_line_break_bytes(cjk,0,sizeof(cjk)-1,&policy,&cut));
    assert(cut.end==3 && cut.next==3 && cut.width==10);
    policy.squeeze=true;policy.hang=7;
    assert(re_line_break_bytes(cjk,0,sizeof(cjk)-1,&policy,&cut));
    assert(cut.end==9 && cut.next==9 && cut.width==30);
    char crlf[]="a\r\nb";
    policy.ctx=crlf;
    assert(re_line_break_bytes(crlf,0,sizeof(crlf)-1,&policy,&cut));
    assert(cut.end==1 && cut.next==1 && cut.width==5);
    char invalid[]="\xf0\x80";
    policy.ctx=invalid;
    assert(!re_line_break_bytes(invalid,0,sizeof(invalid)-1,&policy,&cut));
    assert(cut.end==1 && cut.next==1 && cut.width==5);
}

static re_glyph_metrics_t test_break_glyph(void *ctx,const re_style_t *style,uint32_t cp) {
    (void)ctx;(void)style;
    return (re_glyph_metrics_t){.advance=cp=='-'?2:5,.ascent=8,.descent=2};
}

static void native_line_breaks(void) {
    static const char html[]="<p id=w>abcdefghij!</p>";
    re_arena_t arena,rules,computed;init(&arena);init(&rules);init(&computed);
    re_dom_t *dom;
    assert(parse(&arena,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,19,&dom)==ESP_OK);
    re_css_t *css=re_css_create(&rules);
    re_css_styles_t *styles=NULL;
    re_css_prefs_t prefs={.book_style=true,.font_px=10};
    assert(css && re_css_compute(&computed,css,dom,&prefs,&styles)==ESP_OK);
    re_layout_geometry_t g={.width=37,.height=180,.english_hyphen=true};
    re_layout_metrics_t m={.hyphen=test_break_mask,.glyph=test_break_glyph};
    geometry_test_t *v=calloc(1,sizeof(*v));assert(v);
    assert(re_layout_h(dom,styles,0,NULL,&g,&m,page_capture,v)==ESP_OK && v->pages==1);
    unsigned dashes=0,source=0;
    uint32_t id=node(dom,anchor(dom,"w"))->first_child;
    for (unsigned i=0;i<v->used;++i) {
        const re_paint_cmd_t *c=&v->cmd[i];
        if (c->kind!=RE_PAINT_TEXT_RUN || c->node!=id) continue;
        if (c->flags&RE_PAINT_GENERATED_HYPHEN) {
            // 显示连字符不属于选区；下一行必须从同一原文字节继续。/ The display dash is not selectable; the next line starts at the same source byte.
            assert(c->offset==6 && c->length==0 && c->box.w==2 && source==6);
            ++dashes;
        } else {
            assert(c->offset==source);
            source+=c->length;
        }
    }
    assert(dashes==1 && source==11);
    free(v);reset(&computed);reset(&rules);reset(&arena);assert(!blocks);
}

static uint64_t latin_break_mask(const char *word,size_t bytes) {
    // 只允许在 hyphenation 的第 5 个字母后断开，模拟真实断词表给出的单个音节边界。
    return bytes==11 && !memcmp(word,"hyphenation",bytes) ? UINT64_C(1)<<5 : 0;
}

// 纯拉丁折行保持自然词间距：不为避免跨行而把整词推走再拉长空格。
// Latin-only wrapped lines keep natural word spacing; gaps are not stretched to fill the line.
static void latin_hyphen_without_stretch(void) {
    static const char html[]="<p id=w style='text-align:justify'>ab cd hyphenation ef</p>";
    re_arena_t arena,rules,computed;init(&arena);init(&rules);init(&computed);
    re_dom_t *dom;
    assert(parse(&arena,html,sizeof(html)-1,RE_FRAGMENT_HTML_UTF8,19,&dom)==ESP_OK);
    re_css_t *css=re_css_create(&rules);
    re_css_styles_t *styles=NULL;
    re_css_prefs_t prefs={.book_style=true,.font_px=10};
    assert(css && re_css_compute(&computed,css,dom,&prefs,&styles)==ESP_OK);
    re_layout_geometry_t g={.width=70,.height=180,.english_hyphen=true};
    re_layout_metrics_t m={.hyphen=latin_break_mask,.glyph=test_break_glyph};
    geometry_test_t *v=calloc(1,sizeof(*v));assert(v);
    assert(re_layout_h(dom,styles,0,NULL,&g,&m,page_capture,v)==ESP_OK && v->pages==1);
    const uint32_t id=node(dom,anchor(dom,"w"))->first_child;
    int first_base=-1,width_sum=0,dashes=0;
    uint32_t source=0;
    for (unsigned i=0;i<v->used;++i) {
        const re_paint_cmd_t *c=&v->cmd[i];
        if (c->kind!=RE_PAINT_TEXT_RUN || c->node!=id) continue;
        if (first_base<0) first_base=c->baseline;
        if (c->baseline!=first_base) continue;
        width_sum+=c->box.w;
        if (c->flags&RE_PAINT_GENERATED_HYPHEN)++dashes;
        else { assert(c->offset==source); source+=c->length; }
    }
    // 首行只排 "ab cd"，宽度是自然字宽之和（5 个字形共 25 px），远小于 70 px 行宽。
    // 若回退到两端对齐，词间距会被拉开把整行填满，width_sum 会接近 70。
    // The first line holds only "ab cd" at its natural width (5 glyphs, 25 px), well under the 70 px line.
    // Falling back to justification would stretch the gaps and push width_sum toward 70.
    assert(dashes==0 && source==5 && width_sum==25);
    free(v);reset(&computed);reset(&rules);reset(&arena);assert(!blocks);
    puts("PASS: Latin lines keep natural word spacing instead of stretching gaps");
}

// 检查全部合法标量及故意非法序列；失败不能推进读端或改输出。
// Check every valid scalar and representative malformed forms; failures never advance or mutate output.
static void utf8_units(void) {
    for (uint32_t cp=0;cp<=0x10ffffu;++cp) {
        if (cp>=0xd800u && cp<=0xdfffu) continue;
        char bytes[4];
        const size_t n=re_utf8_encode_scalar(cp,bytes);
        uint32_t decoded=UINT32_MAX;
        assert(n==(cp<0x80u?1u:cp<0x800u?2u:cp<0x10000u?3u:4u));
        assert(re_utf8_read_scalar(bytes,n-1,&decoded)==0 && decoded==UINT32_MAX);
        assert(re_utf8_read_scalar(bytes,n,&decoded)==n && decoded==cp);
        assert(re_utf8_read_scalar(bytes,n,NULL)==n);
    }
    static const char invalid[][5]={
        "\x80", "\xc0\x80", "\xc1\xbf", "\xe0\x9f\xbf", "\xed\xa0\x80", "\xed\xbf\xbf",
        "\xf0\x8f\xbf\xbf", "\xf4\x90\x80\x80", "\xf5\x80\x80\x80", "\xff", "\xdf\x7f",
        "\xe2\x82\x41", "\xf0\x90\x80\xc2"
    };
    for (size_t i=0;i<sizeof(invalid)/sizeof(*invalid);++i) {
        uint32_t decoded=UINT32_MAX;
        assert(re_utf8_read_scalar(invalid[i],sizeof(invalid[i]),&decoded)==0 && decoded==UINT32_MAX);
    }
    assert(re_utf8_read_scalar(NULL,0,NULL)==0);
}

static void position_map_pages(void) {
    const uint32_t words=4000, text_len=words*2u-1u, old_len=words*3u-2u;
    char *body=malloc(text_len), *old=malloc(old_len);
    assert(body && old);
    memset(body,' ',text_len); memset(old,' ',old_len);
    for (uint32_t i=0;i<words;++i) body[i*2u]=old[i*3u]='x';
    re_arena_t storage,scratch;
    init(&storage); init(&scratch);
    re_dom_t *dom;
    assert(parse(&storage,body,text_len,RE_FRAGMENT_TEXT_UTF8,181,&dom)==ESP_OK);
    re_position_map_t map={.old_start=123};
    const size_t resident=live_bytes;
    fail_after=calls+1;
    assert(re_position_map_build(&map,&scratch,dom,old,old_len,NULL,NULL)==ESP_ERR_NO_MEM);
    fail_after=SIZE_MAX;
    assert(map.old_start==123 && !map.count && !scratch.committed && live_bytes==resident);
    assert(re_position_map_build(&map,&scratch,dom,old,old_len,NULL,NULL)==ESP_OK && map.count==words);
    for (uint32_t i=0;i<words;++i) {
        uint32_t a,b;
        assert(re_position_to_old(&map,i*2u,&a) && a==i*3u);
        assert(re_position_to_dom(&map,a,&b) && b==i*2u);
        if (i+1u<words) assert(re_position_to_old(&map,b+1u,&a) && a==(i+1u)*3u);
    }
    reset(&scratch); reset(&storage);
    free(old); free(body);
    assert(!blocks);
    puts("PASS: paged legacy coordinate spans preserve all word and whitespace boundaries and roll back a partial allocation");
}

typedef struct {
    uint32_t cls_link, cls_text, plain_link, plain_text;
    bool checked;
} note_hit_check_t;
static esp_err_t check_note_hits(void *ctx, uint32_t page_index, const re_page_t *page) {
    note_hit_check_t *t = ctx;
    if (page_index) return ESP_OK;
    geometry_test_t cap = {0};
    assert(page_capture(&cap, 0, page) == ESP_OK);
    const re_paint_cmd_t *nc = find_cmd(&cap, RE_PAINT_TEXT_RUN, t->cls_text, NULL);
    const re_paint_cmd_t *pc = find_cmd(&cap, RE_PAINT_TEXT_RUN, t->plain_text, NULL);
    assert(nc && pc);
    const re_rect_t cls_box = nc->box, plain_box = pc->box;
    assert(re_page_hit(page, cls_box.x + cls_box.w / 2, cls_box.y + cls_box.h / 2) == t->cls_link);
    assert(re_page_hit(page, cls_box.x + cls_box.w / 2, cls_box.y + cls_box.h + 20) == t->cls_link);
    assert(re_page_hit(page, cls_box.x + cls_box.w / 2, cls_box.y - 20) == t->cls_link);
    assert(re_page_hit(page, cls_box.x - 20, cls_box.y + cls_box.h / 2) == t->cls_link);
    assert(re_page_hit(page, cls_box.x + cls_box.w + 20, cls_box.y + cls_box.h / 2) == t->cls_link);
    assert(re_page_hit(page, plain_box.x + plain_box.w / 2, plain_box.y + plain_box.h / 2) == t->plain_link);
    assert(re_page_hit(page, plain_box.x + plain_box.w / 2, plain_box.y + plain_box.h + 20) == 0);
    t->checked = true;
    return ESP_OK;
}
static void note_superscript_and_hits(void) {
    static const char html[] =
        "<html><head><style>.fn{font-size:.7em;vertical-align:super;text-decoration:none}</style></head><body>"
        "<p id=body>命后稷予众庶难得之食<a id=sem epub:type=noteref href='#n1'>26</a>，"
        "以贡<a id=cls class=fn href='#n2'>27</a>，"
        "始<a id=br href='#n3'>〔28〕</a>，"
        "口<a id=circ href='#n4'>①</a>，"
        "原<sup><a id=sup_out href='#n5'>29</a></sup>，"
        "功<a id=sup_in href='#n6'><sup id=sup_child>30</sup></a>，"
        "见<a id=plain href='ch2.xhtml'>第二章</a>。</p>"
        "<nav><p><a id=nav_num href='ch26.xhtml'>26</a></p></nav>"
        "<p id=n1><a id=back1 href='#body'>26</a> 索隐注释。</p>"
        "<aside id=n2 epub:type=footnote><p><a id=back2 href='#body'>27</a> 注释正文。</p></aside>"
        "<p><a id=back3 role=doc-backlink href='#body'>28</a> 返回。</p>"
        "</body></html>";
    re_arena_t a, rules, computed; init(&a); init(&rules); init(&computed);
    re_dom_t *dom;
    assert(parse(&a, html, sizeof(html) - 1, RE_FRAGMENT_HTML_UTF8, 183, &dom) == ESP_OK);
    re_css_t *css = re_css_create(&rules); assert(css && re_css_add_dom(css, NULL, 0, dom) == ESP_OK);
    re_css_styles_t *s = NULL;
    re_css_prefs_t prefs = {.book_style = false, .font_px = 40, .line_percent = 140};
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    // 关闭书内样式时，语义和角标形态注释转为角标并去掉默认下划线，已有 sup 不叠缩。
    // With book styles off, semantic and marker notes render as superscripts without underline or double-shrinking.
    const char *sup_ids[] = {"sem", "cls", "br", "circ"};
    for (size_t i = 0; i < sizeof(sup_ids) / sizeof(*sup_ids); ++i) {
        assert(prop(s, dom, sup_ids[i], RE_CSS_FONT_SIZE) == CV_PX(30));
        assert(prop(s, dom, sup_ids[i], RE_CSS_VERTICAL_ALIGN) == RE_CSS_SUPER);
        assert(prop(s, dom, sup_ids[i], RE_CSS_TEXT_DECORATION) == 0);
    }
    assert(prop(s, dom, "sup_out", RE_CSS_FONT_SIZE) == CV_PX(30));
    assert(prop(s, dom, "sup_out", RE_CSS_VERTICAL_ALIGN) == RE_CSS_BASELINE);
    assert(prop(s, dom, "sup_out", RE_CSS_TEXT_DECORATION) == 0);
    assert(prop(s, dom, "sup_in", RE_CSS_FONT_SIZE) == CV_PX(40));
    assert(prop(s, dom, "sup_in", RE_CSS_VERTICAL_ALIGN) == RE_CSS_BASELINE);
    assert(prop(s, dom, "sup_in", RE_CSS_TEXT_DECORATION) == 0);
    assert(prop(s, dom, "sup_child", RE_CSS_FONT_SIZE) == CV_PX(30));
    assert(prop(s, dom, "sup_child", RE_CSS_VERTICAL_ALIGN) == RE_CSS_SUPER);
    assert(prop(s, dom, "sup_child", RE_CSS_TEXT_DECORATION) == 0);
    // 普通链接、目录数字与注释回跳链接保持正文样式。
    // Ordinary links, nav numbers and note backlinks remain normal inline links.
    const char *plain_ids[] = {"plain", "nav_num", "back1", "back2", "back3"};
    for (size_t i = 0; i < sizeof(plain_ids) / sizeof(*plain_ids); ++i) {
        assert(prop(s, dom, plain_ids[i], RE_CSS_FONT_SIZE) == CV_PX(40));
        assert(prop(s, dom, plain_ids[i], RE_CSS_VERTICAL_ALIGN) == RE_CSS_BASELINE);
        assert(prop(s, dom, plain_ids[i], RE_CSS_TEXT_DECORATION) == RE_CSS_UNDERLINE);
    }
    // 注释弹层的统一字号模式不受影响。/ Size-locked note sheets are unaffected.
    reset(&computed);
    prefs.force_size = true;
    assert(re_css_compute(&computed, css, dom, &prefs, &s) == ESP_OK);
    assert(prop(s, dom, "sem", RE_CSS_FONT_SIZE) == CV_PX(40));
    assert(prop(s, dom, "sem", RE_CSS_VERTICAL_ALIGN) == RE_CSS_BASELINE);
    // 横竖排下正文注释标记（无论开关书内样式）都获得扩充触控热区，普通长链接保持原盒。
    // Both horizontal and vertical layouts expand note-marker touch targets regardless of book_style, leaving ordinary links exact.
    const uint32_t cls_link = anchor(dom, "cls"), plain_link = anchor(dom, "plain");
    const uint32_t cls_text = node(dom, cls_link)->first_child, plain_text = node(dom, plain_link)->first_child;
    const re_layout_geometry_t geo = {.width = 600, .height = 800};
    for (unsigned v = 0; v < 2; ++v) for (unsigned styled = 0; styled < 2; ++styled) {
        reset(&computed);
        re_css_prefs_t p = {.book_style = styled != 0, .font_px = 40, .line_percent = 140};
        assert(re_css_compute(&computed, styled ? css : NULL, dom, &p, &s) == ESP_OK);
        note_hit_check_t chk = {.cls_link = cls_link, .cls_text = cls_text, .plain_link = plain_link, .plain_text = plain_text};
        assert((v ? re_layout_v(dom, s, 183, &geo, NULL, check_note_hits, &chk)
                  : re_layout_h(dom, s, 183, NULL, &geo, NULL, check_note_hits, &chk)) == ESP_OK);
        assert(chk.checked);
    }
    reset(&computed); reset(&rules); reset(&a);
    assert(!blocks);
    puts("PASS: book-style-off superscript note styling and expanded horizontal/vertical note hit targets");
}

int main(int argc, char **argv) {
    assert(argc == 2);
    utf8_units(); markup_lexing(); css_lexing(); css_selector_walk(); markup_buffers(); legacy_window_stream(); line_edges(); line_breaks(); native_line_breaks(); latin_hyphen_without_stretch(); entities(argv[1]); heading_prefix(); fixtures(); failures(); fuzz(); pointers(); large_fragments(); cascade(); reader_margins(); prose_ink(); typographic_em_lengths(); css_shorthands_and_borders(); css_torture(); css_slices(); woff(); notes_and_history(); commands(); small_cache(); classic_headings(); horizontal_boxes(); prose_indent(); body_closers(); body_last_line(); justify_mixed_without_spaces(); inline_bg_auto_margin_and_mixed_justify(); table_grid(); narrow_dividers(); authored_rows(); flex_rows(); vertical_columns(); vertical_decorated_heading(); chapter_transactions(); projected_chapter(); index_pressure_keeps_source(); bounded_page_index(); replay_bank_transactions(); full_page_index_limit(); extended_page_origin(); borrowed_dom_text(); positioned_slices(); legacy_coordinates(); legacy_fragment_parts(); legacy_sliced_coordinates(); position_map_pages(); note_superscript_and_hits();
}
