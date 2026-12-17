/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：多月阅读统计、书目目录、全历史日汇总、七日打卡与二进制编解码实现。
 * English: Multi-month reading statistics, book catalog, daily summaries, seven-day streak and binary codecs.
 */
#include "reading_journal_model.h"
#include "../time/device_zone.h"
#include "esp_heap_caps.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- 内存分配与字节序工具 / Memory and endian helpers ---- */

static void *stats_alloc(size_t size) {
    if (!size) size = 1;
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

static void *stats_calloc(size_t n, size_t size) {
    return heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

static void *stats_realloc_copy(void *old_ptr, size_t old_bytes, size_t new_bytes) {
    void *next = stats_alloc(new_bytes);
    if (!next) return NULL;
    if (old_ptr && old_bytes) memcpy(next, old_ptr, old_bytes < new_bytes ? old_bytes : new_bytes);
    free(old_ptr);
    return next;
}

static void copy_utf8(char *dst, size_t cap, const char *src) {
    if (!dst || !cap) return;
    if (!src || !*src) { dst[0] = 0; return; }
    size_t len = strlen(src);
    if (len >= cap) {
        len = cap - 1;
        while (len && ((uint8_t)src[len] & 0xC0u) == 0x80u) --len;
    }
    memcpy(dst, src, len);
    dst[len] = 0;
}

static uint32_t add_sat32(uint32_t a, uint32_t b) {
    return UINT32_MAX - a < b ? UINT32_MAX : a + b;
}

static uint16_t add_sat16(uint16_t a, uint16_t b) {
    return (uint16_t)((UINT16_MAX - a < b) ? UINT16_MAX : (a + b));
}

static uint64_t add_sat64(uint64_t a, uint64_t b) {
    return UINT64_MAX - a < b ? UINT64_MAX : a + b;
}

static void put16(uint8_t *p, uint16_t n) {
    p[0] = (uint8_t)n;
    p[1] = (uint8_t)(n >> 8);
}

static uint16_t get16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void put32(uint8_t *p, uint32_t n) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(n >> (8 * i));
}

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put64(uint8_t *p, uint64_t n) {
    put32(p, (uint32_t)n);
    put32(p + 4, (uint32_t)(n >> 32));
}

static uint64_t get64(const uint8_t *p) {
    return (uint64_t)get32(p) | ((uint64_t)get32(p + 4) << 32);
}

static uint32_t fnv_checksum(const uint8_t *data, size_t length, size_t skip_at) {
    uint32_t value = 2166136261u;
    for (size_t i = 0; i < length; ++i) {
        if (i < skip_at || i >= skip_at + 4) value = (value ^ data[i]) * 16777619u;
    }
    return value;
}

/* ---- 民用日期与月份工具 / Civil date and month helpers ---- */

static bool month_valid(uint32_t month) {
    return month >= 202401u && month <= 209912u && month % 100u >= 1u && month % 100u <= 12u;
}

static int month_days(int year, int month) {
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return days[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

// 2024-01-01 = 19723, 2099-12-31 = 47481。/ Civil day serial range for 2024-01-01..2099-12-31.
static bool serial_valid(int32_t serial) {
    return serial >= 19723 && serial <= 47481;
}

bool reading_stats_date_from_serial(int32_t serial, reading_journal_date_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!serial_valid(serial)) return false;
    time_t civil = (time_t)serial * 86400;
    struct tm date = {0};
    if (!gmtime_r(&civil, &date)) return false;
    *out = (reading_journal_date_t){
        .year = date.tm_year + 1900,
        .month = date.tm_mon + 1,
        .day = date.tm_mday,
        .weekday = (date.tm_wday + 6) % 7,
        .serial = serial,
    };
    out->days = month_days(out->year, out->month);
    out->first_weekday = (out->weekday + 35 - (out->day - 1) % 7) % 7;
    return true;
}

bool reading_journal_date(int64_t utc_ms, reading_journal_date_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (utc_ms < INT64_C(1704067200000) || utc_ms >= INT64_C(4102444800000)) return false;
    int32_t serial = (int32_t)(device_local_seconds(utc_ms / 1000) / 86400);
    return reading_stats_date_from_serial(serial, out);
}

bool reading_stats_month_info(uint32_t ym, reading_journal_date_t *out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!month_valid(ym)) return false;
    struct tm t = {.tm_year = (int)(ym / 100u) - 1900, .tm_mon = (int)(ym % 100u) - 1, .tm_mday = 1};
    // 通过纯公历公式计算自1970-01-01的天数，避免依赖本地时区或timegm。
    // Pure proleptic Gregorian days since 1970-01-01, independent of local timezone or timegm.
    int y = t.tm_year + 1900;
    int m = t.tm_mon + 1;
    y -= (m <= 2);
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153u * (unsigned)(m + (m > 2 ? -3 : 9)) + 2u) / 5u;
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    int32_t serial = era * 146097 + (int32_t)doe - 719468;
    return reading_stats_date_from_serial(serial, out);
}

uint32_t reading_stats_month_step(uint32_t ym, int delta_months) {
    if (!month_valid(ym)) return 0;
    int total = (int)(ym / 100u) * 12 + (int)(ym % 100u - 1u) + delta_months;
    if (total < 2024 * 12 || total > 2099 * 12 + 11) return 0;
    return (uint32_t)(total / 12) * 100u + (uint32_t)(total % 12 + 1);
}

/* ---- 清理与打卡逻辑 / Cleanup and streak logic ---- */

void reading_stats_month_clear(reading_stats_month_t *m) {
    if (!m) return;
    reading_journal_record_t *row = m->records;
    while (row) {
        reading_journal_record_t *next = row->next;
        free(row);
        row = next;
    }
    m->records = NULL;
    m->count = 0;
}

void reading_stats_book_detail_clear(reading_stats_book_detail_t *detail) {
    if (!detail) return;
    free(detail->days);
    memset(detail, 0, sizeof(*detail));
}

void reading_journal_clear(reading_journal_model_t *model) {
    if (!model) return;
    reading_stats_month_clear(&model->active);
    free(model->books);
    free(model->days);
    free(model->months);
    memset(model, 0, sizeof(*model));
}

static uint32_t streak_sum(uint32_t a, uint32_t b) {
    return b >= READING_STREAK_GOAL_MS - a ? READING_STREAK_GOAL_MS : a + b;
}

static bool streak_sync(reading_streak_t *streak, int32_t day) {
    if (streak->day == day) return false;
    if (!streak->day || day < streak->day || day - streak->day > READING_STREAK_DAYS) {
        memset(streak, 0, sizeof(*streak));
        streak->day = day;
        return true;
    }
    while (streak->day < day) {
        streak->before = streak->milliseconds[0] >= READING_STREAK_GOAL_MS ? streak->before + 1 : 0;
        memmove(streak->milliseconds, streak->milliseconds + 1, (READING_STREAK_DAYS - 1) * sizeof(uint32_t));
        streak->milliseconds[READING_STREAK_DAYS - 1] = 0;
        ++streak->day;
    }
    return true;
}

