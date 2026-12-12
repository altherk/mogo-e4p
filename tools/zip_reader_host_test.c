/* SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 运行真实 ZIP 解析与边界校验，inflate 在主机适配到 zlib。
 * Run real ZIP parsing and boundary checks, adapting host inflate to zlib.
 * 冻结：只读取 ZIP 夹具，恢复缓存仅写入独立的临时测试文件。
 * Frozen: Read ZIP fixtures only; write recovery caches only to a separate temporary test file.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../main/reader_engine/re_zip_archive.h"

typedef struct {
    const char* path;
    bool called;
} cache_fixture_t;

static FILE* fixture_cache_open(void* ctx) {
    cache_fixture_t* fixture = ctx;
    assert(!fixture->called);
    fixture->called = true;
    return fopen(fixture->path, "rb");
}

typedef struct {
    FILE *expected;
    size_t bytes, calls;
    bool cancel;
} stream_test_t;

static esp_err_t collect(void *ctx, const uint8_t *data, size_t n) {
    stream_test_t *test = ctx;
    assert(data && n && n <= 32768);
    test->bytes += n;
    ++test->calls;
    if (test->expected) for (size_t j = 0; j < n; ++j) assert(fgetc(test->expected) == data[j]);
    return test->cancel ? ESP_ERR_NOT_SUPPORTED : ESP_OK;
}

int main(int argc, char** argv) {
    assert(argc >= 3);
    re_zip_archive_t* zip = NULL;
    const char* mode = argv[1];
    bool recovery = !strncmp(mode, "recover-", 8);
    bool normal_epub = !strncmp(mode, "epub-", 5);
    re_zip_epub_open_mode_t opened = RE_ZIP_EPUB_STRICT;
    re_zip_epub_open_mode_t expect = recovery ? RE_ZIP_EPUB_REBUILT : RE_ZIP_EPUB_STRICT;
    bool write_cache = false;
    bool expect_callback = false;
    cache_fixture_t cache = {0};
    if (recovery) mode += 8;
    if (normal_epub) mode += 5;
    bool compatibility = !strncmp(mode, "compat-", 7);
    if (compatibility) mode += 7;
    if (!strncmp(mode, "cache-", 6)) {
        assert(argc >= 5);
        cache.path = argv[--argc];
        mode += 6;
        if (!strncmp(mode, "write-", 6)) { expect = RE_ZIP_EPUB_REBUILT; write_cache = true; mode += 6; }
        else if (!strncmp(mode, "use-", 4)) { expect = RE_ZIP_EPUB_CACHED; expect_callback = true; mode += 4; }
        else if (!strncmp(mode, "miss-", 5)) { expect = RE_ZIP_EPUB_REBUILT; expect_callback = true; mode += 5; }
        else { assert(!strncmp(mode, "ignore-", 7)); mode += 7; }
    }
    esp_err_t err = recovery || normal_epub || cache.path ?
        re_zip_open_epub(argv[2], &zip, &opened, cache.path && !write_cache ? fixture_cache_open : NULL, &cache) :
        re_zip_open(argv[2], &zip);
    assert(cache.called == expect_callback);
    if (!strcmp(mode, "reject-open")) {
        assert(err != ESP_OK && zip == NULL && opened == RE_ZIP_EPUB_STRICT);
        return 0;
    }
    assert(err == ESP_OK && zip && opened == expect);
    if (write_cache) {
        FILE* file = fopen(cache.path, "wb");
        assert(file && re_zip_write_epub_recovery_cache(zip, file) && fclose(file) == 0);
    }
    assert(re_zip_find(zip, "not-present") == -1);
    assert(re_zip_find(NULL, "x") == -1);
    assert(re_zip_entry_size(zip, -1) == 0);
    if (!strcmp(mode, "empty")) { re_zip_close(zip); return 0; }
    assert(argc >= 4);
    int index = compatibility ? re_zip_find_compat(zip, argv[3]) : re_zip_find(zip, argv[3]);
    if (!strcmp(mode, "miss")) {
        assert(index < 0);
        re_zip_close(zip);
        return 0;
    }
    assert(index >= 0);
    size_t size = re_zip_entry_size(zip, index);
    if (!strncmp(mode, "stream-", 7)) {
        stream_test_t test = {.cancel = !strcmp(mode, "stream-cancel")};
        if (!strcmp(mode, "stream-read")) {
            assert(argc == 5);
            test.expected = fopen(argv[4], "rb");
            assert(test.expected);
        }
        err = re_zip_extract_stream(zip, index, collect, &test);
        if (test.expected) {
            assert(err == ESP_OK && test.bytes == size && fgetc(test.expected) == EOF);
            fclose(test.expected);
        } else if (test.cancel) {
            assert(err == ESP_ERR_NOT_SUPPORTED && test.calls == 1 && test.bytes < size);
        } else if (!strcmp(mode, "stream-crc")) {
            assert(err == ESP_ERR_INVALID_CRC && test.bytes == size);
        } else {
            assert(!strcmp(mode, "stream-reject") && err != ESP_OK);
        }
        re_zip_close(zip);
        return 0;
    }
    if (!strcmp(mode, "reject-prefix")) {
        unsigned char byte = 0xcc;
        assert(re_zip_extract_prefix(zip, index, &byte, 1) != ESP_OK && byte == 0xcc);
        re_zip_close(zip);
        return 0;
    }
    if (!strcmp(mode, "prefix")) {
        unsigned char bounded[257 + 16];
        memset(bounded, 0xcc, sizeof(bounded));
        const size_t written = size < 257 ? size : 257;
        assert(re_zip_extract_prefix(zip, index, bounded, 257) == ESP_OK);
        assert(argc == 5);
        FILE *expected = fopen(argv[4], "rb");
        assert(expected);
        for (size_t i = 0; i < written; ++i) assert(fgetc(expected) == bounded[i]);
        for (size_t i = written; i < sizeof(bounded); ++i) assert(bounded[i] == 0xcc);
        fclose(expected);
        re_zip_close(zip);
        return 0;
    }
    unsigned char* out = malloc(size ? size : 1);
    assert(out);
    if (size) assert(re_zip_extract(zip, index, out, size - 1) != ESP_OK);
    err = re_zip_extract(zip, index, out, size);
    if (!strcmp(mode, "reject-extract")) assert(err != ESP_OK);
    else {
        assert(err == ESP_OK && argc == 5);
        FILE* expected = fopen(argv[4], "rb");
        assert(expected);
        for (size_t i = 0; i < size; ++i) assert(fgetc(expected) == out[i]);
        assert(fgetc(expected) == EOF);
        fclose(expected);
        if (!size) assert(re_zip_extract(zip, index, NULL, 0) == ESP_OK);
    }
    free(out);
    re_zip_close(zip);
    re_zip_close(NULL);
}
