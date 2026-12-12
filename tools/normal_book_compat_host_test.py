#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
"""中文：普通版拒绝历史中的非本地书源，继续阅读/开书不被无效清单占用。
English: Unsupported history sources must not occupy ordinary shelf, Home or open requests.
"""
from pathlib import Path
import subprocess
import sys
import tempfile
from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
reader = ROOT / 'main/apps/app_book.c'
home = ROOT / 'main/apps/app_dashboard.c'
unit = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <dirent.h>
#include <time.h>
#include "book_file_path.h"
#include "book_shelf_model.h"
#define BOOK_STORE_PATH_MAX 288
#define NVS_READONLY 0
#define SHELF_HIDDEN_NS "rp_shelf_hide"
#define ESP_OK 0
typedef int esp_err_t;
#define ESP_FAIL (-1)
typedef int nvs_handle_t;
typedef struct {int leaf;} app_ctx_t;
typedef struct {uint32_t file_size;uint16_t chapter;uint32_t byte_off;uint8_t px,pct;uint32_t last_open_s;} book_progress_t;
typedef bool (*book_progress_visit_fn)(const char*,const book_progress_t*,void*);
typedef struct {char path[288];book_progress_t progress;} saved_t;
static saved_t records[5];
static char last[288],books_root[288];
static unsigned revision=1,s_progress_revision;
static int reserves,sorts;
static int nvs_open(const char *ns,int mode,nvs_handle_t *h){(void)ns;assert(mode==0);*h=1;return ESP_OK;}
static void nvs_close(nvs_handle_t h){assert(h==1);}
static bool shelf_hidden_read_handle(nvs_handle_t h,const char *p){assert(h==1);(void)p;return false;}
static bool favorite_read_handle(nvs_handle_t h,const char *p){assert(h==1);(void)p;return false;}
static int book_progress_list(book_progress_visit_fn visit,void *ctx){for(int i=0;i<5;++i)if(!visit(records[i].path,&records[i].progress,ctx))break;return ESP_OK;}
static bool book_progress_last_path(char *out,size_t cap){snprintf(out,cap,"%s",last);return *last;}
static bool book_progress_load(const char *p,uint32_t size,book_progress_t *out){
 for(int i=0;i<5;++i)if(!strcmp(p,records[i].path)&&records[i].progress.file_size==size){*out=records[i].progress;return true;}return false;
}
static bool book_progress_load_handle(uintptr_t h,const char *p,uint32_t size,book_progress_t *out){assert(h==1);return book_progress_load(p,size,out);}
static unsigned book_progress_revision(void){return revision;}
static void copy_text(char *out,size_t cap,const char *s){snprintf(out,cap,"%s",s);}
static bool book_title_from_path(const char *p,char *out,size_t cap){const char *base=strrchr(p,'/');copy_text(out,cap,base?base+1:p);return true;}
static void clean_filename(char *out,size_t cap,const char *s){copy_text(out,cap,s);}
static bool pico_boot_asset_allowed(const char *p){(void)p;return true;}
static bool book_search_match(const char *name,const char *query){(void)name;(void)query;return true;}
static bool book_metadata_supported(const char *path){const char *ext=strrchr(path,'.');return ext&&(!strcasecmp(ext,".epub")||!strcasecmp(ext,".mobi")||!strcasecmp(ext,".azw3"));}
static int book_metadata_cached(const char *p,char *title,size_t tcap,char *author,size_t acap){assert(book_file_path_supported(p));title[0]=author[0]=0;(void)tcap;(void)acap;return ESP_FAIL;}
static int book_metadata_read(const char *p,char *title,size_t tcap,char *author,size_t acap){return book_metadata_cached(p,title,tcap,author,acap);}
'''
unit += 'typedef book_shelf_entry_t shelf_entry_t;\n'
unit += r'''
static shelf_entry_t s_shelf_storage[8],*s_shelf=s_shelf_storage;
static int s_count,s_visible_count,s_view=0;
enum {SHELF};
static char s_query[65],s_requested_open[288];
static void reader_progress_set_latest(const char *path){(void)path;}
static bool s_recent_sort=true,s_requested_open_home;
static bool s_requested_resume;
static int64_t s_resume_next_ms,s_resume_deadline_ms;
typedef struct {shelf_entry_t **entries;int *count;size_t *capacity;} book_shelf_catalog_t;
typedef struct book_shelf_cache book_shelf_cache_t;
typedef struct {book_shelf_catalog_t catalog;const char *query;bool (*cancel)(void*);void *cancel_ctx;int (*category_add)(const char*);bool (*favorite_read)(nvs_handle_t,const char*);bool (*hidden_read)(nvs_handle_t,const char*);nvs_handle_t progress;bool progress_checked;book_shelf_cache_t *cache;bool bulk_progress;} book_shelf_scan_t;
static bool book_shelf_cache_lookup(const book_shelf_cache_t *cache,const char *path,uint32_t size,int64_t modified,char *name,size_t name_cap,char *author,size_t author_cap){(void)cache;(void)path;(void)size;(void)modified;(void)name;(void)name_cap;(void)author;(void)author_cap;return false;}
typedef struct {const book_shelf_scan_t *scan;nvs_handle_t favorites,hidden;bool truncated,cancelled;} shelf_backfill_t;
static bool shelf_reserve(void){++reserves;return s_count<8;}
static bool book_shelf_catalog_reserve(const book_shelf_catalog_t *catalog){assert(catalog->count==&s_count);return shelf_reserve();}
static book_shelf_scan_t shelf_scan_context(app_ctx_t *ctx){(void)ctx;return (book_shelf_scan_t){.catalog={&s_shelf,&s_count,NULL},.query=s_query,.favorite_read=favorite_read_handle,.hidden_read=shelf_hidden_read_handle};}
typedef struct {bool recent_sort;} query_t;
static query_t shelf_query(void){return (query_t){s_recent_sort};}
static bool shelf_collection_sync(bool added){(void)added;return true;}
static void shelf_category_restore(app_ctx_t *ctx){(void)ctx;}
static void shelf_categories_recount(void){}
static void sort_shelf(app_ctx_t *ctx){(void)ctx;++sorts;s_visible_count=s_count;}
'''
for name in ('app_book_request_open','app_book_request_open_from_home','app_book_request_resume'):
    unit += function(name, reader) + '\n'
for name in ('clean_author','title_byline','book_shelf_resolve_author','shelf_backfill_visit', 'book_shelf_scan_backfill'):
    unit += function(name, ROOT / 'main/book/book_shelf_scan.c') + '\n'
for name in ('shelf_backfill_read_books', 'refresh_cached_progress'):
    unit += function(name, reader) + '\n'
unit += r'''
typedef struct {char path[288],title[256],author[128];time_t modified;bool has_progress;book_progress_t progress;} home_book_t;
static home_book_t s_current,s_recent[6];
static home_book_t *book_at(int index){return index==0?&s_current:&s_recent[index-1];}
static const char *app_settings_books_dir(void){return books_root;}
static bool book_store_flash_ready(void){return false;}
typedef struct {bool mounted;} board_sd_info_t;
static void board_sd_get_info(board_sd_info_t *out){out->mounted=true;}
'''
for name in ('is_book','copy_title','title_for','consider_book','scan_root','recent_visit','scan_books'):
    unit += function(name, home) + '\n'
unit += r'''
static void seed(const char *dir){
 const char *names[]={"books/first.TXT","books/second.EpUb","cache/catalog.wread","cache/catolog.weread","cache/other.bin"};
 for(int i=0;i<5;++i){snprintf(records[i].path,288,"%s/%s",dir,names[i]);records[i].progress=(book_progress_t){.file_size=1,.chapter=2,.byte_off=17,.px=48,.pct=42,.last_open_s=(uint32_t)i+1};}
 snprintf(books_root,sizeof(books_root),"%s/books",dir);strcpy(last,records[2].path);
}
int main(int argc,char **argv){
 assert(argc==3);seed(argv[1]);saved_t before[5];memcpy(before,records,sizeof(before));char oldlast[288];strcpy(oldlast,last);app_ctx_t ctx={0};
 if(!strcmp(argv[2],"shelf")){
  bool truncated=false;assert(shelf_backfill_read_books(&truncated));assert(!truncated&&s_count==2&&reserves==2);
  for(int repeat=0;repeat<5;++repeat){++revision;refresh_cached_progress(&ctx);assert(s_count==2);}
  for(int i=0;i<s_count;++i)assert(book_file_path_supported(s_shelf[i].path)&&s_shelf[i].has_progress&&s_shelf[i].pct==42);
  assert(s_shelf[0].size==1&&s_shelf[1].size==1);
 }else if(!strcmp(argv[2],"home")){
  for(int i=2;i<5;++i){
   memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));strcpy(last,records[i].path);scan_books();
   assert(!s_current.path[0]);assert(!strcmp(s_recent[0].path,records[1].path));
   for(int j=0;j<6;++j)assert(!s_recent[j].path[0]||book_file_path_supported(s_recent[j].path));
  }
  memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));strcpy(last,records[0].path);scan_books();assert(!strcmp(s_current.path,records[0].path));
  strcpy(last,oldlast);
 }else{
  assert(app_book_request_open_from_home(records[0].path)&&s_requested_open_home);
  for(int i=2;i<5;++i){assert(!app_book_request_open(records[i].path));assert(!app_book_request_resume(records[i].path));assert(!strcmp(s_requested_open,records[0].path));}
  assert(!app_book_request_open(NULL)&&!app_book_request_open(""));
  assert(app_book_request_resume(records[1].path)&&!strcmp(s_requested_open,records[1].path));
 }
 saved_t saved=records[2];snprintf(records[2].path,288,"%s/cache/third.MOBI",argv[1]);strcpy(last,records[2].path);
 assert(app_book_request_resume(records[2].path)&&!strcmp(s_requested_open,records[2].path));
 s_count=s_visible_count=0;bool truncated=false;assert(shelf_backfill_read_books(&truncated)&&!truncated&&s_count==3);
 memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));scan_books();assert(!strcmp(s_current.path,records[2].path)&&s_current.has_progress&&s_current.progress.byte_off==17);
 records[2]=saved;strcpy(last,oldlast);
 assert(!memcmp(before,records,sizeof(before))&&!strcmp(last,oldlast));
 printf("PASS: %s ignores unsupported shared records, accepts real local paths and preserves history\n",argv[2]);
}
'''
with tempfile.TemporaryDirectory(prefix='normal-book-compat-') as directory:
    tmp = Path(directory)
    names = ['books/first.TXT','books/second.EpUb','cache/catalog.wread','cache/catolog.weread','cache/other.bin','cache/third.MOBI']
    for name in names:
        p = tmp / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b'x')
    c, exe = tmp/'test.c', tmp/'test'
    c.write_text(unit)
    subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-variable','-Wno-unused-function','-Wno-sign-compare',
                    '-fsanitize=address,undefined','-I'+str(ROOT/'main/book'),str(c),'-o',str(exe)],check=True)
    for case in ['shelf','home','request']:
        result = subprocess.run([str(exe),str(tmp),case],capture_output=True,text=True)
        if '--expect-fail' in sys.argv:
            assert result.returncode != 0 and 'Assertion' in result.stderr, result.stdout+result.stderr
            print('REPRODUCED before fix:',case)
        else:
            assert result.returncode == 0, result.stdout+result.stderr
            print(result.stdout.strip())
    assert all((tmp/name).read_bytes() == b'x' for name in names)
