/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：EPUB 容器、spine、目录与正文集成测试。
 * English: EPUB container, spine, navigation and text integration tests.
 * 冻结：仅用于主机测试。/ Frozen: Host tests only.
 */
#include "book_epub.h"
#include "../main/reader_engine/re_zip_archive.h"
#include "../main/reader_engine/re_doc.h"
#ifdef MOGO_EPUB_TEST_PROSE
#include "../main/reader_engine/re_html.h"
#include "../main/reader_engine/re_position_map.h"
#endif
#include "ttf_font.h"
#include <assert.h>
#include "reader_flow_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// 缺省拒绝字体；选定的夹具模拟四个书内槽和一套损坏字体，不链接光栅引擎。
// Reject faces by default; the chosen fixture simulates four embedded slots and one bad face without the rasterizer.
static unsigned font_open_calls, font_slots;
static bool allow_book_faces, check_unwrapped;
static char font_attempts[8][32];
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
size_t book_epub_test_free_bytes = 16u * 1024u * 1024u;
size_t book_epub_test_largest = 16u * 1024u * 1024u;
#endif
int ttf_font_open_mem(uint8_t *data, size_t len, const char *label) {
    unsigned attempt = font_open_calls++;
    if (allow_book_faces) {
        assert(attempt < sizeof(font_attempts) / sizeof(font_attempts[0]));
        assert(len >= 4 && !memcmp(data, "\0\1\0\0", 4));
        if (!strcmp(label, "Wrapped")) {
            assert(len == 400 && !memcmp(data + 12, "head", 4) && !memcmp(data + 28, "name", 4));
            uint32_t sum = 0;
            for (size_t i = 0; i < len; i += 4)
                sum += (uint32_t)data[i] << 24 | (uint32_t)data[i+1] << 16 | (uint32_t)data[i+2] << 8 | data[i+3];
            assert(sum == 0xb1b0afbAu);
        }
        if (check_unwrapped) {
            size_t expected = !strcmp(label, "Idpf Font") ? 1301u : !strcmp(label, "Adobe Font") ? 1117u :
                              !strcmp(label, "Short Font") ? 80u : 0;
            assert(expected && len == expected);
            for (size_t i = 4; i < len; ++i) assert(data[i] == (uint8_t)((i - 4) * 29 + 11));
        }
        snprintf(font_attempts[attempt], sizeof(font_attempts[0]), "%s", label);
    }
    free(data);
    if (!allow_book_faces || font_slots == TTF_FONT_SLOTS - 1u || !strcmp(label, "Broken")) return -1;
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
    assert(book_epub_test_free_bytes >= len);
    book_epub_test_free_bytes -= len;
#endif
    return (int)++font_slots;
}
void ttf_font_close_embedded(void) { font_slots = 0; }

static size_t find_block(const html_text_t *text, const char *expected) {
    size_t len = strlen(expected);
    for (size_t i = 0; i < text->count; ++i) {
        const html_slice_block_t *block = &text->slice_blocks[i];
        if ((html_span_end(block)-block->start) == len && !memcmp(text->utf8 + block->start, expected, len)) return i;
    }
    assert(!"expected text block not found");
    return SIZE_MAX;
}

static void assert_block_slots(const html_text_t *text, size_t index, const char *expected,
                               const uint8_t *slots, size_t count) {
    assert(index < text->count);
    const html_slice_block_t *block = &text->slice_blocks[index];
    assert((html_span_end(block)-block->start) == strlen(expected) && !memcmp(text->utf8 + block->start, expected, (html_span_end(block)-block->start)));
    assert(fixture_run_count(text,index) == count);
    for (size_t i = 0; i < count; ++i) assert(text->runs[fixture_run_first(text,index) + i].slot == slots[i]);
}

static void used_book_faces(book_epub_t *book) {
    allow_book_faces = true;
    font_open_calls = 0;
    html_text_t text = {0};
    assert(book_epub_load(book, 0, &text) == ESP_OK);
    assert(text.image_count == 1 && font_open_calls == 0 && !text.runs);
    html_text_free(&text);

    book_epub_set_fonts_enabled(book, false);
    assert(book_epub_load(book, 1, &text) == ESP_OK && font_open_calls == 0 && !text.runs);
    html_text_free(&text);
    book_epub_set_fonts_enabled(book, true);
    assert(book_epub_load(book, 1, &text) == ESP_OK && text.count == 4);
    assert(font_open_calls == 4);
    assert(!strcmp(font_attempts[0], "Heading") && !strcmp(font_attempts[1], "Broken") &&
           !strcmp(font_attempts[2], "Verse") && !strcmp(font_attempts[3], "Note"));
    assert_block_slots(&text, 0, "章", (uint8_t[]){1}, 1);
    assert_block_slots(&text, 1, "诗一", (uint8_t[]){2}, 1);
    assert_block_slots(&text, 2, "诗二", (uint8_t[]){2}, 1);
    assert_block_slots(&text, 3, "文注末", (uint8_t[]){0, 3, 0}, 3);
    html_text_free(&text);

    assert(book_epub_load(book, 2, &text) == ESP_OK && font_open_calls == 5);
    assert(!strcmp(font_attempts[4], "Later"));
    assert_block_slots(&text, 0, "以后", (uint8_t[]){4}, 1);
    html_text_free(&text);

    assert(book_epub_load(book, 3, &text) == ESP_OK && font_open_calls == 5 && font_slots == 4);
    assert_block_slots(&text, 0, "末章", (uint8_t[]){4}, 1);
    assert_block_slots(&text, 1, "正文", NULL, 0);
    html_text_free(&text);

    assert(book_epub_load(book, 1, &text) == ESP_OK && font_open_calls == 5);
    assert_block_slots(&text, 1, "诗一", (uint8_t[]){2}, 1);
    html_text_free(&text);
    allow_book_faces = false;
}

