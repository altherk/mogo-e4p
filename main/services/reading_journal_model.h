/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：多月阅读统计、单书汇总、每日聚合、七日打卡及二进制编解码模型；不访问时钟或存储。
 * English: Multi-month reading statistics, per-book catalog, daily aggregates, streak and binary codecs, without clock or storage IO.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define READING_JOURNAL_CHAPTERS 8192
#define READING_JOURNAL_RECORDS 512
#define READING_JOURNAL_FILE_LIMIT (640u * 1024u)
#define READING_STATS_INDEX_LIMIT (512u * 1024u)
#define READING_STATS_MAX_BOOKS 512
#define READING_STATS_MAX_DAYS 4096
#define READING_STATS_MAX_MONTHS 256
#define READING_STATS_PATH_MAX 288
#define READING_STATS_TITLE_MAX 128
#define READING_STATS_PCT_UNKNOWN 0xFFu
#define READING_STREAK_DAYS 7
#define READING_STREAK_GOAL_MS (30u * 60000u)

typedef enum {
    READING_STATS_STYLE_HEATMAP = 0, ///< 16周热力图 / 16-week heatmap
    READING_STATS_STYLE_BAR = 1,     ///< 14天柱状图 / 14-day bar chart
    READING_STATS_STYLE_CURVE = 2,   ///< 30天趋势曲线 / 30-day trend curve
    READING_STATS_STYLE_COUNT = 3,
} reading_stats_style_t;

typedef enum {
    READING_STATS_SORT_RECENT = 0,   ///< 最近阅读 / Most recent
    READING_STATS_SORT_DURATION = 1, ///< 累计时长 / Total duration
    READING_STATS_SORT_TURNS = 2,    ///< 累计翻页 / Total turns
    READING_STATS_SORT_COUNT = 3,
} reading_stats_book_sort_t;

typedef struct {
    int year, month, day, weekday, days, first_weekday;
    int32_t serial;
} reading_journal_date_t;

typedef struct reading_journal_record {
    struct reading_journal_record *next;
    uint64_t book;
    uint32_t milliseconds, turns;
    uint16_t chapters;
    uint8_t day;
    uint8_t start_pct; ///< 当日首读整数百分比，0xFF表示未知。/ First integer pct of the day, or 0xFF if unknown.
    uint8_t end_pct;   ///< 当日末次整数百分比，0xFF表示未知。/ Last integer pct of the day, or 0xFF if unknown.
    char title[READING_STATS_TITLE_MAX];
    uint8_t visited[READING_JOURNAL_CHAPTERS / 8];
} reading_journal_record_t;

typedef struct {
    reading_journal_record_t *records;
    uint32_t month; ///< YYYYMM（如202612）。/ Year-month packed as YYYY*100+MM.
    unsigned count;
} reading_stats_month_t;

typedef struct {
    uint64_t book;
    uint64_t legacy_book; ///< 已导入的 KJR 书籍标识，供移动后重试去重。/ Imported KJR ID for deduplicating retries after moves.
    uint32_t file_size;
    uint64_t total_ms;
    uint32_t total_turns;
    uint32_t total_chapters;
    uint16_t reading_days;
    int32_t first_day; ///< 首读民用日序号。/ First civil day serial.
    int32_t last_day;  ///< 最近阅读民用日序号。/ Most recent civil day serial.
    uint8_t first_pct; ///< 首次记录整数进度，0xFF未知。/ Earliest integer pct, or 0xFF if unknown.
    uint8_t last_pct;  ///< 最近记录整数进度，0xFF未知。/ Latest integer pct, or 0xFF if unknown.
    char title[READING_STATS_TITLE_MAX];
    char path[READING_STATS_PATH_MAX];
} reading_stats_book_t;

typedef struct {
    int32_t serial;
    uint32_t milliseconds;
    uint32_t turns;
    uint16_t chapters;
    uint16_t books;
} reading_stats_day_t;

typedef struct {
    uint64_t book;
    uint64_t milliseconds;
    uint32_t turns;
    uint32_t chapters;
    uint16_t days;
    uint8_t start_pct;
    uint8_t end_pct;
    uint8_t last_day;
    char title[READING_STATS_TITLE_MAX];
} reading_stats_month_book_t;

typedef struct {
    uint32_t month;
    int32_t serial;
    uint32_t milliseconds;
    uint32_t turns;
    uint16_t chapters;
    uint8_t day;
    uint8_t start_pct;
    uint8_t end_pct;
} reading_stats_book_day_t;

