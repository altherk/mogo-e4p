"""票根字体上下文与浅睡恢复，使用真实切换函数。/ Actual ticket font switching and light-wake restoration.
SPDX-License-Identifier: Apache-2.0
"""
from pathlib import Path
import subprocess
import tempfile
from home_cover_cache_host_test import function
ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / 'main/services/app_font_context.c'
unit = r'''
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define ESP_OK 0
typedef int esp_err_t;
#define TTF_FONT_PATH_MAX 288
#define TTF_FONT_BUILTIN "builtin"
#define FONT_REJECT_RETRY_US (30 * 1000 * 1000)
typedef struct {char path[288];bool reading;bool stashed;} app_lock_font_t;
typedef struct {char path[288];} ttf_font_item_t;
static bool s_reading,s_reading_antialias_suppressed,system_face,system_scale,recovery;
static char s_rejected[TTF_FONT_PATH_MAX],corrupt[288];
static time_t s_rejected_mtime;
static off_t s_rejected_size;
static int64_t s_rejected_us,mock_us;
static int64_t esp_timer_get_time(void){return mock_us;}
static int stroke,reading_weight=2;
static unsigned cache_clears;
static int app_settings_book_weight_fine(void){return reading_weight;}
static void ttf_set_stroke_adjust_fine(int level){if(stroke!=level)++cache_clears;stroke=level;}
static void ttf_set_stroke_adjust_fine_scoped(int level){stroke=level;}
static void ttf_set_stroke_adjust(int level){ttf_set_stroke_adjust_fine(level*16);}
typedef enum { APP_BOOK_AA_OFF, APP_BOOK_AA_STANDARD, APP_BOOK_AA_WEAK } app_book_antialias_t;
static app_book_antialias_t reading_aa=APP_BOOK_AA_OFF;
static bool aa=true;
static app_book_antialias_t app_settings_book_antialias(void){return reading_aa;}
static void ttf_set_antialias(bool enabled){aa=enabled;}
static char chosen[288]="/fonts/system.ttf",reader[288]="/fonts/reader.ttf",active[288]="builtin",missing[288],io_error[288];
static char stashed_face[288];
static bool stashed_valid,can_stash=true,needs_reload;
static unsigned opens,stream_opens,push_calls,pop_calls;
static int mock_stat(const char *path,struct stat *st){
 if(!*path || !strncmp(path,"/absent/",8) || !strcmp(path,missing)){errno=ENOENT;return -1;}
 if(*io_error && !strcmp(path,io_error)){errno=EIO;return -1;}
 memset(st,0,sizeof(*st));st->st_mode=S_IFREG;st->st_size=100;st->st_mtime=1;return 0;
}
#define stat(path,st) mock_stat(path,st)
static bool pico_boot_recovery(void){return recovery;}
static const char *app_settings_system_font_path(void){return chosen;}
static const char *app_settings_font_path(void){return reader;}
static const char *app_settings_fonts_dir(void){return "/absent/fonts";}
static bool ttf_font_ready(void){return active[0]!=0;}
static bool ttf_font_needs_reload(void){return active[0]!=0&&needs_reload;}
static bool retry_candidate_fails;
static bool ttf_font_retry_source(void){
 if(!needs_reload)return false;
 ++opens;if(retry_candidate_fails)return false;needs_reload=false;return true;
}
static const char *ttf_font_path(void){return active;}
static bool ttf_font_is_builtin(void){return !strcmp(active,"builtin");}
static bool ttf_font_path_is_builtin(const char *path){return !*path||!strcmp(path,"builtin");}
static int ttf_font_count(void){return 0;}
static void ttf_font_scan(void){}
static const ttf_font_item_t *ttf_font_item(int index){(void)index;return NULL;}
static bool ttf_font_open_io_error(void){return false;}
static int ttf_font_open(const char *path){++opens;if(!strcmp(path,missing)||!strcmp(path,corrupt)){active[0]=0;return -1;}snprintf(active,sizeof(active),"%s",path);needs_reload=false;return ESP_OK;}
static int ttf_font_open_stream(const char *path){++stream_opens;return ttf_font_open(path);}
static int ttf_font_open_builtin(void){return ttf_font_open("builtin");}
static int ttf_font_push_stream(const char *path,bool *stashed){
 ++push_calls;if(stashed)*stashed=false;
 if(can_stash&&!stashed_valid&&active[0]){
  if(!strcmp(path,missing)||!strcmp(path,corrupt))return -1;
  snprintf(stashed_face,sizeof(stashed_face),"%s",active);stashed_valid=true;
  snprintf(active,sizeof(active),"%s",path);if(stashed)*stashed=true;return ESP_OK;
 }
 if(!strcmp(path,missing)||!strcmp(path,corrupt)){active[0]=0;return -1;}
 snprintf(active,sizeof(active),"%s",path);return ESP_OK;
}
static bool ttf_font_pop_stashed(void){
 ++pop_calls;if(!stashed_valid)return false;
 snprintf(active,sizeof(active),"%s",stashed_face);stashed_face[0]=0;stashed_valid=false;return true;
}
static void app_font_release_reader_panel(void){}
static void ui_text_set_system_font(bool on){system_face=on;}
static void ui_text_set_system_scale(bool on){system_scale=on;}
static void ui_nav_status_font_context(bool reading,bool changed){(void)changed;assert(reading==s_reading);}
'''
for name in ('font_file', 'live_face', 'system_path', 'activate_face', 'activate', 'activate_stream', 'app_font_activate_system', 'reading_antialias_enabled',
             'app_font_suppress_reading_antialias', 'app_font_activate_reading',
             'app_font_retry_active', 'app_font_begin_lock', 'app_font_end_lock'):
    unit += function(name, FONT) + '\n'
