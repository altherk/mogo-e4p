/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：以真实文件验证书源解析。
 * English: Exercise source parsing with real files.
 * 冻结：仅供主机验证。/ Frozen: Host validation only.
 */
#include "book_source_internal.h"
#include "reader_session.h"
#include "gbk.h"
#include "book_txt_codec.h"
#include "gbk_table.h"
#include <assert.h>
#include "reader_flow_fixture.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// 字体引擎的宿主替身：一律拒绝，书内字体在书源测试里回退系统字体。
// 真实引擎在装载失败时也会释放调用方交出的那块内存，这里保持一致。
// Host stand-in for the font engine: always declines, so embedded faces fall back to the system
// face under test. The real engine also frees the bytes handed to it when a load fails.
int ttf_font_open_mem(uint8_t* data, size_t len, const char* label) {
    (void)len; (void)label;
    free(data);
    return -1;
}
void ttf_font_close_embedded(void) {}
static const char *path = "/tmp/book-source-test.txt";
static void write_bytes(const char *s, size_t n) {
    FILE *f = fopen(path, "wb"); assert(f); assert(fwrite(s, 1, n, f) == n); fclose(f);
}
typedef struct { const char *expected; size_t remaining, chunks; bool reject; } txt_stream_probe_t;
static esp_err_t compare_txt_chunk(void *ctx, const uint8_t *bytes, size_t n) {
    txt_stream_probe_t *p = ctx;
    assert(n && n <= 4096u && n <= p->remaining && !memcmp(p->expected, bytes, n));
    // 转码块不能从 UTF-8 续字节起步。/ A decoded chunk cannot start at a UTF-8 continuation byte.
    assert((bytes[0] & 0xc0u) != 0x80u);
    p->expected += n;
    p->remaining -= n;
    ++p->chunks;
    return p->reject ? ESP_ERR_NO_MEM : ESP_OK;
}
static void check_txt_stream(size_t chapter, const html_text_t *flat, bool reject) {
    txt_stream_probe_t probe = {.expected = flat->utf8, .remaining = flat->len, .reject = reject};
    const re_doc_t *doc = book_active_doc();
    assert(re_doc_fragment_kind(doc) == RE_FRAGMENT_TEXT_UTF8);
    esp_err_t err = re_doc_stream_fragment(doc, chapter, compare_txt_chunk, &probe);
    if (reject) assert(err == ESP_ERR_NO_MEM && probe.chunks == 1);
    else assert(err == ESP_OK && probe.remaining == 0);
}
static void roundtrip(const char *s, size_t n) {
    size_t seen = 0;
    assert(book_open(path) == ESP_OK); assert(book_total_bytes() == n);
    for (size_t i = 0; i < book_chapter_count(); ++i) {
        assert(book_chapter_byte_offset(i) == seen);
        html_text_t out;
        assert(book_chapter_load_flow(i, &out) == ESP_OK);
        assert(out.len <= 96 * 1024); assert(memcmp(out.utf8, s + seen, out.len) == 0);
        assert(out.utf8[out.len] == 0);
        check_txt_stream(i, &out, false);
        seen += out.len;
        html_text_free(&out);
    }
    assert(seen == n); book_close();
}
static void session_roundtrip(const char *source) {
    reader_session_t session = {0}, other = {0};
    assert(reader_session_open(&session, "/tmp/missing.unknown") == ESP_ERR_NOT_SUPPORTED);
    assert(!reader_session_has_source(&session));
    assert(reader_session_open(&session, source) == ESP_OK);
    size_t chapters = book_chapter_count();
    assert(chapters && reader_session_has_source(&session));
    assert(reader_session_open(&other, source) == ESP_ERR_INVALID_STATE);
    assert(book_chapter_count() == chapters);
    for (size_t i = 0; i < chapters; ++i) {
        html_text_t next = {0};
        assert(book_chapter_load_flow(i, &next) == ESP_OK);
        char *text = next.utf8; size_t bytes = next.len;
        reader_session_adopt_chapter(&session, &next);
        assert(next.utf8 == NULL && next.images == NULL);
        assert(reader_session_content(&session)->utf8 == text);
        assert(reader_session_content(&session)->len == bytes);
    }
    const char *held = reader_session_content(&session)->utf8;
    html_text_t failed = {0};
    assert(book_chapter_load_flow(chapters, &failed) != ESP_OK);
    html_text_free(&failed);
    assert(reader_session_content(&session)->utf8 == held);
    reader_session_close(&other);
    assert(book_chapter_count() == chapters);
    reader_session_close(&session); reader_session_close(&session);
    assert(!reader_session_has_source(&session));
    assert(book_kind() == BOOK_KIND_TXT && book_chapter_count() == 0);
}
// 长标题、缩进和连续重复题头不能使整本书退回 Part。/ Long, indented and repeated headings must not force a whole-book Part fallback.
static void txt_heading_regressions(void) {
    const char *first = "第二十九篇 第三十五章 原始宇宙的末期";
    const char *last = "第二十九篇 第三十六章 超脱轮回（大结局）下";
    FILE *f = fopen(path, "wb"); assert(f);
    fprintf(f, "书前说明\r\n\t%s  \r\n", first);
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 20000; ++j) fputc('x', f);
        fprintf(f, "\r\n　　第%d章 中间章节\r\n　　第%d章 中间章节\r\n正文\r\n", i + 1, i + 1);
    }
    fprintf(f, "　%s\r\n正文", last); fclose(f);
    assert(book_open(path) == ESP_OK);
    assert(book_chapter_count() == 5);
    char title[256];
    assert(book_chapter_title(0, title, sizeof(title)) == ESP_OK && !strcmp(title, first));
    assert(book_chapter_title(4, title, sizeof(title)) == ESP_OK && !strcmp(title, last));
    assert(book_chapter_byte_offset(0) == 0);
    book_close();
    const char *s = "第1章 择徒\n　　第1章 择徒\n正文\n第2章 火虎牙\n　　第2章 火虎牙\n正文\n";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK && book_chapter_count() == 2); book_close();
    s = "第一章 单章\n正文\n";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK);
    assert(book_chapter_title(0, title, sizeof(title)) == ESP_OK && !strcmp(title, "第一章 单章"));
    book_close();
    s = "第1章 开始\n正文\n第1章 开始\n另一段正文\n第2章 结束";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK && book_chapter_count() == 3); book_close();
    s = "第一章 开始\n正文\n第一部分乃是修行之法。\n第九集团军，很强。\n第一章到！今天继续更新。\n第二章 结束\n正文";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK && book_chapter_count() == 2); book_close();
    s = "第一篇 一夜觉醒 第一集 深夜觉醒\n第一章 罗峰\n正文\n第二篇 战神罗峰 第一章 三个月的修炼\n　　第二篇战神罗峰第一章三个月的修炼\n　　第一章 三个月的修炼\n正文";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK && book_chapter_count() == 3); book_close();
    s = "  chapter 1 Start\rtext\r\tCHAPTER 2 End\rtext";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK && book_chapter_count() == 2); book_close();
    s = "第〇一章 开始\n正文\n第１２章结束\n正文\n第十三章 末尾";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK && book_chapter_count() == 3); book_close();
    s = "第1卷 第1章 开始\n第2卷 第1章 新卷\n正文";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    assert(book_open(path) == ESP_OK && book_chapter_count() == 2); book_close();
}
// 长书目录与续读分段分开验证。/ Check the long-book TOC independently of resume segments.
static void txt_long_toc_regressions(void) {
    FILE *f = fopen(path, "wb"); assert(f);
    const char *preface = "\xef\xbb\xbf书前说明\r\n";
    assert(fputs(preface, f) >= 0);
    size_t legacy[16] = {0}, parts = 1;
    size_t expected_part[2200], expected_text[2200];
    for (size_t i = 0; i < 2200; ++i) {
        size_t start = (size_t)ftell(f);
        expected_part[i] = parts - 1;
        expected_text[i] = start - (parts == 1 ? 3 : legacy[parts - 1]);
        for (size_t row = 0; row < 3; ++row) {
            if (row == 2) fprintf(f, "正文：飞流直下三千尺。\r\n");
            else if (i >= 2149) fprintf(f, "  %zu. 第%zu章 测试\r\n", i + 3, i + 1);
            else fprintf(f, "第%zu章 测试\r\n", i + 1);
            size_t end = (size_t)ftell(f);
            if (end - legacy[parts - 1] >= 48 * 1024 && !(i == 2199 && row == 2)) {
                assert(parts < sizeof(legacy) / sizeof(legacy[0]));
                legacy[parts++] = end;
            }
        }
    }
    assert(!fclose(f)); assert(book_open(path) == ESP_OK);
    assert(parts > 1 && book_chapter_count() == parts && book_navigation_count() == 2200);
    for (size_t i = 0; i < parts; ++i) assert(book_chapter_byte_offset(i) == legacy[i]);
    size_t selected;
    assert(book_navigation_txt_position(0, 0, &selected) && selected == SIZE_MAX);
    for (size_t i = 0; i < 2200; ++i) {
        char title[128], expected[128]; snprintf(expected, sizeof(expected), "第%zu章 测试", i + 1);
        assert(book_navigation_title(i, title, sizeof(title)) == ESP_OK && !strcmp(title, expected));
        size_t part = book_navigation_chapter(i), offset = book_navigation_source_offset(i);
        assert(part == expected_part[i] && offset == expected_text[i]);
        assert(book_navigation_txt_position(part, offset, &selected) && selected == i);
        if (offset && i) assert(book_navigation_txt_position(part, offset - 1, &selected) && selected == i - 1);
        if (i == 0 || i == 2149 || i == 2199) {
            html_text_t text = {0}; size_t target = SIZE_MAX;
            assert(book_chapter_load_flow_target(part, NULL, offset, &target, &text) == ESP_OK);
            const char *heading = strstr(text.utf8 + target, expected);
            const char *newline = strchr(text.utf8 + target, '\n');
            assert(target == offset && heading && newline && heading < newline);
            html_text_free(&text);
        }
    }
    book_close();

    // GBK 的目录目标必须使用转码后的字节数，不可直接沿用原文件偏移。
    // GBK targets must use converted byte counts, not offsets from the original file.
    const char *gbk = "\xd6\xd0\xce\xc4\r\n8.\xb5\xda" "1\xd5\xc2" "\r\n"
                      "\xd6\xd0\xce\xc4\r\n9.\xb5\xda" "2\xd5\xc2";
    write_bytes(gbk, strlen(gbk)); assert(book_open(path) == ESP_OK);
    assert(book_chapter_count() == 1 && book_navigation_count() == 2);
    html_text_t text = {0}; size_t target;
    assert(book_navigation_source_offset(1) == strlen("中文\r\n8.第1章\r\n中文\r\n"));
    assert(book_chapter_load_flow_target(0, NULL, book_navigation_source_offset(1), &target, &text) == ESP_OK);
    assert(!strcmp(text.utf8 + target, "9.第2章")); html_text_free(&text);
    assert(book_chapter_load_flow_target(0, NULL, target + 3, &target, &text) == ESP_ERR_INVALID_SIZE);
    book_close();

    const char *list = "列表\n1. 准备\n2. 开始\n3. 结束";
    write_bytes(list, strlen(list)); assert(book_open(path) == ESP_OK);
    char title[128];
    assert(book_navigation_count() == 1 && !book_navigation_txt_position(0, 0, &selected));
    assert(book_navigation_title(0, title, sizeof(title)) == ESP_OK && !strcmp(title, "Part 1"));
    book_close();
}
static void packed_pair_regressions(void) {
    unsigned legacy=0;
    uint64_t big5=UINT64_C(0xcbf29ce484222325);
    for (unsigned lead=0x81;lead<=0xfe;++lead) for (unsigned trail=0x40;trail<=0xfe;++trail) {
        if (trail!=0x7f) assert(gbk_codepoint(lead,trail)==s_gbk_table[legacy++]);
        if (trail>0x7e && trail<0xa1) continue;
        const unsigned char pair[]={lead,trail};
        book_txt_unit_t decoded;
        (void)book_txt_decode(BOOK_TXT_BIG5,pair,sizeof(pair),&decoded);
        big5=(big5^decoded.cp)*UINT64_C(0x100000001b3);
        big5=(big5^decoded.extra)*UINT64_C(0x100000001b3);
    }
    // 摘要来自固定 WHATWG 标量表（含四条双标量特例），不是紧凑表输出。
    // The digest comes from the pinned WHATWG scalar table plus four two-scalar cases, not the compact output.
    assert(legacy==23940 && big5==UINT64_C(0x56f7c337cd0c73ef));
    puts("PASS: all 23940 legacy GBK pairs and 19782 Big5 scalar pairs match");
}
int main(int argc, char **argv) {
    const unsigned char raw_utf8[]={0,0xf0,0x90,0x80,0x80,0xed,0xa0,0x80,'x'};
    char utf8_bytes[4];
    uint32_t cp=UINT32_MAX;
    assert(book_txt_utf8_one(raw_utf8,sizeof(raw_utf8),&cp)==1 && cp==0);
    assert(book_txt_utf8_encode(cp,utf8_bytes)==3 && !memcmp(utf8_bytes,"\xef\xbf\xbd",3));
    assert(book_txt_utf8_one(raw_utf8+1,3,&cp)==1 && cp==0xfffdu);
    assert(book_txt_utf8_one(raw_utf8+1,4,&cp)==4 && cp==0x10000u);
    for (size_t i=5;i<8;++i) assert(book_txt_utf8_one(raw_utf8+i,sizeof(raw_utf8)-i,&cp)==1 && cp==0xfffdu);
    assert(book_txt_utf8_one(raw_utf8+8,1,&cp)==1 && cp=='x');
    assert(book_txt_utf8_one(NULL,0,&cp)==0 && cp==0xfffdu);
    packed_pair_regressions();
    txt_heading_regressions();
    txt_long_toc_regressions();
    const char *s = "Chapter 1 Start\nhello\nChapter 2 End\nworld\n";
    write_bytes(s, strlen(s)); assert(book_open(path) == ESP_OK);
    assert(book_chapter_count() == 2); char title[256];
    assert(book_chapter_title(1, title, sizeof(title)) == ESP_OK);
    assert(strcmp(title, "Chapter 2 End") == 0); book_close(); roundtrip(s, strlen(s));
    s = "第一章 开始\n你好\n第二章 结束\n再见\n";
    write_bytes(s, strlen(s)); assert(book_open(path) == ESP_OK); assert(book_chapter_count() == 2); book_close();
    char *large = malloc(300000); assert(large);
    for (size_t i = 0; i < 100000; ++i) memcpy(large + i * 3, "中", 3);
    write_bytes(large, 300000); roundtrip(large, 300000); free(large);
    const char gbk[] = { (char)0xd6,(char)0xd0,(char)0xce,(char)0xc4,'\n' };
    write_bytes(gbk, sizeof(gbk)); assert(book_open(path) == ESP_OK);
    html_text_t out; assert(book_chapter_load_flow(0, &out) == ESP_OK);
    assert(strcmp(out.utf8, "中文\n") == 0); check_txt_stream(0, &out, false); html_text_free(&out); book_close();
    char tiny[5] = {0};
    assert(gbk_to_utf8(gbk, sizeof(gbk), tiny, 4) == 3); assert(strcmp(tiny, "中") == 0);
    assert(gbk_to_utf8("\x81", 1, tiny, sizeof(tiny)) == 3); assert(strcmp(tiny, "\xef\xbf\xbd") == 0);
    s = "\xef\xbb\xbf" "Chapter 1\r\nx\xff\nChapter 2\r\ny";
    write_bytes(s, strlen(s)); assert(book_open(path) == ESP_OK); assert(book_chapter_count() == 2);
    assert(book_chapter_load_flow(0, &out) == ESP_OK);
    assert(strcmp(out.utf8, "Chapter 1\r\nx\xef\xbf\xbd\n") == 0);
    check_txt_stream(0, &out, false); html_text_free(&out);
    assert(book_chapter_title(0, tiny, sizeof(tiny)) == ESP_ERR_INVALID_SIZE);
    assert(book_chapter_load_flow(99, &out) == ESP_ERR_INVALID_ARG); assert(!out.utf8 && !out.len); book_close();
    large = malloc(70000); assert(large); memset(large, 'a', 65535);
    memcpy(large + 65535, "中\n", 4); write_bytes(large, 65539); roundtrip(large, 65539);
    large[65535] = (char)0xd6; large[65536] = (char)0xd0; large[65537] = '\n';
    write_bytes(large, 65538); assert(book_open(path) == ESP_OK);
    assert(book_chapter_load_flow(0, &out) == ESP_OK); assert(out.len == 65539);
    assert(!memcmp(out.utf8 + 65535, "中\n", 4));
    check_txt_stream(0, &out, true); check_txt_stream(0, &out, false);
    html_text_free(&out); free(large); book_close();
    s = "preface\nChapter 1\nbody\nChapter 2\nend";
    write_bytes(s, strlen(s)); roundtrip(s, strlen(s));
    write_bytes("", 0); assert(book_open(path) == ESP_OK); assert(book_chapter_count() == 1); book_close();
    assert(book_open("/tmp/missing.epub") == ESP_ERR_NOT_FOUND);
    assert(book_open("/tmp/missing.unknown") == ESP_ERR_NOT_SUPPORTED);
    assert(book_chapter_count() == 0);
    for (int a = 1; a < argc; ++a) {
        // 不支持的旧清单失败后，下一本正常书仍可解析；循环覆盖句柄/书源恢复。
        // An unsupported old manifest must not poison the next real book or leak source state.
        assert(book_open("/sdcard/.cache/catalog.wread") == ESP_ERR_NOT_SUPPORTED);
        assert(book_open("/sdcard/.cache/catolog.weread") == ESP_ERR_NOT_SUPPORTED);
        assert(book_open(argv[a]) == ESP_OK); assert(book_chapter_count() > 0);
        bool epub = strstr(argv[a], ".epub") != NULL;
        assert(book_kind() == (epub ? BOOK_KIND_EPUB : BOOK_KIND_TXT));
        size_t sum = 0;
        for (size_t i = 0; i < book_chapter_count(); ++i) {
            html_text_t blocks = {0}; assert(book_chapter_load_flow(i, &blocks) == ESP_OK);
            assert(blocks.utf8[blocks.len] == 0);
            if (!epub) check_txt_stream(i, &blocks, false);
            sum += blocks.len;
            assert(epub ? blocks.slice_blocks != NULL && blocks.count > 0 : blocks.slice_blocks == NULL && blocks.count == 0);
            if (strstr(argv[a], "河边记事_图文.epub")) {
                assert(blocks.image_count == 60);
                size_t images = 0;
                for (size_t b = 0; b < blocks.count; ++b) if ((fixture_style(&blocks,b).art-1) >= 0) {
                    int image = (fixture_style(&blocks,b).art-1);
                    assert(image < (int)blocks.image_count);
                    unsigned width = 0, height = 0;
                    assert(book_chapter_image_dimensions(i, blocks.images[image], &width, &height) == ESP_OK);
                    assert(width == 384 && height == 128);
                    ++images;
                }
                assert(images == 60);
                uint8_t *data = NULL; size_t bytes = 0; bool png = false;
                assert(book_chapter_image(i, blocks.images[0], &data, &bytes, &png) == ESP_OK);
                assert(png && bytes > 32 && !memcmp(data, "\x89PNG\r\n\x1a\n", 8));
                free(data);
            }
            html_text_free(&blocks);
            assert(book_chapter_title(i, title, sizeof(title)) == ESP_OK);
            char cached[256] = {0};
            if (title[0]) {
                assert(book_chapter_title_cached(i, cached, sizeof(cached)) == ESP_OK && !strcmp(cached, title));
            }
        }
        printf("fixture %s: %zu chapters, %zu UTF-8 bytes\n", argv[a], book_chapter_count(), sum);
        book_close();
        assert(book_kind() == BOOK_KIND_TXT && book_chapter_count() == 0);
        session_roundtrip(argv[a]);
    }
    puts("book source host tests passed"); return 0;
}