typedef struct {
    bool valid;
    bool file_exists;
    reading_stats_book_t book;
    reading_stats_book_day_t *days; ///< 按serial升序排列的该书逐日记录。/ Daily rows for this book sorted by serial ascending.
    unsigned day_count;
    unsigned day_cap;
} reading_stats_book_detail_t;

typedef struct {
    int32_t day; ///< 七日窗口末日。/ Last civil day in the seven-day window.
    uint32_t before; ///< 窗口前一日结束的连续达标天数。/ Completed run ending immediately before the window.
    uint32_t milliseconds[READING_STREAK_DAYS]; ///< 逐日累计，封顶30分钟。/ Daily totals capped at thirty minutes.
} reading_streak_t;

typedef struct {
    bool valid;
    unsigned days;
    uint8_t dates[READING_STREAK_DAYS];
    uint32_t milliseconds[READING_STREAK_DAYS];
} reading_streak_view_t;

typedef struct {
    reading_stats_month_t active;
    reading_streak_t streak;
    reading_stats_book_t *books;
    unsigned book_count, book_cap;
    reading_stats_day_t *days;
    unsigned day_count, day_cap;
    uint32_t *months;
    unsigned month_count, month_cap;
} reading_journal_model_t;

typedef struct {
    uint64_t milliseconds;
    uint32_t turns, chapters;
    unsigned books, days;
} reading_journal_totals_t;

/// 按设备时区，未对时或越界返回false；周一为0。/ Device time zone; reject unsynced/out-of-range time; Monday is zero.
bool reading_journal_date(int64_t utc_ms, reading_journal_date_t *out);
/// 按民用日序号还原日期（2024-01-01..2099-12-31）。/ Convert a civil day serial back into calendar fields.
bool reading_stats_date_from_serial(int32_t serial, reading_journal_date_t *out);
/// 查询指定YYYYMM月份的日历信息（day固定为1）。/ Populate calendar metadata for a given YYYYMM (day=1).
bool reading_stats_month_info(uint32_t ym, reading_journal_date_t *out);
/// 按月份步进，越界返回0。/ Step a YYYYMM by delta_months; return 0 if out of valid 2024..2099 range.
uint32_t reading_stats_month_step(uint32_t ym, int delta_months);

void reading_stats_month_clear(reading_stats_month_t *m);
void reading_stats_book_detail_clear(reading_stats_book_detail_t *detail);
void reading_journal_clear(reading_journal_model_t *model);

/// 同步连续阅读窗口与当前活跃月份；跨月切换时清空active并保留历史索引与打卡。
/// Sync streak window and active month; month rollovers clear active while preserving index history and streak.
bool reading_journal_sync(reading_journal_model_t *model, const reading_journal_date_t *date);
/// 从现存活跃月明细补齐打卡窗口。/ Import known active-month totals into the streak window.
bool reading_journal_streak_import(reading_journal_model_t *model, const reading_journal_date_t *date);
/// 与正文采样共用毫秒，允许午夜尾段写入昨日。/ Use body-time samples and accept yesterday's midnight tail.
void reading_journal_streak_add(reading_journal_model_t *model, int32_t day, uint32_t milliseconds);
/// 只读纯视图；今日未达标时显示截至昨日的连续段。/ Pure view; an incomplete today retains the run through yesterday.
reading_streak_view_t reading_journal_streak_view(const reading_journal_model_t *model, const reading_journal_date_t *date);

uint64_t reading_journal_book_id(const char *path, uint32_t size);

/// 向单月模型追加/合并记录，支持起止整数进度（pct<0或>100视为未知）。
/// Add or merge a row in one month with integer progress (pct outside 0..100 means unknown).
bool reading_stats_month_add(reading_stats_month_t *m, unsigned day, uint64_t book,
                             const char *title, unsigned chapter, uint32_t milliseconds,
                             uint32_t turns, int pct, bool *new_row, bool *new_chapter);

/// 兼容旧签名：向活跃月添加记录（进度未知）。/ Legacy helper adding into active month with unknown progress.
bool reading_journal_add(reading_journal_model_t *model, unsigned day, uint64_t book,
                         const char *title, unsigned chapter, uint32_t milliseconds, uint32_t turns);

