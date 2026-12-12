"""书签持久化、旧版迁移与失败隔离。/ Bookmark persistence, migration and failure isolation."""
from pathlib import Path
import subprocess
import tempfile

from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / 'main/apps/app_book.c'
PANEL = BOOK.with_name('reader_bookmarks_panel.c')
unit = r'''
#define main history_roundtrip
#include "book_history_backup_host_test.c"
#undef main
#include "../main/book/reader_session.h"
static reader_session_t s_reader_session;
static char s_reader_notice[128];static int64_t s_reader_notice_until;
static size_t page_stride=1;
static bool native_enabled;
static unsigned native_displacement;
static bool book_layout_native_position(size_t off,uint16_t chapter,re_xpointer_t *out){
    if(!native_enabled || off>=100)return false;
    *out=(re_xpointer_t){.fragment=(uint16_t)(chapter+native_displacement),.path_len=1,.path={1},.offset=(uint32_t)off,.text_off_hint=(uint32_t)off+4};
    return !native_displacement || re_xpointer_pack_hybrid(out,chapter);
}
static bool slice_map=true,slice_legacy_coordinates=true;
static bool book_layout_slice_has_legacy_coordinates(void){return slice_legacy_coordinates;}
static bool book_layout_slice_local_offset(uint32_t old,uint32_t *local){
    if(!slice_map || old<1000 || old>=1100)return false;
    *local=old-1000;return true;
}
static bool book_layout_slice_legacy_offset(uint32_t local,uint32_t *old){
    if(!slice_map || local>=100)return false;
    *old=local+1000;return true;
}
static bool book_layout_native_resolve(const re_xpointer_t *pos,uint16_t chapter,size_t *offset){
    if(!native_enabled || pos->fragment!=chapter)return false;
    *offset=pos->offset;return true;
}
static size_t book_layout_page_count(void){return 100;}
static size_t book_layout_page_start_offset(size_t page){return page*page_stride;}
static int64_t esp_timer_get_time(void){return 0;}
static void copy_text(char *out,size_t n,const char *s){snprintf(out,n,"%s",s);}
esp_err_t nvs_erase_key(nvs_handle_t h,const char *key){
    record_t *r=find_record(h-1,key); if(!r)return ESP_ERR_NVS_NOT_FOUND;
    *r=records[active][--counts[active]];return ESP_OK;
}
#include <time.h>
static bool fail_growth;
static void *try_growth(void *p,size_t n){return fail_growth?NULL:realloc(p,n);}
#define realloc try_growth
'''
unit += r'''
typedef struct { const char *path; off_t size; mode_t mode; } card_file_t;
static card_file_t card_files[12];
static size_t card_file_count;
static void card_file_add(const char *path, off_t size, mode_t mode) {
    assert(card_file_count < sizeof(card_files) / sizeof(card_files[0]));
    card_files[card_file_count++] = (card_file_t){path, size, mode};
}
static int test_card_stat(const char *path, struct stat *st) {
    if (!strncmp(path, "/sdcard/", 8)) {
        for (size_t i = 0; i < card_file_count; ++i) {
            if (!strcmp(card_files[i].path, path)) {
                memset(st, 0, sizeof(*st));
                st->st_mode = card_files[i].mode;
                st->st_size = card_files[i].size;
                return 0;
            }
        }
        errno = ENOENT;
        return -1;
    }
    return stat(path, st);
}
#define stat(path, st) test_card_stat((path), (st))
'''
unit += '#include "'+str(ROOT/'main/book/book_bookmark_compat.c')+'"\n'
unit += '#undef stat\n'
view=ROOT/'main/apps/reader_view.c'
header=view.with_suffix('.h').read_text()
unit+=r'''
typedef struct {int x,y,width,height;} EpdRect;
typedef enum { READER_PANEL_BOOKMARKS,READER_PANEL_STATS } reader_panel_t;
static reader_panel_t s_reader_panel,s_bookmark_parent;
static unsigned title_reads;
#define UI_LOCK_WIDTH 684
static bool ui_rect_hit(EpdRect r,int x,int y){return x>=r.x && x<r.x+r.width && y>=r.y && y<r.y+r.height;}
static int app_settings_system_font_size(void){return 100;}
#ifndef ui_tr
#define ui_tr(text) (text)
#endif
static size_t book_layout_page_for_offset(size_t off){return off/page_stride;}
static esp_err_t book_chapter_title(uint16_t chapter,char *out,size_t cap){
    ++title_reads;
    if (chapter==2) return ESP_ERR_NOT_FOUND;
    snprintf(out,cap,"title %u",chapter);return ESP_OK;
}
'''
unit+=header[header.index('#define READER_BOOKMARK_SHEET_TOP'):header.index('/// 只绘制已有正文')]
for name in ('reader_view_bookmark_step','reader_view_bookmark_rows','reader_view_bookmark_rect'):
    unit+=function(name,view)+'\n'
