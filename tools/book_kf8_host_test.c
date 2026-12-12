/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：包含 KF8 后端以核对原始记录、索引与缓存，不向固件暴露测试接口。
 * English: Include the KF8 backend for raw-record, index and cache checks without exposing firmware test APIs.
 */
#include "../main/book/book_kf8.c"
#include "../main/reader_engine/re_html.h"
#include <assert.h>
#include "reader_flow_fixture.h"
#include <unistd.h>
#include <sys/stat.h>

static int cache_mkdir(const char *path, mode_t mode) {
    if (!strcmp(path, "/sdcard/.readpico") || !strcmp(path, "/sdcard/.readpico/index")) return 0;
    return mkdir(path, mode);
}
#define mkdir cache_mkdir
#include "../main/book/book_index_cache.c"
#undef mkdir

static void huff_codec_test(void) {
    /* 中文：构造含 <=8 位定长码、>8 位变长码及递归词条的 HUFF/CDIC 自有夹具。
     * English: Build a minimal HUFF/CDIC fixture with <=8-bit, >8-bit and recursive entries. */
    /* Phrase 0: literal "AB" (code 11, len 2 -> top bits 11xxxxxx, raw_max=3)
     * Phrase 1: literal "CD" (code 10, len 2 -> top bits 10xxxxxx, r = 3 - 2 = 1)
     * Phrase 2: recursive -> encodes Phrase 0 + Phrase 1 (bits 1110_0000 = 0xe0? Wait: exact bits = 11 10 -> 4 bits!
     *           Note CDIC recursive entries decode full bytes, so pick 4x 2-bit codes = 8 bits = 1 byte: 11 10 11 10 = 0xee -> "ABCDABCD"!)
     *           Wait: let's make Phrase 2 have 9-bit code 000000001 (raw_min=1, raw_max=1 -> r = 1 - 1 + ? -> actually in canonical HUFF,
     *           maxcode[L] is chosen so maxcode[L] - code = phrase_index!
     *           So for len=9: code=0b0_0000_0001 (1) maps to phrase 2 => raw_max[9] = 1 + 2 = 3, raw_min[9] = 1!
     *           Let's verify: (3 - 1) = 2! And code=0b0_0000_0000 (0) maps to phrase 3 => (3 - 0) = 3!
     *           For len=2: code=3 (11) -> phrase 0 => raw_max=3 (3-3=0); code=2 (10) -> phrase 1 => raw_max=3 (3-2=1)!
     */
    uint8_t huff[24 + 1024 + 256];
    memset(huff, 0, sizeof(huff));
    memcpy(huff, "HUFF", 4);
    huff[7] = 24;
    huff[11] = 24;
    huff[14] = (24 + 1024) >> 8; huff[15] = (24 + 1024) & 0xff;
    /* table1:
     * 0xc0..0xff (top bits 11): codelen=2, term=0x80, raw_max=3
     * 0x80..0xbf (top bits 10): codelen=2, term=0x80, raw_max=3
     * 0x00..0x7f: codelen=9, term=0, raw_max=0 (falls through to table2) */
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t v;
        if (i >= 0x80u) v = (3u << 8) | 0x80u | 2u;
        else v = 9u;
        uint8_t *p = huff + 24 + i * 4;
        p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
    }
    /* table2: len=9 (index 8): raw_min=0, raw_max=3 (maps 9-bit 0->3, 1->2) */
    {
        uint8_t *p = huff + 24 + 1024 + 8 * 8;
        p[3] = 0; /* raw_min = 0 */
        p[7] = 3; /* raw_max = 3 */
    }
    /* Build CDIC with 4 phrases (bits=4):
     * 0: literal "AB"
     * 1: literal "CD"
     * 2: recursive byte 0xee (bits 11 10 11 10 -> "ABCDABCD")
     * 3: literal "!" */
    uint8_t cdic[64];
    memset(cdic, 0, sizeof(cdic));
    memcpy(cdic, "CDIC", 4);
    cdic[7] = 16; /* hdr_len = 16 */
    cdic[11] = 4; /* phrases = 4 */
    cdic[15] = 4; /* bits = 4 */
    /* Offsets at cdic+16 (relative to cdic+16): table takes 8 bytes (offs 0..7) */
    const uint16_t offs[4] = {8, 12, 16, 19};
    for (int i = 0; i < 4; ++i) {
        cdic[16 + i * 2] = (uint8_t)(offs[i] >> 8);
        cdic[16 + i * 2 + 1] = (uint8_t)(offs[i] & 0xff);
    }
    /* Phrase 0 at 16+8=24: 0x8002 "AB" */
    cdic[24] = 0x80; cdic[25] = 2; cdic[26] = 'A'; cdic[27] = 'B';
    /* Phrase 1 at 16+12=28: 0x8002 "CD" */
    cdic[28] = 0x80; cdic[29] = 2; cdic[30] = 'C'; cdic[31] = 'D';
    /* Phrase 2 at 16+16=32: 0x0001 0xee (recursive!) */
    cdic[32] = 0x00; cdic[33] = 1; cdic[34] = 0xee;
    /* Phrase 3 at 16+19=35: 0x8001 "!" */
    cdic[35] = 0x80; cdic[36] = 1; cdic[37] = '!';

    mobi_codec_slice_t slice = {cdic, 38};
    size_t needed = mobi_codec_huff_needed(&slice, 1);
    assert(needed > 0);
    void *ws = malloc(needed);
    assert(ws);
    mobi_huff_ctx_t *ctx = mobi_codec_huff_init(ws, needed, huff, sizeof(huff), &slice, 1);
    assert(ctx);

    /* Input bitstream:
     * code(2)=000000001 (9 bits) + code(3)=000000000 (9 bits) + code(0)=11 (2 bits) + pad 0000 (4 bits)
     * 9+9+2 = 20 bits -> 3 bytes: 00000000 10000000 00110000 = 0x00, 0x80, 0x30
     * Wait: trailing 4 bits (0000) would start a 9-bit code, bit_pos + 9 > 24 -> stops cleanly!
     * Expected output: "ABCDABCD" + "!" + "AB" = "ABCDABCD!AB" (11 bytes) */
    const uint8_t in_bits[] = {0x00, 0x80, 0x30};
    uint8_t out[32];
    size_t out_len = sizeof(out);
    assert(mobi_codec_huff_decode(ctx, out, &out_len, in_bits, sizeof(in_bits)));
    assert(out_len == 11 && !memcmp(out, "ABCDABCD!AB", 11));

    /* Output cap rejection */
    out_len = 5;
    assert(!mobi_codec_huff_decode(ctx, out, &out_len, in_bits, sizeof(in_bits)));
    free(ws);

    /* Recursion cycle bomb: phrase 0 recursively invokes phrase 0 (0xc0 = 11 000000) */
    cdic[24] = 0x00; cdic[25] = 1; cdic[26] = 0xc0;
    ws = malloc(needed);
    assert(ws);
    ctx = mobi_codec_huff_init(ws, needed, huff, sizeof(huff), &slice, 1);
    assert(ctx);
    const uint8_t bomb[] = {0xc0};
    out_len = sizeof(out);
    assert(!mobi_codec_huff_decode(ctx, out, &out_len, bomb, sizeof(bomb)));
    free(ws);
    puts("PASS: clean-room HUFF/CDIC <=8-bit, >8-bit, recursive expansion, cap and cycle bomb guard");
}