void reading_journal_streak_add(reading_journal_model_t *model, int32_t day, uint32_t milliseconds) {
    int offset = model->streak.day - day;
    if (!model->streak.day || offset < 0 || offset >= READING_STREAK_DAYS) return;
    uint32_t *value = &model->streak.milliseconds[READING_STREAK_DAYS - 1 - offset];
    *value = streak_sum(*value, milliseconds);
}

static void streak_rebuild_from_days(reading_journal_model_t *model, int32_t today_serial) {
    if (!serial_valid(today_serial)) return;
    for (int i = 0; i < READING_STREAK_DAYS; ++i) {
        int32_t s = today_serial - READING_STREAK_DAYS + 1 + i;
        const reading_stats_day_t *d = reading_stats_find_day(model, s);
        if (d) {
            uint32_t capped = d->milliseconds > READING_STREAK_GOAL_MS ? READING_STREAK_GOAL_MS : d->milliseconds;
            model->streak.milliseconds[i] = capped;
        }
    }
    int32_t edge = today_serial - READING_STREAK_DAYS;
    unsigned known = 0;
    for (int32_t s = edge; serial_valid(s); --s) {
        const reading_stats_day_t *d = reading_stats_find_day(model, s);
        if (!d || d->milliseconds < READING_STREAK_GOAL_MS) break;
        ++known;
    }
    unsigned before = known > model->streak.before ? known : model->streak.before;
    // 窗口外的旧计数也不能跨过已知未达标日；没有明细的日子仍可由旧快照补足。
    // Historical streak counts cannot cross a known missed day; days without details may still use legacy evidence.
    for (unsigned i = model->day_count; i > 0; --i) {
        const reading_stats_day_t *d = &model->days[i - 1];
        if (d->serial > edge) continue;
        unsigned distance = (unsigned)(edge - d->serial);
        if (distance >= before) break;
        if (d->milliseconds < READING_STREAK_GOAL_MS) { before = distance; break; }
    }
    model->streak.before = before;
}

bool reading_journal_streak_import(reading_journal_model_t *model, const reading_journal_date_t *date) {
    if (!date || !date->serial) return false;
    reading_streak_t old = model->streak;
    (void)streak_sync(&model->streak, date->serial);
    if (model->active.month == (uint32_t)(date->year * 100 + date->month)) {
        uint32_t totals[31] = {0};
        for (const reading_journal_record_t *r = model->active.records; r; r = r->next) {
            if (r->day >= 1 && r->day <= 31)
                totals[r->day - 1] = streak_sum(totals[r->day - 1], r->milliseconds);
        }
        for (int day = 1; day <= date->day; ++day) {
            int index = READING_STREAK_DAYS - 1 + day - date->day;
            if (index >= 0 && totals[day - 1] > model->streak.milliseconds[index])
                model->streak.milliseconds[index] = totals[day - 1];
        }
        unsigned before = 0;
        for (int day = date->day - READING_STREAK_DAYS; day > 0 && totals[day - 1] >= READING_STREAK_GOAL_MS; --day)
            ++before;
        if (before > model->streak.before) model->streak.before = before;
    }
    streak_rebuild_from_days(model, date->serial);
    return memcmp(&old, &model->streak, sizeof(old)) != 0;
}

reading_streak_view_t reading_journal_streak_view(const reading_journal_model_t *model, const reading_journal_date_t *date) {
    reading_streak_view_t view = {0};
    if (!model || !date || !date->serial || model->streak.day != date->serial) return view;
    view.valid = true;
    memcpy(view.milliseconds, model->streak.milliseconds, sizeof(view.milliseconds));
    for (int i = 0; i < READING_STREAK_DAYS; ++i) {
        reading_journal_date_t d;
        if (reading_stats_date_from_serial(date->serial - READING_STREAK_DAYS + 1 + i, &d))
            view.dates[i] = (uint8_t)d.day;
    }
    int i = view.milliseconds[READING_STREAK_DAYS - 1] >= READING_STREAK_GOAL_MS
                ? READING_STREAK_DAYS - 1
                : READING_STREAK_DAYS - 2;
    for (; i >= 0 && view.milliseconds[i] >= READING_STREAK_GOAL_MS; --i) ++view.days;
    if (i < 0) view.days += model->streak.before;
    return view;
}

bool reading_journal_sync(reading_journal_model_t *model, const reading_journal_date_t *date) {
    if (!model || !date || !date->serial) return false;
    bool changed = false;
    if (!model->streak.day || date->serial < model->streak.day) {
        if (date->serial < model->streak.day) memset(&model->streak, 0, sizeof(model->streak));
        changed |= reading_journal_streak_import(model, date);
    }
    changed |= streak_sync(&model->streak, date->serial);
    if (changed) streak_rebuild_from_days(model, date->serial);
    uint32_t month = (uint32_t)(date->year * 100 + date->month);
    if (model->active.month != month) {
        reading_stats_month_clear(&model->active);
        model->active.month = month;
        changed = true;
    }
    return changed;
}

/* ---- 书目、日汇总与月列表内部维护 / Book, daily summary & month list helpers ---- */

uint64_t reading_journal_book_id(const char *path, uint32_t size) {
    uint64_t id = UINT64_C(14695981039346656037);
    for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
        id = (id ^ *p) * UINT64_C(1099511628211);
    for (unsigned i = 0; i < 4; ++i)
        id = (id ^ ((size >> (8 * i)) & 255u)) * UINT64_C(1099511628211);
    return id ? id : 1;
}

static bool ensure_month_listed(reading_journal_model_t *model, uint32_t ym) {
    if (!month_valid(ym)) return false;
    unsigned lo = 0, hi = model->month_count;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (model->months[mid] == ym) return true;
        if (model->months[mid] < ym) lo = mid + 1;
        else hi = mid;
    }
    if (model->month_count >= READING_STATS_MAX_MONTHS) return false;
    if (model->month_count == model->month_cap) {
        unsigned next_cap = model->month_cap ? model->month_cap * 2 : 16;
        if (next_cap > READING_STATS_MAX_MONTHS) next_cap = READING_STATS_MAX_MONTHS;
        uint32_t *arr = stats_realloc_copy(model->months, model->month_cap * sizeof(uint32_t),
                                           next_cap * sizeof(uint32_t));
        if (!arr) return false;
        model->months = arr;
        model->month_cap = next_cap;
    }
    if (lo < model->month_count)
        memmove(model->months + lo + 1, model->months + lo, (model->month_count - lo) * sizeof(uint32_t));
    model->months[lo] = ym;
    ++model->month_count;
    return true;
}

static reading_stats_day_t *upsert_day(reading_journal_model_t *model, int32_t serial) {
    if (!serial_valid(serial)) return NULL;
    unsigned lo = 0, hi = model->day_count;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (model->days[mid].serial == serial) return &model->days[mid];
        if (model->days[mid].serial < serial) lo = mid + 1;
        else hi = mid;
    }
    if (model->day_count >= READING_STATS_MAX_DAYS) return NULL;
    if (model->day_count == model->day_cap) {
        unsigned next_cap = model->day_cap ? model->day_cap * 2 : 64;
        if (next_cap > READING_STATS_MAX_DAYS) next_cap = READING_STATS_MAX_DAYS;
        reading_stats_day_t *arr = stats_realloc_copy(model->days,
            model->day_cap * sizeof(reading_stats_day_t), next_cap * sizeof(reading_stats_day_t));
        if (!arr) return NULL;
        model->days = arr;
        model->day_cap = next_cap;
    }
    if (lo < model->day_count)
        memmove(model->days + lo + 1, model->days + lo, (model->day_count - lo) * sizeof(reading_stats_day_t));
    memset(&model->days[lo], 0, sizeof(model->days[lo]));
    model->days[lo].serial = serial;
    ++model->day_count;
    return &model->days[lo];
}