static void font_review_regressions(book_epub_t* book, const char* path) {
    html_text_t text = {0};
    allow_book_faces = true;
    font_open_calls = 0;
    if (strstr(path, "_runs")) {
        size_t offset = 0;
        assert(book_epub_load_anchor(book, 0, "late", &offset, &text) == ESP_OK);
        assert(font_open_calls == 2 && !strcmp(font_attempts[0], "Common") &&
               !strcmp(font_attempts[1], "Late"));
        assert(text.count == 2 && text.run_count == 2 && fixture_run_count(&text,0) == 1);
        assert(text.runs[0].slot == 1 && text.runs[0].len == HTML_RUN_MAX + 8);
        assert(offset == text.slice_blocks[1].start && text.link_count == 1);
        assert(text.links[0].offset == offset && text.links[0].len == strlen("后来"));
        assert_block_slots(&text, 1, "后来", (uint8_t[]){2}, 1);
    } else if (strstr(path, "_body")) {
        assert(book_epub_load(book, 0, &text) == ESP_OK && text.count == 6);
        assert(font_open_calls == 2 && !strcmp(font_attempts[0], "DefaultFace") &&
               !strcmp(font_attempts[1], "Verse"));
        assert_block_slots(&text, 0, "继承", (uint8_t[]){1}, 1);
        assert_block_slots(&text, 1, "诗句", (uint8_t[]){2}, 1);
        assert_block_slots(&text, 2, "恢复", (uint8_t[]){1}, 1);
        assert_block_slots(&text, 3, "覆写", NULL, 0);
        assert_block_slots(&text, 4, "末段", (uint8_t[]){2}, 1);
        assert_block_slots(&text, 5, "外段", (uint8_t[]){1}, 1);
        html_text_free(&text);
        assert(book_epub_load(book, 1, &text) == ESP_OK && text.count == 2 && font_open_calls == 2);
        assert_block_slots(&text, 0, "显式", (uint8_t[]){2}, 1);
        assert_block_slots(&text, 1, "不继承", NULL, 0);
        for (size_t chapter = 2; chapter < 4; ++chapter) {
            html_text_free(&text);
            size_t offset = SIZE_MAX;
            assert(book_epub_load_anchor(book, chapter, "outside", &offset, &text) == ESP_OK);
            assert(text.count == 2 && font_open_calls == 2);
            assert_block_slots(&text, 0, "列表诗句", (uint8_t[]){2}, 1);
            assert_block_slots(&text, 1, "列表外正文", (uint8_t[]){1}, 1);
            assert(offset == strlen("列表诗句") + 1 && offset == text.slice_blocks[1].start);
            assert(text.link_count == 1 && text.links[0].offset == offset &&
                   text.links[0].len == strlen("列表外正文") &&
                   text.links[0].href_len == strlen("#outside") &&
                   !memcmp(text.strings + text.links[0].href, "#outside", strlen("#outside")));
        }
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
    } else if (strstr(path,"_large_face")) {
        const size_t mib=1024u*1024u;
        book_epub_test_free_bytes=10*mib-1;
        assert(book_epub_load(book,0,&text)==ESP_OK && font_open_calls==1 && !strcmp(font_attempts[0],"Fallback"));
        assert_block_slots(&text,0,"正文",(uint8_t[]){1},1);
        html_text_free(&text);
        book_epub_test_free_bytes=12*mib;
        book_epub_test_largest=7*mib-1;
        assert(book_epub_load(book,0,&text)==ESP_OK && font_open_calls==1);
        html_text_free(&text);
        book_epub_test_free_bytes=10*mib;
        book_epub_test_largest=16*mib;
        assert(book_epub_load(book,0,&text)==ESP_OK && font_open_calls==2 && !strcmp(font_attempts[1],"Pixel"));
        assert_block_slots(&text,0,"正文",(uint8_t[]){2},1);
        html_text_free(&text);
        assert(book_epub_load(book,1,&text)==ESP_OK && font_open_calls==2);
        html_text_free(&text);
        book_epub_test_free_bytes=16*mib;
        assert(book_epub_load(book,1,&text)==ESP_OK && font_open_calls==3 && !strcmp(font_attempts[2],"Later"));
    } else if (strstr(path, "_budget")) {
        bool gated = strstr(path, "_gated") != NULL;
        book_epub_test_free_bytes = 2600u * 1024u;
        assert(book_epub_load(book, 0, &text) == ESP_OK && text.count == 3);
        assert(font_open_calls == 2 && !strcmp(font_attempts[0], "Small") &&
               !strcmp(font_attempts[1], "Poem"));
        assert_block_slots(&text, 0, "大标题", (uint8_t[]){2}, 1);
        assert_block_slots(&text, 1, "正文", (uint8_t[]){1}, 1);
        assert_block_slots(&text, 2, "诗句", (uint8_t[]){2}, 1);
        html_text_free(&text);
        book_epub_test_free_bytes = 4000u * 1024u;
        assert(book_epub_load(book, 0, &text) == ESP_OK && font_open_calls == (gated ? 4u : 3u));
        assert(!strcmp(font_attempts[2], "Big"));
        assert_block_slots(&text, 0, "大标题", (uint8_t[]){3}, 1);
        if (gated) {
            assert(!strcmp(font_attempts[3], "Unfit"));
            assert_block_slots(&text, 1, "正文", (uint8_t[]){4}, 1);
            assert_block_slots(&text, 2, "诗句", (uint8_t[]){4}, 1);
        }
#endif
    } else assert(!"unknown font regression fixture");
    html_text_free(&text);
    allow_book_faces = false;
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
    book_epub_test_free_bytes = 16u * 1024u * 1024u;
#endif
}

static void recovered_toc(const char *path, bool open_only) {
    book_epub_t *book = NULL;
    html_text_t text = {0};
    char title[160];
    assert(book_epub_open(path, &book) == ESP_OK && book_epub_chapter_count(book) == 258);
    // 开书后立刻能读到逻辑目录，验证首个跳章动作不会生成目录。
    // The logical TOC must already be cached on open, before the first jump or other navigation query.
    assert(book_epub_navigation_title_cached(book, 1, title, sizeof(title)) == ESP_OK && strstr(title, "同文件"));
    assert(book_epub_chapter_title_cached(book, 0, title, sizeof(title)) == ESP_OK && strstr(title, "开端"));
    if (!open_only) {
        assert(book_epub_navigation_count(book) == 259);
        assert(book_epub_navigation_chapter(book, 0) == 0 && book_epub_navigation_chapter(book, 1) == 0);
        size_t first = book_epub_navigation_source_offset(book, 0);
        size_t next = book_epub_navigation_source_offset(book, 1);
        assert(first < next && next != SIZE_MAX);
        size_t target = 0;
        assert(book_epub_load_target(book, 0, NULL, next, &target, &text) == ESP_OK && target > 0);
        html_text_free(&text);
    }
    book_epub_close(book);
}

#ifdef MOGO_EPUB_TEST_PROSE