static void base32_and_css_test(void) {
    uint32_t v = 0;
    assert(book_kf8_parse_base32("001L", 4, &v) && v == 53u);
    assert(book_kf8_parse_base32("00000005QK", 10, &v) && v == 5u * 1024u + 26u * 32u + 20u);
    assert(!book_kf8_parse_base32("", 0, &v));
    assert(!book_kf8_parse_base32("00W0", 4, &v)); /* W is outside base32 0-9A-V */

    const char *css = "/* url(kindle:embed:0001) */ body { background-image: url(kindle:embed:0002?mime=image/png); } "
                      "@font-face { src: url(res:///opt/font.ttf); }";
    char *rewritten = NULL;
    size_t rlen = 0;
    assert(book_kf8_rewrite_css(css, strlen(css), 100u, 110u, UINT32_MAX, &rewritten, &rlen) == ESP_OK);
    assert(rewritten && strstr(rewritten, "url('kf8-101')") != NULL);
    assert(strstr(rewritten, "url(res:///opt/font.ttf)") != NULL);
    assert(strstr(rewritten, "/* url(kindle:embed:0001) */") != NULL);
    free(rewritten);
    puts("PASS: KF8 base32 decoding and comment-safe CSS url() rewriting");
}

static size_t native_test_count(const void *ctx) { return book_kf8_chapter_count(ctx); }
static re_fragment_kind_t native_test_kind(const void *ctx) { return book_kf8_fragment_kind(ctx); }
static esp_err_t native_test_stream(void *ctx,size_t i,re_doc_sink_fn sink,void *arg) {
    return book_kf8_stream(ctx,i,sink,arg);
}
static void long_fragment_anchors(book_kf8_t *book) {
    assert(book->chapter_count==1 && book->chapters[0].assembled_len>BOOK_KF8_FLAT_CHAPTER_LIMIT);
    html_text_t legacy={0};
    assert(book_kf8_load_target(book,0,NULL,SIZE_MAX,NULL,&legacy)==ESP_ERR_INVALID_SIZE && !legacy.utf8);
    static const re_doc_ops_t ops={.count=native_test_count,.kind=native_test_kind,.stream=native_test_stream};
    re_doc_t doc={.state=book,.ops=&ops,.format=RE_DOC_KF8};
    re_arena_t arena={0};
    re_html_slice_t slice={0};
    uint32_t node=0;
    assert(re_html_find_slice(&doc,0,"start",0,&arena,&slice,&node)==ESP_OK && !slice.index);
    assert(re_dom_find_id(slice.dom,"start",5)==node);
    re_arena_reset(&arena);
    assert(re_html_find_slice(&doc,0,"late",0,&arena,&slice,&node)==ESP_OK && slice.index>0);
    assert(slice.source_end==book->chapters[0].assembled_len && re_dom_source(slice.dom,node)>BOOK_KF8_FLAT_CHAPTER_LIMIT);
    assert(re_dom_find_id(slice.dom,"late",4)==node);
    re_arena_reset(&arena);
}