static reading_stats_book_t *find_book_mut(reading_journal_model_t *model, uint64_t book_id) {
    for (unsigned i = 0; i < model->book_count; ++i) {
        if (model->books[i].book == book_id) return &model->books[i];
    }
    return NULL;
}

static reading_stats_book_t *upsert_book(reading_journal_model_t *model, uint64_t book_id,
                                         const char *path, const char *title, uint32_t file_size,
                                         int32_t serial) {
    reading_stats_book_t *b = find_book_mut(model, book_id);
    if (!b) {
        if (model->book_count >= READING_STATS_MAX_BOOKS) return NULL;
        if (model->book_count == model->book_cap) {
            unsigned next_cap = model->book_cap ? model->book_cap * 2 : 32;
            if (next_cap > READING_STATS_MAX_BOOKS) next_cap = READING_STATS_MAX_BOOKS;
            reading_stats_book_t *arr = stats_realloc_copy(model->books,
                model->book_cap * sizeof(reading_stats_book_t), next_cap * sizeof(reading_stats_book_t));
            if (!arr) return NULL;
            model->books = arr;
            model->book_cap = next_cap;
        }
        b = &model->books[model->book_count++];
        memset(b, 0, sizeof(*b));
        b->book = book_id;
        b->file_size = file_size;
        b->first_day = serial;
        b->last_day = serial;
        b->first_pct = READING_STATS_PCT_UNKNOWN;
        b->last_pct = READING_STATS_PCT_UNKNOWN;
    }
    if (title && *title) copy_utf8(b->title, sizeof(b->title), title);
    if (path && *path) copy_utf8(b->path, sizeof(b->path), path);
    if (file_size) b->file_size = file_size;
    if (serial_valid(serial)) {
        if (!b->first_day || serial < b->first_day) b->first_day = serial;
        if (serial > b->last_day) b->last_day = serial;
    }
    return b;
}

/* ---- 单月记录与完整写入 / Monthly record & full event ingestion ---- */

bool reading_stats_month_add(reading_stats_month_t *m, unsigned day, uint64_t book,
                             const char *title, unsigned chapter, uint32_t milliseconds,
                             uint32_t turns, int pct, bool *new_row, bool *new_chapter) {
    if (new_row) *new_row = false;
    if (new_chapter) *new_chapter = false;
    if (!m || !month_valid(m->month) || !day || day > (unsigned)month_days(m->month / 100u, m->month % 100u) ||
        !book || !title || !*title || chapter >= READING_JOURNAL_CHAPTERS) return false;
    reading_journal_record_t *row = m->records;
    while (row && (row->day != day || row->book != book)) row = row->next;
    bool created = false;
    if (!row) {
        if (m->count >= READING_JOURNAL_RECORDS) return false;
        row = stats_calloc(1, sizeof(*row));
        if (!row) return false;
        row->day = (uint8_t)day;
        row->book = book;
        row->start_pct = READING_STATS_PCT_UNKNOWN;
        row->end_pct = READING_STATS_PCT_UNKNOWN;
        copy_utf8(row->title, sizeof(row->title), title);
        row->next = m->records;
        m->records = row;
        ++m->count;
        created = true;
    }
    uint8_t mask = (uint8_t)(1u << (chapter % 8u));
    bool ch_added = false;
    if (!(row->visited[chapter / 8u] & mask)) {
        row->visited[chapter / 8u] |= mask;
        ++row->chapters;
        ch_added = true;
    }
    row->milliseconds = add_sat32(row->milliseconds, milliseconds);
    row->turns = add_sat32(row->turns, turns);
    if (pct >= 0 && pct <= 100) {
        if (row->start_pct == READING_STATS_PCT_UNKNOWN) row->start_pct = (uint8_t)pct;
        row->end_pct = (uint8_t)pct;
    }
    if (new_row) *new_row = created;
    if (new_chapter) *new_chapter = ch_added;
    return true;
}

bool reading_journal_add(reading_journal_model_t *model, unsigned day, uint64_t book,
                         const char *title, unsigned chapter, uint32_t milliseconds, uint32_t turns) {
    return reading_stats_month_add(&model->active, day, book, title, chapter, milliseconds, turns, -1, NULL, NULL);
}

// 失败时只撤销本次新增的索引键；已扩容的缓冲可复用。/ On failure, roll back only newly inserted keys and keep reusable capacity.
static void undo_record_keys(reading_journal_model_t *m, uint32_t ym, int32_t serial,
                             unsigned months, unsigned days, unsigned books) {
    m->book_count = books;
    if (m->day_count > days) {
        unsigned i = 0;
        while (m->days[i].serial != serial) ++i;
        memmove(m->days + i, m->days + i + 1, (days - i) * sizeof(*m->days));
        m->day_count = days;
    }
    if (m->month_count > months) {
        unsigned i = 0;
        while (m->months[i] != ym) ++i;
        memmove(m->months + i, m->months + i + 1, (months - i) * sizeof(*m->months));
        m->month_count = months;
    }
}

bool reading_stats_record_in_month(reading_journal_model_t *model, reading_stats_month_t *month,
                                   const reading_journal_date_t *date, const char *path,
                                   const char *title, uint32_t file_size, unsigned chapter,
                                   uint32_t milliseconds, uint32_t turns, int pct) {
    if (!model || !month || !date || !serial_valid(date->serial) || !path || !*path || !title || !*title)
        return false;
    uint32_t ym = (uint32_t)(date->year * 100 + date->month);
    if (month->month != ym) return false;
    uint64_t book_id = reading_journal_book_id(path, file_size);
    unsigned months = model->month_count, days = model->day_count, books = model->book_count;
    bool new_row = false, new_ch = false;
    reading_stats_day_t *ds;
    if (!ensure_month_listed(model, ym) || !(ds = upsert_day(model, date->serial)) ||
        !upsert_book(model, book_id, NULL, NULL, 0, 0) ||
        !reading_stats_month_add(month, (unsigned)date->day, book_id, title,
                                 chapter, milliseconds, turns, pct, &new_row, &new_ch)) {
        undo_record_keys(model, ym, date->serial, months, days, books);
        return false;
    }
    ds->milliseconds = add_sat32(ds->milliseconds, milliseconds);
    ds->turns = add_sat32(ds->turns, turns);
    if (new_ch) ds->chapters = add_sat16(ds->chapters, 1);
    if (new_row) ds->books = add_sat16(ds->books, 1);
    reading_stats_book_t *bk = upsert_book(model, book_id, path, title, file_size, date->serial);
    bk->total_ms = add_sat64(bk->total_ms, milliseconds);
    bk->total_turns = add_sat32(bk->total_turns, turns);
    if (new_ch) bk->total_chapters = add_sat32(bk->total_chapters, 1);
    if (new_row) bk->reading_days = add_sat16(bk->reading_days, 1);
    if (pct >= 0 && pct <= 100) {
        if (bk->first_pct == READING_STATS_PCT_UNKNOWN) bk->first_pct = (uint8_t)pct;
        if (date->serial == bk->last_day) bk->last_pct = (uint8_t)pct;
    }
    reading_journal_streak_add(model, date->serial, milliseconds);
    return true;
}

