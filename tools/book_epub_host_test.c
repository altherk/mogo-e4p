/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：EPUB 容器、spine、目录与正文集成测试。
 * English: EPUB container, spine, navigation and text integration tests.
 * 冻结：仅用于主机测试。/ Frozen: Host tests only.
 */
#include "book_epub.h"
#include "ttf_font.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// 缺省拒绝字体；选定的夹具模拟四个书内槽和一套损坏字体，不链接光栅引擎。
// Reject faces by default; the chosen fixture simulates four embedded slots and one bad face without the rasterizer.
static unsigned font_open_calls, font_slots;
static bool allow_book_faces;
static char font_attempts[8][32];
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
size_t book_epub_test_free_bytes = 16u * 1024u * 1024u;
#endif
int ttf_font_open_mem(uint8_t *data, size_t len, const char *label) {
    unsigned attempt = font_open_calls++;
    if (allow_book_faces) {
        assert(attempt < sizeof(font_attempts) / sizeof(font_attempts[0]));
        assert(len >= 4 && !memcmp(data, "\0\1\0\0", 4));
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

static const blk_t *find_block(const html_text_t *text, const char *expected) {
    size_t len = strlen(expected);
    for (size_t i = 0; i < text->count; ++i) {
        const blk_t *block = &text->blocks[i];
        if (block->len == len && !memcmp(text->utf8 + block->offset, expected, len)) return block;
    }
    assert(!"expected text block not found");
    return NULL;
}

static void assert_block_slots(const html_text_t *text, size_t index, const char *expected,
                               const uint8_t *slots, size_t count) {
    assert(index < text->count);
    const blk_t *block = &text->blocks[index];
    assert(block->len == strlen(expected) && !memcmp(text->utf8 + block->offset, expected, block->len));
    assert(block->run_count == count);
    for (size_t i = 0; i < count; ++i) assert(text->runs[block->run_first + i].slot == slots[i]);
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
        assert(text.count == 2 && text.run_count == 2 && text.blocks[0].run_count == 1);
        assert(text.runs[0].slot == 1 && text.runs[0].len == HTML_RUN_MAX + 8);
        assert(offset == text.blocks[1].offset && text.link_count == 1);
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
            assert(offset == strlen("列表诗句") + 1 && offset == text.blocks[1].offset);
            assert(text.link_count == 1 && text.links[0].offset == offset &&
                   text.links[0].len == strlen("列表外正文") &&
                   text.links[0].href_len == strlen("#outside") &&
                   !memcmp(text.strings + text.links[0].href, "#outside", strlen("#outside")));
        }
#ifdef MOGO_EPUB_TEST_HEAP_BUDGET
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
#endif

int main(int argc, char **argv) {
    assert(argc > 1);
    if (argc == 4 && !strcmp(argv[1], "--recovered-toc")) {
        recovered_toc(argv[2], !strcmp(argv[3], "open"));
        return 0;
    }
#ifdef MOGO_EPUB_TEST_HEADING_IO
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
        if (strstr(argv[a], "/bad_")) {
            assert(book_epub_open(argv[a], &book) != ESP_OK && !book);
            printf("epub rejection passed: %s\n", argv[a]); continue;
        }
        assert(book_epub_open(argv[a], &book) == ESP_OK && book);
        assert(book_epub_is_comic(book) == (strstr(argv[a], "/good_comic_") != NULL));
        if (strstr(argv[a], "/good_duplicate_css")) {
            assert(book_epub_chapter_count(book) == 4);
            assert(book_epub_navigation_count(book) == 4);
            html_text_t text = {0};
            assert(book_epub_load(book, 0, &text) == ESP_OK && text.count == 2);
            bool missing_first = strstr(argv[a], "missing_first") != NULL;
            assert(text.blocks[0].align == (missing_first ? 0 : 1));
            assert(text.blocks[1].align == 2);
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
            assert(!font_open_calls && find_block(&text, "正文一")->align == 1 && text.image_count == 1);
            assert(find_block(&text, "Contents")->auxiliary && text.link_count == 1);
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
            assert(book_epub_load(book, 2, &text) == ESP_OK && find_block(&text, "正文二")->align == 1 && text.image_count == 1);
            assert(font_open_calls == 1);
            assert(book_epub_image_dimensions(book, 2, text.images[0], &w, &h) == ESP_OK && w == 80 && h == 20);
            html_text_free(&text);
            // 再次加载同深度 ch2 不重复尝试已拒绝字体。
            // Reloading ch2 does not retry the rejected face.
            assert(book_epub_load(book, 2, &text) == ESP_OK && find_block(&text, "正文二")->align == 1 && text.image_count == 1);
            assert(font_open_calls == 1);
            html_text_free(&text);
            // 更深目录的 ch3 必须按新深度重定基 url()，图片尺寸仍可解析。
            // Deeper ch3 must rebase url() for its depth so its background image still resolves.
            assert(book_epub_load(book, 3, &text) == ESP_OK && find_block(&text, "正文三")->align == 1 && text.image_count == 1);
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
                if (text.blocks[i].offset == anchor) note = i;
            assert(note != SIZE_MAX && text.blocks[note].len >= 3 &&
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
            size_t marked = 0;
            for (size_t i = 0; i < text.count; ++i) {
                const blk_t *block = &text.blocks[i];
                if (block->chapter_start) {
                    assert(!block->linked && !block->auxiliary && block->heading_level == 1);
                    const char *expected = marked ? (named ? "归来" : "第2章 第二站") : (named ? "出发" : "第一章 起点");
                    assert(block->len == strlen(expected));
                    assert(!memcmp(text.utf8 + block->offset, expected, block->len));
                    if (marked) assert(offset == block->offset);
                    ++marked;
                }
            }
            assert(marked == (auxiliary ? 0u : 2u));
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
            assert(book_epub_chapter_count(book) == 4);
            assert(book_epub_navigation_count(book) == (corrupt ? 2 : 4));
            for (size_t i = 0; i < (corrupt ? 2u : 4u); ++i) {
                size_t expected_chapter = corrupt ? i * 2 : i;
                assert(book_epub_navigation_chapter(book, i) == expected_chapter);
                char title[160];
                assert(book_epub_navigation_title(book, i, title, sizeof(title)) == ESP_OK);
                const char *source = corrupt || i % 2 == 0 ? "NCX" : "NAV";
                char expected[32];
                snprintf(expected, sizeof(expected), "%s %u", source,
                         (unsigned)expected_chapter + 1);
                assert(!strcmp(title, expected));
            }
            book_epub_close(book);
            printf("epub partial-navigation fixture passed: %s\n", argv[a]);
            continue;
        }
        if (strstr(argv[a], "good_no_cover")) {
            uint8_t *cover = NULL; size_t cover_size = 0; bool png = false;
            assert(book_epub_cover(argv[a], &cover, &cover_size, &png) == ESP_ERR_NOT_FOUND);
            assert(!cover && !cover_size && !png);
        }
        if (strstr(argv[a], "good_body_")) {
            bool samefile = strstr(argv[a], "samefile") != NULL;
            bool partial = strstr(argv[a], "partial") != NULL;
            bool false_positive = strstr(argv[a], "false_positive") != NULL;
            assert(book_epub_chapter_count(book) == (samefile ? 1 :
                strstr(argv[a], "priority") || strstr(argv[a], "without_nav") ||
                strstr(argv[a], "ideographic") ? 5 : 4));
            assert(book_epub_navigation_count(book) == (samefile ? 2 : 4));
            char title[160];
            assert(book_epub_navigation_title(book, 0, title, sizeof(title)) == ESP_OK);
            if (false_positive) assert(!strcmp(title, "Parent & One"));
            else assert(!strcmp(title, "第一章 起点"));
            if (!partial && !false_positive) {
                assert(book_epub_navigation_title(book, 1, title, sizeof(title)) == ESP_OK);
                assert(!strcmp(title, strstr(argv[a], "ideographic") ? "第2章　第二站" : "第2章 第二站"));
                for (size_t i = 0; i < (samefile ? 2 : 4); ++i) {
                    size_t chapter = book_epub_navigation_chapter(book, i);
                    size_t source = book_epub_navigation_source_offset(book, i);
                    html_text_t text = {0}; size_t offset = 0;
                    assert(source != SIZE_MAX);
                    assert(book_epub_navigation_anchor(book, i) == NULL);
                    assert(book_epub_load_target(book, chapter, NULL, source, &offset, &text) == ESP_OK);
                    assert(offset < text.len);
                    assert(text.utf8[offset] == (char)0xe7);
                    html_text_free(&text);
                }
            } else if (partial) {
                assert(book_epub_navigation_title(book, 1, title, sizeof(title)) == ESP_OK);
                assert(!strcmp(title, "Child Two"));
            }
            book_epub_close(book); printf("epub fixture passed: %s\n", argv[a]); continue;
        }
        if (strstr(argv[a], "good_multianchor")) {
            assert(book_epub_chapter_count(book) == 1);
            assert(book_epub_navigation_count(book) == 2);
            char first_title[160];
            assert(book_epub_chapter_title(book, 0, first_title, sizeof(first_title)) == ESP_OK);
            assert(!strcmp(first_title, "第一章 起点"));
            for (size_t i = 0; i < 2; ++i) {
                char title[160]; html_text_t text = {0}; size_t offset = 0;
                assert(book_epub_navigation_chapter(book, i) == 0);
                assert(book_epub_navigation_title(book, i, title, sizeof(title)) == ESP_OK);
                assert(!strncmp(title, i ? "第二章" : "第一章", strlen("第一章")));
                const char *anchor = book_epub_navigation_anchor(book, i);
                assert(anchor && !strcmp(anchor, i ? "two" : "one"));
                assert(book_epub_load_anchor(book, 0, anchor, &offset, &text) == ESP_OK);
                assert(offset > 0 && offset < text.len);
                assert(strstr(text.utf8 + offset, i ? "第二章" : "第一章") == text.utf8 + offset);
                html_text_free(&text);
            }
            book_epub_close(book); printf("epub fixture passed: %s\n", argv[a]); continue;
        }
        bool frontmatter = strstr(argv[a], "good_frontmatter") != NULL;
        size_t chapters = frontmatter ? 5 : 4;
        assert(book_epub_chapter_count(book) == chapters);
        assert(book_epub_navigation_count(book) == 4);
        for (size_t i = 0; i < 4; ++i)
            assert(book_epub_navigation_chapter(book, i) == i + (frontmatter ? 1 : 0));
        assert(book_epub_navigation_chapter(book, 4) == SIZE_MAX);
        uint32_t previous = 0;
        for (size_t i = 0; i < chapters; ++i) {
            char title[160]; html_text_t text = {0};
            assert(book_epub_chapter_title(book, i, title, sizeof(title)) == ESP_OK);
            assert(title[0]);
            if (frontmatter && i == 0) assert(!strcmp(title, "作者信息"));
            else if (strstr(argv[a], "good_defaults") || (frontmatter && i > 0 && strstr(argv[a], "fallback")))
                assert(!strncmp(title, "Chapter ", strlen("Chapter ")));
            else assert(strncmp(title, "第 ", strlen("第 ")));
            if (strstr(argv[a], "good_paths") && i < 2) assert(!strcmp(title, i ? "Child Two" : "Parent & One"));
            if (strstr(argv[a], "good_navfallback") || strstr(argv[a], "good_navrole") ||
                strstr(argv[a], "good_navtype") || strstr(argv[a], "good_navunmarked"))
                assert(!strncmp(title, "NAV ", 4));
            uint32_t offset = book_epub_chapter_byte_offset(book, i);
            assert(i ? offset > previous : offset == 0); previous = offset;
            assert(book_epub_load(book, i, &text) == ESP_OK);
            assert(text.utf8 && text.len && text.blocks && text.count);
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
                assert(text.blocks[0].align == 1);
            }
            html_text_free(&text);
        }
        assert(book_epub_total_bytes(book) > previous);
        book_epub_close(book); printf("epub fixture passed: %s\n", argv[a]);
    }
    puts("epub host tests passed");
}
