#!/usr/bin/env python3
"""中文：在临时目录验证真实 TXT 索引缓存的升级、命中与损坏恢复。
English: Verify actual TXT cache upgrades, hits and corruption recovery in a temporary directory.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r'''
#include "book_source_internal.h"
#include "book_index_cache.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// 仅统计 TXT 解析器的读取，不计测试比对与缓存头。/ Count parser reads, not fixture checks or cache headers.
static size_t bytes_read;
size_t txt_test_read(void *ptr, size_t size, size_t count, FILE *file) {
    size_t got = fread(ptr, size, count, file);
    bytes_read += size * got;
    return got;
}
static char cache_path[512];
int cache_test_mkdir(const char *path, mode_t mode) {
    (void)mode;
    assert(!strcmp(path, "/sdcard/.readpico") || !strcmp(path, "/sdcard/.readpico/index"));
    return 0;
}
// 仅将缓存位置改到临时目录；真实缓存头校验、读写与解析器参与测试。
// Relocate caches only; use the actual header checks, file operations and parser.
bool book_index_cache_prepare(const char *source, const char *tag, uint32_t version,
                              char *path, size_t cap, book_index_cache_header_t *header) {
    struct stat st; assert(!stat(source, &st)); assert(!strcmp(tag, "txt"));
    *header = (book_index_cache_header_t){.magic=1234, .version=version,
        .source_size=(uint32_t)st.st_size, .modified=st.st_mtime, .path_hash=42};
    int n = snprintf(path, cap, "%s", cache_path);
    return n > 0 && (size_t)n < cap;
}
static void close_book(book_txt_t *b) {
    fclose(b->file); free(b->entries); free(b->nav); *b = (book_txt_t){0};
}
static void open_book(book_txt_t *b, const char *source) {
    assert(book_txt_open(b, source) == ESP_OK && b->count == 2);
}

static void verify_encoded(const char *dir, const char *name, book_txt_encoding_t encoding, unsigned bom) {
    char source[512], expected[512];
    snprintf(source, sizeof(source), "%s/%s.txt", dir, name);
    snprintf(expected, sizeof(expected), "%s/%s.utf8", dir, name);
    unlink(cache_path);
    FILE *f = fopen(expected, "rb"); assert(f);
    char *want = malloc(256 * 1024); assert(want);
    size_t expected_n = fread(want, 1, 256 * 1024, f);
    assert(feof(f) && !fclose(f));
    for (unsigned open = 0; open < 2; ++open) {
        book_txt_t b = {0};
        bytes_read = 0;
        assert(book_txt_open(&b, source) == ESP_OK);
        if (!open) assert(bytes_read == b.total);
        assert(b.encoding == encoding && b.bom == bom);
        const char *titles[] = {"序言", "第一卷 星图", "第1章 夜航", "Chapter II Landing", "Part III: Crossing", "Volume 2: Return", "第３幕 大结局", "Epilogue: Home"};
        uint8_t levels[] = {0, 0, 1, 1, 1, 0, 1, 1};
        if (!strncmp(name, "utf-16-", 7)) {
            assert(b.nav_count == sizeof(levels));
            for (size_t i = 0; i < b.nav_count; ++i) {
                book_txt_nav_t *entry = &b.nav[i];
                assert(!strcmp(entry->title, titles[i]) && entry->level == levels[i]);
                char *part; size_t len;
                assert(book_txt_load(&b, entry->part, &part, &len) == ESP_OK);
                size_t n = strlen(entry->title);
                assert(entry->text_offset + n <= len && !memcmp(part + entry->text_offset, entry->title, n));
                free(part);
            }
        }
        if (!strcmp(name, "utf8-prose")) {
            // 三字节字符跨过硬分段；坏字节和 NUL 的替换量不能让后续目录偏移漂移。
            // A three-byte scalar crosses the hard split. Replacements must not shift later navigation offsets.
            assert(b.count == 2 && b.entries[1].offset == BOOK_CHAPTER_BYTES_MAX - 4 + 2);
            assert(b.nav_count == 2 && b.nav[0].part == 1 && b.nav[1].part == 1);
            assert(b.nav[0].text_offset == strlen("正�文�\r\n"));
            assert(b.nav[1].text_offset == strlen("正�文�\r\n序章 开始\r\n正文。\r"));
        }
        size_t start = 0;
        for (size_t part = 0; part < b.count; ++part) {
            char *text; size_t n;
            bytes_read = 0;
            assert(book_txt_load(&b, part, &text, &n) == ESP_OK);
            size_t end = part + 1 < b.count ? b.entries[part+1].offset : b.total;
            assert(bytes_read == end - (part ? b.entries[part].offset : b.bom));
            assert(start + n <= expected_n && !memcmp(want + start, text, n));
            start += n; free(text);
        }
        assert(start == expected_n); close_book(&b);
    }
    free(want);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char source[512]; snprintf(source, sizeof(source), "%s/source.txt", argv[1]);
    snprintf(cache_path, sizeof(cache_path), "%s/index.bin", argv[1]);
    FILE *f = fopen(source, "wb"); assert(f);
    fprintf(f, "第1章 ");
    for (unsigned i=0; i<60; ++i) fprintf(f, "中");
    fprintf(f, "\n正文\n　　第2章 结束\n正文"); assert(!fclose(f));
    char path[512]; book_index_cache_header_t header;
    assert(book_index_cache_prepare(source, "txt", 2, path, sizeof(path), &header));
    // 构造完整旧版 Part 缓存，升级必须重扫，不能继续返回旧标题。
    // A complete v2 Part cache must be rebuilt rather than returning old titles.
    f = fopen(path, "wb"); assert(f);
    assert(fwrite(&header, sizeof(header), 1, f) == 1);
    uint32_t payload[4] = {header.source_size, 0, 1, 0};
    assert(fwrite(payload, sizeof(payload), 1, f) == 1);
    book_entry_t old = {.title="Part 1"};
    assert(fwrite(&old, sizeof(old), 1, f) == 1); assert(!fclose(f));
    book_txt_t book = {0}; open_book(&book, source);
    assert(!strncmp(book.entries[0].title, "第1章 ", strlen("第1章 ")));
    assert(strlen(book.entries[0].title) == strlen("第1章 ") + 39 * 3);
    assert(!strcmp(book.entries[1].title, "第2章 结束")); close_book(&book);
    f = fopen(path, "r+b"); assert(f);
    assert(fread(&header, sizeof(header), 1, f) == 1 && header.version == 5);
    assert(!fseek(f, (long)sizeof(header) + 20, SEEK_SET));
    book_entry_t entry = {.title="cached heading"};
    assert(fwrite(&entry, sizeof(entry), 1, f) == 1); assert(!fclose(f));
    open_book(&book, source);
    assert(!strcmp(book.entries[0].title, "cached heading")); close_book(&book);
    f = fopen(path, "r+b"); assert(f);
    assert(!fseek(f, (long)sizeof(header) + 20 + sizeof(uint32_t), SEEK_SET));
    char invalid[sizeof(entry.title)]; memset(invalid, 'x', sizeof(invalid));
    assert(fwrite(invalid, sizeof(invalid), 1, f) == 1); assert(!fclose(f));
    open_book(&book, source);
    assert(!strncmp(book.entries[0].title, "第1章 ", strlen("第1章 "))); close_book(&book);
    f = fopen(path, "wb"); assert(f); assert(!fclose(f));
    open_book(&book, source); close_book(&book);
    f = fopen(source, "wb"); assert(f);
    assert(fputs("说明\n1.第1章 开始\n正文\n3.第2章 结束", f) >= 0 && !fclose(f));
    assert(book_txt_open(&book, source) == ESP_OK && book.count == 1 && book.nav_count == 2);
    assert(book.nav[0].text_offset == strlen("说明\n") && !strcmp(book.nav[1].title, "第2章 结束"));
    book_txt_nav_t last = book.nav[1]; close_book(&book);
    long nav2 = (long)(sizeof(header) + 20 + sizeof(book_entry_t) + sizeof(book_txt_nav_t));
    f = fopen(path, "r+b"); assert(f && !fseek(f, nav2, SEEK_SET));
    strcpy(last.title, "cached logical heading");
    assert(fwrite(&last, sizeof(last), 1, f) == 1 && !fclose(f));
    assert(book_txt_open(&book, source) == ESP_OK && book.nav_count == 2);
    assert(!strcmp(book.nav[1].title, last.title)); close_book(&book);
    f = fopen(path, "r+b"); assert(f && !fseek(f, nav2, SEEK_SET));
    last.text_offset = 0;
    assert(fwrite(&last, sizeof(last), 1, f) == 1 && !fclose(f));
    assert(book_txt_open(&book, source) == ESP_OK && book.nav_count == 2);
    assert(!strcmp(book.nav[1].title, "第2章 结束") && book.nav[1].text_offset > book.nav[0].text_offset);
    close_book(&book);
    // 升级 v4 后带标点的编号题头重建目录，不改分段，不把报更或普通段落当成章节。
    // Rebuild v4 for punctuated chapter titles, without moving segments or admitting update notices/prose.
    f = fopen(source, "wb"); assert(f);
    const char *novel = "说明\r\n第一章 罗哥，你好\r\n　　第一章 罗哥，你好\r\n正文\n第一章到～～\n"
                        "第二篇 春天 第七章 买不买？\n正文\n9.第8章 放人！\n第九集团军，很强。";
    assert(fputs(novel, f) >= 0 && !fclose(f));
    assert(book_txt_open(&book, source) == ESP_OK && book.count == 2 && book.nav_count == 3);
    assert(book.entries[1].offset == (size_t)(strstr(novel, "第二篇") - novel));
    assert(book.nav[0].text_offset == strlen("说明\r\n") && !strcmp(book.nav[0].title, "第一章 罗哥，你好"));
    assert(book.nav[1].part == 1 && book.nav[1].text_offset == 0 && !strcmp(book.nav[2].title, "第8章 放人！"));
    close_book(&book);
    f = fopen(path, "r+b"); assert(f && fread(&header, sizeof(header), 1, f) == 1);
    header.version = 4; rewind(f);
    assert(fwrite(&header, sizeof(header), 1, f) == 1 && !fseek(f, 20 + sizeof(uint32_t), SEEK_CUR));
    assert(fputs("stale", f) >= 0 && !fclose(f));
    assert(book_txt_open(&book, source) == ESP_OK && book.nav_count == 3 && !strcmp(book.entries[0].title, "第一章 罗哥，你好"));
    close_book(&book);
    verify_encoded(argv[1], "utf8-prose", BOOK_TXT_UTF8, 3);
    verify_encoded(argv[1], "utf-16-le-bom", BOOK_TXT_UTF16LE, 2);
    verify_encoded(argv[1], "utf-16-be-bom", BOOK_TXT_UTF16BE, 2);
    verify_encoded(argv[1], "utf-16-le-no-bom", BOOK_TXT_UTF16LE, 0);
    verify_encoded(argv[1], "utf-16-be-no-bom", BOOK_TXT_UTF16BE, 0);
    verify_encoded(argv[1], "odd-surrogates", BOOK_TXT_UTF16LE, 2);
    verify_encoded(argv[1], "empty-bom", BOOK_TXT_UTF16BE, 2);
    verify_encoded(argv[1], "gb18030", BOOK_TXT_GB18030, 0);
    verify_encoded(argv[1], "big5", BOOK_TXT_BIG5, 0);
    verify_encoded(argv[1], "big5-hkscs", BOOK_TXT_BIG5, 0);
    book_txt_unit_t unit;
    assert(book_txt_decode(BOOK_TXT_GB18030, (const unsigned char*)"\x81\x30\x81\x30", 4, &unit) == 4 && unit.cp == 0x80);
    assert(book_txt_decode(BOOK_TXT_GB18030, (const unsigned char*)"\x81\x35\xf4\x37", 4, &unit) == 4 && unit.cp == 0xe7c7);
    assert(book_txt_decode(BOOK_TXT_GB18030, (const unsigned char*)"\xfe\x39\xfe\x39", 4, &unit) == 4 && unit.cp == 0xfffd);
    assert(book_txt_decode(BOOK_TXT_GB18030, (const unsigned char*)"\x81\x30 A", 4, &unit) == 1 && unit.cp == 0xfffd);
    assert(book_txt_decode(BOOK_TXT_BIG5, (const unsigned char*)"\x81\x40", 2, &unit) == 1 && unit.cp == 0xfffd);
    assert(book_txt_decode(BOOK_TXT_BIG5, (const unsigned char*)"\x88\x62", 2, &unit) == 2 && unit.cp == 0xca && unit.extra == 0x304);
    puts("TXT cache: v2 rebuild, v5 logical TOC hit, UTF-8 truncation, UTF-16/GB18030/Big5 and precise nested navigation passed");
    return 0;
}
'''


def main():
    with tempfile.TemporaryDirectory(prefix="txt-cache-") as directory:
        folder = Path(directory)
        prefix = "序言\r\n前记\r\n第一卷 星图\r\n第1章 夜航\r\n"
        # Put a surrogate pair across a 64 KiB source boundary.
        bulk = "星" * (32767 - len(prefix)) + "𠀀"
        ending = ("\r\nChapter II Landing\r\n第二部分是普通句子。\r\nChapter IIII\r\nPart III: Crossing\r\nVolume 2: Return\r\n"
                  "第３幕 大结局\r\n正文\r\nEpilogue: Home\r\n最后。")
        text = prefix + bulk + ending
        for codec, bom in [("utf-16-le", b"\xff\xfe"), ("utf-16-be", b"\xfe\xff")]:
            for with_bom in [False, True]:
                base = folder / (codec + ("-bom" if with_bom else "-no-bom"))
                base.with_suffix(".txt").write_bytes((bom if with_bom else b"") + text.encode(codec))
                base.with_suffix(".utf8").write_bytes(text.encode())
        (folder / "odd-surrogates.txt").write_bytes(b"\xff\xfe\x00\xd8A\x00\x00\xdcB")
        (folder / "odd-surrogates.utf8").write_bytes("�A��".encode())
        (folder / "empty-bom.txt").write_bytes(b"\xfe\xff")
        (folder / "empty-bom.utf8").write_bytes(b"")
        # 探测块末端跨四字节标量，硬分段跨三字节标量。/ Split four bytes at the probe and three at the segment limit.
        data = "文".encode().ljust(65534, b"x") + "🙂".encode()
        data = data.ljust(96 * 1024 - 5 - 3, b"z") + "界正".encode() + b"\0" + "文".encode() + b"\xff"
        data += "\r\n序章 开始\r\n正文。\r尾声 结束".encode()
        (folder / "utf8-prose.txt").write_bytes(b"\xef\xbb\xbf" + data)
        (folder / "utf8-prose.utf8").write_bytes(data.decode("utf8", "replace").replace("\0", "�").encode())
        gb_intro = "第一卷 开始\r\n第一章 正文\r\n𠀀与🙂\r\n"
        encoding_fixtures = {
            "gb18030": ("gb18030", gb_intro + "中" * ((65535 - len(gb_intro.encode("gb18030"))) // 2) + "𠀀\r\n第二章 结束。"),
            "big5": ("big5", "第一卷 星圖\n第一章 開始\n我們在這裡看書，歡迎來到門前。\n第二章 回家。"),
            "big5-hkscs": ("big5hkscs", "第一卷 書中世界\r\n這是譯者的話。\r\n𧉧Ê̄ê̌\r\n第二章 關門。"),
        }
        for name, (codec, text) in encoding_fixtures.items():
            (folder / (name + ".txt")).write_bytes(text.encode(codec))
            (folder / (name + ".utf8")).write_bytes(text.encode())
        source = folder / "test.c"
        source.write_text(HARNESS)
        flags = ["cc", "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
                 "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                 "-Itools/book_epub_stubs", "-Itools/book_layout_stubs", "-Imain/book", "-Imain"]
        obj, binary = folder / "cache.o", folder / "test"
        subprocess.run(flags + ["-Dbook_index_cache_prepare=unused_cache_prepare",
                               "-Dmkdir=cache_test_mkdir", "-c",
                               "main/book/book_index_cache.c", "-o", str(obj)], cwd=ROOT, check=True)
        txt = folder / "txt.o"
        subprocess.run(flags + ["-Dfread=txt_test_read", "-c", "main/book/book_txt.c", "-o", str(txt)], cwd=ROOT, check=True)
        subprocess.run(flags + [str(source), str(txt), "main/book/book_txt_codec.c","main/reader_engine/re_utf8_scalar.c",
                               "main/book/gbk.c",
                               str(obj), "-o", str(binary)], cwd=ROOT, check=True)
        subprocess.run([str(binary), str(folder)], cwd=ROOT, check=True)


if __name__ == "__main__":
    main()