bool reading_stats_record(reading_journal_model_t *model, const reading_journal_date_t *date,
                          const char *path, const char *title, uint32_t file_size,
                          unsigned chapter, uint32_t milliseconds, uint32_t turns, int pct) {
    if (!model || !date) return false;
    if (!model->active.month) {
        if (!serial_valid(date->serial)) return false;
        model->active.month = (uint32_t)(date->year * 100 + date->month);
    }
    return reading_stats_record_in_month(model, &model->active, date, path, title, file_size,
                                         chapter, milliseconds, turns, pct);
}

/* ---- 汇总与排序查询 / Aggregation and sorting queries ---- */

reading_journal_totals_t reading_stats_month_totals(const reading_stats_month_t *m, unsigned day) {
    reading_journal_totals_t total = {0};
    if (!m) return total;
    uint32_t days_mask = 0;
    for (const reading_journal_record_t *r = m->records; r; r = r->next) {
        if (day && r->day != day) continue;
        total.milliseconds += r->milliseconds;
        total.turns = add_sat32(total.turns, r->turns);
        total.chapters = add_sat32(total.chapters, r->chapters);
        if (r->day >= 1 && r->day <= 31) days_mask |= 1u << (r->day - 1u);
        bool seen = false;
        for (const reading_journal_record_t *p = m->records; p != r; p = p->next) {
            if ((!day || p->day == day) && p->book == r->book) { seen = true; break; }
        }
        if (!seen) ++total.books;
    }
    for (; days_mask; days_mask &= days_mask - 1u) ++total.days;
    return total;
}

const reading_journal_record_t *reading_stats_month_at(const reading_stats_month_t *m, unsigned day, unsigned index) {
    if (!m) return NULL;
    for (const reading_journal_record_t *r = m->records; r; r = r->next) {
        if (r->day == day && !index--) return r;
    }
    return NULL;
}

static int month_rank_compare(const void *a, const void *b) {
    uint64_t left = *(const uint64_t *)a, right = *(const uint64_t *)b;
    return left > right ? -1 : left < right;
}

unsigned reading_stats_month_books(const reading_stats_month_t *m, unsigned offset,
                                  reading_stats_month_book_t *out, unsigned cap) {
    if (!m) return 0;
    if (!out || !cap) return reading_stats_month_totals(m, 0).books;
    // 只保存排序键：日、至多31条 UINT32_MAX 时长、9位行号；不在栈上保存整个月的书目。
    // Keep only sort keys: day, up to 31 UINT32_MAX durations, and a 9-bit row index.
    uint64_t ranks[READING_JOURNAL_RECORDS];
    unsigned count = 0, row = 0;
    for (const reading_journal_record_t *r = m->records; r && row < READING_JOURNAL_RECORDS; r = r->next, ++row) {
        const reading_journal_record_t *p = m->records;
        while (p != r && p->book != r->book) p = p->next;
        if (p != r) continue;
        uint64_t ms = 0;
        unsigned last = 0;
        for (; p; p = p->next) {
            if (p->book != r->book) continue;
            ms += p->milliseconds;
            if (p->day > last) last = p->day;
        }
        ranks[count++] = ((uint64_t)last << 46) | (ms << 9) | (511u - row);
    }
    qsort(ranks, count, sizeof(*ranks), month_rank_compare);
    for (unsigned i = 0; i < cap && offset < count; ++i, ++offset) {
        unsigned pos = 511u - (unsigned)(ranks[offset] & 511u);
        const reading_journal_record_t *r = m->records;
        while (pos--) r = r->next;
        reading_stats_month_book_t *book = &out[i];
        *book = (reading_stats_month_book_t){.book = r->book, .start_pct = READING_STATS_PCT_UNKNOWN,
                                             .end_pct = READING_STATS_PCT_UNKNOWN};
        copy_utf8(book->title, sizeof(book->title), r->title);
        unsigned first_known = 32, last_known = 0;
        for (const reading_journal_record_t *p = r; p; p = p->next) {
            if (p->book != r->book) continue;
            if (p->day < first_known && p->start_pct != READING_STATS_PCT_UNKNOWN) {
                first_known = p->day;
                book->start_pct = p->start_pct;
            }
            if (p->day > last_known && p->end_pct != READING_STATS_PCT_UNKNOWN) {
                last_known = p->day;
                book->end_pct = p->end_pct;
            }
            if (p->day > book->last_day) book->last_day = p->day;
            book->milliseconds += p->milliseconds;
            book->turns = add_sat32(book->turns, p->turns);
            book->chapters = add_sat32(book->chapters, p->chapters);
            ++book->days;
        }
    }
    return count;
}

reading_journal_totals_t reading_journal_totals(const reading_journal_model_t *model, unsigned day) {
    return model ? reading_stats_month_totals(&model->active, day) : (reading_journal_totals_t){0};
}

const reading_journal_record_t *reading_journal_at(const reading_journal_model_t *model, unsigned day, unsigned index) {
    return model ? reading_stats_month_at(&model->active, day, index) : NULL;
}

const reading_stats_day_t *reading_stats_find_day(const reading_journal_model_t *model, int32_t serial) {
    if (!model || !model->day_count || !serial_valid(serial)) return NULL;
    unsigned lo = 0, hi = model->day_count;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (model->days[mid].serial == serial) return &model->days[mid];
        if (model->days[mid].serial < serial) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

const reading_stats_book_t *reading_stats_find_book(const reading_journal_model_t *model, uint64_t book_id) {
    if (!model || !book_id) return NULL;
    for (unsigned i = 0; i < model->book_count; ++i) {
        if (model->books[i].book == book_id) return &model->books[i];
    }
    return NULL;
}

bool reading_stats_has_month(const reading_journal_model_t *model, uint32_t ym) {
    if (!model || !model->month_count) return false;
    unsigned lo = 0, hi = model->month_count;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (model->months[mid] == ym) return true;
        if (model->months[mid] < ym) lo = mid + 1;
        else hi = mid;
    }
    return false;
}

static bool book_better(const reading_stats_book_t *a, const reading_stats_book_t *b, reading_stats_book_sort_t sort) {
    if (sort == READING_STATS_SORT_DURATION) {
        if (a->total_ms != b->total_ms) return a->total_ms > b->total_ms;
        if (a->last_day != b->last_day) return a->last_day > b->last_day;
        return a->total_turns > b->total_turns;
    }
    if (sort == READING_STATS_SORT_TURNS) {
        if (a->total_turns != b->total_turns) return a->total_turns > b->total_turns;
        if (a->total_ms != b->total_ms) return a->total_ms > b->total_ms;
        return a->last_day > b->last_day;
    }
    // 默认按最近阅读日期降序、时长降序。/ Default: most recently read, then longest duration.
    if (a->last_day != b->last_day) return a->last_day > b->last_day;
    if (a->total_ms != b->total_ms) return a->total_ms > b->total_ms;
    return a->total_turns > b->total_turns;
}

