#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：实际正文计时门槛、空闲保存及锁屏收尾。/ English: Regress actual body timing, idle persistence and pre-lock flush."""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / "main/apps/app_book.c"
turn = function("turn_page", BOOK)
assert turn.index("const int prior_pct") < turn.index("reader_controller_turn(")
assert turn.index("track_ticket_stats_at(ctx, false, (unsigned)prior_chapter, prior_pct)") < turn.index("app_reading_journal_record(")
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "book_file_path.h"
#define ESP_OK 0
enum {READING,SHELF,CATEGORIES,SEARCH,PRESET_RENAME,OPENING};
enum {READER_PANEL_NONE,READER_PANEL_TOOLS,READER_PANEL_SETTINGS,READER_PANEL_BACKGROUND,READER_PANEL_TYPOGRAPHY_PRESETS};
typedef struct {int64_t now_ms;} app_ctx_t;
static int s_reader_slider;
static int s_view=READING,s_reader_panel=READER_PANEL_NONE;
#define s_toolbar (s_reader_panel!=READER_PANEL_NONE)
static const char *s_text="text";
static int64_t s_stats_last_ms,s_stats_activity_ms;
static uint32_t s_stats_pending_ms,s_session_read_ms,s_stats_pending_turns;
static struct {struct {char path[128],title[128];uint32_t file_size;}book;struct {unsigned chapter,page;}position;}s_reader_session={.book={"/book.epub","Book",500},.position={3,2}};
static uint32_t journal_ms,ticket_seconds,ticket_turns;
static unsigned records,polls,flushes,latest,saves,overlay_calls,live_sets;
static bool overlay_saved_after;
static bool ticket_ok=true;
typedef struct {bool active;char path[288];uint32_t file_size;uint16_t chapter;uint8_t pct;uint32_t pending_seconds;uint32_t pending_turns;} book_ticket_live_t;
static book_ticket_live_t live_snapshot;
static void book_ticket_set_live(const book_ticket_live_t *live){++live_sets;if(!live)memset(&live_snapshot,0,sizeof(live_snapshot));else live_snapshot=*live;}
static size_t book_layout_page_count(void){return 10;}
static int percent(size_t page){return (int)(page*10+25);}
static void copy_text(char *dst,size_t cap,const char *src){snprintf(dst,cap,"%s",src);}
typedef struct {bool dirty,progress_saved;uint32_t persisted_revision;} pending_progress_t;
static pending_progress_t mock_pending={.dirty=false,.progress_saved=true,.persisted_revision=1};
static uint32_t mock_revision=1;
static pending_progress_t *pending_find(const char *path){(void)path;return &mock_pending;}
static uint32_t book_progress_revision(void){return mock_revision;}
static int book_ticket_record(uint32_t seconds,uint32_t turns){if(!ticket_ok)return 1;ticket_seconds+=seconds;ticket_turns+=turns;return 0;}
static void app_reading_journal_record(const char *path,const char *title,uint32_t size,unsigned chapter,uint32_t ms,uint32_t turns,int pct){
    assert(!strcmp(path,"/book.epub")&&!strcmp(title,"Book")&&size==500&&chapter==3&&!turns&&pct==45);journal_ms+=ms;++records;
}
static bool app_reading_journal_poll(void){++polls;return false;}
static bool app_reading_journal_flush(void){++flushes;return true;}
static void reader_indent_hold_cancel(void){}
static bool auto_turn_active;
static void reader_auto_turn_stop(void){auto_turn_active=false;}
static int s_category_ui;
static unsigned category_suspends;
static void book_category_ui_suspend(int *ui){assert(ui==&s_category_ui);++category_suspends;}
static int s_search_parent;
static bool s_shelf_selecting;
static unsigned keyboard_ends,category_resets,selections_cleared,shelf_sorts,shelf_restores;
static void ui_keyboard_end(void){++keyboard_ends;}
static unsigned preset_resets;
static void reader_presets_reset_state(bool clear_cache){assert(!clear_cache);++preset_resets;}
static void set_reader_view(int view){s_view=view;}
static void category_reset(void){++category_resets;}
static void clear_selection(void){++selections_cleared;}
static void sort_shelf(app_ctx_t *ctx){(void)ctx;++shelf_sorts;}
static void shelf_category_restore(app_ctx_t *ctx){(void)ctx;++shelf_restores;}
static bool s_shelf_key_mode,s_shelf_key_paint_pending;
static void reader_motion_after_sleep(void) {}
static int s_shelf_key_delta,s_shelf_key_pressed,s_shelf_categories;
static void shelf_category_remember(app_ctx_t *ctx){(void)ctx;}
static void book_shelf_categories_menu_close(int *value){(void)value;}
static void lock_draw(void){}
static void invalidate_prep(void){}
static void dictionary_cancel(void){}
static unsigned bg_sheet_closes;
static bool chapter_scrubber_open;
static void reader_chapter_scrubber_reset(void){chapter_scrubber_open=false;}
static void ui_reader_bg_sheet_close(void){++bg_sheet_closes;}
static int s_orientation;
static void reader_orientation_cancel(int *state){(void)state;}
static bool on_system_overlay_opts(app_ctx_t *ctx,bool save_after){(void)ctx;++overlay_calls;overlay_saved_after=save_after;return false;}
static void unlock_draw(void){}
static void reader_open_finish_pending(app_ctx_t *ctx,bool success){(void)ctx;(void)success;}
static void save_progress(void){++saves;mock_pending.dirty=false;mock_pending.progress_saved=true;mock_pending.persisted_revision=mock_revision;}
static int book_progress_set_last_path(const char *p){assert(!strcmp(p,"/book.epub"));++latest;++mock_revision;return ESP_OK;}
'''
unit += function("reader_progress_set_last_before_lock", BOOK.parent.parent / "book/reader_progress_queue.c") + "\n"
unit += "\n".join(function(name, BOOK) for name in ("flush_ticket_stats", "track_ticket_stats_at", "track_ticket_stats_impl", "track_ticket_stats", "before_lock", "lock_persist"))
unit += r'''
int main(void){
    app_ctx_t ctx={.now_ms=2000};s_stats_last_ms=s_stats_activity_ms=1000;
    track_ticket_stats(&ctx);assert(journal_ms==1000&&records==1&&s_stats_pending_ms==1000&&s_session_read_ms==1000);
    for(int panel=READER_PANEL_TOOLS;panel<=READER_PANEL_TYPOGRAPHY_PRESETS;++panel){
        s_reader_panel=panel;ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==1000&&polls==(unsigned)(panel-READER_PANEL_TOOLS+1));
    }
    s_reader_panel=READER_PANEL_NONE;s_stats_activity_ms=ctx.now_ms;
    ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==2000);
    ctx.now_ms+=5001;track_ticket_stats(&ctx);assert(journal_ms==2000);
    ctx.now_ms+=300000;track_ticket_stats(&ctx);assert(journal_ms==2000);
    unsigned old_polls=polls;ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==2000&&polls==old_polls+1);
    s_stats_last_ms=0;s_stats_activity_ms=ctx.now_ms;ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==2000);
    ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==3000);
    ctx.now_ms-=500;track_ticket_stats(&ctx);assert(journal_ms==3000);
    s_view=SHELF;ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==3000);
    s_view=READING;s_text=NULL;ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==3000);
    s_text="text";s_stats_activity_ms=ctx.now_ms;ctx.now_ms+=1000;s_stats_pending_turns=5;
    // 出图前 before_lock 仅结算内存并发布实时快照，不触发任何写盘或手账轮询；lock_persist 统一提交并同步版本。
    // Pre-present before_lock settles memory and publishes the live snapshot with zero writes/polls; lock_persist commits and syncs revision.
    unsigned polls_before=polls;
    s_reader_panel=READER_PANEL_BACKGROUND;
    auto_turn_active=chapter_scrubber_open=true;
    before_lock(&ctx);
    assert(!auto_turn_active&&!chapter_scrubber_open);
    assert(s_reader_panel==READER_PANEL_NONE&&bg_sheet_closes==1);
    assert(journal_ms==4000&&!saves&&!flushes&&!latest&&polls==polls_before&&!ticket_seconds&&!s_stats_last_ms);
    assert(overlay_calls==1&&!overlay_saved_after);
    assert(live_snapshot.active&&!strcmp(live_snapshot.path,"/book.epub")&&live_snapshot.file_size==500);
    assert(live_snapshot.chapter==3&&live_snapshot.pct==45&&live_snapshot.pending_seconds==4&&live_snapshot.pending_turns==5);
    lock_persist(&ctx);
    assert(saves==1&&flushes==1&&latest==1&&ticket_seconds==4&&ticket_turns==5&&!live_snapshot.active);
    assert(mock_pending.persisted_revision==mock_revision);
    ctx.now_ms+=100000;track_ticket_stats(&ctx);assert(journal_ms==4000);
    ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(journal_ms==5000);
    s_stats_pending_ms=29999;ctx.now_ms+=1000;track_ticket_stats(&ctx);assert(ticket_seconds>=34&&s_stats_pending_ms==999);
    ticket_ok=false;s_stats_pending_ms=30000;s_stats_pending_turns=2;flush_ticket_stats();assert(s_stats_pending_ms==30000&&s_stats_pending_turns==2);
    ticket_ok=true;flush_ticket_stats();assert(!s_stats_pending_ms&&!s_stats_pending_turns&&ticket_turns==7);
    uint32_t before_category=journal_ms;
    s_view=CATEGORIES;s_text=NULL;before_lock(&ctx);assert(category_suspends==1&&journal_ms==before_category&&flushes==1&&!live_snapshot.active);
    lock_persist(&ctx);assert(flushes==2);
    assert(s_view==SHELF&&keyboard_ends==1&&category_resets==1&&selections_cleared==1&&shelf_sorts==1&&shelf_restores==1);
    s_view=SEARCH;s_search_parent=CATEGORIES;before_lock(&ctx);
    assert(s_view==SHELF&&category_suspends==2&&keyboard_ends==2&&category_resets==2);
    s_view=SHELF;s_shelf_selecting=true;before_lock(&ctx);
    assert(!s_shelf_selecting&&s_view==SHELF&&category_suspends==3&&selections_cleared==3&&shelf_restores==3);
    strcpy(s_reader_session.book.path,"/sdcard/highlights/Book.txt");s_text="note";
    lock_persist(&ctx);assert(latest==1);
    strcpy(s_reader_session.book.path,"/book.epub");s_reader_session.position.chapter=4;s_reader_session.position.page=0;
    s_view=READING;s_text="text";s_reader_panel=READER_PANEL_NONE;
    s_stats_last_ms=s_stats_activity_ms=ctx.now_ms;ctx.now_ms+=400;
    uint32_t before_turn=journal_ms;track_ticket_stats_at(&ctx,false,3,45);
    assert(journal_ms==before_turn+400 && s_stats_last_ms==ctx.now_ms);
    s_view=PRESET_RENAME;s_reader_panel=READER_PANEL_TYPOGRAPHY_PRESETS;s_stats_last_ms=0;
    const unsigned prior_keyboard_ends=keyboard_ends;
    before_lock(&ctx);
    assert(preset_resets==1&&keyboard_ends==prior_keyboard_ends+1);
    assert(s_view==READING&&s_reader_panel==READER_PANEL_NONE);
    puts("PASS: actual reader timing excludes panels/shelf/unloaded/sleep/backward/gapped/idle intervals; before_lock is write-free with live snapshot and lock_persist commits cleanly");
}
'''
with tempfile.TemporaryDirectory(prefix="journal-reader-") as directory:
    work = Path(directory)
    env, compiler = toolchain(work)
    source, binary = work / "test.c", work / "test"
    source.write_text(unit)
    subprocess.run(compiler + ["-std=gnu11", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-I", str(ROOT / "main/book"), str(source), "-o", str(binary)], env=env, check=True)
    subprocess.run([str(binary)], env=env, check=True)