unit += r'''
int main(void){
 app_lock_font_t saved;
 // 缺失字体可重复尝试，但不会重载内建或报告变化。/ Retry missing fonts without reloading built-in or reporting changes.
 strcpy(missing,chosen);unsigned first=opens;
 assert(!app_font_activate_system()&&ttf_font_is_builtin()&&opens==first);
 assert(!app_font_retry_active()&&ttf_font_is_builtin()&&opens==first);
 missing[0]=0;unsigned stream_before=stream_opens;
 assert(app_font_retry_active()&&!strcmp(active,chosen)&&stream_opens==stream_before+1);
 assert(!app_font_retry_active());

 // 阅读页锁屏流式借用系统字体并暂存 0 号槽，解锁零重开且不清空字形缓存。
 // Reader lock borrows a stream-only system face while stashing slot 0; wake restores with zero reopens and no cache clears.
 stream_before=stream_opens;
 app_font_activate_reading();assert(s_reading&&!system_face&&!system_scale&&!strcmp(active,reader)&&stroke==reading_weight&&!aa&&stream_opens==stream_before);
 unsigned opens_before=opens,clears_before=cache_clears,pushes_before=push_calls,pops_before=pop_calls;
 app_font_begin_lock(&saved);assert(!s_reading&&system_face&&system_scale&&!strcmp(active,chosen)&&stroke==0&&aa);
 assert(saved.reading&&saved.stashed&&!strcmp(saved.path,reader)&&push_calls==pushes_before+1&&opens==opens_before&&cache_clears==clears_before);
 // 嵌套锁屏（定时关机）同路径短路，不覆盖外层暂存槽。/ Nested lock (timed shutdown) short-circuits on the same face without clobbering the outer stash.
 app_lock_font_t nested;
 app_font_begin_lock(&nested);assert(!nested.stashed&&push_calls==pushes_before+1&&opens==opens_before);
 app_font_end_lock(&nested);assert(stashed_valid&&!strcmp(active,chosen));
 app_font_end_lock(&saved);assert(s_reading&&!system_face&&!system_scale&&!strcmp(active,reader)&&stroke==reading_weight&&!aa);
 assert(pop_calls==pops_before+1&&opens==opens_before&&cache_clears==clears_before&&!stashed_valid);
 // 系统页锁屏已是同路径：零推栈、零重开。/ System page already on system face: zero pushes and zero opens.
 app_font_activate_system();unsigned before=opens;pushes_before=push_calls;
 app_font_begin_lock(&saved);assert(!s_reading&&system_face&&system_scale&&!strcmp(active,chosen)&&stroke==0&&!saved.stashed);
 app_font_end_lock(&saved);assert(!s_reading&&system_face&&system_scale&&!strcmp(active,chosen)&&opens==before&&push_calls==pushes_before);
 // 低内存回退（无法暂存）与锁屏期间失卡（暂存槽被卸）均走回退重开；缺失阅读字体安全退回内建。
 // Both low-PSRAM fallback (not stashed) and media-lost unload during lock fall back to activate() and builtin when missing.
 can_stash=false;app_font_activate_reading();app_font_begin_lock(&saved);assert(!saved.stashed);strcpy(missing,reader);
 app_font_end_lock(&saved);assert(s_reading&&!system_face&&!system_scale&&ttf_font_is_builtin());
 can_stash=true;missing[0]=0;app_font_activate_reading();app_font_begin_lock(&saved);assert(saved.stashed);
 stashed_valid=false;strcpy(missing,reader);
 app_font_end_lock(&saved);assert(s_reading&&!system_face&&!system_scale&&ttf_font_is_builtin());
 // 临时锁屏字体损坏失败时保留已暂存的阅读字体，不回退内建。
 // A corrupt lock face keeps the stashed reader face intact without dropping to built-in.
 missing[0]=0;app_font_activate_reading();strcpy(corrupt,chosen);
 app_font_begin_lock(&saved);assert(!saved.stashed&&!stashed_valid&&!strcmp(active,reader));
 app_font_end_lock(&saved);assert(s_reading&&!strcmp(active,reader));
 corrupt[0]=0;s_rejected[0]=0;
 strcpy(missing,chosen);app_font_begin_lock(&saved);assert(ttf_font_is_builtin()&&!system_face&&system_scale);
 assert(!strcmp(chosen,"/fonts/system.ttf")&&!strcmp(reader,"/fonts/reader.ttf"));
 app_font_end_lock(&saved);assert(s_reading&&!system_face&&!system_scale&&!strcmp(active,reader));
 missing[0]=chosen[0]=0;app_font_begin_lock(&saved);assert(ttf_font_is_builtin()&&!system_face&&system_scale);
 app_font_end_lock(&saved);assert(s_reading&&!system_scale&&!strcmp(active,reader));
 // 已装载的字体从卡上消失：重试不碰卡也不换内建，多次重试保持稳定。/ A face already loaded when its card file disappears: the retry never touches the card or swaps to built-in, and repeats stay stable.
 strcpy(reader,"/fonts/reader.ttf");missing[0]=0;app_font_activate_reading();strcpy(missing,reader);
 before=opens;assert(!app_font_retry_active()&&!ttf_font_is_builtin()&&!strcmp(active,reader)&&opens==before);
 for(int i=0;i<100;++i)assert(!app_font_retry_active()&&!ttf_font_is_builtin()&&!strcmp(active,reader)&&opens==before);
 missing[0]=0;assert(!app_font_retry_active()&&!ttf_font_is_builtin()&&!strcmp(active,reader)&&opens==before);strcpy(corrupt,reader);active[0]=0;
 // 未装载时重试仍会校验：打开失败回退内建并记住拒绝，清掉拒绝后重新装载。/ With nothing loaded the retry validates again: a failed open falls back to built-in and is remembered; clearing it reloads.
 assert(app_font_retry_active()&&ttf_font_is_builtin());before=opens;
 for(int i=0;i<100;++i)assert(!app_font_retry_active()&&opens==before);
 corrupt[0]=0;s_rejected[0]=0;assert(app_font_retry_active()&&!ttf_font_is_builtin()&&!strcmp(active,reader));
 // 系统字体同样不因卡读失败换内建；保存的选择不被覆盖。/ The system face is not swapped to built-in by a card read failure either; saved choices stay untouched.
 strcpy(chosen,"/fonts/system.ttf");app_font_activate_system();strcpy(missing,chosen);
 before=opens;assert(!app_font_retry_active()&&!ttf_font_is_builtin()&&!strcmp(active,chosen)&&opens==before);
 for(int i=0;i<100;++i)assert(!app_font_retry_active()&&!ttf_font_is_builtin()&&!strcmp(active,chosen)&&opens==before);
 missing[0]=0;
 assert(!strcmp(chosen,"/fonts/system.ttf")&&!strcmp(reader,"/fonts/reader.ttf"));
 // 卡上读错（EIO）不是文件缺失：保留当前字体，不掉内建也不拉黑。
 // A card read error (EIO) is not a missing file: keep the live face, no built-in and no blacklist.
 strcpy(io_error,reader);before=opens;
 assert(!app_font_activate_reading());
 assert(!ttf_font_is_builtin()&&!strcmp(active,chosen)&&opens==before&&!s_rejected[0]);
 io_error[0]=0;assert(app_font_activate_reading()&&!strcmp(active,reader));
 // 拉黑会过期：卡恢复后同一文件重新尝试，不必等用户换字体。
 // A rejection expires: the same file is retried once the card recovers, without user action.
 strcpy(corrupt,reader);active[0]=0;mock_us=0;s_rejected[0]=0;
 assert(app_font_retry_active()&&ttf_font_is_builtin());
 corrupt[0]=0;
 assert(!app_font_retry_active()&&ttf_font_is_builtin());
 mock_us=FONT_REJECT_RETRY_US+1;
 assert(app_font_retry_active()&&!ttf_font_is_builtin()&&!strcmp(active,reader));
 strcpy(chosen,"/fonts/system.ttf");recovery=true;
 app_font_begin_lock(&saved);assert(ttf_font_is_builtin()&&!system_face);app_font_end_lock(&saved);
 // 夜间覆盖不得写回偏好；字体重试、目录往返和锁屏不得打开正文抗锯齿。
 // The temporary override leaves preferences intact and survives font retry, TOC round trips and lock/wake.
 recovery=false;reading_aa=APP_BOOK_AA_WEAK;app_font_activate_reading();assert(aa);
 app_font_suppress_reading_antialias(true);assert(!aa&&reading_aa==APP_BOOK_AA_WEAK);
 app_font_retry_active();assert(!aa);
 app_font_activate_system();assert(aa);
 app_font_activate_reading();assert(!aa);
 app_font_begin_lock(&saved);assert(aa);
 app_font_end_lock(&saved);assert(!aa&&reading_aa==APP_BOOK_AA_WEAK);
 app_font_suppress_reading_antialias(false);assert(aa&&reading_aa==APP_BOOK_AA_WEAK);
 reading_aa=APP_BOOK_AA_OFF;app_font_activate_reading();assert(!aa);
 app_font_suppress_reading_antialias(true);app_font_suppress_reading_antialias(false);assert(!aa&&reading_aa==APP_BOOK_AA_OFF);
 // 普通激活不抢跑；候选失败不拉黑、不改路径，下一次安全边界才提交。
 // Normal activation does not preempt retry; a failed candidate preserves the path, with a later boundary committing it.
 strcpy(reader,"/fonts/reader.ttf");missing[0]=0;app_font_activate_reading();
 before=opens;needs_reload=true;retry_candidate_fails=true;
 assert(!app_font_activate_reading()&&opens==before&&needs_reload);
 assert(!app_font_retry_active()&&opens==before+1&&needs_reload&&!strcmp(active,reader)&&!s_rejected[0]);
 retry_candidate_fails=false;
 assert(app_font_retry_active()&&opens==before+2&&!needs_reload&&!strcmp(active,reader));
 assert(!app_font_retry_active()&&opens==before+2);
 app_font_begin_lock(NULL);app_font_end_lock(NULL);
 puts("PASS: tickets from reader/system use the same system face/scale; wake restores reader context; missing card/font falls back safely without overwriting saved choices");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
    c, exe = Path(folder) / 'test.c', Path(folder) / 'test'
    c.write_text(unit)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    str(c), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