unsigned reading_stats_sort_books(const reading_journal_model_t *model, reading_stats_book_sort_t sort,
                                  unsigned *indices, unsigned cap) {
    if (!model || !indices || !cap) return 0;
    unsigned n = model->book_count < cap ? model->book_count : cap;
    for (unsigned i = 0; i < n; ++i) indices[i] = i;
    for (unsigned i = 1; i < n; ++i) {
        unsigned key = indices[i];
        unsigned j = i;
        while (j > 0 && book_better(&model->books[key], &model->books[indices[j - 1]], sort)) {
            indices[j] = indices[j - 1];
            --j;
        }
        indices[j] = key;
    }
    return n;
}

const reading_stats_book_day_t *reading_stats_book_detail_find_day(const reading_stats_book_detail_t *detail,
                                                                   uint32_t ym, unsigned day) {
    if (!detail || !detail->valid || !detail->day_count || !day) return NULL;
    for (unsigned i = 0; i < detail->day_count; ++i) {
        if (detail->days[i].month == ym && detail->days[i].day == day) return &detail->days[i];
    }
    return NULL;
}

bool reading_stats_book_detail_append_month(reading_stats_book_detail_t *detail,
                                            const reading_stats_month_t *m, uint64_t book_id) {
    if (!detail || !m || !month_valid(m->month) || !book_id) return false;
    reading_journal_date_t base;
    if (!reading_stats_month_info(m->month, &base)) return false;
    for (const reading_journal_record_t *r = m->records; r; r = r->next) {
        if (r->book != book_id) continue;
        int32_t serial = base.serial + (int32_t)r->day - 1;
        // 避免重复插入同一天。/ Avoid duplicate insertion for the same day serial.
        bool dup = false;
        for (unsigned i = 0; i < detail->day_count; ++i) {
            if (detail->days[i].serial == serial) { dup = true; break; }
        }
        if (dup) continue;
        if (detail->day_count == detail->day_cap) {
            unsigned next_cap = detail->day_cap ? detail->day_cap * 2 : 32;
            reading_stats_book_day_t *arr = stats_realloc_copy(detail->days,
                detail->day_cap * sizeof(reading_stats_book_day_t), next_cap * sizeof(reading_stats_book_day_t));
            if (!arr) return false;
            detail->days = arr;
            detail->day_cap = next_cap;
        }
        reading_stats_book_day_t entry = {
            .month = m->month,
            .serial = serial,
            .milliseconds = r->milliseconds,
            .turns = r->turns,
            .chapters = r->chapters,
            .day = r->day,
            .start_pct = r->start_pct,
            .end_pct = r->end_pct,
        };
        // 按 serial 升序插入。/ Insert sorted ascending by serial.
        unsigned pos = detail->day_count;
        while (pos > 0 && detail->days[pos - 1].serial > serial) {
            detail->days[pos] = detail->days[pos - 1];
            --pos;
        }
        detail->days[pos] = entry;
        ++detail->day_count;
    }
    return true;
}

/* ---- 书目迁移合并 / Book relocation and collision merging ---- */

bool reading_stats_relocate_month(reading_stats_month_t *m, uint64_t old_id, uint64_t new_id) {
    if (!m || !old_id || !new_id || old_id == new_id) return false;
    bool changed = false;
    reading_journal_record_t **p = &m->records;
    while (*p) {
        reading_journal_record_t *r = *p;
        if (r->book != old_id) { p = &r->next; continue; }
        reading_journal_record_t *match = m->records;
        while (match && (match->book != new_id || match->day != r->day)) match = match->next;
        if (match) {
            match->milliseconds = add_sat32(match->milliseconds, r->milliseconds);
            match->turns = add_sat32(match->turns, r->turns);
            if (match->start_pct == READING_STATS_PCT_UNKNOWN) match->start_pct = r->start_pct;
            if (match->end_pct == READING_STATS_PCT_UNKNOWN) match->end_pct = r->end_pct;
            match->chapters = 0;
            for (unsigned i = 0; i < sizeof(match->visited); ++i) {
                match->visited[i] |= r->visited[i];
                for (unsigned bits = match->visited[i]; bits; bits &= bits - 1u) ++match->chapters;
            }
            *p = r->next;
            free(r);
            --m->count;
        } else {
            r->book = new_id;
            p = &r->next;
        }
        changed = true;
    }
    return changed;
}

bool reading_stats_relocate_book(reading_journal_model_t *model, uint64_t old_id, uint64_t new_id,
                                 const char *new_path, uint32_t file_size) {
    if (!model || !old_id || !new_id) return false;
    reading_stats_book_t *src = find_book_mut(model, old_id);
    reading_stats_book_t *dst = old_id == new_id ? NULL : find_book_mut(model, new_id);
    if (src && dst && src->legacy_book && dst->legacy_book && src->legacy_book != dst->legacy_book) return false;
    bool changed = reading_stats_relocate_month(&model->active, old_id, new_id);
    if (!src) return changed;
    if (old_id == new_id) {
        if (new_path && *new_path) copy_utf8(src->path, sizeof(src->path), new_path);
        if (file_size) src->file_size = file_size;
        return true;
    }
    if (dst) {
        if (!dst->legacy_book) dst->legacy_book = src->legacy_book;
        dst->total_ms = add_sat64(dst->total_ms, src->total_ms);
        dst->total_turns = add_sat32(dst->total_turns, src->total_turns);
        dst->total_chapters = add_sat32(dst->total_chapters, src->total_chapters);
        dst->reading_days = add_sat16(dst->reading_days, src->reading_days);
        if (src->first_day && (!dst->first_day || src->first_day < dst->first_day)) {
            dst->first_day = src->first_day;
            if (src->first_pct != READING_STATS_PCT_UNKNOWN) dst->first_pct = src->first_pct;
        } else if (dst->first_pct == READING_STATS_PCT_UNKNOWN && src->first_pct != READING_STATS_PCT_UNKNOWN) {
            dst->first_pct = src->first_pct;
        }
        if (src->last_day > dst->last_day) {
            dst->last_day = src->last_day;
            if (src->last_pct != READING_STATS_PCT_UNKNOWN) dst->last_pct = src->last_pct;
        } else if (dst->last_pct == READING_STATS_PCT_UNKNOWN && src->last_pct != READING_STATS_PCT_UNKNOWN) {
            dst->last_pct = src->last_pct;
        }
        if (new_path && *new_path) copy_utf8(dst->path, sizeof(dst->path), new_path);
        if (file_size) dst->file_size = file_size;
        unsigned idx = (unsigned)(src - model->books);
        if (idx + 1 < model->book_count)
            memmove(model->books + idx, model->books + idx + 1,
                    (model->book_count - idx - 1) * sizeof(reading_stats_book_t));
        --model->book_count;
    } else {
        src->book = new_id;
        if (new_path && *new_path) copy_utf8(src->path, sizeof(src->path), new_path);
        if (file_size) src->file_size = file_size;
    }
    return true;
}