api=PANEL.with_suffix('.h').read_text()
unit+=api[api.index('typedef enum {'):api.index('/// 同步书签快照')]
panel=PANEL.read_text()
unit+=panel[panel.index('static reader_bookmarks_unbounded_t *s_reader_bookmarks;'):]
for name in ('bookmark_snapshot_load','bookmark_page_marked','bookmark_is_current','bookmark_sheet_open','bookmark_toggle_current'):
    unit+=function(name,BOOK)+'\n'
unit += r'''
#define bookmark_load(out) bookmark_load(&s_reader_session,out)
#define bookmark_delete_selected() bookmark_delete_selected(&s_reader_session)
#define bookmark_sheet_refresh(titles) bookmark_sheet_refresh(&s_reader_session,titles)
int main(void){
    assert(!history_roundtrip()); counts[active]=0;
    const char *path="/sdcard/books/legacy.txt";
    strcpy(s_reader_session.book.path,path); s_reader_session.book.file_size=13;
    legacy_reader_bookmark_t old={.magic=0x52504d31,.file_size=13,.byte_off=31};strcpy(old.path,path);
    char key[11];bookmark_key(path,key);assert(!put(2,key,NVS_TYPE_BLOB,&old,sizeof(old)));
    reader_bookmarks_unbounded_t *m=NULL;
    assert(bookmark_load(&m)==ESP_OK && m->count==1 && m->entries[0].byte_off==31);free(m);
    assert(access(BOOKMARK_ROOT,F_OK)!=0 && find_record(2,key));
    bookmark_snapshot_load();
    assert(bookmark_page_marked(31)&&!bookmark_is_current());
    assert(bookmark_toggle_current()&&bookmark_is_current()&&!s_reader_notice[0]&&!find_record(2,key));
    assert(!bookmark_load(&m)&&m->count==2);free(m);
    slot_path_t file;assert(record_path(BOOKMARK_ROOT,path,"",file));
    FILE *f=fopen(file,"wb");assert(f && fputc(3,f)!=EOF && !fclose(f));assert(!put(2,key,NVS_TYPE_BLOB,&old,sizeof(old)));
    assert(bookmark_load(&m)==ESP_ERR_INVALID_STATE && !m && !bookmark_toggle_current());
    struct stat st;assert(!stat(file,&st) && st.st_size==1 && find_record(2,key));assert(!unlink(file));
    assert(!rmdir(BOOKMARK_ROOT) && !rmdir(BOOKMARK_PARENT));
    s_reader_session.position.page=31;assert(bookmark_toggle_current() && !find_record(2,key));
    assert(access(BOOKMARK_PARENT,F_OK)!=0);
    bookmark_snapshot_replace(NULL);
    assert(!bookmark_is_current());
    strcpy(s_reader_session.book.path,"/flash/books/internal.txt");
    s_reader_notice[0]=0;
    for(unsigned i=0;i<73;++i){s_reader_session.position.page=i;assert(bookmark_toggle_current());}
    s_reader_session.position.page=73;
    assert(!bookmark_is_current());
    assert(bookmark_toggle_current()&&bookmark_is_current()&&!s_reader_notice[0]);
    assert(!bookmark_load(&m)&&m->count==74&&m->entries[73].byte_off==73);free(m);
    assert(bookmark_toggle_current()&&!bookmark_is_current()&&!s_reader_notice[0]);
    assert(!bookmark_load(&m)&&m->count==73&&m->entries[72].byte_off==72);free(m);
    bookmark_snapshot_replace(NULL);
    assert(!bookmark_page_marked(72));
    bookmark_snapshot_load();
    assert(bookmark_page_marked(72));
    s_reader_session.position.page=73;
    assert(bookmark_toggle_current());
    s_reader_session.position.chapter=1;
    assert(!bookmark_page_marked(72));
    s_reader_session.position.page=72;
    assert(bookmark_toggle_current());
    s_reader_session.position.chapter=0;
    page_stride=2;
    assert(bookmark_page_marked(36)&&!bookmark_page_marked(72));
    s_reader_session.position.page=36;
    assert(bookmark_toggle_current()&&!bookmark_is_current()&&!s_reader_notice[0]);
    assert(bookmark_page_marked(35));
    bookmark_snapshot_load();
    assert(!bookmark_is_current()&&s_reader_bookmarks->count==73);
    s_reader_session.position.chapter=1;
    assert(bookmark_is_current());
    assert(bookmark_toggle_current()&&!bookmark_is_current());
    s_reader_session.position.chapter=0;
    page_stride=1;
    assert(!bookmark_page_marked(72)&&!bookmark_page_marked(73)&&bookmark_page_marked(71));
    s_reader_session.position.page=72;
    assert(bookmark_toggle_current()&&bookmark_is_current());
    fail_growth=true;s_reader_session.position.page=80;s_reader_notice[0]=0;
    assert(!bookmark_toggle_current() && !strcmp(s_reader_notice,"书签保存失败"));
    assert(!bookmark_is_current()&&bookmark_page_marked(72));
    assert(!bookmark_load(&m) && m->count==73 && m->entries[72].byte_off==72);free(m);
    s_reader_panel=READER_PANEL_STATS;
    bookmark_sheet_open();
    assert(s_bookmark_parent==READER_PANEL_STATS && s_reader_panel==READER_PANEL_BOOKMARKS);
    assert(s_bookmark_sheet.row_count==6 && title_reads==6 && !s_bookmark_sheet.read_error);
    assert(s_bookmark_sheet.row[0].page==73 && !strcmp(s_bookmark_sheet.row[0].title,"title 0"));
    reader_bookmarks_target_t target={0};
    EpdRect first=bookmark_row_rect(0);
    assert(reader_bookmarks_tap(&s_reader_session,first.x,first.y,&target)==READER_BOOKMARKS_LAND);
    assert(target.mark.byte_off==72 && target.mark.chapter==0 && !target.structural && title_reads==6);
    reader_bookmarks_landing_failed(&s_reader_session);
    assert(reader_bookmarks_view()->row_count==6 && title_reads==6);
    assert(reader_bookmarks_tap(&s_reader_session,22,READER_BOOKMARK_SHEET_TOP-1,&target)==READER_BOOKMARKS_DISMISS);
    assert(reader_bookmarks_tap(&s_reader_session,22,READER_BOOKMARK_SHEET_TOP+20,&target)==READER_BOOKMARKS_MORE);

    s_bookmark_edit=true;s_bookmark_page=1;bookmark_sheet_refresh(true);
    assert(s_bookmark_sheet.row_count==5 && title_reads==11 && s_bookmark_sheet.row[0].page==68);
    assert(bookmark_selection_prepare(73));bookmark_selected_set(67,true);bookmark_sheet_refresh(false);
    assert(s_bookmark_sheet.row[0].selected && s_bookmark_sheet.selected_count==1 && title_reads==11);
    // 换掉磁盘中同一个索引，确认不会删到新书签。/ Replacing the displayed index on disk must not delete a different bookmark.
    assert(bookmark_load(&m)==ESP_OK);
    uint32_t old_off=m->entries[67].byte_off;
    m->entries[67].byte_off=96;assert(book_bookmark_compat_save(m)==ESP_OK);
    assert(!bookmark_delete_selected());
    m->entries[67].byte_off=old_off;assert(book_bookmark_compat_save(m)==ESP_OK);free(m);
    bookmark_selection_clear();
    assert(bookmark_selection_prepare(73));
    bookmark_selected_set(72,true);
    assert(bookmark_delete_selected()&&!bookmark_page_marked(72)&&bookmark_page_marked(71));
    bookmark_snapshot_replace(NULL);

    // 仅当前可证实的章节升级，分配失败留 v3；删除与增长保持每条尾块的归属。
    // Upgrade only the verified fragment; OOM leaves v3 and growth/compaction retain tail ownership.
    strcpy(s_reader_session.book.path,"/sdcard/books/structured.mobi");
    native_displacement=1;
    s_reader_session.book.file_size=92;
    s_reader_session.position.chapter=0; s_reader_session.position.page=7;
    fail_growth=false; assert(bookmark_toggle_current());
    s_reader_session.position.chapter=1; s_reader_session.position.page=11;
    assert(bookmark_toggle_current());
    re_xpointer_t pos;
    native_enabled=true; fail_growth=true;
    bookmark_snapshot_load();
    assert(s_reader_bookmarks->magic==BOOKMARK_MAGIC_V3);
    assert(!bookmark_load(&m)&&m->magic==BOOKMARK_MAGIC_V3); free(m);
    fail_growth=false; bookmark_snapshot_load();
    assert(!bookmark_load(&m)&&m->magic==BOOKMARK_MAGIC_V4&&m->count==2);
    assert(!reader_bookmark_position(m,0,&pos)&&reader_bookmark_position(m,1,&pos)&&pos.fragment==1&&pos.text_off_hint==15);
    re_xpointer_t actual;
    assert(pos.flags==(RE_XP_HYBRID_KF8|RE_XP_KF8_SPINE) && m->entries[1].byte_off==11 &&
        re_xpointer_unpack_hybrid(&pos,1,2,&actual)); free(m);
    s_reader_session.position.page=15; assert(bookmark_toggle_current());
    assert(!bookmark_load(&m)&&m->count==3&&reader_bookmark_position(m,2,&pos)&&pos.text_off_hint==19); free(m);
    assert(bookmark_selection_prepare(3));bookmark_selected_set(0,true);
    assert(bookmark_load(&m)==ESP_OK && reader_bookmark_position(m,2,&actual));
    re_xpointer_t changed=actual; ++changed.text_off_hint;
    assert(reader_bookmark_set_position(m,2,&changed) && book_bookmark_compat_save(m)==ESP_OK);
    assert(!bookmark_delete_selected() && bookmark_selected_at(0));
    assert(reader_bookmark_set_position(m,2,&actual) && book_bookmark_compat_save(m)==ESP_OK);free(m);
    assert(bookmark_delete_selected());
    assert(!bookmark_load(&m)&&m->count==2&&reader_bookmark_position(m,0,&pos)&&pos.text_off_hint==15&&
        reader_bookmark_position(m,1,&pos)&&pos.text_off_hint==19&&re_xpointer_unpack_hybrid(&pos,1,2,&actual));
    size_t native_bytes;
    assert(reader_bookmarks_record_size(m->magic,m->count,&native_bytes)&&reader_bookmarks_record_valid(m,native_bytes));
    assert(!reader_bookmarks_record_valid(m,native_bytes-1));
    uint8_t *tail=(uint8_t *)reader_bookmarks_tail(m);tail[0]=2;
    assert(!reader_bookmarks_record_valid(m,native_bytes)&&book_bookmark_store_save(m)==ESP_ERR_INVALID_ARG);
    free(m);
    reader_bookmarks_open(&s_reader_session);
    first=bookmark_row_rect(0);
    assert(reader_bookmarks_tap(&s_reader_session,first.x,first.y,&target)==READER_BOOKMARKS_LAND);
    assert(target.mark.byte_off==15 && target.mark.chapter==1 && target.structural);
    const unsigned before_close=title_reads;
    reader_bookmarks_close();
    assert(!reader_bookmarks_count() && !bookmark_is_current() && !s_bookmark_selection_bits);
    assert(target.position.text_off_hint==19 && re_xpointer_unpack_hybrid(&target.position,1,2,&actual) && title_reads==before_close);
    assert(book_bookmark_store_remove(s_reader_session.book.path)==ESP_OK);

    // 切片优先精确位置，必要时回读旧偏移；无法投影的候选不覆盖快照。/ A slice prefers exact positions, can read legacy bytes, and never commits an unmapped candidate.
    strcpy(s_reader_session.book.path,"/sdcard/books/sliced.azw3");
    s_reader_session.position.page=12;
    s_reader_session.sliced=true;
    native_displacement=0;
    assert(bookmark_toggle_current() && bookmark_is_current());
    assert(bookmark_load(&m)==ESP_OK && m->count==1 && m->entries[0].byte_off==1012);
    free(m);
    native_enabled=false;
    assert(bookmark_is_current() && !bookmark_page_marked(13));
    native_enabled=true; slice_map=false;
    s_reader_session.position.page=13;
    assert(!bookmark_toggle_current() && !bookmark_is_current());
    assert(bookmark_load(&m)==ESP_OK && m->count==1 && m->entries[0].byte_off==1012);
    free(m);
    slice_legacy_coordinates=false;
    assert(bookmark_toggle_current());
    assert(bookmark_load(&m)==ESP_OK && m->count==2 && m->entries[1].byte_off==0);
    free(m);
    s_reader_session.sliced=false;
    reader_bookmarks_close();
    assert(book_bookmark_store_remove(s_reader_session.book.path)==ESP_OK);
    native_enabled=false; slice_map=true;

    // 批量迁移旧 TF 卡书签：仅迁移本卡大小匹配的记录，保留异卡、改大小、损坏侧车、内置书与写卡失败项。
    // Batch-migrate legacy TF bookmarks only for matching books on the mounted card; preserve other cards,
    // resized books, corrupt sidecars, internal books, and failed writes.
    counts[active]=0; card_file_count=0; fail_growth=false;
    const char *p_v1="/sdcard/books/v1.txt", *p_v2="/sdcard/books/v2.txt", *p_empty="/sdcard/books/empty.txt";
    const char *p_already="/sdcard/books/already.txt", *p_resized="/sdcard/books/resized.txt";
    const char *p_other="/sdcard/books/other_card.txt", *p_corrupt="/sdcard/books/corrupt.txt";
    const char *p_flash="/flash/books/stay.txt";
    card_file_add(p_v1, 101, S_IFREG); card_file_add(p_v2, 202, S_IFREG);
    card_file_add(p_empty, 303, S_IFREG); card_file_add(p_already, 404, S_IFREG);
    card_file_add(p_resized, 999, S_IFREG); card_file_add(p_corrupt, 606, S_IFREG);
    legacy_reader_bookmark_t b_v1={.magic=0x52504d31,.file_size=101,.chapter=1,.byte_off=44}; strcpy(b_v1.path,p_v1);
    reader_bookmarks_t b_v2={.magic=0x52504d32,.file_size=202,.count=2}; strcpy(b_v2.path,p_v2);
    b_v2.entries[0]=(reader_bookmark_entry_t){.chapter=0,.byte_off=10,.saved_s=1};
    b_v2.entries[1]=(reader_bookmark_entry_t){.chapter=2,.byte_off=88,.saved_s=2};
    reader_bookmarks_t b_empty={.magic=0x52504d32,.file_size=303,.count=0}; strcpy(b_empty.path,p_empty);
    reader_bookmarks_t b_already={.magic=0x52504d32,.file_size=404,.count=1}; strcpy(b_already.path,p_already);
    b_already.entries[0]=(reader_bookmark_entry_t){.chapter=0,.byte_off=7,.saved_s=1};
    legacy_reader_bookmark_t b_resized={.magic=0x52504d31,.file_size=505,.byte_off=12}; strcpy(b_resized.path,p_resized);
    legacy_reader_bookmark_t b_other={.magic=0x52504d31,.file_size=555,.byte_off=15}; strcpy(b_other.path,p_other);
    legacy_reader_bookmark_t b_corrupt={.magic=0x52504d31,.file_size=606,.byte_off=21}; strcpy(b_corrupt.path,p_corrupt);
    legacy_reader_bookmark_t b_flash={.magic=0x52504d31,.file_size=707,.byte_off=99}; strcpy(b_flash.path,p_flash);
    char k_v1[11],k_v2[11],k_empty[11],k_already[11],k_resized[11],k_other[11],k_corrupt[11],k_flash[11];
    bookmark_key(p_v1,k_v1); bookmark_key(p_v2,k_v2); bookmark_key(p_empty,k_empty);
    bookmark_key(p_already,k_already); bookmark_key(p_resized,k_resized);
    bookmark_key(p_other,k_other); bookmark_key(p_corrupt,k_corrupt); bookmark_key(p_flash,k_flash);
    assert(!put(2,k_v1,NVS_TYPE_BLOB,&b_v1,sizeof(b_v1)));
    assert(!put(2,k_v2,NVS_TYPE_BLOB,&b_v2,sizeof(b_v2)));
    assert(!put(2,k_empty,NVS_TYPE_BLOB,&b_empty,sizeof(b_empty)));
    assert(!put(2,k_already,NVS_TYPE_BLOB,&b_already,sizeof(b_already)));
    assert(!put(2,k_resized,NVS_TYPE_BLOB,&b_resized,sizeof(b_resized)));
    assert(!put(2,k_other,NVS_TYPE_BLOB,&b_other,sizeof(b_other)));
    assert(!put(2,k_corrupt,NVS_TYPE_BLOB,&b_corrupt,sizeof(b_corrupt)));
    assert(!put(2,k_flash,NVS_TYPE_BLOB,&b_flash,sizeof(b_flash)));
    reader_bookmarks_unbounded_t *seed_already=book_bookmark_alloc(1); assert(seed_already);
    seed_already->file_size=404; strcpy(seed_already->path,p_already);
    seed_already->entries[0]=(reader_bookmark_entry_t){.chapter=3,.byte_off=999,.saved_s=9};
    assert(book_bookmark_store_save(seed_already)==ESP_OK); free(seed_already);
    slot_path_t corrupt_slot, empty_slot;
    assert(record_path(BOOKMARK_ROOT,p_corrupt,"",corrupt_slot));
    assert(record_path(BOOKMARK_ROOT,p_empty,"",empty_slot));
    f=fopen(corrupt_slot,"wb"); assert(f && fputc(7,f)!=EOF && !fclose(f));
    fail_promotion=".tmp";
    assert(book_bookmark_migrate_card_nvs()==2);
    assert(!find_record(2,k_empty) && access(empty_slot,F_OK)!=0);
    assert(!find_record(2,k_already));
    assert(find_record(2,k_v1) && find_record(2,k_v2));
    fail_promotion=NULL;
    assert(book_bookmark_migrate_card_nvs()==2);
    assert(!find_record(2,k_v1) && !find_record(2,k_v2));
    assert(find_record(2,k_resized) && find_record(2,k_other) && find_record(2,k_corrupt) && find_record(2,k_flash));
    assert(!stat(corrupt_slot,&st) && st.st_size==1);
    strcpy(s_reader_session.book.path,p_v1); s_reader_session.book.file_size=101;
    assert(bookmark_load(&m)==ESP_OK && m->count==1 && m->entries[0].chapter==1 && m->entries[0].byte_off==44); free(m);
    strcpy(s_reader_session.book.path,p_v2); s_reader_session.book.file_size=202;
    assert(bookmark_load(&m)==ESP_OK && m->count==2 && m->entries[1].byte_off==88); free(m);
    s_reader_session.position.chapter=2; s_reader_session.position.page=88;
    s_reader_notice[0]=0;
    bookmark_snapshot_load();
    assert(bookmark_is_current());
    fail_promotion=".tmp";
    assert(!bookmark_toggle_current() && bookmark_is_current());
    assert(!strcmp(s_reader_notice,"书签保存失败"));
    fail_promotion=NULL;
    assert(!bookmark_load(&m) && m->count==2);free(m);
    s_reader_notice[0]=0;
    assert(bookmark_toggle_current() && !bookmark_is_current() && !s_reader_notice[0]);
    assert(!bookmark_load(&m) && m->count==1 && m->entries[0].byte_off==10);free(m);
    bookmark_snapshot_replace(NULL);
    strcpy(s_reader_session.book.path,p_already); s_reader_session.book.file_size=404;
    assert(bookmark_load(&m)==ESP_OK && m->count==1 && m->entries[0].byte_off==999); free(m);
    assert(book_bookmark_migrate_card_nvs()==0);
    puts("reader: passive legacy reads, migration on edit, proactive NVS migration, page toggling across reflow, failed deletion, unreadable sidecar 73 internal bookmarks, v4 promotion, guarded trailer and compaction passed");
}
'''
with tempfile.TemporaryDirectory(prefix='mogo-bookmarks-') as tmp:
    folder = Path(tmp)
    src, binary = folder / 'test.c', folder / 'test'
    src.write_text(unit)
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-I'+str(ROOT/'tools/settings_backup_stubs'), '-I'+str(ROOT/'components/restore_nvs/include'), '-I'+str(ROOT/'tools'),
                    '-DPROGRESS_PARENT="."', '-DREADER_NATIVE_TEXT_HOST', str(src), str(ROOT/'main/book/book_progress_store.c'), str(ROOT/'main/reader_engine/re_xpointer_wire.c'), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], cwd=folder, check=True)