// 用原解析器作为逐字节见证；同时确认新路径确实被执行，而不是两边都走回退。
// Use the old decoder as a byte-level oracle and prove the new path actually ran, not fallback on both sides.
typedef struct {
    const char *bytes;
    size_t len,chunk,consumed;
    esp_err_t finish;
} prose_feed_fixture_t;
static size_t proof_count(const void *ctx) { (void)ctx; return 1; }
static uint32_t proof_offset(const void *ctx,size_t i) { (void)ctx; (void)i; return 0; }
static uint32_t proof_total(const void *ctx) { return (uint32_t)((const prose_feed_fixture_t *)ctx)->len; }
static re_fragment_kind_t proof_kind(const void *ctx) { (void)ctx; return RE_FRAGMENT_HTML_UTF8; }
static esp_err_t proof_stream(void *ctx,size_t i,re_doc_sink_fn sink,void *out) {
    prose_feed_fixture_t *f=ctx;
    assert(!i); f->consumed=0;
    while (f->consumed<f->len) {
        size_t n=f->len-f->consumed;
        if (n>f->chunk) n=f->chunk;
        const esp_err_t err=sink(out,(const uint8_t *)f->bytes+f->consumed,n);
        if (err!=ESP_OK) return err;
        f->consumed+=n;
    }
    return f->finish;
}
static void check_prose_stream_boundaries(void) {
    static const re_doc_ops_t ops={.count=proof_count,.offset=proof_offset,.total=proof_total,.kind=proof_kind,.stream=proof_stream};
    const char html[]="\xef\xbb\xbf<?xml version='1.0'?>" "<!DOCTYPE html><!-- note -->"
        "<html><head><title>Preface</title></head><body><p class='a>b'>A &amp; 中📖 and &#0000000000000065;</p>"
        "<p id='target'>The last <em>word</em> before dawn.</p></body></html>";
    const char expected[]="A & 中📖 and A\nThe last word before dawn.";
    const char *tag=strstr(html,"<p id='target'>");
    prose_feed_fixture_t input={.bytes=html,.len=sizeof(html)-1};
    const re_doc_t doc={.ops=&ops,.state=&input,.format=RE_DOC_KF8};
    for (size_t n=1;n<=sizeof(html);++n) {
        input.chunk=n;
        size_t pos=SIZE_MAX;
        assert(book_verify_prose(&doc,0,"target",SIZE_MAX,&pos,expected,sizeof(expected)-1,NULL,NULL,NULL)==ESP_OK);
        assert(pos==sizeof("A & 中📖 and A\n")-1 && input.consumed==input.len);
        assert(book_verify_prose(&doc,0,NULL,(size_t)(tag-html),&pos,NULL,0,NULL,NULL,NULL)==ESP_OK);
        assert(pos==sizeof("A & 中📖 and A\n")-1);
    }
    input.chunk=1; input.len--;
    size_t pos=73;
    assert(book_verify_prose(&doc,0,NULL,SIZE_MAX,&pos,expected,sizeof(expected)-1,NULL,NULL,NULL)==ESP_ERR_NOT_SUPPORTED);
    assert(pos==73 && input.consumed==input.len);
    input.finish=ESP_ERR_INVALID_CRC;
    assert(book_verify_prose(&doc,0,NULL,SIZE_MAX,&pos,"not a match",11,NULL,NULL,NULL)==ESP_ERR_INVALID_CRC);
    assert(pos==73 && input.consumed==input.len);
    puts("PASS: strict historical proof is stable across all chunk sizes; malformed EOF and CRC do not publish");
}

static esp_err_t replay_html_fixture(void *ctx,re_doc_sink_fn sink,void *out) {
    return proof_stream(ctx,0,sink,out);
}

static void check_compat_stream_boundaries(void) {
    const char html[]="\xef\xbb\xbf<html><head><!-- <style>p{text-align:left}</style> -->"
        "<script>var ignored='<div>';</script></head><body><div class='frame'><p><em>A</em> &amp; 中📖</p>"
        "<p id='target'>注<a role='doc-noteref' href='#fn7'><img src='icon.png'/></a></p></div></body></html>";
    const char sheets[]="<style>.frame > p{text-align:right}</style>";
    const size_t raw=(size_t)(strstr(html,"<p id='target'>")-html);
    html_text_t expected={0};
    size_t expected_at;
    assert(html_to_flow_with_css_target(html,sizeof(html)-1,".frame > p{text-align:right}",sizeof(".frame > p{text-align:right}")-1,NULL,NULL,
        raw,&expected_at,&expected)==ESP_OK && expected.count==2 && fixture_style(&expected,0).align==2);
    for (size_t chunk=1;chunk<=sizeof(html);++chunk) {
        prose_feed_fixture_t in={.bytes=html,.len=sizeof(html)-1,.chunk=chunk};
        html_text_t actual={0};
        size_t at=SIZE_MAX;
        assert(html_read_flow(replay_html_fixture,&in,sheets,sizeof(sheets)-1,NULL,0,NULL,NULL,raw,&at,&actual,HTML_BODY_FLOW)==ESP_OK);
        assert(at==expected_at && actual.len==expected.len && !memcmp(actual.utf8,expected.utf8,expected.len));
        assert(actual.count==2 && fixture_style(&actual,0).align==2 && fixture_style(&actual,1).align==2 &&
            !actual.image_count && actual.link_count==1 && actual.links[0].image_noteref && actual.anchor_count==1);
        html_text_free(&actual);
        in.consumed=0; in.finish=ESP_ERR_INVALID_CRC;
        assert(html_read_flow(replay_html_fixture,&in,sheets,sizeof(sheets)-1,NULL,0,NULL,NULL,raw,&at,&actual,HTML_BODY_FLOW)==ESP_ERR_INVALID_CRC);
        assert(at==0 && !actual.utf8 && !actual.slice_blocks && !actual.links && !actual.anchors);
    }
    html_text_free(&expected);
    puts("PASS: EPUB compatibility stream keeps scoped styles, historical icon notes and exact offsets across all chunk sizes; CRC never publishes a candidate");
}