/* ---- 二进制编解码：MGS1 总索引 / MGM1 月分片 / KJR1-2 迁移 ---- */
/* ---- Binary codecs: MGS1 master index / MGM1 monthly shard / KJR1-2 legacy ---- */

static size_t bits_length(const reading_journal_record_t *r) {
    size_t n = sizeof(r->visited);
    while (n && !r->visited[n - 1]) --n;
    return n;
}

// MGM1 Header: 24 bytes
// [0..3]="MGM1", [4..7]=length, [8..11]=checksum(skip 8..11), [12..15]=month(YYYYMM), [16..17]=rows, [18..23]=0
// Row: 22 bytes header + title + visited_bits
// [0..7]=book_id, [8..11]=ms, [12..15]=turns, [16]=day, [17]=start_pct, [18]=end_pct, [19]=title_len, [20..21]=bits_len
size_t reading_stats_month_encode(const reading_stats_month_t *m, uint8_t *out, size_t capacity) {
    if (!m || !month_valid(m->month)) return 0;
    size_t size = 24;
    for (const reading_journal_record_t *r = m->records; r; r = r->next) {
        size += 22 + strlen(r->title) + bits_length(r);
    }
    if (!out) return size;
    if (capacity < size || size > READING_JOURNAL_FILE_LIMIT) return 0;
    memset(out, 0, 24);
    memcpy(out, "MGM1", 4);
    put32(out + 4, (uint32_t)size);
    put32(out + 12, m->month);
    put16(out + 16, (uint16_t)m->count);
    size_t at = 24;
    for (const reading_journal_record_t *r = m->records; r; r = r->next) {
        size_t tlen = strlen(r->title), blen = bits_length(r);
        put64(out + at, r->book);
        put32(out + at + 8, r->milliseconds);
        put32(out + at + 12, r->turns);
        out[at + 16] = r->day;
        out[at + 17] = r->start_pct;
        out[at + 18] = r->end_pct;
        out[at + 19] = (uint8_t)tlen;
        put16(out + at + 20, (uint16_t)blen);
        at += 22;
        memcpy(out + at, r->title, tlen);
        at += tlen;
        memcpy(out + at, r->visited, blen);
        at += blen;
    }
    put32(out + 8, fnv_checksum(out, size, 8));
    return size;
}

bool reading_stats_month_decode(reading_stats_month_t *m, const uint8_t *data, size_t length) {
    if (!m || !data || length < 24 || length > READING_JOURNAL_FILE_LIMIT ||
        memcmp(data, "MGM1", 4) != 0 || get32(data + 4) != length ||
        fnv_checksum(data, length, 8) != get32(data + 8))
        return false;
    uint32_t month = get32(data + 12);
    unsigned rows = get16(data + 16);
    if (!month_valid(month) || rows > READING_JOURNAL_RECORDS) return false;
    reading_stats_month_t cand = {.month = month};
    reading_journal_record_t **tail = &cand.records;
    size_t at = 24;
    unsigned max_day = (unsigned)month_days(month / 100u, month % 100u);
    for (unsigned i = 0; i < rows; ++i) {
        if (length - at < 22) goto failed;
        uint64_t book = get64(data + at);
        uint32_t ms = get32(data + at + 8);
        uint32_t turns = get32(data + at + 12);
        unsigned day = data[at + 16];
        uint8_t sp = data[at + 17];
        uint8_t ep = data[at + 18];
        unsigned tlen = data[at + 19];
        unsigned blen = get16(data + at + 20);
        if (!book || !day || day > max_day || !tlen || tlen >= READING_STATS_TITLE_MAX ||
            !blen || blen > sizeof(((reading_journal_record_t *)0)->visited) ||
            (sp > 100u && sp != READING_STATS_PCT_UNKNOWN) ||
            (ep > 100u && ep != READING_STATS_PCT_UNKNOWN) ||
            length - at - 22 < tlen + blen)
            goto failed;
        for (const reading_journal_record_t *p = cand.records; p; p = p->next) {
            if (p->book == book && p->day == day) goto failed;
        }
        reading_journal_record_t *r = stats_calloc(1, sizeof(*r));
        if (!r) goto failed;
        *tail = r;
        tail = &r->next;
        ++cand.count;
        r->book = book;
        r->day = (uint8_t)day;
        r->milliseconds = ms;
        r->turns = turns;
        r->start_pct = sp;
        r->end_pct = ep;
        at += 22;
        if (memchr(data + at, 0, tlen)) goto failed;
        memcpy(r->title, data + at, tlen);
        at += tlen;
        memcpy(r->visited, data + at, blen);
        at += blen;
        for (unsigned j = 0; j < blen; ++j) {
            for (uint8_t v = r->visited[j]; v; v &= (uint8_t)(v - 1u)) ++r->chapters;
        }
        if (!r->chapters) goto failed;
    }
    if (at != length) goto failed;
    reading_stats_month_clear(m);
    *m = cand;
    return true;
failed:
    reading_stats_month_clear(&cand);
    return false;
}

// MGS1 Master Index Header: 64 bytes
// [0..3]="MGS1", [4..7]=length, [8..11]=checksum(skip 8..11),
// [12..15]=streak.day, [16..19]=streak.before, [20..47]=streak.ms[7],
// [48..49]=book_count, [50..51]=day_count, [52..53]=month_count, [54]=book extension (0 or 1), [55..63]=0
// 书目扩展为 1 时在路径和标题前附加旧 KJR 标识。/ Extension 1 adds a legacy KJR ID before title and path.
// Book entry: 44 bytes fixed (52 with extension) + title_len + path_len
// [0..7]=book, [8..11]=file_size, [12..19]=total_ms, [20..23]=total_turns,
// [24..27]=total_chapters, [28..29]=reading_days, [30]=first_pct, [31]=last_pct,
// [32..35]=first_day, [36..39]=last_day, [40]=title_len, [41..42]=path_len, [43]=0
// [44..51]=legacy_book (extension 1 only)
// Day entry: 16 bytes fixed
// [0..3]=serial, [4..7]=ms, [8..11]=turns, [12..13]=chapters, [14..15]=books
// Month entry: 4 bytes (YYYYMM)
size_t reading_stats_index_encode(const reading_journal_model_t *model, uint8_t *out, size_t capacity) {
    if (!model) return 0;
    size_t book_bytes = 44;
    for (unsigned i = 0; i < model->book_count; ++i) {
        if (model->books[i].legacy_book) { book_bytes = 52; break; }
    }
    size_t size = 64;
    for (unsigned i = 0; i < model->book_count; ++i) {
        size += book_bytes + strlen(model->books[i].title) + strlen(model->books[i].path);
    }
    size += (size_t)model->day_count * 16u + (size_t)model->month_count * 4u;
    if (!out) return size;
    if (capacity < size || size > READING_STATS_INDEX_LIMIT) return 0;
    memset(out, 0, 64);
    memcpy(out, "MGS1", 4);
    put32(out + 4, (uint32_t)size);
    put32(out + 12, (uint32_t)model->streak.day);
    put32(out + 16, model->streak.before);
    for (unsigned i = 0; i < READING_STREAK_DAYS; ++i) put32(out + 20 + 4 * i, model->streak.milliseconds[i]);
    put16(out + 48, (uint16_t)model->book_count);
    put16(out + 50, (uint16_t)model->day_count);
    put16(out + 52, (uint16_t)model->month_count);
    out[54] = book_bytes == 52;
    size_t at = 64;
    for (unsigned i = 0; i < model->book_count; ++i) {
        const reading_stats_book_t *b = &model->books[i];
        size_t tlen = strlen(b->title), plen = strlen(b->path);
        put64(out + at, b->book);
        put32(out + at + 8, b->file_size);
        put64(out + at + 12, b->total_ms);
        put32(out + at + 20, b->total_turns);
        put32(out + at + 24, b->total_chapters);
        put16(out + at + 28, b->reading_days);
        out[at + 30] = b->first_pct;
        out[at + 31] = b->last_pct;
        put32(out + at + 32, (uint32_t)b->first_day);
        put32(out + at + 36, (uint32_t)b->last_day);
        out[at + 40] = (uint8_t)tlen;
        put16(out + at + 41, (uint16_t)plen);
        out[at + 43] = 0;
        if (book_bytes == 52) put64(out + at + 44, b->legacy_book);
        at += book_bytes;
        memcpy(out + at, b->title, tlen);
        at += tlen;
        memcpy(out + at, b->path, plen);
        at += plen;
    }
    for (unsigned i = 0; i < model->day_count; ++i) {
        const reading_stats_day_t *d = &model->days[i];
        put32(out + at, (uint32_t)d->serial);
        put32(out + at + 4, d->milliseconds);
        put32(out + at + 8, d->turns);
        put16(out + at + 12, d->chapters);
        put16(out + at + 14, d->books);
        at += 16;
    }
    for (unsigned i = 0; i < model->month_count; ++i) {
        put32(out + at, model->months[i]);
        at += 4;
    }
    put32(out + 8, fnv_checksum(out, size, 8));
    return size;
}

