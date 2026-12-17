/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/// 离线公农历与民俗数据，公历支持2000–2099年。/ Offline solar/lunar and folk data for 2000–2099.
typedef struct {
    int year, month, day, weekday, days, first_weekday;
    int lunar_year, lunar_month, lunar_day;
    int year_cycle, month_cycle, day_cycle;
    const char *yi, *ji, *wealth, *clash, *sha;
    /// 日粒度民俗方位、神煞与建除，沿用固定源的默认流派。/ Civil-day folk directions, spirits and officer using the pinned source's default school.
    const char *joy, *fortune, *auspicious, *inauspicious, *officer, *guardian, *guardian_type;
    /// 词表展开后的宜忌与神煞缓冲，由 yi/ji/auspicious/inauspicious 指向。/ Expanded token buffers backing yi, ji, auspicious and inauspicious.
    char yi_buf[240], ji_buf[240], auspicious_buf[112], inauspicious_buf[112];
} calendar_date_t;
/// 输入设备本地时间的公历日期；非法日期返回false并清空输出。/ Accept a local civil date; clear output and return false for invalid dates.
bool calendar_date(int year, int month, int day, calendar_date_t *out);
/// UTC毫秒转设备本地时间；未校准的产品时钟（2024年前）不显示假日期。/ Convert UTC milliseconds to local time; reject uncalibrated product clocks before 2024.
bool calendar_from_utc(int64_t milliseconds, calendar_date_t *out);
/// 格式化农历日期或月历格短标签，节气优先。/ Format lunar date or short grid label, preferring solar terms.
void calendar_lunar_text(const calendar_date_t *date, bool short_label, char *out, unsigned capacity);
/// 干支和当月两节气。/ Stem/branch names and the month's two solar terms.
const char *calendar_cycle_name(int cycle);
const char *calendar_term(int year, int month, int which, int *day);
/// 返回指定本地公历日期所处的节气序号（0=立春..23=大寒），非法日期返回 -1。/ Return the active solar term index (0=Lichun..23=Dahan) for a local civil date, or -1 if invalid.
int calendar_solar_term_for_date(int year, int month, int day);
/// 按 UTC 毫秒换算设备本地时间后返回当前节气序号（0=立春..23=大寒），未校准时钟返回 -1。/ Return the active solar term index (0=Lichun..23=Dahan) from UTC milliseconds in local time, or -1 if uncalibrated.
int calendar_solar_term_from_utc(int64_t milliseconds);
const char *calendar_month_name(int month);