static void check_prose_projection(book_epub_t *book, const char *path) {
    re_zip_archive_t *zip = NULL;
    assert(re_zip_open(path, &zip) == ESP_OK);
    int index = re_zip_find(zip, "OPS/text/part 1&x.xhtml"); assert(index >= 0);
    size_t len = re_zip_entry_size(zip, index);
    char *source = malloc(len + 1); assert(source);
    assert(re_zip_extract(zip, index, source, len) == ESP_OK); source[len] = 0;
    re_zip_close(zip);
    size_t source_pos = SIZE_MAX;
    const char *pos = strstr(source, "<strong");
    if (pos) source_pos = (size_t)(pos - source);
    html_text_t legacy = {0}, projected = {0};
    size_t old_off = SIZE_MAX, new_off = SIZE_MAX;
    bool accepted = strstr(path, "_fallback_") == NULL;
    assert(html_to_flow_with_css_target(source, len, NULL, 0, NULL, "target", source_pos, &old_off, &legacy) == ESP_OK);
    assert(book_epub_load_target(book, 0, "target", source_pos, &new_off, &projected) == ESP_OK);
    assert(old_off == new_off && legacy.len == projected.len && !memcmp(legacy.utf8, projected.utf8, legacy.len + 1));
    assert(legacy.count == projected.count && legacy.heading_first == projected.heading_first && legacy.heading_end == projected.heading_end);
    assert(legacy.anchor_count == projected.anchor_count && legacy.strings_len == projected.strings_len &&
           legacy.link_count == projected.link_count && legacy.image_count == projected.image_count);
    if (legacy.strings_len) assert(!memcmp(legacy.strings, projected.strings, legacy.strings_len));
    for (size_t i = 0; i < legacy.anchor_count; ++i) {
        const html_anchor_t a = legacy.anchors[i], b = projected.anchors[i];
        assert(a.offset == b.offset && a.id == b.id && a.id_len == b.id_len);
    }
    for (size_t i = 0; i < legacy.link_count; ++i) {
        const html_link_t a = legacy.links[i], b = projected.links[i];
        assert(a.offset == b.offset && a.len == b.len && a.href == b.href && a.href_len == b.href_len &&
               a.image_noteref == b.image_noteref);
    }
    assert(legacy.change_count==projected.change_count && legacy.run_count==projected.run_count);
    if (legacy.count) assert(!memcmp(legacy.slice_blocks,projected.slice_blocks,legacy.count*sizeof(*legacy.slice_blocks)));
    if (legacy.change_count) assert(!memcmp(legacy.changes,projected.changes,legacy.change_count*sizeof(*legacy.changes)));
    const bool identity = accepted && legacy.len && !strstr(path, "_link");
    size_t proved = SIZE_MAX;
    assert(book_epub_verify_prose_bytes(source, len, legacy.utf8, legacy.len,
                                        "target", SIZE_MAX, &proved) == identity);
    if (identity) {
        size_t anchor;
        assert(html_text_find_anchor(&legacy, "target", 6, &anchor) && anchor == proved);
        if (source_pos != SIZE_MAX) {
            html_text_t raw_only = {0}; size_t raw_old = SIZE_MAX;
            assert(html_to_flow_with_css_target(source, len, NULL, 0, NULL, NULL, source_pos, &raw_old, &raw_only) == ESP_OK);
            assert(book_epub_verify_prose_bytes(source, len, legacy.utf8, legacy.len,
                                                NULL, source_pos, &proved) && proved == raw_old);
            html_text_free(&raw_only);
        }
        // 长度、后段同长替换和不存在的锚点都不能提交书位。
        // Neither length mismatch, a late same-length substitution, nor a missing ID may commit a position.
        proved = SIZE_MAX;
        assert(!book_epub_verify_prose_bytes(source, len, legacy.utf8, legacy.len - 1, NULL, SIZE_MAX, &proved));
        assert(!book_epub_verify_prose_bytes(source, len, legacy.utf8, legacy.len + 1, NULL, SIZE_MAX, &proved));
        assert(!book_epub_verify_prose_bytes(source, len, legacy.utf8, legacy.len, "missing", SIZE_MAX, &proved));
        projected.utf8[projected.len - 1] = projected.utf8[projected.len - 1] == 'x' ? 'y' : 'x';
        assert(!book_epub_verify_prose_bytes(source, len, projected.utf8, projected.len, NULL, SIZE_MAX, &proved));
    }
    if (!identity) assert(proved == SIZE_MAX);
    if (strstr(path, "_native_identity")) {
        // 真实 ZIP 条目用新 DOM 投影作候选；对照旧书位，不能用测试内手填的正文冒充。
        // Compare an actual native DOM projection of the ZIP entry to old positions, not hand-written candidate text.
        re_arena_t arena;
        re_arena_init(&arena, RE_ARENA_BLOCK_SMALL, RE_ARENA_CHAPTER_BUDGET, 0);
        re_html_t *parser = re_html_begin(&arena, RE_FRAGMENT_HTML_DETECT);
        re_dom_t *dom = NULL;
        char text[96]; size_t bytes = 0;
        assert(parser && re_html_feed(parser, (const uint8_t *)source, len) == ESP_OK);
        assert(re_html_finish(parser, &dom) == ESP_OK);
        assert(re_position_slice_text(dom, text, sizeof(text), &bytes) == ESP_OK);
        assert(book_epub_verify_prose_bytes(source, len, text, bytes, "target", SIZE_MAX, &proved));
        size_t anchor;
        assert(html_text_find_anchor(&legacy, "target", 6, &anchor) && proved == anchor);
        char *second = strstr(text, "Second.");
        assert(second && (size_t)(second - text) == proved && second[-1] == '\n');
        second[-1] = ' ';
        assert(!book_epub_verify_prose_bytes(source, len, text, bytes, "target", SIZE_MAX, &proved) && proved == anchor);
        second[-1] = '\n';
        const char invalid[] = "<html><body><p id='target'>A &amp; 中📖</p><p id='target'>Second.</p></body></html>";
        assert(!book_epub_verify_prose_bytes(invalid, sizeof(invalid) - 1, text, bytes, "target", SIZE_MAX, &proved));
        assert(proved == anchor);
        re_arena_reset(&arena);
    }
    html_text_free(&legacy);
    html_text_free(&projected);
    free(source);
}
#endif

static void check_tree(book_epub_t *book, const char *path) {
    bool deep = strstr(path, "_deep") != NULL;
    bool legacy = strstr(path, "_legacy") != NULL;
    size_t n = book_epub_navigation_count(book);
    if (deep) {
        assert(n == 12);
        for (size_t i = 0; i < n; ++i) assert(book_epub_navigation_level(book, i) == (i < 6 ? i : 5));
        return;
    }
    const char *titles[] = {"卷一", "序言", "附记", "第二章", strstr(path, "_markup") ? "后 记" : "后记"};
    const char *anchors[] = {NULL, "one", "extra", "two", NULL};
    const size_t chapters[] = {SIZE_MAX, 0, 0, 1, 2};
    const uint8_t levels[] = {0, 1, 2, 1, 0};
    assert(n == (legacy ? 4u : 5u));
    for (size_t i = legacy ? 1 : 0, row = 0; i < 5; ++i, ++row) {
        char title[160];
        assert(book_epub_navigation_title_cached(book, row, title, sizeof(title)) == ESP_OK);
        assert(!strcmp(title, titles[i]) && book_epub_navigation_chapter(book, row) == chapters[i]);
        assert(book_epub_navigation_level(book, row) == (legacy ? 0 : levels[i]));
        const char *actual = book_epub_navigation_anchor(book, row);
        assert(anchors[i] ? actual && !strcmp(actual, anchors[i]) : !actual);
        if (i == 2) {
            html_text_t text = {0}; size_t offset = 0;
            assert(book_epub_load_anchor(book, chapters[i], actual, &offset, &text) == ESP_OK);
            assert(offset < text.len && !strncmp(text.utf8 + offset, "附记正文", strlen("附记正文")));
            html_text_free(&text);
        }
    }
}