bool reading_stats_index_decode(reading_journal_model_t *model, const uint8_t *data, size_t length) {
    if (!model || !data || length < 64 || length > READING_STATS_INDEX_LIMIT ||
        memcmp(data, "MGS1", 4) != 0 || get32(data + 4) != length || data[54] > 1 ||
        fnv_checksum(data, length, 8) != get32(data + 8))
        return false;
    reading_journal_model_t cand = {0};
    cand.streak.day = (int32_t)get32(data + 12);
    cand.streak.before = get32(data + 16);
    if ((cand.streak.day && !serial_valid(cand.streak.day)) || cand.streak.before > 27759u ||
        (!cand.streak.day && cand.streak.before))
        return false;
    for (unsigned i = 0; i < READING_STREAK_DAYS; ++i) {
        cand.streak.milliseconds[i] = get32(data + 20 + 4 * i);
        if (cand.streak.milliseconds[i] > READING_STREAK_GOAL_MS ||
            (!cand.streak.day && cand.streak.milliseconds[i]))
            return false;
    }
    unsigned bcount = get16(data + 48);
    unsigned dcount = get16(data + 50);
    unsigned mcount = get16(data + 52);
    if (bcount > READING_STATS_MAX_BOOKS || dcount > READING_STATS_MAX_DAYS || mcount > READING_STATS_MAX_MONTHS)
        return false;
    size_t at = 64;
    size_t book_bytes = data[54] ? 52 : 44;
    if (bcount) {
        cand.books = stats_calloc(bcount, sizeof(reading_stats_book_t));
        if (!cand.books) goto failed;
        cand.book_cap = bcount;
        for (unsigned i = 0; i < bcount; ++i) {
            if (length - at < book_bytes) goto failed;
            reading_stats_book_t *b = &cand.books[i];
            b->book = get64(data + at);
            if (book_bytes == 52) b->legacy_book = get64(data + at + 44);
            b->file_size = get32(data + at + 8);
            b->total_ms = get64(data + at + 12);
            b->total_turns = get32(data + at + 20);
            b->total_chapters = get32(data + at + 24);
            b->reading_days = get16(data + at + 28);
            b->first_pct = data[at + 30];
            b->last_pct = data[at + 31];
            b->first_day = (int32_t)get32(data + at + 32);
            b->last_day = (int32_t)get32(data + at + 36);
            unsigned tlen = data[at + 40];
            unsigned plen = get16(data + at + 41);
            if (!b->book || !tlen || tlen >= READING_STATS_TITLE_MAX || plen >= READING_STATS_PATH_MAX ||
                (b->first_pct > 100u && b->first_pct != READING_STATS_PCT_UNKNOWN) ||
                (b->last_pct > 100u && b->last_pct != READING_STATS_PCT_UNKNOWN) ||
                (b->first_day && !serial_valid(b->first_day)) ||
                (b->last_day && !serial_valid(b->last_day)) ||
                length - at - book_bytes < tlen + plen)
                goto failed;
            for (unsigned j = 0; j < i; ++j) {
                if (cand.books[j].book == b->book || (b->legacy_book && cand.books[j].legacy_book == b->legacy_book))
                    goto failed;
            }
            at += book_bytes;
            if (memchr(data + at, 0, tlen)) goto failed;
            memcpy(b->title, data + at, tlen);
            at += tlen;
            if (plen && memchr(data + at, 0, plen)) goto failed;
            if (plen) memcpy(b->path, data + at, plen);
            at += plen;
            ++cand.book_count;
        }
    }
    if (dcount) {
        if (length - at < (size_t)dcount * 16u) goto failed;
        cand.days = stats_calloc(dcount, sizeof(reading_stats_day_t));
        if (!cand.days) goto failed;
        cand.day_cap = dcount;
        int32_t prev_s = 0;
        for (unsigned i = 0; i < dcount; ++i) {
            reading_stats_day_t *d = &cand.days[i];
            d->serial = (int32_t)get32(data + at);
            d->milliseconds = get32(data + at + 4);
            d->turns = get32(data + at + 8);
            d->chapters = get16(data + at + 12);
            d->books = get16(data + at + 14);
            if (!serial_valid(d->serial) || (i > 0 && d->serial <= prev_s)) goto failed;
            prev_s = d->serial;
            at += 16;
            ++cand.day_count;
        }
    }
    if (mcount) {
        if (length - at < (size_t)mcount * 4u) goto failed;
        cand.months = stats_calloc(mcount, sizeof(uint32_t));
        if (!cand.months) goto failed;
        cand.month_cap = mcount;
        uint32_t prev_m = 0;
        for (unsigned i = 0; i < mcount; ++i) {
            uint32_t ym = get32(data + at);
            if (!month_valid(ym) || (i > 0 && ym <= prev_m)) goto failed;
            cand.months[i] = ym;
            prev_m = ym;
            at += 4;
            ++cand.month_count;
        }
    }
    if (at != length) goto failed;
    // 保留现有 active 月数据（如调用方另行加载则覆盖），仅替换索引部分。
    // Preserve active month pointer only via caller; here replace full index cleanly.
    reading_stats_month_t saved_active = model->active;
    model->active = (reading_stats_month_t){0};
    reading_journal_clear(model);
    *model = cand;
    model->active = saved_active;
    return true;
failed:
    reading_journal_clear(&cand);
    return false;
}