static void cache_test(book_kf8_t *cold) {
    char path[KF8_PATH_CAP];
    assert(snprintf(path, sizeof(path), "%s.index", cold->path) < (int)sizeof(path));
    book_index_cache_header_t key = {
        .magic = 12345, .version = KF8_CACHE_VERSION,
        .source_size = cold->size, .modified = 1, .path_hash = 42,
    };
    for (unsigned corruption = 0; corruption < 4; ++corruption) {
        cache_write(cold, path, &key);
        if (corruption == 1 || corruption == 2) {
            FILE *file = fopen(path, "r+b");
            assert(file);
            if (corruption == 1) {
                assert(!fseek(file, -1, SEEK_END));
                int c = fgetc(file);
                assert(c != EOF);
                assert(!fseek(file, -1, SEEK_END) && fputc(c ^ 1, file) != EOF);
            } else {
                assert(!ftruncate(fileno(file), (off_t)(sizeof(key) + sizeof(kf8_cache_t) + 1)));
            }
            assert(!fclose(file));
        }
        book_kf8_t *hot = NULL;
        assert(headers(cold->path, &hot) == ESP_OK);
        if (corruption == 3) ++hot->fingerprint;
        assert(cache_read(hot, path, &key) == (corruption == 0));
        if (corruption) assert(build_index(hot) == ESP_OK);
        assert(cold->chapter_count == hot->chapter_count &&
               cold->nav_count == hot->nav_count &&
               cold->total_bytes == hot->total_bytes &&
               index_checksum(cold) == index_checksum(hot));
        for (size_t i = 0; i < cold->nav_count; ++i) {
            assert(book_kf8_navigation_level(cold, i) == book_kf8_navigation_level(hot, i));
            assert(book_kf8_navigation_chapter(cold, i) == book_kf8_navigation_chapter(hot, i));
            assert(book_kf8_navigation_source_offset(cold, i) == book_kf8_navigation_source_offset(hot, i));
            char ta[KF8_TITLE_CAP], tb[KF8_TITLE_CAP];
            assert(book_kf8_navigation_title(cold, i, ta, sizeof(ta)) == ESP_OK);
            assert(book_kf8_navigation_title(hot, i, tb, sizeof(tb)) == ESP_OK);
            assert(!strcmp(ta, tb));
        }
        size_t check_n = cold->chapter_count < 6 ? cold->chapter_count : 6;
        for (size_t i = 0; i < check_n; ++i) {
            if (cold->chapters[i].assembled_len>BOOK_KF8_FLAT_CHAPTER_LIMIT) {
                long_fragment_anchors(hot);
                continue;
            }
            html_text_t a = {0}, b = {0};
            size_t x = 0, y = 0;
            assert(book_kf8_load_target(cold, i, NULL, 0, &x, &a) == ESP_OK);
            assert(book_kf8_load_target(hot, i, NULL, 0, &y, &b) == ESP_OK);
            assert(x == y && a.len == b.len && !memcmp(a.utf8, b.utf8, a.len));
            html_text_free(&a);
            html_text_free(&b);
        }
        book_kf8_close(hot);
    }
    assert(!remove(path));
    cache_write(cold, "/nonexistent/azw3-index", &key);
    puts("PASS: AZW3 cold/hot cache positions and content match; corrupt, truncated, stale and unavailable cache recover");
}