#ifdef MOGO_EPUB_TEST_HEADING_IO
extern size_t heading_prefix_calls, heading_full_calls, heading_prefix_bytes;
static void cold_headings(const char *path) {
    book_epub_t *book = NULL;
    char title[160];
    html_text_t text = {0};
    assert(book_epub_open(path, &book) == ESP_OK && book_epub_chapter_count(book) == 4);
    size_t prior = heading_prefix_calls, full = heading_full_calls, bytes = heading_prefix_bytes;
    for (unsigned i = 0; i < 4; ++i) {
        assert(book_epub_chapter_title(book, 0, title, sizeof(title)) == ESP_OK && !strstr(title, "North"));
        assert(book_epub_chapter_title(book, 2, title, sizeof(title)) == ESP_OK && !strstr(title, "Not a title"));
        assert(book_epub_chapter_title(book, 3, title, sizeof(title)) == ESP_OK && !strcmp(title, "Provisional"));
    }
    assert(heading_prefix_calls == prior + 3 && heading_full_calls == full && heading_prefix_bytes == bytes + 3 * 65536u);
    assert(book_epub_chapter_title(book, 1, title, sizeof(title)) == ESP_OK && !strcmp(title, "East Gate"));
    assert(book_epub_load(book, 0, &text) == ESP_OK);
    html_text_free(&text);
    assert(book_epub_chapter_title_cached(book, 0, title, sizeof(title)) == ESP_OK && !strcmp(title, "North Star"));
    book_epub_close(book);

    // 完整题头能重开命中；仅前缀读出的标题不可随索引落盘。
    // Reopen keeps verified titles, not a title read only from an unchecked prefix.
    assert(book_epub_open(path, &book) == ESP_OK);
    assert(book_epub_chapter_title_cached(book, 0, title, sizeof(title)) == ESP_OK && !strcmp(title, "North Star"));
    assert(book_epub_chapter_title_cached(book, 1, title, sizeof(title)) == ESP_OK && !strcmp(title, "East Gate"));
    assert(book_epub_chapter_title_cached(book, 3, title, sizeof(title)) == ESP_ERR_NOT_FOUND);
    assert(book_epub_load(book, 3, &text) == ESP_OK);
    html_text_free(&text);
    assert(book_epub_chapter_title_cached(book, 3, title, sizeof(title)) == ESP_OK && !strcmp(title, "Provisional"));
    book_epub_close(book);
    puts("EPUB cold heading: one prefix per long chapter, closed multiline titles, full-load correction and checked cache passed");
}

static void cold_heading_crc(const char *path) {
    book_epub_t *book = NULL;
    char title[160];
    html_text_t text = {0};
    assert(book_epub_open(path, &book) == ESP_OK);
    assert(book_epub_chapter_title(book, 1, title, sizeof(title)) == ESP_OK && strcmp(title, "East Gate"));
    assert(book_epub_chapter_title(book, 3, title, sizeof(title)) == ESP_OK && !strcmp(title, "Provisional"));
    for (size_t i = 1; i < 4; i += 2) {
        assert(book_epub_chapter_title_cached(book, i, title, sizeof(title)) == ESP_ERR_NOT_FOUND);
        assert(book_epub_load(book, i, &text) == ESP_ERR_INVALID_CRC && !text.utf8);
        assert(book_epub_chapter_title_cached(book, i, title, sizeof(title)) == ESP_ERR_NOT_FOUND);
    }
    book_epub_close(book);
    assert(book_epub_open(path, &book) == ESP_OK);
    assert(book_epub_chapter_title_cached(book, 1, title, sizeof(title)) == ESP_ERR_NOT_FOUND);
    assert(book_epub_chapter_title_cached(book, 3, title, sizeof(title)) == ESP_ERR_NOT_FOUND);
    book_epub_close(book);
    puts("EPUB cold heading CRC: corrupt short title rejected, unchecked long preview never persisted");
}
#endif

typedef struct { char bytes[128]; size_t len; } note_fixture_t;

static esp_err_t collect_note_fixture(void *ctx,const uint8_t *bytes,size_t len) {
    note_fixture_t *note=ctx;
    if (len>=sizeof(note->bytes)-note->len) return ESP_ERR_INVALID_SIZE;
    memcpy(note->bytes+note->len,bytes,len);
    note->len+=len;
    note->bytes[note->len]=0;
    return ESP_OK;
}