bool reading_journal_decode_legacy(reading_stats_month_t *month_out, reading_streak_t *streak_out,
                                   uint64_t *sequence, const uint8_t *data, size_t length) {
    if (!data || length < 32 || length > READING_JOURNAL_FILE_LIMIT ||
        (memcmp(data, "KJR1", 4) && memcmp(data, "KJR2", 4)) ||
        get32(data + 4) != length || fnv_checksum(data, length, 28) != get32(data + 28))
        return false;
    uint32_t month = get32(data + 16);
    int32_t scene_day = (int32_t)get32(data + 20);
    unsigned scene = data[24];
    unsigned rows = data[26] + 256u * data[27];
    if ((month && !month_valid(month)) || scene >= 6u || data[25] > 1u ||
        rows > READING_JOURNAL_RECORDS || (rows && !month) ||
        scene_day < 0 || scene_day > 47481)
        return false;
    reading_streak_t streak = {0};
    size_t at = 32;
    if (!memcmp(data, "KJR2", 4)) {
        if (length < 68) return false;
        streak.day = (int32_t)get32(data + 32);
        streak.before = get32(data + 36);
        if (streak.day < 0 || streak.day > 47481 || streak.before > 27759u ||
            (streak.day && streak.day < 19723))
            return false;
        for (unsigned i = 0; i < READING_STREAK_DAYS; ++i) {
            streak.milliseconds[i] = get32(data + 40 + 4 * i);
            if (streak.milliseconds[i] > READING_STREAK_GOAL_MS ||
                (!streak.day && streak.milliseconds[i]))
                return false;
        }
        if (!streak.day && streak.before) return false;
        at = 68;
    }
    reading_stats_month_t cand = {.month = month};
    reading_journal_record_t **tail = &cand.records;
    unsigned max_day = month ? (unsigned)month_days(month / 100u, month % 100u) : 0;
    for (unsigned i = 0; i < rows; ++i) {
        if (length - at < 20) goto failed;
        uint64_t book = get64(data + at);
        unsigned day = data[at + 16], tlen = data[at + 17], blen = get16(data + at + 18);
        if (!book || !day || day > max_day || !tlen || tlen >= READING_STATS_TITLE_MAX ||
            !blen || blen > 1024u || length - at - 20 < tlen + blen)
            goto failed;
        for (const reading_journal_record_t *p = cand.records; p; p = p->next) {
            if (p->book == book && p->day == day) goto failed;
        }
        reading_journal_record_t *r = stats_calloc(1, sizeof(*r));
        if (!r) goto failed;
        *tail = r;
        tail = &r->next;
        ++cand.count;
        r->book = book;
        r->day = (uint8_t)day;
        r->milliseconds = get32(data + at + 8);
        r->turns = get32(data + at + 12);
        r->start_pct = READING_STATS_PCT_UNKNOWN;
        r->end_pct = READING_STATS_PCT_UNKNOWN;
        at += 20;
        if (memchr(data + at, 0, tlen)) goto failed;
        memcpy(r->title, data + at, tlen);
        at += tlen;
        memcpy(r->visited, data + at, blen);
        at += blen;
        for (unsigned j = 0; j < blen; ++j) {
            for (uint8_t v = r->visited[j]; v; v &= (uint8_t)(v - 1u)) ++r->chapters;
        }
        if (!r->chapters) goto failed;
    }
    if (at != length) goto failed;
    if (month_out) {
        reading_stats_month_clear(month_out);
        *month_out = cand;
    } else {
        reading_stats_month_clear(&cand);
    }
    if (streak_out) *streak_out = streak;
    if (sequence) *sequence = get64(data + 8);
    return true;
failed:
    reading_stats_month_clear(&cand);
    return false;
}

bool reading_stats_import_legacy(reading_journal_model_t *model, reading_stats_month_t *target,
                                 const reading_stats_month_t *legacy_month,
                                 const reading_streak_t *legacy_streak, const reading_journal_date_t *today) {
    if (!model) return false;
    if (legacy_month && legacy_month->records) {
        reading_journal_date_t base;
        if (!target || target->month != legacy_month->month || !reading_stats_month_info(target->month, &base))
            return false;
        for (const reading_journal_record_t *r = legacy_month->records; r; r = r->next) {
            reading_stats_book_t *bk = NULL;
            for (unsigned i = 0; i < model->book_count; ++i) {
                if (model->books[i].legacy_book == r->book) { bk = &model->books[i]; break; }
            }
            if (!bk) bk = find_book_mut(model, r->book);
            uint64_t id = bk ? bk->book : r->book;
            if (bk && !bk->legacy_book) bk->legacy_book = r->book;
            const reading_journal_record_t *existing = target->records;
            while (existing && (existing->day != r->day || existing->book != id)) existing = existing->next;
            // 同一天同一本书优先保留 TF 上已有的行；重复导入不累计。/ Existing TF rows win; re-importing cannot double count.
            if (existing) continue;
            int32_t serial = base.serial + (int32_t)r->day - 1;
            if (target->count >= READING_JOURNAL_RECORDS || !ensure_month_listed(model, target->month)) return false;
            reading_stats_day_t *ds = upsert_day(model, serial);
            bk = upsert_book(model, id, NULL, bk ? NULL : r->title, 0, serial);
            reading_journal_record_t *row = ds && bk ? stats_alloc(sizeof(*row)) : NULL;
            if (!row) return false;
            *row = *r;
            row->book = id;
            if (!bk->legacy_book) bk->legacy_book = r->book;
            row->next = target->records;
            target->records = row;
            ++target->count;
            ds->milliseconds = add_sat32(ds->milliseconds, r->milliseconds);
            ds->turns = add_sat32(ds->turns, r->turns);
            ds->chapters = add_sat16(ds->chapters, r->chapters);
            ds->books = add_sat16(ds->books, 1);
            bk->total_ms = add_sat64(bk->total_ms, r->milliseconds);
            bk->total_turns = add_sat32(bk->total_turns, r->turns);
            bk->total_chapters = add_sat32(bk->total_chapters, r->chapters);
            bk->reading_days = add_sat16(bk->reading_days, 1);
        }
    }
    if (legacy_streak && legacy_streak->day) {
        reading_streak_t imported = *legacy_streak;
        int32_t end = imported.day > model->streak.day ? imported.day : model->streak.day;
        (void)streak_sync(&model->streak, end);
        (void)streak_sync(&imported, end);
        if (imported.before > model->streak.before) model->streak.before = imported.before;
        for (unsigned i = 0; i < READING_STREAK_DAYS; ++i)
            if (imported.milliseconds[i] > model->streak.milliseconds[i])
                model->streak.milliseconds[i] = imported.milliseconds[i];
    }
    if (today && today->serial && (!model->streak.day || model->streak.day <= today->serial)) {
        (void)streak_sync(&model->streak, today->serial);
    }
    // 已合并的每日明细优先；旧打卡窗口只为缺少明细的日期补值。
    // Merged day detail wins; the legacy streak fills only dates without detailed records.
    streak_rebuild_from_days(model, model->streak.day);
    return true;
}