int main(int argc, char **argv) {
    assert(argc >= 2);
    if (!strcmp(argv[1], "codec")) {
        huff_codec_test();
        base32_and_css_test();
        return 0;
    }
    assert(argc == 3);
    book_kf8_t *b = NULL;
    esp_err_t err = book_kf8_open(argv[2], &b);
    if (!strcmp(argv[1], "unsupported")) {
        assert(err == ESP_ERR_NOT_SUPPORTED && !b);
        return 0;
    }
    if (!strcmp(argv[1], "invalid")) {
        assert(err != ESP_OK && !b);
        return 0;
    }
    if (err != ESP_OK) fprintf(stderr, "KF8 open error 0x%x for %s\n", (unsigned)err, argv[2]);
    assert(err == ESP_OK && b);

    if (!strcmp(argv[1], "html-toc")) {
        const char *labels[] = {"Preface", "Volume A", "Chapter 1", "Chapter 3"};
        const uint8_t levels[] = {0, 0, 1, 2};
        assert(book_kf8_navigation_count(b) == sizeof(levels));
        for (size_t i = 0; i < sizeof(levels); ++i) {
            char title[64];
            size_t ch = book_kf8_navigation_chapter(b, i), off = book_kf8_navigation_source_offset(b, i);
            assert(book_kf8_navigation_level(b, i) == levels[i]);
            assert(book_kf8_navigation_title(b, i, title, sizeof(title)) == ESP_OK && !strcmp(title, labels[i]));
            if (i == 1) { assert(ch == SIZE_MAX && off == SIZE_MAX); continue; }
            html_text_t text = {0}; size_t target;
            assert(book_kf8_load_target(b, ch, NULL, off, &target, &text) == ESP_OK);
            assert(target < text.len && !strncmp(text.utf8 + target, title, strlen(title)));
            html_text_free(&text);
        }
        cache_test(b);
        puts("PASS: KF8 author HTML TOC with local anchor, cross-fragment links and pure group");
    } else if (!strcmp(argv[1], "tree")) {
        const char *titles[] = {"Book A", "Chapter 1", "Nested", "Chapter 2", "Book B", "Chapter 3"};
        const uint8_t levels[] = {0, 1, 2, 1, 0, 1};
        assert(book_kf8_navigation_count(b) == sizeof(levels));
        for (size_t i = 0; i < sizeof(levels); ++i) {
            char title[64];
            assert(book_kf8_navigation_level(b, i) == levels[i]);
            assert(book_kf8_navigation_title(b, i, title, sizeof(title)) == ESP_OK && !strcmp(title, titles[i]));
            assert((book_kf8_navigation_chapter(b, i) == SIZE_MAX) == (i == 0));
            assert((book_kf8_navigation_source_offset(b, i) == SIZE_MAX) == (i == 0));
        }
        cache_test(b);
    } else if (!strcmp(argv[1], "fixture")) {
        char title[256], author[160];
        assert(book_kf8_metadata(argv[2], title, sizeof(title), author, sizeof(author)) == ESP_OK);
        assert(!strcmp(title, "Original KF8 Title") && !strcmp(author, "First Author"));

        /* Verify BFS->DFS pre-order TOC: Book A -> Ch 1 -> Ch 2 -> Book B -> Ch 3 */
        const char *expected_nav[] = {"Book A", "Chapter 1", "Chapter 2", "Book B", "Chapter 3"};
        assert(book_kf8_navigation_count(b) == 5);
        for (size_t i = 0; i < 5; ++i) {
            char ntitle[128];
            assert(book_kf8_navigation_title(b, i, ntitle, sizeof(ntitle)) == ESP_OK);
            assert(!strcmp(ntitle, expected_nav[i]));
            assert(book_kf8_navigation_level(b, i) == (i == 0 || i == 3 ? 0 : 1));
            size_t ch = book_kf8_navigation_chapter(b, i);
            size_t off = book_kf8_navigation_source_offset(b, i);
            assert(ch < b->chapter_count && off != SIZE_MAX);
            html_text_t t = {0};
            size_t toff = SIZE_MAX;
            assert(book_kf8_load_target(b, ch, NULL, off, &toff, &t) == ESP_OK);
            assert(toff <= t.len);
            html_text_free(&t);
        }

        /* Chapter 0: SVG flow cover page -> kindle:embed:0001 (PNG 17x23) */
        {
            html_text_t t = {0};
            assert(book_kf8_load_target(b, 0, NULL, SIZE_MAX, NULL, &t) == ESP_OK);
            assert(t.image_count == 1);
            uint8_t *data = NULL; size_t sz = 0; bool png = false; unsigned w = 0, h = 0;
            assert(book_kf8_image(b, 0, t.images[0], &data, &sz, &png) == ESP_OK && png && sz);
            free(data);
            assert(book_kf8_image_dimensions(b, 0, t.images[0], &w, &h) == ESP_OK && w == 17 && h == 23);
            html_text_free(&t);
        }

        /* Chapter 1: CSS alignment + body background + same-chapter footnote + cross-chapter link + WebP + GIF + late JPEG */
        {
            html_text_t t = {0};
            assert(book_kf8_load_target(b, 1, NULL, SIZE_MAX, NULL, &t) == ESP_OK);
            assert(!strstr(t.utf8, "MOBI6 MUST NOT APPEAR"));
            assert(strstr(t.utf8, "Caf\xc3\xa9 \xe2\x82\xac & words") != NULL);
            /* CSS .centered applied */
            bool saw_centered = false;
            for (size_t j = 0; j < t.count; ++j) {
                if (fixture_style(&t,j).align == 1) saw_centered = true;
            }
            assert(saw_centered);
            assert(b->css_cache != NULL && b->css_cache_len > 0);
            /* Same-chapter footnote [1] -> #kf8-... + cross-chapter [2] (kf8-pos:) and [3] (part0002.html#part-note) */
            bool saw_note = false, saw_cross_pos = false, saw_cross_part = false;
            const char *css_before_notes = b->css_cache;
            for (size_t k = 0; k < t.link_count; ++k) {
                const char *href = t.strings + t.links[k].href;
                size_t hlen = t.links[k].href_len;
                const char *ltxt = t.utf8 + t.links[k].offset;
                size_t llen = t.links[k].len;
                while (llen && (unsigned char)*ltxt <= ' ') { ++ltxt; --llen; }
                if (hlen > 1 && href[0] == '#') {
                    char id[64];
                    assert(hlen < sizeof(id));
                    memcpy(id, href + 1, hlen - 1);
                    id[hlen - 1] = 0;
                    size_t target = 0;
                    html_text_t again = {0};
                    assert(book_kf8_load_target(b, 1, id, SIZE_MAX, &target, &again) == ESP_OK);
                    assert(strstr(again.utf8 + target, "A readable KF8 footnote.") != NULL);
                    html_text_free(&again);
                    saw_note = true;
                } else if (llen == 3 && !memcmp(ltxt, "[2]", 3)) {
                    char uri[HTML_LINK_HREF_MAX+1];
                    size_t part;
                    uint32_t raw;
                    assert(hlen>8 && hlen<sizeof(uri) && !memcmp(href,"kf8-pos:",8));
                    memcpy(uri,href,hlen); uri[hlen]=0;
                    assert(book_kf8_link_target(b,uri,&part,&raw) && part==2);
                    saw_cross_pos = true;
                } else if (llen == 3 && !memcmp(ltxt, "[3]", 3)) {
                    const char target[]="part0002.html#part-note";
                    assert(hlen==sizeof(target)-1u && !memcmp(href,target,hlen));
                    saw_cross_part = true;
                }
                /* Cross-chapter link must never leak raw kindle: URIs */
                assert(hlen < 7 || memcmp(href, "kindle:", 7) != 0);
            }
            assert(saw_note && saw_cross_pos && saw_cross_part);
            assert(b->css_cache == css_before_notes);
            size_t part;
            uint32_t raw;
            assert(!book_kf8_compat_part("../part0002.html",&part));
            assert(!book_kf8_link_target(b,"kf8-pos:999:0",&part,&raw));
            assert(!book_kf8_link_target(b,"kf8-pos:1:4294967295",&part,&raw));
            /* Verify WebP, late JPEG, and graceful GIF rejection */
            bool saw_webp = false, saw_late = false, saw_gif = false;
            for (size_t k = 0; k < t.image_count; ++k) {
                unsigned w = 0, h = 0;
                uint8_t *data = NULL; size_t sz = 0; bool png = false;
                esp_err_t ierr = book_kf8_image(b, 1, t.images[k], &data, &sz, &png);
                if (ierr == ESP_ERR_NOT_SUPPORTED) {
                    saw_gif = true;
                    assert(book_kf8_image_dimensions(b, 1, t.images[k], &w, &h) == ESP_ERR_NOT_SUPPORTED);
                } else {
                    assert(ierr == ESP_OK && data && sz);
                    esp_err_t derr = book_kf8_image_dimensions(b, 1, t.images[k], &w, &h);
                    assert(derr == ESP_OK);
                    if (w == 13 && h == 19 && !png) saw_webp = true;
                    if (w == 64 && h == 32 && !png) saw_late = true;
                    free(data);
                }
            }
            assert(saw_webp && saw_late && saw_gif);
            html_text_free(&t);
        }

        /* Chapter 2 reuses cross-chapter CSS cache without reallocating */
        {
            const char *prev_css = b->css_cache;
            html_text_t t = {0};
            assert(book_kf8_load_target(b, 2, NULL, SIZE_MAX, NULL, &t) == ESP_OK);
            assert(b->css_cache == prev_css);
            html_text_free(&t);
        }

        /* Cover bounded checks */
        {
            uint8_t *data = NULL; size_t sz = 0; bool png = false;
            assert(book_kf8_cover_bounded(argv[2], &data, &sz, &png, 1) == ESP_ERR_NO_MEM && !data);
            assert(book_kf8_cover_bounded(argv[2], &data, &sz, &png, 4 * 1024 * 1024) == ESP_OK && data && sz);
            unsigned w = 0, h = 0;
            assert(book_image_dimensions(data, sz, png, &w, &h) && w == 53 && h == 71);
            free(data);
        }
        cache_test(b);
    } else if (!strcmp(argv[1], "long-fragment")) {
        long_fragment_anchors(b);
        cache_test(b);
        puts("PASS: real >1 MiB unsplittable KF8 skeleton streams into exact DOM slices without a flat buffer");
    } else if (!strcmp(argv[1], "oversize") || !strcmp(argv[1], "fallback")) {
        assert(b->chapter_count > 1);
        size_t total_paras = 0;
        for (size_t i = 0; i < b->chapter_count; ++i) {
            html_text_t t = {0};
            assert(book_kf8_load_target(b, i, NULL, SIZE_MAX, NULL, &t) == ESP_OK);
            assert(book_mobi_utf8(t.utf8, t.len));
            for (const char *p = t.utf8; (p = strstr(p, "Readable paragraph")); ++p) ++total_paras;
            html_text_free(&t);
        }
        assert(total_paras >= 1000);
        cache_test(b);
    } else if (!strcmp(argv[1], "sample")) {
        char title[256], author[160];
        assert(book_kf8_metadata(argv[2], title, sizeof(title), author, sizeof(author)) == ESP_OK);
        assert(!strcmp(title, "百年孤独 Anthology"));
        assert(!strcmp(author, "[哥伦比亚] 加西亚·马尔克斯"));
        assert(book_kf8_chapter_count(b) == 312);
        assert(book_kf8_navigation_count(b) == 197);

        /* Verify DFS pre-order TOC: Book 0 followed immediately by Book 0's children */
        char nav0[128], nav1[128], nav5[128];
        assert(book_kf8_navigation_title(b, 0, nav0, sizeof(nav0)) == ESP_OK);
        assert(book_kf8_navigation_title(b, 1, nav1, sizeof(nav1)) == ESP_OK);
        assert(book_kf8_navigation_title(b, 5, nav5, sizeof(nav5)) == ESP_OK);
        assert(strstr(nav0, "百年孤独") != NULL);
        assert(!strcmp(nav1, "书名页"));
        assert(!strcmp(nav5, "第一章"));

        /* Cover JPEG 221,896 bytes */
        uint8_t *cdata = NULL; size_t csz = 0; bool cpng = false; unsigned cw = 0, ch_h = 0;
        assert(book_kf8_cover_bounded(argv[2], &cdata, &csz, &cpng, 4 * 1024 * 1024) == ESP_OK);
        assert(!cpng && csz == 221896 && book_image_dimensions(cdata, csz, cpng, &cw, &ch_h) && cw > 0 && ch_h > 0);
        free(cdata);

        /* Load ALL 312 chapters under ASan/UBSan and validate images, SVG flows and footnotes */
        size_t ok_images = 0, gif_skips = 0, resolved_notes = 0;
        for (size_t i = 0; i < book_kf8_chapter_count(b); ++i) {
            html_text_t t = {0};
            assert(book_kf8_load_target(b, i, NULL, SIZE_MAX, NULL, &t) == ESP_OK);
            assert(book_mobi_utf8(t.utf8, t.len));
            if (i == 0) assert(t.image_count == 1); /* SVG Flow 9 cover -> JPEG */
            for (size_t k = 0; k < t.image_count; ++k) {
                unsigned w = 0, h = 0;
                uint8_t *data = NULL; size_t sz = 0; bool png = false;
                esp_err_t ierr = book_kf8_image(b, i, t.images[k], &data, &sz, &png);
                if (ierr == ESP_ERR_NOT_SUPPORTED) {
                    ++gif_skips;
                } else {
                    assert(ierr == ESP_OK && data && sz);
                    assert(book_kf8_image_dimensions(b, i, t.images[k], &w, &h) == ESP_OK && w > 0 && h > 0);
                    free(data);
                    ++ok_images;
                }
            }
            if (i == 4 || i == 5) {
                for (size_t k = 0; k < t.link_count; ++k) {
                    const char *href = t.strings + t.links[k].href;
                    if (t.links[k].href_len > 1 && href[0] == '#') {
                        char id[64];
                        memcpy(id, href + 1, t.links[k].href_len - 1);
                        id[t.links[k].href_len - 1] = 0;
                        bool found_anchor = false;
                        for (size_t a = 0; a < t.anchor_count; ++a) {
                            if (t.anchors[a].id_len == strlen(id) &&
                                !memcmp(t.strings + t.anchors[a].id, id, strlen(id))) {
                                found_anchor = true;
                                break;
                            }
                        }
                        assert(found_anchor);
                        ++resolved_notes;
                    }
                }
            }
            html_text_free(&t);
        }
        assert(ok_images >= 90 && gif_skips == 2 && resolved_notes >= 10);

        /* Verify all 197 NCX navigation targets map inside valid chapters */
        for (size_t i = 0; i < book_kf8_navigation_count(b); ++i) {
            size_t ch = book_kf8_navigation_chapter(b, i);
            size_t off = book_kf8_navigation_source_offset(b, i);
            assert(ch < b->chapter_count && off < b->chapters[ch].assembled_len);
        }
        cache_test(b);
        printf("PASS: sample 百年孤独 Anthology.azw3: 312 chapters, 197 DFS TOCs, %zu images (%zu GIF skipped), %zu footnotes\n",
               ok_images, gif_skips, resolved_notes);
    }
    book_kf8_close(b);
    return 0;
}