/// 完整写入一次阅读事件：同时更新活跃月明细、全历史日汇总、书目汇总、月份目录和连续打卡。
/// Record one reading event across active month, daily summary, book catalog, month directory and streak.
bool reading_stats_record(reading_journal_model_t *model, const reading_journal_date_t *date,
                          const char *path, const char *title, uint32_t file_size,
                          unsigned chapter, uint32_t milliseconds, uint32_t turns, int pct);

/// 在指定月分片记录事件，同时更新索引；失败不留下部分记录。/ Record into a specified shard and index together, or leave both unchanged.
bool reading_stats_record_in_month(reading_journal_model_t *model, reading_stats_month_t *month,
                                   const reading_journal_date_t *date, const char *path,
                                   const char *title, uint32_t file_size, unsigned chapter,
                                   uint32_t milliseconds, uint32_t turns, int pct);
/// 单月汇总：day=0汇总整月，day=1..31汇总指定日。/ Month totals (day=0) or single-day totals (day=1..31).
reading_journal_totals_t reading_stats_month_totals(const reading_stats_month_t *m, unsigned day);
const reading_journal_record_t *reading_stats_month_at(const reading_stats_month_t *m, unsigned day, unsigned index);
/// 按书聚合指定月份读过的书目，按最近阅读日降序、时长降序排列。/ Roll up distinct books in one month, newest then longest.
unsigned reading_stats_month_books(const reading_stats_month_t *m, unsigned offset,
                                  reading_stats_month_book_t *out, unsigned cap);

/// 活跃月快捷查询。/ Active-month convenience wrappers.
reading_journal_totals_t reading_journal_totals(const reading_journal_model_t *model, unsigned day);
const reading_journal_record_t *reading_journal_at(const reading_journal_model_t *model, unsigned day, unsigned index);

/// 索引快速只读查询（纯内存，无I/O）。/ Pure in-memory index queries without IO.
const reading_stats_day_t *reading_stats_find_day(const reading_journal_model_t *model, int32_t serial);
const reading_stats_book_t *reading_stats_find_book(const reading_journal_model_t *model, uint64_t book_id);
bool reading_stats_has_month(const reading_journal_model_t *model, uint32_t ym);
/// 返回排好序的书籍索引数组长度。/ Fill indices with sorted book positions and return the count.
unsigned reading_stats_sort_books(const reading_journal_model_t *model, reading_stats_book_sort_t sort,
                                  unsigned *indices, unsigned cap);
/// 在单书详情中查找某天记录。/ Look up one day's record inside a book detail snapshot.
const reading_stats_book_day_t *reading_stats_book_detail_find_day(const reading_stats_book_detail_t *detail,
                                                                   uint32_t ym, unsigned day);
/// 向单书详情追加单月内匹配的逐日记录。/ Append matching rows from one month into a book detail snapshot.
bool reading_stats_book_detail_append_month(reading_stats_book_detail_t *detail,
                                            const reading_stats_month_t *m, uint64_t book_id);

/// 在单月与索引中迁移书籍身份（改名或移分类时合并冲突记录）。
/// Relocate a book identity across a month shard and the master catalog, merging collisions safely.
bool reading_stats_relocate_month(reading_stats_month_t *m, uint64_t old_id, uint64_t new_id);
bool reading_stats_relocate_book(reading_journal_model_t *model, uint64_t old_id, uint64_t new_id,
                                 const char *new_path, uint32_t file_size);

/// 二进制编解码：总索引(MGS1)、月分片(MGM1)与旧版快照(KJR1/KJR2)。
/// Binary codecs: master index (MGS1), monthly shard (MGM1) and legacy snapshots (KJR1/KJR2).
size_t reading_stats_index_encode(const reading_journal_model_t *model, uint8_t *out, size_t capacity);
bool reading_stats_index_decode(reading_journal_model_t *model, const uint8_t *data, size_t length);
size_t reading_stats_month_encode(const reading_stats_month_t *m, uint8_t *out, size_t capacity);
bool reading_stats_month_decode(reading_stats_month_t *m, const uint8_t *data, size_t length);
bool reading_journal_decode_legacy(reading_stats_month_t *month_out, reading_streak_t *streak_out,
                                   uint64_t *sequence, const uint8_t *data, size_t length);
bool reading_stats_import_legacy(reading_journal_model_t *model, reading_stats_month_t *target,
                                 const reading_stats_month_t *legacy_month,
                                 const reading_streak_t *legacy_streak, const reading_journal_date_t *today);
