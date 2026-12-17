#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：多月阅读统计模型、TF分片存储、KJR2迁移、单书详情与跨月迁移回归。
English: Regress multi-month reading stats model, TF shards, KJR2 migration, per-book details and cross-month relocation."""
from pathlib import Path
import subprocess
import tempfile
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
UNIT = r'''
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "reading_journal.h"
#include "device_power.h"

static bool allocation_ok = true, mount_ok = true;
static int64_t clock_ms, monotonic_us;
void *heap_caps_malloc(size_t n, int caps) { (void)caps; return allocation_ok ? malloc(n) : NULL; }
void *heap_caps_calloc(size_t n, size_t size, int caps) { (void)caps; return allocation_ok ? calloc(n, size) : NULL; }
int book_store_prepare_or_init_blank(void) { return mount_ok ? 0 : 1; }
int64_t esp_timer_get_time(void) { return monotonic_us; }
const pmu_snapshot_t *device_power_get(void) { return NULL; }

static int test_gettimeofday(struct timeval *t, void *zone) {
    (void)zone;
    t->tv_sec = clock_ms / 1000;
    t->tv_usec = (clock_ms % 1000) * 1000;
    return 0;
}
#define gettimeofday test_gettimeofday
#include "reading_journal_model.c"
static const char *fail_write_path;
static const char *short_write_path;
static FILE *short_write_file;
static bool block_flag_sync, no_install_space;
static int flag_fd = -1;
static FILE *injected_fopen(const char *path, const char *mode) {
    if (mode[0] == 'w' && fail_write_path && strstr(path, fail_write_path)) { errno = EIO; return NULL; }
    FILE *file = fopen(path, mode);
    if (mode[0] == 'w' && short_write_path && strstr(path, short_write_path)) short_write_file = file;
    if (mode[0] == 'w' && file && strstr(path, "/commit.bin")) flag_fd = fileno(file);
    return file;
}
static size_t injected_fwrite(const void *p, size_t size, size_t count, FILE *file) {
    if (file == short_write_file) { short_write_file = NULL; count /= 2; }
    return fwrite(p, size, count, file);
}
static int injected_fsync(int fd) {
    if (fd == flag_fd) {
        flag_fd = -1;
        if (block_flag_sync) { errno = EIO; return -1; }
    }
    return fsync(fd);
}
static int injected_statvfs(const char *path, struct statvfs *info) {
    int status = statvfs(path, info);
    if (status == 0 && no_install_space) info->f_bavail = 0;
    return status;
}
#define statvfs(path, info) injected_statvfs(path, info)
#define fopen injected_fopen
#define fwrite injected_fwrite
#define fsync injected_fsync
#define rename(...) forbid_stats_fat_rename()
#include "reading_journal.c"
#undef rename
#undef statvfs
#undef fsync
#undef fwrite
#undef fopen
#undef gettimeofday

static int64_t civil_ms(int year, int month, int day, int hour, int minute, int second) {
    struct tm d = {.tm_year = year - 1900, .tm_mon = month - 1, .tm_mday = day,
                   .tm_hour = hour, .tm_min = minute, .tm_sec = second};
    return ((int64_t)timegm(&d) - 8 * 3600) * 1000;
}

static reading_journal_date_t make_date(int year, int month, int day) {
    reading_journal_date_t d;
    assert(reading_journal_date(civil_ms(year, month, day, 12, 0, 0), &d));
    return d;
}

static void reset_service(void) {
    app_reading_journal_on_media_lost();
    memset(&s_today, 0, sizeof(s_today));
    s_started = false;
    s_retry_us = s_saved_us = 0;
}

static void test_model_and_codecs(void) {
    reading_journal_model_t m = {0};
    reading_journal_date_t d1 = make_date(2026, 11, 28);
    assert(d1.days == 30 && d1.weekday == 5);
    assert(reading_stats_month_step(202612, 1) == 202701);
    assert(reading_stats_month_step(202601, -1) == 202512);
    assert(reading_stats_month_step(202401, -1) == 0);

    // 同一天记录多次阅读，验证整数进度起止区间与章节去重。
    assert(reading_stats_record(&m, &d1, "/sdcard/books/a.epub", "三体", 1000, 1, 600000, 20, 12));
    assert(reading_stats_record(&m, &d1, "/sdcard/books/a.epub", "三体", 1000, 1, 600000, 15, 18));
    assert(reading_stats_record(&m, &d1, "/sdcard/books/a.epub", "三体", 1000, 2, 600000, 10, 25));
    assert(reading_stats_record(&m, &d1, "/sdcard/books/b.txt", "活着", 500, 0, 300000, 8, 5));

    const reading_journal_record_t *ra = reading_journal_at(&m, 28, 1);
    assert(ra && ra->start_pct == 12 && ra->end_pct == 25 && ra->chapters == 2 && ra->turns == 45 && ra->milliseconds == 1800000);
    reading_journal_totals_t tot = reading_journal_totals(&m, 28);
    assert(tot.books == 2 && tot.chapters == 3 && tot.turns == 53 && tot.milliseconds == 2100000);

    // 打卡：当天累计 35 分钟 >= 30 分钟，达标 1 天。
    reading_streak_view_t sv = reading_journal_streak_view(&m, &d1);
    assert(!sv.valid); // 未 sync 前 streak.day 为 0
    assert(reading_journal_sync(&m, &d1));
    sv = reading_journal_streak_view(&m, &d1);
    assert(sv.valid && sv.days == 1);

    // 书目排序：时长 vs 翻页 vs 最近。
    unsigned idx[4];
    assert(reading_stats_sort_books(&m, READING_STATS_SORT_DURATION, idx, 4) == 2);
    assert(strcmp(m.books[idx[0]].title, "三体") == 0);
    assert(m.books[idx[0]].first_pct == 12 && m.books[idx[0]].last_pct == 25 && m.books[idx[0]].reading_days == 1);

    // MGS1 总索引与 MGM1 月分片完整编码、解码与逐字节篡改检测。
    size_t idx_len = reading_stats_index_encode(&m, NULL, 0);
    uint8_t *idx_buf = malloc(idx_len);
    assert(reading_stats_index_encode(&m, idx_buf, idx_len) == idx_len);
    reading_journal_model_t dec_idx = {0};
    assert(reading_stats_index_decode(&dec_idx, idx_buf, idx_len));
    assert(dec_idx.book_count == 2 && dec_idx.day_count == 1 && dec_idx.month_count == 1);
    assert(dec_idx.books[0].last_pct == 25 && dec_idx.days[0].turns == 53);
    for (size_t i = 0; i < idx_len; ++i) {
        idx_buf[i] ^= 1;
        assert(!reading_stats_index_decode(&dec_idx, idx_buf, idx_len));
        idx_buf[i] ^= 1;
    }
    free(idx_buf);
    reading_journal_clear(&dec_idx);

    size_t mon_len = reading_stats_month_encode(&m.active, NULL, 0);
    uint8_t *mon_buf = malloc(mon_len);
    assert(reading_stats_month_encode(&m.active, mon_buf, mon_len) == mon_len);
    reading_stats_month_t dec_mon = {0};
    assert(reading_stats_month_decode(&dec_mon, mon_buf, mon_len));
    assert(dec_mon.month == 202611 && dec_mon.count == 2);
    for (size_t i = 0; i < mon_len; ++i) {
        mon_buf[i] ^= 1;
        assert(!reading_stats_month_decode(&dec_mon, mon_buf, mon_len));
        mon_buf[i] ^= 1;
    }
    free(mon_buf);
    reading_stats_month_clear(&dec_mon);
    reading_journal_clear(&m);
    puts("PASS: model, integer progress, sorting, MGS1/MGM1 codecs & corruption checks");
}

static void test_tf_multimonth_and_book_detail(const char *book_file) {
    reset_service();
    // 2026-11-29 读《三体》与《活着》
    clock_ms = civil_ms(2026, 11, 29, 21, 0, 0);
    app_reading_journal_record(book_file, "三体", 2048, 2, 4000, 12, 10);
    app_reading_journal_record(book_file, "三体", 2048, 3, 4000, 18, 22);
    app_reading_journal_record("/sdcard/books/other.epub", "活着", 1024, 1, 3000, 5, 30);
    assert(app_reading_journal_flush());

    // 跨月进入 2026-12-07 继续读《三体》
    clock_ms = civil_ms(2026, 12, 7, 10, 0, 0);
    assert(app_reading_journal_poll());
    app_reading_journal_record(book_file, "三体", 2048, 5, 5000, 25, 48);
    assert(app_reading_journal_flush());

    // 重启重新加载，确认 11 月与 12 月完整保留！
    reset_service();
    clock_ms = civil_ms(2026, 12, 7, 11, 0, 0);
    assert(app_reading_journal_poll());
    const reading_journal_model_t *m = app_reading_journal_model();
    assert(m->month_count == 2 && m->months[0] == 202611 && m->months[1] == 202612);
    assert(m->book_count == 2 && m->day_count == 2);

    // 切换查看历史 11 月
    app_reading_journal_select_month(202611);
    const reading_stats_month_t *nov = app_reading_journal_month(202611);
    assert(nov && nov->month == 202611 && reading_stats_month_totals(nov, 29).books == 2);

    // 加载《三体》单书详情：应包含 11/29 和 12/07 两天，file_exists 为真，进度 10% -> 48%
    uint64_t bid = reading_journal_book_id(book_file, 2048);
    assert(app_reading_journal_load_book_detail(bid));
    const reading_stats_book_detail_t *det = app_reading_journal_book_detail();
    assert(det->valid && det->file_exists && det->day_count == 2);
    assert(det->book.first_pct == 10 && det->book.last_pct == 48 && det->book.reading_days == 2);
    assert(det->book.total_turns == 55 && det->book.total_chapters == 3);
    assert(reading_stats_book_detail_find_day(det, 202611, 29)->end_pct == 22);
    assert(reading_stats_book_detail_find_day(det, 202612, 7)->end_pct == 48);

    // 跨月书籍改名/移分类：11 月和 12 月分片及总索引同步迁移！
    char new_path[256];
    snprintf(new_path, sizeof(new_path), "%s.moved", book_file);
    fail_write_path = "/m202612.bin";
    assert(!app_reading_journal_relocate(book_file, new_path, 2048) && s_replay_pending);
    fail_write_path = NULL;
    reset_service();
    assert(app_reading_journal_poll());
    uint64_t new_bid = reading_journal_book_id(new_path, 2048);
    assert(!app_reading_journal_has_book(bid) && app_reading_journal_has_book(new_bid));
    assert(app_reading_journal_load_book_detail(new_bid));
    assert(app_reading_journal_book_detail()->day_count == 2);

    // 备份兼容：新备份写 0，回读成功。
    FILE *tmp = tmpfile();
    assert(tmp);
    assert(app_reading_journal_backup_write(tmp) == ESP_OK);
    rewind(tmp);
    bool needs_vol = false;
    assert(app_reading_journal_backup_read(tmp, false, &needs_vol) == ESP_OK && !needs_vol);
    fclose(tmp);

    // 拔卡与插卡恢复
    app_reading_journal_on_media_lost();
    assert(!app_reading_journal_card_ready());
    assert(!app_reading_journal_book_detail()->valid);
    app_reading_journal_on_media_ready();
    assert(app_reading_journal_poll());
    assert(app_reading_journal_card_ready() && app_reading_journal_model()->book_count == 2);
    puts("PASS: TF multi-month archive, restart reload, book detail across months, cross-month relocate & media handoff");
}

static void write_legacy_kjr2(const char *slot_path, uint64_t id) {
    // 构造一份合法的旧 KJR2 快照（2026年12月，1条记录，连续打卡3天）
    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));
    const char *title = "旧手账书";
    size_t tlen = strlen(title);
    size_t total = 68 + 20 + tlen + 1;
    memcpy(buf, "KJR2", 4);
    put32(buf + 4, (uint32_t)total);
    put64(buf + 8, 9);
    put32(buf + 16, 202612);
    reading_journal_date_t d = make_date(2026, 12, 5);
    put32(buf + 20, (uint32_t)d.serial);
    buf[24] = 2; buf[25] = 1;
    put16(buf + 26, 1);
    put32(buf + 32, (uint32_t)d.serial);
    put32(buf + 36, 2);
    put32(buf + 40 + 4 * 6, READING_STREAK_GOAL_MS);
    size_t at = 68;
    put64(buf + at, id);
    put32(buf + at + 8, 2400000);
    put32(buf + at + 12, 42);
    buf[at + 16] = 5;
    buf[at + 17] = (uint8_t)tlen;
    put16(buf + at + 18, 1);
    memcpy(buf + at + 20, title, tlen);
    buf[at + 20 + tlen] = 0x05; // 2 chapters visited
    put32(buf + 28, fnv_checksum(buf, total, 28));
    FILE *f = fopen(slot_path, "wb");
    assert(f && fwrite(buf, 1, total, f) == total && fclose(f) == 0);
}

static int restore_file(const char *path);

static void test_legacy_kjr2_migration(const char *legacy_slot0, const char *books_root) {
    reset_service();
    // 删除 index.bin 模拟首次升级迁移
    char main_p[192], bak_p[192];
    index_paths(main_p, sizeof(main_p), NULL, bak_p);
    remove(main_p);
    remove(bak_p);
    char m_p[192], mb_p[192];
    month_paths(202612, m_p, sizeof(m_p), NULL, mb_p);
    remove(m_p);
    remove(mb_p);

    // 旧 ID 的路径与大小匹配时才能补回路径。/ Recover paths only when the legacy ID matches path and size.
    char cat_dir[256], cat_book[320];
    snprintf(cat_dir, sizeof(cat_dir), "%s/玄幻", books_root);
    assert(mkdir(cat_dir, 0755) == 0 || errno == EEXIST);
    snprintf(cat_book, sizeof(cat_book), "%s/旧手账书.epub", cat_dir);
    FILE *bf = fopen(cat_book, "wb");
    assert(bf && fwrite("epub-body-data", 1, 14, bf) == 14 && fclose(bf) == 0);
    uint64_t id = reading_journal_book_id(cat_book, 14);
    write_legacy_kjr2(legacy_slot0, id);
    clock_ms = civil_ms(2026, 12, 5, 18, 0, 0);

    // 索引首次升级前的分片错误既不能覆盖原资料，也不能阻止后续重放。
    // A shard install failure during upgrade must not hide the source or prevent replay.
    fail_write_path = "/m202612.bin";
    app_reading_journal_poll();
    assert(!s_loaded && s_replay_pending && access(legacy_slot0, F_OK) == 0);
    fail_write_path = NULL;
    reset_service();
    assert(app_reading_journal_poll());
    const reading_journal_model_t *m = app_reading_journal_model();
    assert(m->book_count == 1 && m->books[0].book == id && !m->books[0].path[0]);
    assert(m->books[0].total_ms == 2400000 && m->books[0].total_turns == 42 && m->books[0].total_chapters == 2);
    assert(reading_journal_streak_view(m, app_reading_journal_today()).days >= 1);
    assert(app_reading_journal_load_book_detail(id));
    assert(strcmp(m->books[0].path, cat_book) == 0 && m->books[0].file_size == 14);
    assert(app_reading_journal_book_detail()->file_exists && app_reading_journal_book_detail()->day_count == 1);

    char other[320];
    snprintf(other, sizeof(other), "%s/旧手账书.epub", books_root);
    assert(rename(cat_book, other) == 0);
    assert(app_reading_journal_relocate(cat_book, other, 14));
    uint64_t moved = reading_journal_book_id(other, 14);
    assert(!app_reading_journal_has_book(id) && app_reading_journal_has_book(moved));
    reset_service();
    assert(app_reading_journal_poll() && restore_file(legacy_slot0) == ESP_OK);
    assert(s_model.book_count == 1 && !app_reading_journal_has_book(id));
    assert(reading_stats_find_book(&s_model, moved)->total_turns == 42);
    assert(app_reading_journal_load_book_detail(moved) && app_reading_journal_open_book_path());
    bf = fopen(other, "wb");
    assert(bf && fwrite("different", 1, 9, bf) == 9 && fclose(bf) == 0);
    assert(!app_reading_journal_open_book_path() && !app_reading_journal_book_detail()->file_exists);
    assert(app_reading_journal_load_book_detail(moved));
    assert(!app_reading_journal_book_detail()->file_exists && app_reading_journal_book_detail()->day_count == 1);
    assert(remove(other) == 0 && remove(legacy_slot0) == 0);
    puts("PASS: restart-safe KJR2 migration, exact path recovery, explicit move and identity-safe open");
}

static void clear_test_card(void) {
    reset_service();
    DIR *dir = opendir(READING_STATS_ROOT);
    if (!dir) return;
    struct dirent *e;
    while ((e = readdir(dir)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char path[512];
        assert(join_path(path, sizeof(path), READING_STATS_ROOT, e->d_name));
        assert(remove(path) == 0);
    }
    closedir(dir);
}

static void test_replay_clock_and_rollover(const char *book) {
    clear_test_card();
    uint64_t id = reading_journal_book_id(book, 2048);
    clock_ms = civil_ms(2026, 11, 30, 23, 59, 56);
    app_reading_journal_record(book, "统计", 2048, 1, 2000, 1, 20);
    assert(app_reading_journal_flush());
    app_reading_journal_record(book, "统计", 2048, 1, 2000, 1, 21);
    clock_ms = civil_ms(2026, 12, 1, 0, 0, 1);
    fail_write_path = "/commit.bin";
    app_reading_journal_poll();
    assert(s_model.active.month == 202611 && s_dirty_active && s_storage_error);
    assert(reading_stats_month_at(&s_model.active, 30, 0)->turns == 2);
    fail_write_path = NULL;
    monotonic_us += 31000000;
    assert(app_reading_journal_poll());
    assert(s_model.active.month == 202612 && !s_storage_error);

    app_reading_journal_record(book, "统计", 2048, 1, 4000, 1, 21);
    short_write_path = "/index.bin";
    assert(!app_reading_journal_flush() && s_replay_pending);
    assert(access(STATS_TXN_MARKER, F_OK) == 0 && access(STATS_TXN_TEMP, F_OK) == 0);
    char final_month[192], staged_month[192], backup_month[192];
    txn_paths(202612, final_month, staged_month, backup_month);
    struct stat final, staged;
    assert(stat(final_month, &final) == 0 && stat(staged_month, &staged) == 0 && final.st_ino != staged.st_ino);
    short_write_path = NULL;
    // 重启看到已提交事务和受损正式文件；副本仍可重建。/ Restart with damaged targets and intact independent copies.
    FILE *damaged = fopen(final_month, "wb");
    assert(damaged && fputs("partial FAT write", damaged) >= 0 && fclose(damaged) == 0);
    reset_service();
    clock_ms = 0;
    assert(app_reading_journal_poll());
    assert(s_loaded && !s_model.active.month && access(STATS_TXN_MARKER, F_OK) != 0);
    clock_ms = civil_ms(2026, 12, 2, 9, 0, 0);
    app_reading_journal_record(book, "统计", 2048, 2, 500, 1, 22);
    assert(app_reading_journal_flush());
    reset_service();
    assert(app_reading_journal_poll());
    assert(reading_stats_month_at(&s_model.active, 1, 0)->milliseconds == 1000);
    assert(reading_stats_month_at(&s_model.active, 2, 0)->milliseconds == 500);
    assert(app_reading_journal_load_book_detail(id));
    const reading_stats_book_detail_t *detail = app_reading_journal_book_detail();
    const reading_stats_book_day_t *nov = reading_stats_book_detail_find_day(detail, 202611, 30);
    reading_journal_date_t d = make_date(2026, 11, 30);
    assert(nov && nov->milliseconds == 7000 && nov->turns == 2);
    assert(reading_stats_find_day(&s_model, d.serial)->milliseconds == nov->milliseconds);
    assert(detail->book.total_turns == 4);
    puts("PASS: pre-commit failure retains outgoing data; restart replays both shards and index; clock recovery preserves data");
}

static int restore_file(const char *path) {
    FILE *in = fopen(path, "rb"), *out = tmpfile();
    assert(in && out && fputc(1, out) != EOF);
    int byte;
    while ((byte = fgetc(in)) != EOF) assert(fputc(byte, out) != EOF);
    assert(fclose(in) == 0);
    rewind(out);
    int result = app_reading_journal_backup_read(out, true, NULL);
    assert(fclose(out) == 0);
    return result;
}

static void test_restore_and_wrong_shard(const char *book, const char *backup) {
    clear_test_card();
    clock_ms = civil_ms(2026, 12, 31, 12, 0, 0);
    app_reading_journal_record(book, "旧手账书", 2048, 0, 3000, 1, 30);
    assert(app_reading_journal_flush());
    clock_ms = civil_ms(2027, 1, 1, 12, 0, 0);
    assert(app_reading_journal_poll());
    uint64_t legacy_id = 0x123456789ABCDEF0ULL;
    write_legacy_kjr2(backup, legacy_id);
    fail_write_path = "/commit.bin";
    assert(restore_file(backup) == ESP_FAIL && !app_reading_journal_has_book(legacy_id));
    fail_write_path = NULL;
    assert(restore_file(backup) == ESP_OK && restore_file(backup) == ESP_OK);
    assert(reading_stats_find_book(&s_model, legacy_id)->total_turns == 42);
    assert(app_reading_journal_load_book_detail(legacy_id));
    assert(!app_reading_journal_book_detail()->file_exists);
    app_reading_journal_select_month(202612);
    const reading_stats_month_t *dec = app_reading_journal_month(202612);
    assert(dec && dec->count == 2 && reading_stats_month_at(dec, 31, 0)->turns == 1);

    char dec_path[192], jan_path[192];
    month_paths(202612, dec_path, sizeof(dec_path), NULL, NULL);
    month_paths(202701, jan_path, sizeof(jan_path), NULL, NULL);
    assert(rename(dec_path, jan_path) == 0);
    assert(!app_reading_journal_load_book_detail(legacy_id));
    assert(!strcmp(app_reading_journal_notice(), "TF 卡读取失败，请检查存储卡"));
    reading_stats_month_t wrong = {0};
    assert(load_month_shard(202701, &wrong) == -1 && !wrong.records);
    assert(remove(backup) == 0);
    puts("PASS: old backup preserves existing detail, retry is idempotent, and wrong-month decode frees records");
}

static void test_full_card_rejects_before_commit(const char *book) {
    clear_test_card();
    clock_ms = civil_ms(2026, 12, 31, 8, 0, 0);
    app_reading_journal_record(book, "统计", 2048, 1, 3000, 1, 20);
    assert(app_reading_journal_flush());
    clock_ms = civil_ms(2027, 1, 1, 8, 0, 0);
    app_reading_journal_record(book, "统计", 2048, 2, 1000, 1, 25);
    no_install_space = true;
    assert(!app_reading_journal_flush() && !s_replay_pending && s_dirty_active);
    assert(access(STATS_TXN_MARKER, F_OK) != 0 && access(STATS_TXN_TEMP, F_OK) != 0);
    char main_p[192], new_p[192], bak_p[192];
    txn_paths(202701, main_p, new_p, bak_p);
    assert(access(main_p, F_OK) != 0 && access(new_p, F_OK) != 0);
    no_install_space = false;
    assert(app_reading_journal_flush());
    reset_service();
    assert(app_reading_journal_poll() && s_model.active.count == 1 && s_model.month_count == 2);
}

static void test_commit_flag_sync_retry(const char *book) {
    clear_test_card();
    clock_ms = civil_ms(2026, 12, 6, 12, 0, 0);
    app_reading_journal_record(book, "统计", 2048, 1, 3000, 1, 20);
    assert(app_reading_journal_flush());
    app_reading_journal_record(book, "统计", 2048, 1, 2000, 1, 25);
    block_flag_sync = true;
    assert(!app_reading_journal_flush() && s_publish_pending && s_replay_pending);
    reading_stats_month_t durable = {0};
    assert(load_month_shard(202612, &durable) == 1);
    assert(reading_stats_month_at(&durable, 6, 0)->milliseconds == 3000);
    reading_stats_month_clear(&durable);
    block_flag_sync = false;
    assert(app_reading_journal_flush() && !s_publish_pending && !s_replay_pending);
    assert(load_month_shard(202612, &durable) == 1);
    assert(reading_stats_month_at(&durable, 6, 0)->milliseconds == 5000);
    reading_stats_month_clear(&durable);
}

static void test_restore_overlapping_streak(const char *book, const char *backup) {
    clear_test_card();
    clock_ms = civil_ms(2026, 12, 5, 12, 0, 0);
    app_reading_journal_record(book, "统计", 2048, 1, 3000, 1, 20);
    write_legacy_kjr2(backup, reading_journal_book_id(book, 2048));
    for (unsigned i = 0; i < 2; ++i) {
        assert(restore_file(backup) == ESP_OK);
        const reading_stats_day_t *day = reading_stats_find_day(&s_model, s_today.serial);
        assert(day && day->milliseconds == 3000 && day->turns == 1);
        reading_streak_view_t streak = reading_journal_streak_view(&s_model, &s_today);
        assert(streak.milliseconds[6] == day->milliseconds);
    }
    assert(remove(backup) == 0);
}

static void test_legacy_streak_break_before_window(void) {
    reading_journal_model_t m = {0};
    reading_journal_date_t nov = make_date(2026, 11, 30);
    reading_journal_date_t dec = make_date(2026, 12, 7);
    assert(reading_journal_sync(&m, &nov));
    assert(reading_stats_record(&m, &nov, "/book.epub", "统计", 7, 0, 3000, 0, 20));
    reading_streak_t legacy = {.day = dec.serial, .before = 3};
    for (unsigned i = 0; i < READING_STREAK_DAYS; ++i) legacy.milliseconds[i] = READING_STREAK_GOAL_MS;
    assert(reading_stats_import_legacy(&m, NULL, NULL, &legacy, &dec));
    assert(m.streak.before == 0 && reading_journal_streak_view(&m, &dec).days == 7);
    reading_journal_clear(&m);
}

static void test_midnight_positions(const char *book) {
    for (unsigned cross = 0; cross < 2; ++cross) {
        clear_test_card();
        int d = cross ? 30 : 29;
        clock_ms = civil_ms(2026, 11, d, 23, 59, 59);
        app_reading_journal_record(book, "统计", 2048, 1, 0, 0, 30);
        clock_ms = cross ? civil_ms(2026, 12, 1, 0, 0, 0) : civil_ms(2026, 11, 30, 0, 0, 0);
        clock_ms += 100;
        app_reading_journal_record(book, "统计", 2048, 1, 400, 0, 30);
        app_reading_journal_record(book, "统计", 2048, 2, 0, 1, 60);
        assert(app_reading_journal_flush());
        app_reading_journal_select_month(202611);
        const reading_journal_record_t *before = reading_stats_month_at(app_reading_journal_month(202611), d, 0);
        const reading_journal_record_t *after = reading_stats_month_at(&s_model.active, s_today.day, 0);
        assert(before && before->milliseconds == 300 && before->chapters == 1 && before->end_pct == 30 && before->turns == 0);
        assert(after && after->milliseconds == 100 && after->chapters == 2 && after->end_pct == 60 && after->turns == 1);
    }
}

// 开罗从前一日 23:59:59 跳到 01:00:00，不重分既有记录。/ Cairo skips midnight without rebucketing history.
static void test_zone_change(const char *book) {
    clear_test_card();
    device_zone_apply(28);
    clock_ms = INT64_C(1776981599000);
    app_reading_journal_record(book, "统计", 2048, 1, 0, 0, 30);
    clock_ms += 1100;
    app_reading_journal_record(book, "统计", 2048, 1, 400, 1, 30);
    assert(s_today.day == 24 && app_reading_journal_flush());
    device_zone_apply(16);
    app_reading_journal_poll();
    assert(s_today.day == 23);
    const reading_journal_record_t *a = reading_stats_month_at(&s_model.active, 23, 0);
    const reading_journal_record_t *b = reading_stats_month_at(&s_model.active, 24, 0);
    assert(a && b && a->milliseconds == 300 && b->milliseconds == 100);
    device_zone_apply(ZONE_BEIJING);
}

static void test_capacity_and_month_pages(void) {
    reading_journal_model_t m = {0};
    reading_journal_date_t d = make_date(2026, 12, 5);
    char path[64];
    for (unsigned i = 0; i < READING_STATS_MAX_BOOKS; ++i) {
        snprintf(path, sizeof(path), "/sdcard/books/%u.epub", i);
        assert(reading_stats_record(&m, &d, path, path, 100, 1, i, 1, 42));
    }
    reading_stats_month_book_t row[3];
    assert(reading_stats_month_books(&m.active, 63, row, 3) == READING_STATS_MAX_BOOKS);
    assert(row[2].milliseconds == READING_STATS_MAX_BOOKS - 1 - 65);
    assert(reading_stats_month_books(&m.active, 510, row, 3) == READING_STATS_MAX_BOOKS);
    assert(row[0].milliseconds == 1 && row[1].milliseconds == 0);
    d = make_date(2027, 1, 1);
    assert(reading_journal_sync(&m, &d));
    assert(!reading_stats_record(&m, &d, "/sdcard/books/overflow.epub", "overflow", 100, 1, 1, 1, 0));
    assert(!m.active.count && m.day_count == 1 && m.month_count == 1);
    reading_journal_clear(&m);
    puts("PASS: paginate beyond 64 books and reject an over-capacity event without a partial row");
}

int main(int argc, char **argv) {
    assert(argc == 4);
    test_model_and_codecs();
    test_tf_multimonth_and_book_detail(argv[1]);
    test_legacy_kjr2_migration(argv[2], argv[3]);
    test_replay_clock_and_rollover(argv[1]);
    test_restore_and_wrong_shard(argv[1], argv[2]);
    test_full_card_rejects_before_commit(argv[1]);
    test_commit_flag_sync_retry(argv[1]);
    test_restore_overlapping_streak(argv[1], argv[2]);
    test_legacy_streak_break_before_window();
    test_midnight_positions(argv[1]);
    test_zone_change(argv[1]);
    test_capacity_and_month_pages();
    reset_service();
    return 0;
}
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        src = tmp_path / "test.c"
        exe = tmp_path / "test"
        book_file = tmp_path / "santi.epub"
        book_file.write_bytes(bytes(2048))
        books_root = tmp_path / "books"
        books_root.mkdir()
        legacy_prefix = tmp_path / "legacy-journal"
        parent_dir = tmp_path / ".readpico"
        stats_dir = parent_dir / "reading-stats"
        src.write_text(UNIT)
        (tmp_path / "esp_heap_caps.h").write_text("#pragma once\n#include <stddef.h>\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\nvoid *heap_caps_malloc(size_t,int);\nvoid *heap_caps_calloc(size_t,size_t,int);\n")
        (tmp_path / "esp_err.h").write_text("#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n#define ESP_FAIL -1\n#define ESP_ERR_NO_MEM 0x101\n#define ESP_ERR_INVALID_STATE 0x103\n#define ESP_ERR_INVALID_RESPONSE 0x108\n")
        (tmp_path / "book_store.h").write_text("#pragma once\n#define ESP_OK 0\nint book_store_prepare_or_init_blank(void);\n")
        (tmp_path / "esp_timer.h").write_text("#pragma once\n#include <stdint.h>\nint64_t esp_timer_get_time(void);\n")
        (tmp_path / "device_power.h").write_text("#pragma once\n#include <stdbool.h>\n#include <stdint.h>\ntypedef struct {bool time_synced;uint32_t unix_sec;} pmu_snapshot_t;\nconst pmu_snapshot_t *device_power_get(void);\n")
        env, compiler = toolchain(tmp_path)
        subprocess.run(compiler + [
            "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-g", "-fsanitize=address,undefined",
            "-I", str(tmp_path), "-I", str(ROOT / "main/services"), "-I", str(ROOT / "main/book"),
            f'-DREADING_STATS_PARENT="{parent_dir}"',
            f'-DREADING_STATS_ROOT="{stats_dir}"',
            f'-DREADING_JOURNAL_LEGACY_STORAGE="{legacy_prefix}"',
            f'-DREADING_STATS_BOOKS_DIR="{books_root}"',
            str(ROOT / "main/time/device_zone.c"), str(src), "-o", str(exe)
        ], env=env, check=True)
        subprocess.run([str(exe), str(book_file), f"{legacy_prefix}-0.bin", str(books_root)], env=env, check=True)


if __name__ == "__main__":
    main()
