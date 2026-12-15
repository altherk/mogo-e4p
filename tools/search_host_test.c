/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 离线书名匹配边界与性能测试。/ Offline filename boundary and performance tests.
 */
#include "book_search.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static void match(const char* name, const char* q) { assert(book_search_match(name, q)); }
static void miss(const char* name, const char* q) { assert(!book_search_match(name, q)); }
int main(void) {
    match("三体.txt", "st"); match("三体.TXT", "san ti"); match("三体.txt", "SANTI");
    match("三体.txt", "体"); match("三体.txt", ""); match("三体.epub", "   ");
    miss("三体.txt", "txt"); miss("三体.EPUB", "epub"); miss("三体.mobi", "mobi"); miss("三体.AZW3", "azw3"); miss("三体.txt", "santi2");
    match("百年孤独.azw3", "bngd"); match("百年孤独.AZW3", "bainiangudu");
    match("重庆.epub", "chongqing"); match("重庆.epub", "zhongqing"); match("重庆.epub", "cq");
    match("长安.txt", "changan"); match("长安.txt", "zhang an");
    match("女儿与绿茶.epub", "nver"); match("女儿与绿茶.epub", "lvcha");
    match("The Art of War.txt", "TAOW"); match("The Art of War.txt", "ART OF");
    match("The Art of War.txt", "theartofwar");
    match("三体 Three Body 2026.epub", "sttb2026");
    match("三体 Three Body 2026.epub", "santithreebody2026");
    match("ABC甲乙.txt", "bcjiayi"); match("ABC甲乙.txt", "ajy");
    match("第2部.txt", "d2b"); match("第2部.txt", "di2bu");
    miss("甲🙂乙.txt", "jiayi"); match("甲🙂乙.txt", "🙂");
    miss("甲\xc0\xaf.txt", "a"); miss("甲.txt", "\xed\xa0\x80");
    miss("甲\xf0\x9f.txt", "a"); miss(NULL, ""); miss("a.txt", NULL);
    uint32_t candidates[12] = {0};
    size_t found = book_search_candidates("hai", candidates, 12, 0);
    bool saw_sea = false;
    for (size_t i = 0; i < found; ++i) if (candidates[i] == 0x6d77) saw_sea = true;
    assert(saw_sea);
    assert(book_search_candidates("hai1", candidates, 12, 0) == 0);
    uint32_t next[5] = {0};
    assert(book_search_candidates("xin", candidates, 5, 0) == 5);
    assert(book_search_candidates("xin", next, 5, 5) > 0);
    assert(candidates[0] != next[0]);
    char query[66]; memset(query, 'a', 64); query[64] = 0;
    char title[257]; memset(title, 'a', 251); memcpy(title + 251, ".txt", 5);
    match(title, query); query[64] = 'a'; query[65] = 0; miss(title, query);
    memset(title, 'a', 252); memcpy(title + 252, ".txt", 5); miss(title, "a");
    // 长多音书名避免组合爆炸；1000个255字节书名。/ Long polyphonic names avoid exponential combinations; 1000 names of 255 bytes.
    for (int i = 0; i < 83; ++i) memcpy(title + i * 3, "重", 3);
    memcpy(title + 249, "AA.txt", 7);
    clock_t start = clock();
    for (int i = 0; i < 1000; ++i) miss(title, "chongzhongchongzhongchongzhongchongzhongchongzhongchongzhongxyz");
    double elapsed = (double)(clock() - start) / CLOCKS_PER_SEC;
    // 首字母连续前缀匹配与动态可用字母掩码。/ Consecutive initials prefix match and next-letter availability mask.
    uint32_t next_mask = 0;
    assert(book_search_initials_prefix("《三体》.epub", "", &next_mask));
    assert(next_mask == (UINT32_C(1) << ('s' - 'a')));
    assert(book_search_initials_prefix("《三体》.epub", "S", &next_mask));
    assert((next_mask & (UINT32_C(1) << ('t' - 'a'))) != 0);
    assert(book_search_initials_prefix("《三体》.epub", "st", &next_mask));
    assert(next_mask == 0);
    assert(book_search_initials_prefix("《三门》.epub", "S", &next_mask) && next_mask == (UINT32_C(1) << ('m' - 'a')));
    assert(!book_search_initials_prefix("《三体》.epub", "T", &next_mask));
    assert(!book_search_initials_prefix("《三体》.epub", "STT", &next_mask));
    // 多音字首字母（重庆 -> C/Z -> Q）。/ Polyphonic initials (重庆 -> C/Z -> Q).
    assert(book_search_initials_prefix("重庆森林.txt", "", &next_mask));
    assert((next_mask & (UINT32_C(1) << ('c' - 'a'))) && (next_mask & (UINT32_C(1) << ('z' - 'a'))));
    assert(book_search_initials_prefix("重庆森林.txt", "C", &next_mask) && next_mask == (UINT32_C(1) << ('q' - 'a')));
    assert(book_search_initials_prefix("重庆森林.txt", "ZQ", &next_mask) && next_mask == (UINT32_C(1) << ('s' - 'a')));
    // 英文单词首字母与数字 #。/ English word initials and '#' digits/symbols.
    assert(book_search_initials_prefix("Harry Potter.epub", "H", &next_mask) && next_mask == (UINT32_C(1) << ('p' - 'a')));
    assert(book_search_initials_prefix("Harry Potter.epub", "HP", &next_mask) && next_mask == 0);
    assert(book_search_initials_prefix("2001太空漫游.epub", "", &next_mask) && next_mask == BOOK_SEARCH_INITIAL_OTHER);
    assert(book_search_initials_prefix("2001太空漫游.epub", "#", &next_mask) && next_mask == (UINT32_C(1) << ('t' - 'a')));
    assert(book_search_initials_prefix("2001太空漫游.epub", "#TK", &next_mask) && next_mask == (UINT32_C(1) << ('m' - 'a')));
    assert(book_search_initials_prefix("1984.txt", "#", &next_mask) && next_mask == 0);
    assert(book_search_initials_prefix("---.txt", "#", &next_mask) && next_mask == 0);
    assert(!book_search_initials_prefix("三体.txt", "s1", &next_mask));
    assert(!book_search_initials_prefix(NULL, "", &next_mask));

    // 按名称拼音字母序与严格弱序。/ Pinyin name ordering and strict total-order invariants.
    static const char *const ordered[] = {
        "Apple", "白夜行", "《红楼梦》", "活着", "三体", "三体2", "桑", "1984", "2001太空漫游",
    };
    const size_t n_ord = sizeof(ordered) / sizeof(ordered[0]);
    for (size_t i = 0; i < n_ord; ++i) {
        assert(book_search_compare_name(ordered[i], ordered[i]) == 0);
        for (size_t j = i + 1; j < n_ord; ++j) {
            assert(book_search_compare_name(ordered[i], ordered[j]) < 0);
            assert(book_search_compare_name(ordered[j], ordered[i]) > 0);
        }
    }
    printf("search: PASS; 1000 x 255-byte polyphonic names: %.3f seconds\n", elapsed);
    return 0;
}
