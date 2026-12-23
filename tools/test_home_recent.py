#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
"""Run the real home-entry cache decision against changing last-read paths."""
from pathlib import Path
import re
import subprocess
import tempfile

SOURCE = Path(__file__).resolve().parents[1] / "main/apps/app_dashboard.c"


def function(name):
    source = SOURCE.read_text(encoding="utf-8")
    match = re.search(r"^static [^\n]+\b" + name + r"\([^\n]*\) \{", source, re.M)
    assert match, name
    start, cursor, depth = match.start(), match.end(), 1
    while depth:
        if source[cursor] == "{":
            depth += 1
        elif source[cursor] == "}":
            depth -= 1
        cursor += 1
    return source[start:cursor]


UNIT = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define BOOK_STORE_PATH_MAX 288
#define ESP_ERR_NOT_FINISHED 7
typedef struct { char path[BOOK_STORE_PATH_MAX]; } home_book_t;
typedef struct { bool present, mounted; } board_sd_info_t;
typedef struct { int unused; } app_ctx_t;
typedef int esp_err_t;
static home_book_t s_current, s_recent[6];
static bool s_books_cache_valid,s_cached_sd_present,s_cached_sd_mounted,s_scan_pending,s_home_force_full_once;
static unsigned s_cached_store_revision,s_cover_generation;
static char s_cached_books_dir[128],s_cached_last_path[BOOK_STORE_PATH_MAX];
static bool s_manual_refresh_pending;
static char s_pending_open_path[BOOK_STORE_PATH_MAX];
static bool s_clock_pending,s_press_pending,s_cover_waiting;
static int64_t s_mini_after_ms;
static int64_t s_cover_retry_ms;
static bool s_streak_pending,s_weather_tomorrow[2];
static unsigned s_widget_dirty;
static int s_streak;
typedef struct {bool enabled;} weather_t;
static weather_t weather;
enum {APP_HOME_WIDGET_WEATHER,APP_HOME_WIDGET_MINI_LIBRARY,APP_HOME_WIDGET_READING};
static bool reading_widget=true;
static void mini_cancel(void){}
static void home_library_enter(void){}
static void app_weather_init(void){}
static void app_home_components_init(bool on){(void)on;}
static weather_t *app_weather_view(void){return &weather;}
static int64_t app_weather_now(void){return 0;}
static bool app_home_streak_visible(void){return true;}
static bool app_reading_journal_poll(void){return false;}
static const void *app_reading_journal_model(void){return NULL;}
static const void *app_reading_journal_today(void){return NULL;}
static int reading_journal_streak_view(const void *model,const void *today){(void)model;(void)today;return 0;}
static bool app_home_has_widget(int widget){return widget==APP_HOME_WIDGET_READING&&reading_widget;}
static bool ui_weather_prepare(void){return true;}
static void ui_weather_release_backgrounds(void){}
static void ui_weather_sync(const void *v, int64_t now){(void)v;(void)now;}
static uint32_t s_cached_progress_revision=UINT32_MAX;
static int s_cover_next,scans,refreshes,probes;
static char latest[BOOK_STORE_PATH_MAX];
static esp_err_t board_sd_get_info(board_sd_info_t *out){*out=(board_sd_info_t){.present=true,.mounted=true};return 0;}
static unsigned book_store_revision(void){return 7;}
static const char *app_settings_books_dir(void){return "/sdcard/books";}
static bool app_settings_home_full_refresh(void){return false;}
static bool book_progress_last_path(char *out,size_t cap){snprintf(out,cap,"%s",latest);return latest[0]!=0;}
static void home_cover_generation_begin(void){s_cover_generation=1;}
// 进度序号随每次进入推进，模拟离开期间发生过的进度写入。
// The progress serial advances per entry, modeling progress writes while the page was away.
static uint32_t progress_serial;
static uint32_t book_progress_revision(void){return ++progress_serial;}
static void avatar_prepare_state(void){}
static char s_excerpt[240];
static const char *quote="old excerpt";
static unsigned excerpt_loads;
static home_book_t *featured(void){return &s_current;}
static bool book_excerpt_load(const char *path,char *out){assert(!strcmp(path,latest));++excerpt_loads;snprintf(out,sizeof(s_excerpt),"%s",quote);return true;}
static void rp_boot_mark(const char *name){(void)name;}
static void scan_books(void){++scans;snprintf(s_current.path,sizeof(s_current.path),"%s",latest);}
static void refresh_progress(void){++refreshes;}
static void restore_cover_cache(void){}
static void board_sd_start_probe(void){++probes;}
static void ui_header_bg_sync(void){}
'''
UNIT += function("remember_scan_state") + "\n" + function("refresh_excerpt") + "\n" + function("on_enter")
UNIT += r'''
int main(void){
    app_ctx_t ctx={0};
    s_manual_refresh_pending=true;strcpy(s_pending_open_path,"/sdcard/books/prior.epub");
    strcpy(latest,"/sdcard/books/old.epub");on_enter(&ctx);
    assert(scans==1&&probes==1&&!strcmp(s_current.path,latest));
    strcpy(latest,"/sdcard/books/new.epub");on_enter(&ctx);
    assert(scans==2&&probes==1&&!s_scan_pending&&!strcmp(s_current.path,latest));
    quote="new excerpt";
    on_enter(&ctx);
    assert(!s_manual_refresh_pending&&!s_pending_open_path[0]);
    assert(scans==2&&refreshes==1&&probes==1);
    assert(excerpt_loads==3&&!strcmp(s_excerpt,quote));
    latest[0]=0;on_enter(&ctx);
    assert(scans==3&&!s_current.path[0]);
    reading_widget=false;s_scan_pending=true;strcpy(latest,"/sdcard/books/hidden-widget.epub");on_enter(&ctx);
    assert(scans==3&&excerpt_loads==4&&!s_scan_pending&&s_mini_after_ms==INT64_MAX);
    reading_widget=true;on_enter(&ctx);assert(scans==4&&excerpt_loads==5);
    puts("home_recent: last-read invalidation without reprobe and no resume IO when the widget is disabled");
}
'''

with tempfile.TemporaryDirectory(prefix="home-recent-") as temp:
    source = Path(temp) / "test.c"
    binary = Path(temp) / "test"
    source.write_text(UNIT, encoding="utf-8")
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