int main(int argc, char **argv) {
#ifdef MOGO_EPUB_TEST_PROSE
    check_prose_stream_boundaries();
    check_compat_stream_boundaries();
#endif
    assert(argc > 1);
    if (argc == 4 && !strcmp(argv[1], "--recovered-toc")) {
        recovered_toc(argv[2], !strcmp(argv[3], "open"));
        return 0;
    }
#ifdef MOGO_EPUB_TEST_HEADING_IO
    if (argc == 3 && !strcmp(argv[1], "--tree-cache")) {
        book_epub_t *book = NULL;
        assert(book_epub_open(argv[2], &book) == ESP_OK);
        check_tree(book, argv[2]);
        book_epub_close(book);
        heading_full_calls = 0;
        assert(book_epub_open(argv[2], &book) == ESP_OK && !heading_full_calls);
        check_tree(book, argv[2]);
        book_epub_close(book);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--cold-heading-crc")) {
        cold_heading_crc(argv[2]);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--cold-headings")) {
        cold_headings(argv[2]);
        return 0;
    }
#endif
    for (int a = 1; a < argc; ++a) {
        book_epub_t *book = NULL;
        if (strstr(argv[a], "/good_author_")) {
            char title[256], author[160];
            assert(book_epub_metadata(argv[a], title,sizeof(title),author,sizeof(author))==ESP_OK);
            bool empty = strstr(argv[a], "_empty") != NULL;
            assert(!strcmp(author,empty ? "" : "Writer") && !strcmp(title,empty ? "Book" : ""));
            continue;
        }
        if (strstr(argv[a], "/drm_")) {
            assert(book_epub_open(argv[a], &book) == RE_ERR_DRM_PROTECTED && !book);
            printf("epub DRM rejection passed: %s\n", argv[a]); continue;
        }
        if (strstr(argv[a], "/bad_")) {
            assert(book_epub_open(argv[a], &book) != ESP_OK && !book);
            printf("epub rejection passed: %s\n", argv[a]); continue;
        }
        assert(book_epub_open(argv[a], &book) == ESP_OK && book);
        assert(book_epub_is_comic(book) == (strstr(argv[a], "/good_comic_") != NULL));
#ifdef MOGO_EPUB_TEST_PROSE
        if (strstr(argv[a], "/good_prose_")) {
            check_prose_projection(book, argv[a]);
            book_epub_close(book);
            printf("epub prose byte parity passed: %s\n", argv[a]);
            continue;
        }
#endif
        if (strstr(argv[a], "/good_note_")) {
            note_fixture_t note={0};
            esp_err_t err=book_epub_resource(book,0,"../notes.xhtml",sizeof(note.bytes),collect_note_fixture,&note);
            if (strstr(argv[a],"_crc")) assert(err==ESP_ERR_INVALID_CRC);
            else assert(err==ESP_OK && strstr(note.bytes,"<p id=\"n\">[1] verified note"));
            book_epub_close(book);
            continue;
        }
        if (strstr(argv[a], "/good_tree_")) {
            check_tree(book, argv[a]);
            book_epub_close(book);
            printf("epub hierarchy fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "/good_woff1")) {
            font_open_calls = 0;
            allow_book_faces = true;
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
            size_t budget = book_epub_test_free_bytes;
#endif
            html_text_t chapter = {0};
            assert(book_epub_load(book, 0, &chapter) == ESP_OK);
            assert(font_open_calls == 1 && !strcmp(font_attempts[0], "Wrapped"));
            assert(!book_epub_font_family(book,0) && !strcmp(book_epub_font_family(book,1),"Wrapped"));
            assert(!book_epub_font_family(book,2));
            book_epub_set_fonts_enabled(book,false);
            assert(!book_epub_font_family(book,1));
            book_epub_set_fonts_enabled(book,true);
            assert(find_block(&chapter, "Wrapped text")<chapter.count && find_block(&chapter, "Fallback text")<chapter.count);
            html_text_free(&chapter);
            book_epub_close(book);
            allow_book_faces = false;
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
            book_epub_test_free_bytes = budget;
#endif
            printf("epub verified WOFF1 decodes after OCF unwrapping; bad table falls back: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "/good_protection_")) {
            bool missing_idpf = strstr(argv[a], "missing_idpf") != NULL;
            font_open_calls = 0;
            allow_book_faces = check_unwrapped = true;
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
            size_t budget = book_epub_test_free_bytes;
#endif
            html_text_t chapter = {0};
            book_epub_set_fonts_enabled(book, false);
            assert(book_epub_load(book, 0, &chapter) == ESP_OK && !font_open_calls);
            html_text_free(&chapter);
            book_epub_set_fonts_enabled(book, true);
            assert(book_epub_load(book, 0, &chapter) == ESP_OK && font_open_calls == (missing_idpf ? 1u : 3u));
            assert(find_block(&chapter, "Adobe text")<chapter.count && find_block(&chapter, "Locked text")<chapter.count);
            html_text_free(&chapter);
            book_epub_close(book);
            allow_book_faces = check_unwrapped = false;
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
            book_epub_test_free_bytes = budget;
#endif
            printf("epub font byte restoration and optional-face fallback passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "/good_zip_path_aliases")) {
            assert(book_epub_chapter_count(book) == 4);
            assert(book_epub_navigation_count(book) >= 4);
            char name[80];
            assert(book_epub_chapter_name(book, 0, name, sizeof(name)) == ESP_OK && !strcmp(name, "PART%201%26x.XHTML"));
            assert(book_epub_chapter_name(book, 1, name, sizeof(name)) == ESP_OK && !strcmp(name, "part 2&x.xhtml"));
            html_text_t chapter = {0};
            assert(book_epub_load(book, 0, &chapter) == ESP_OK && strstr(chapter.utf8, "正文 1"));
            assert(chapter.image_count == 1);
            uint8_t *image = NULL;
            size_t bytes = 0;
            bool png = false;
            assert(book_epub_image(book, 0, chapter.images[0], &image, &bytes, &png) == ESP_OK && bytes == 8 && png);
            free(image);
            html_text_free(&chapter);
            book_epub_close(book);
            printf("epub ZIP path aliases fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "/good_skip_") || strstr(argv[a], "/good_package_")) {
            bool skip_manifest = strstr(argv[a], "good_skip_manifest_") != NULL;
            bool skip_spine = strstr(argv[a], "good_skip_spine_") != NULL;
            unsigned expected[] = {skip_manifest ? 2 : 1, skip_manifest || skip_spine ? 3 : 2,
                                   skip_manifest || skip_spine ? 4 : 3, 4};
            size_t count = skip_manifest || skip_spine ? 3 : 4;
            assert(book_epub_chapter_count(book) == count);
            for (size_t i = 0; i < count; ++i) {
                char name[80], want[80];
                snprintf(want, sizeof(want), "part %u&x.xhtml", expected[i]);
                assert(book_epub_chapter_name(book, i, name, sizeof(name)) == ESP_OK && !strcmp(name, want));
                html_text_t text = {0};
                assert(book_epub_load(book, i, &text) == ESP_OK && text.len);
                html_text_free(&text);
            }
            book_epub_close(book);
            printf("epub package recovery fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "/good_emergency_spine_")) {
            const char *names[] = {"part1.html", "part2.htm", "part10.xhtml"};
            const char *labels[] = {"ONE", "TWO", "TEN"};
            assert(book_epub_chapter_count(book) == 3);
            for (size_t i = 0; i < 3; ++i) {
                char name[80];
                assert(book_epub_chapter_name(book, i, name, sizeof(name)) == ESP_OK && !strcmp(name, names[i]));
                html_text_t text = {0};
                assert(book_epub_load(book, i, &text) == ESP_OK && strstr(text.utf8, labels[i]));
                html_text_free(&text);
            }
            book_epub_close(book);
            printf("epub natural-order emergency spine fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "/good_duplicate_css")) {
            assert(book_epub_chapter_count(book) == 4);
            assert(book_epub_navigation_count(book) == 4);
            html_text_t text = {0};
            assert(book_epub_load(book, 0, &text) == ESP_OK && text.count == 2);
            bool missing_first = strstr(argv[a], "missing_first") != NULL;
            assert(fixture_style(&text,0).align == (missing_first ? 0 : 1));
            assert(fixture_style(&text,1).align == 2);
            html_text_free(&text);
            book_epub_close(book);
            printf("epub duplicate stylesheet IDs fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_font_review_")) {
            font_review_regressions(book, argv[a]);
            book_epub_close(book);
            printf("epub font regression fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_used_book_faces")) {
            used_book_faces(book);
            book_epub_close(book);
            printf("epub embedded font binding fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_cross_chapter_opt")) {
            assert(book_epub_chapter_count(book) == 4);
            // 未载章时的惰性标题也排除内嵌目录。/ Cold title lookup also excludes embedded navigation.
            book_epub_t *cold = NULL;
            char title[160] = {0};
            assert(book_epub_open(argv[a], &cold) == ESP_OK);
            assert(book_epub_chapter_title(cold, 0, title, sizeof(title)) == ESP_OK && !strcmp(title, "第一幕 标题"));
            book_epub_close(cold);
            // 先关书内字体加载 ch0，再验证启用后复用 CSS 缓存仍尝试装载实际使用的字体。
            // Load ch0 with fonts off, then re-enable fonts and verify a cache hit still attempts to load the used face.
            font_open_calls = 0;
            book_epub_set_fonts_enabled(book, false);
            html_text_t text = {0};
            assert(book_epub_load(book, 0, &text) == ESP_OK);
            assert(!font_open_calls && fixture_style(&text,find_block(&text, "正文一")).align == 1 && text.image_count == 1);
            assert((text.slice_blocks[find_block(&text,"Contents")].end_flags&HTML_SLICE_AUX) && text.link_count == 1);
            unsigned w = 0, h = 0;
            assert(book_epub_image_dimensions(book, 0, text.images[0], &w, &h) == ESP_OK && w == 80 && h == 20);
            html_text_free(&text);
            // 无目录标题的 ch0 已在 book_epub_load 中提取出正文 h1 标题。
            // Untitled ch0 already resolved its h1 heading during book_epub_load.
            assert(book_epub_chapter_title_cached(book, 0, title, sizeof(title)) == ESP_OK && !strcmp(title, "第一幕 标题"));
            // 无样式插页不驱逐缓存；切到同深度 ch2 命中缓存且启用字体后补装字体。
            // A zero-CSS interlude retains the cache; ch2 hits the cache and preloads faces once fonts are enabled.
            assert(book_epub_load(book, 1, &text) == ESP_OK && text.image_count == 0);
            html_text_free(&text);
            book_epub_set_fonts_enabled(book, true);
            assert(book_epub_load(book, 2, &text) == ESP_OK && fixture_style(&text,find_block(&text, "正文二")).align == 1 && text.image_count == 1);
            assert(font_open_calls == 1);
            assert(book_epub_image_dimensions(book, 2, text.images[0], &w, &h) == ESP_OK && w == 80 && h == 20);
            html_text_free(&text);
            // 再次加载同深度 ch2 不重复尝试已拒绝字体。
            // Reloading ch2 does not retry the rejected face.
            assert(book_epub_load(book, 2, &text) == ESP_OK && fixture_style(&text,find_block(&text, "正文二")).align == 1 && text.image_count == 1);
            assert(font_open_calls == 1);
            html_text_free(&text);
            // 更深目录的 ch3 必须按新深度重定基 url()，图片尺寸仍可解析。
            // Deeper ch3 must rebase url() for its depth so its background image still resolves.
            assert(book_epub_load(book, 3, &text) == ESP_OK && fixture_style(&text,find_block(&text, "正文三")).align == 1 && text.image_count == 1);
            assert(book_epub_image_dimensions(book, 3, text.images[0], &w, &h) == ESP_OK && w == 80 && h == 20);
            html_text_free(&text);
            book_epub_close(book);
            printf("epub cross-chapter optimization fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_footnote")) {
            html_text_t text = {0};
            assert(book_epub_load(book, 0, &text) == ESP_OK);
            assert(text.link_count == 1 && text.links && text.strings);
            assert(text.links[0].len == 3 &&
                   !memcmp(text.utf8 + text.links[0].offset, "[1]", 3));
            assert(text.links[0].href_len == 6 &&
                   !memcmp(text.strings + text.links[0].href, "#note1", 6));
            size_t anchor = SIZE_MAX;
            for (size_t i = 0; i < text.anchor_count; ++i)
                if (text.anchors[i].id_len == 5 &&
                    !memcmp(text.strings + text.anchors[i].id, "note1", 5))
                    anchor = text.anchors[i].offset;
            assert(anchor != SIZE_MAX);
            size_t note = SIZE_MAX;
            for (size_t i = 0; i < text.count; ++i)
                if (text.slice_blocks[i].start == anchor) note = i;
            assert(note != SIZE_MAX && (html_span_end(&text.slice_blocks[note])-text.slice_blocks[note].start) >= 3 &&
                   !memcmp(text.utf8 + anchor, "[1]", 3));
            html_text_free(&text);
            book_epub_close(book);
            printf("epub footnote fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_bounded_cover")) {
            html_text_t text = {0};
            assert(book_epub_load(book, 0, &text) == ESP_OK && text.len > 0);
            html_text_free(&text);
            book_epub_close(book);
            uint8_t *cover = NULL; size_t size = 0; bool png = false;
            for (size_t budget = 0; budget < 128; budget += 127) {
                assert(book_epub_cover_bounded(argv[a], &cover, &size, &png, budget) == ESP_ERR_INVALID_SIZE);
                assert(!cover && !size && !png);
            }
            assert(book_epub_cover_bounded(argv[a], &cover, &size, &png, 128) == ESP_OK);
            assert(cover && size == 128 && png);
            for (unsigned i = 0; i < 128; ++i) assert(cover[i] == i);
            free(cover);
            printf("epub cover budget/cleanup fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_chapter_breaks_")) {
            bool auxiliary = strstr(argv[a], "auxiliary") != NULL;
            bool named = strstr(argv[a], "named") != NULL;
            assert(book_epub_chapter_count(book) == 1);
            assert(book_epub_navigation_count(book) == 2);
            char title[160];
            assert(book_epub_navigation_title(book, 0, title, sizeof(title)) == ESP_OK);
            assert(!strcmp(title, named ? "出发" : "第一章 起点"));
            html_text_t text = {0}; size_t offset = 0;
            assert(book_epub_load_anchor(book, 0, "two", &offset, &text) == ESP_OK);
            const char *labels[2]={named?"出发":"第一章 起点",named?"归来":"第2章 第二站"};
            for (unsigned i=0;i<2;++i) {
                const char *id=i?"two":"one";
                size_t target=SIZE_MAX;
                assert(html_text_find_anchor(&text,id,3,&target));
                bool exact=false;
                for (size_t j=0;j<text.count;++j) {
                    const html_slice_block_t *block=&text.slice_blocks[j];
                    if (block->start!=target) continue;
                    assert((html_span_end(block)-block->start)==strlen(labels[i]) && !memcmp(text.utf8+target,labels[i],(html_span_end(block)-block->start)));
                    assert(html_span_level(block)==1 && !(block->end_flags&HTML_SLICE_LINKED) && !!(block->end_flags&HTML_SLICE_AUX)==auxiliary);
                    exact=true;
                }
                assert(exact && (!i || offset==target));
            }
            html_text_free(&text);
            book_epub_close(book);
            printf("epub chapter boundary fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_dual_samefile_partial_ncx")) {
            assert(book_epub_chapter_count(book) == 1);
            assert(book_epub_navigation_count(book) == 2);
            for (size_t i = 0; i < 2; ++i) {
                assert(book_epub_navigation_chapter(book, i) == 0);
                char title[160];
                assert(book_epub_navigation_title(book, i, title, sizeof(title)) == ESP_OK);
                assert(!strcmp(title, i ? "第二章 继续" : "第一章 起点"));
                assert(book_epub_navigation_anchor(book, i) &&
                       !strcmp(book_epub_navigation_anchor(book, i), i ? "two" : "one"));
            }
            book_epub_close(book);
            printf("epub dual-TOC same-file fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_ncx_")) {
            bool corrupt = strstr(argv[a], "corrupt") != NULL;
            bool sparse = strstr(argv[a], "complement") != NULL;
            size_t count = corrupt || sparse ? 2 : 4;
            assert(book_epub_chapter_count(book) == 4 && book_epub_navigation_count(book) == count);
            for (size_t i = 0; i < count; ++i) {
                size_t expected_chapter = corrupt ? i * 2 : sparse ? i * 2 + 1 : i;
                assert(book_epub_navigation_chapter(book, i) == expected_chapter);
                char title[160], expected[32];
                assert(book_epub_navigation_title(book, i, title, sizeof(title)) == ESP_OK);
                snprintf(expected, sizeof(expected), "%s %u", corrupt ? "NCX" : "NAV",
                         (unsigned)expected_chapter + 1);
                assert(!strcmp(title, expected));
            }
            book_epub_close(book);
            printf("epub NAV/NCX priority fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_no_cover")) {
            uint8_t *cover = NULL; size_t cover_size = 0; bool png = false;
            assert(book_epub_cover(argv[a], &cover, &cover_size, &png) == ESP_ERR_NOT_FOUND);
            assert(!cover && !cover_size && !png);
        }
        if (strstr(argv[a], "good_body_")) {
            bool samefile = strstr(argv[a], "samefile") != NULL;
            bool without_nav = strstr(argv[a], "without_nav") != NULL;
            bool prefaced = without_nav || strstr(argv[a], "priority") || strstr(argv[a], "ideographic");
            size_t count = samefile ? 1 : prefaced ? 5 : 4;
            assert(book_epub_chapter_count(book) == count && book_epub_navigation_count(book) == count);
            char title[160];
            assert(book_epub_navigation_title(book, 0, title, sizeof(title)) == ESP_OK);
            assert(!strcmp(title, samefile ? "全书" : prefaced ? "作者信息" : "NAV 1"));
            if (!samefile) {
                assert(book_epub_navigation_title(book, 1, title, sizeof(title)) == ESP_OK);
                assert(!strcmp(title, without_nav ? "第一章 起点" : prefaced ? "NAV 1" : "NAV 2"));
            }
            for (size_t i = 0; i < count; ++i) {
                size_t chapter = book_epub_navigation_chapter(book, i);
                size_t source = book_epub_navigation_source_offset(book, i);
                assert(chapter == i && book_epub_navigation_anchor(book, i) == NULL);
                if (!without_nav || !i) { assert(source == SIZE_MAX); continue; }
                html_text_t text = {0}; size_t offset = 0;
                assert(source != SIZE_MAX && book_epub_load_target(book, chapter, NULL, source, &offset, &text) == ESP_OK);
                assert(offset < text.len && text.utf8[offset] == (char)0xe7);
                html_text_free(&text);
            }
            book_epub_close(book); printf("epub fixture passed: %s\n", argv[a]); continue;
        }
        if (strstr(argv[a], "good_multianchor")) {
            assert(book_epub_chapter_count(book) == 1 && book_epub_navigation_count(book) == 3);
            char first_title[160];
            assert(book_epub_chapter_title(book, 0, first_title, sizeof(first_title)) == ESP_OK);
            assert(!strcmp(first_title, "作者信息"));
            const char *anchors[] = {"info", "one", "two"};
            const char *titles[] = {"作者信息", "第一章 起点", "第二章 继续"};
            size_t previous = 0;
            for (size_t i = 0; i < 3; ++i) {
                char title[160]; html_text_t text = {0}; size_t offset = 0;
                assert(book_epub_navigation_chapter(book, i) == 0);
                assert(book_epub_navigation_title(book, i, title, sizeof(title)) == ESP_OK && !strcmp(title, titles[i]));
                const char *anchor = book_epub_navigation_anchor(book, i);
                assert(anchor && !strcmp(anchor, anchors[i]));
                assert(book_epub_load_anchor(book, 0, anchor, &offset, &text) == ESP_OK);
                assert((i == 0 || offset > previous) && offset < text.len);
                assert(strstr(text.utf8 + offset, titles[i]) == text.utf8 + offset);
                previous = offset;
                html_text_free(&text);
            }
            book_epub_close(book); printf("epub fixture passed: %s\n", argv[a]); continue;
        }
        bool frontmatter = strstr(argv[a], "good_frontmatter") != NULL;
        size_t chapters = frontmatter ? 5 : 4;
        assert(book_epub_chapter_count(book) == chapters);
        assert(book_epub_navigation_count(book) == chapters);
        for (size_t i = 0; i < chapters; ++i)
            assert(book_epub_navigation_chapter(book, i) == i);
        assert(book_epub_navigation_chapter(book, chapters) == SIZE_MAX);
        uint32_t previous = 0;
        for (size_t i = 0; i < chapters; ++i) {
            char title[160]; html_text_t text = {0};
            assert(book_epub_chapter_title(book, i, title, sizeof(title)) == ESP_OK);
            assert(title[0]);
            if (frontmatter && i == 0) assert(!strcmp(title, "作者信息"));
            else if (strstr(argv[a], "good_defaults") || (frontmatter && i > 0 && strstr(argv[a], "fallback")))
                assert(!strncmp(title, "Chapter ", strlen("Chapter ")));
            else assert(strncmp(title, "第 ", strlen("第 ")));
            if (strstr(argv[a], "good_paths") && i < 2) assert(!strcmp(title, i ? "NAV 2" : "NAV 1"));
            if (strstr(argv[a], "good_navfallback") || strstr(argv[a], "good_navrole") ||
                strstr(argv[a], "good_navtype") || strstr(argv[a], "good_navunmarked"))
                assert(!strncmp(title, "NAV ", 4));
            uint32_t offset = book_epub_chapter_byte_offset(book, i);
            assert(i ? offset > previous : offset == 0); previous = offset;
            assert(book_epub_load(book, i, &text) == ESP_OK);
            assert(text.utf8 && text.len && text.slice_blocks && text.count);
            if (strstr(argv[a], "good_resources") && i == 0) {
                assert(text.image_count == 1 && !strcmp(text.images[0], "../images/pic&one.png"));
                uint8_t *image = NULL; size_t size = 0; bool png = false;
                assert(book_epub_image(book, i, text.images[0], &image, &size, &png) == ESP_OK);
                assert(image && size == 24 && png); free(image);
                assert(book_epub_image(book, i, "../images/wrapper.svg", &image, &size, &png) == ESP_OK);
                assert(image && size == 24 && png); free(image);
                unsigned width = 0, height = 0;
                const char *resources[] = {text.images[0], "../images/wrapper.svg", "../images/late.jpg"};
                for (size_t r = 0; r < sizeof(resources) / sizeof(resources[0]); ++r) {
                    assert(book_epub_image_dimensions(book, i, resources[r], &width, &height) == ESP_OK);
                    assert(width == 80 && height == 20);
                }
                assert(book_epub_image_dimensions(book, i, "../images/missing.png", &width, &height) == ESP_ERR_NOT_FOUND);
                assert(book_epub_image_dimensions(book, i, "../images/broken.jpg", &width, &height) != ESP_OK);
                assert(book_epub_image_dimensions(book, i, "../images/unused.bin", &width, &height) == ESP_ERR_INVALID_SIZE);
                assert(fixture_style(&text,0).align == 1);
            }
            html_text_free(&text);
        }
        assert(book_epub_total_bytes(book) > previous);
        book_epub_close(book); printf("epub fixture passed: %s\n", argv[a]);
    }
    puts("epub host tests passed");
}
