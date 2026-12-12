"""中文：书架真实服务的故障注入与资源、顺序断言，供页面宿主测试复用。
English: Fault injection and resource/order assertions for real shelf services in the page host test.
"""

shelf_hooks = r'''
static int test_nvs_handles,test_service_live;
static int test_frame_oom,test_grow_budget=-1,test_retry_oom,test_read_fault_depth;
static const char *test_stat_fault,*test_open_fault;
static bool test_trace;
static char test_events[128];
static book_shelf_retry_t **test_trace_retries;
static void *test_service_ptrs[64];
static void test_event(char event){
    if(!test_trace)return;
    size_t n=strlen(test_events);assert(n+1<sizeof(test_events));test_events[n]=event;test_events[n+1]=0;
}
static void *test_track(void *p){
    if(p){assert(test_service_live<64);test_service_ptrs[test_service_live++]=p;}
    return p;
}
static void test_service_free(void *p){
    if(p){int i=0;while(i<test_service_live && test_service_ptrs[i]!=p)++i;
        assert(i<test_service_live);test_service_ptrs[i]=test_service_ptrs[--test_service_live];}
    free(p);
}
static void *test_service_calloc(size_t n,size_t size,int caps){
    return test_frame_oom?NULL:test_track(heap_caps_calloc(n,size,caps));
}
static void *test_service_realloc(void *p,size_t size,int caps){
    if(test_grow_budget==0)return NULL;
    if(test_grow_budget>0)--test_grow_budget;
    return heap_caps_realloc(p,size,caps);
}
static void *test_service_malloc(size_t size,int caps){
    test_event('M');return test_retry_oom?NULL:test_track(heap_caps_malloc(size,caps));
}
static void *test_service_fallback(size_t size){
    test_event('m');return test_retry_oom?NULL:test_track(malloc(size));
}
static DIR *test_opendir(const char *path){
    if(test_open_fault && strstr(path,test_open_fault)){errno=EIO;return NULL;}
    DIR *dir=opendir(path);if(dir)++test_open_dirs;return dir;
}
static struct dirent *test_readdir(DIR *dir){
    if(test_read_fault_depth && test_open_dirs>=test_read_fault_depth){
        test_read_fault_depth=0;errno=EIO;return NULL;
    }
    return readdir(dir);
}
static int test_closedir(DIR *dir){assert(test_open_dirs>0);--test_open_dirs;return closedir(dir);}
static int test_stat(const char *path,struct stat *st){
    if(test_stat_fault && strstr(path,test_stat_fault)){errno=EIO;return -1;}
    return stat(path,st);
}
static int test_nvs_open(const char *ns,int mode,nvs_handle_t *out){
    int err=nvs_open(ns,mode,out);if(err==ESP_OK)++test_nvs_handles;return err;
}
static void test_nvs_close(nvs_handle_t h){assert(test_nvs_handles>0);--test_nvs_handles;nvs_close(h);}
static int test_service_delete(const char *path,bool *removed){
    test_event('D');
    if(test_trace){assert(test_trace_retries && book_shelf_retry_find(*test_trace_retries,path));}
    return book_store_delete(path,removed);
}
static int test_service_forget(const char *path){test_event('F');return book_progress_forget(path);}
static void test_service_notify(void){test_event('N');book_store_notify_changed();}
static unsigned test_service_revision(void){test_event('R');return book_store_revision();}
#define opendir test_opendir
#define readdir test_readdir
#define closedir test_closedir
#define stat(...) test_stat(__VA_ARGS__)
#define nvs_open test_nvs_open
#define nvs_close test_nvs_close
'''

sd_dir_fixture = r'''
struct board_sd_dir { const board_sd_dir_entry_t *next; };
static int test_sd_dirs, test_sd_reads, test_sd_categories;
static bool test_sd_read_fault;
static const board_sd_dir_entry_t test_sd_root[] = {
    {.name=".dot.txt"}, {.name="hidden.txt",.hidden=true}, {.name="private",.directory=true,.hidden=true},
    {.name="nested",.directory=true}, {.name="root.txt",.size=42}, {0}
};
static const board_sd_dir_entry_t test_sd_nested[] = { {.name="样书.txt",.size=1048576,.modified=1700000000}, {0} };
static const board_sd_dir_entry_t test_sd_legacy[] = { {.name="old.txt",.hidden=true,.size=21}, {0} };
static esp_err_t board_sd_dir_open(const char *path,board_sd_dir_t **out){
    const board_sd_dir_entry_t *entries;
    if(!strcmp(path,"/sdcard/books"))entries=test_sd_root;
    else if(!strcmp(path,"/sdcard/books/nested"))entries=test_sd_nested;
    else if(!strcmp(path,"/sdcard/book"))entries=test_sd_legacy;
    else return ESP_FAIL;
    *out=malloc(sizeof(**out));assert(*out);
    (*out)->next=entries;++test_sd_dirs;return ESP_OK;
}
static esp_err_t board_sd_dir_read(board_sd_dir_t *dir,board_sd_dir_entry_t *out){
    if(test_sd_read_fault && dir->next==test_sd_nested)return ESP_FAIL;
    *out=*dir->next++;
    if(out->name)++test_sd_reads;
    return ESP_OK;
}
static void board_sd_dir_close(board_sd_dir_t *dir){assert(test_sd_dirs>0);--test_sd_dirs;free(dir);}
static bool test_sd_cancel(void *ctx){(void)ctx;return test_sd_dirs==2;}
static int test_sd_add_category(const char *path){assert(!strcmp(path,"/sdcard/books/nested"));return ++test_sd_categories;}
static int test_sd_cache_checks;
static bool test_scan_cache_lookup(const book_shelf_cache_t *cache,const char *path,uint32_t size,
                                   int64_t modified,char *name,size_t name_cap,char *author,size_t author_cap){
    if(!strcmp(path,"/sdcard/books/nested/样书.txt")){
        assert(size==1048576 && modified==1700000000);++test_sd_cache_checks;
    }
    return book_shelf_cache_lookup(cache,path,size,modified,name,name_cap,author,author_cap);
}
'''

service_hooks = r'''
#define heap_caps_calloc test_service_calloc
#define heap_caps_realloc test_service_realloc
#define heap_caps_malloc test_service_malloc
#define malloc test_service_fallback
#define free test_service_free
#define book_store_delete test_service_delete
#define book_progress_forget test_service_forget
#define book_store_notify_changed test_service_notify
#define book_store_revision test_service_revision
#define book_shelf_cache_lookup test_scan_cache_lookup
'''

service_unhooks = r'''
#undef heap_caps_calloc
#undef heap_caps_realloc
#undef heap_caps_malloc
#undef malloc
#undef free
#undef book_store_delete
#undef book_progress_forget
#undef book_store_notify_changed
#undef book_store_revision
#undef book_shelf_cache_lookup
#undef stat
'''

shelf_checks = r'''
static void test_manage_close(void){test_event('C');free_book();}
static void test_manage_discard(const char *path){test_event('P');pending_discard(path);}
static void test_manage_removed(void *ctx,const char *path){
    (void)ctx;test_event('A');assert(book_shelf_retry_find(*test_trace_retries,path)->entry.removed);
    assert(!pending_find(path));assert(s_store_revision==book_store_revision());
}
static void test_file(const char *path){FILE *f=fopen(path,"w");assert(f);fputs("x",f);assert(fclose(f)==0);}
static void test_scan_flags(const book_shelf_scan_t *scan,const char *root,bool truncated_expected,
                            bool unreadable_expected,int expected){
    *scan->catalog.count=0;
    bool truncated=false,unreadable=false,skipped=false;
    book_shelf_scan_dir(scan,root,false,0,0,&truncated,&unreadable,&skipped);
    assert(truncated==truncated_expected && unreadable==unreadable_expected && !skipped);
    assert(*scan->catalog.count==expected && !test_open_dirs && !test_service_live);
}
static void test_shelf_sd_scan(void){
    strcpy(test_roots[0].path,"/sdcard/books");
    book_shelf_entry_t *entries=NULL;int count=0;size_t capacity=0;
    char cache_token=0;
    book_shelf_scan_t scan={.catalog={&entries,&count,&capacity},.query="",.category_add=test_sd_add_category,
                            .cache=(void *)&cache_token};
    // 假 TF 根不走 POSIX；只扫描一次目录项，缓存仍用原始字节数和修改时间。
    // The synthetic TF root cannot use POSIX; enumerate entries once and carry raw size and mtime to the cache.
    test_scan_flags(&scan,"/sdcard/books",false,false,2);
    assert(!test_sd_dirs && test_sd_reads==6 && test_sd_categories==1 && test_sd_cache_checks==1);
    assert(!strcmp(entries[0].path,"/sdcard/books/nested/样书.txt") && entries[0].size==1048576);
    assert(!strcmp(entries[1].path,"/sdcard/books/root.txt") && entries[1].size==42);
    test_scan_flags(&scan,"/sdcard/book",false,false,1);
    assert(!test_sd_dirs && test_sd_categories==1 && !strcmp(entries[0].path,"/sdcard/book/old.txt"));
    scan.cancel=test_sd_cancel;test_scan_flags(&scan,"/sdcard/books",false,false,0);assert(!test_sd_dirs);
    scan.cancel=NULL;test_sd_read_fault=true;
    test_scan_flags(&scan,"/sdcard/books",false,true,1);
    assert(!test_sd_dirs && !strcmp(entries[0].path,"/sdcard/books/root.txt"));test_sd_read_fault=false;
    free(entries);
}
static book_shelf_entry_t *test_find_row(const char *path) {
    for (int i=0;i<s_count;++i)if(!strcmp(s_shelf[i].path,path))return &s_shelf[i];
    return NULL;
}
static void test_shelf_fast_catalog(void){
    char tmp[64];snprintf(tmp,sizeof(tmp),"/tmp/shelf-fast-catalog-%d",(int)getpid());assert(mkdir(tmp,0700)==0);
    char root[96], path[160];snprintf(root,sizeof(root),"%s/books",tmp);assert(mkdir(root,0700)==0);
    char nested[128];snprintf(nested,sizeof(nested),"%s/category",root);assert(mkdir(nested,0700)==0);
    for(int i=0;i<623;++i){
        snprintf(path,sizeof(path),"%s/title-%03d.epub",i==622?nested:root,i);test_file(path);
    }
    test_root_count=1;strcpy(test_roots[0].path,root);
    snprintf(test_progress[0].path,sizeof(test_progress[0].path),"%s/title-622.epub",nested);
    snprintf(test_progress[1].path,sizeof(test_progress[1].path),"%s/title-001.epub",root);
    snprintf(test_progress[2].path,sizeof(test_progress[2].path),"%s/history.epub",tmp);test_file(test_progress[2].path);
    snprintf(test_progress[3].path,sizeof(test_progress[3].path),"%s/title-550.epub",root);
    test_progress[0].value=(book_progress_t){.file_size=1,.pct=62,.chapter=2,.last_open_s=700};
    test_progress[1].value=(book_progress_t){.file_size=2,.pct=99};
    test_progress[2].value=(book_progress_t){.file_size=1,.pct=4};
    test_progress[3].value=(book_progress_t){.file_size=1,.pct=25};
    test_progress_count=4;
    app_ctx_t ctx={0};s_view=SHELF;
    unsigned lookups=test_progress_reads, walks=test_history_walks, meta=author_cache_reads, opens=author_reads;
    strcpy(s_query,"title-622");
    scan_shelf(&ctx);
    assert(s_count==624 && s_visible_count==1 && !strcmp(s_shelf[0].path,test_progress[0].path));
    assert(s_shelf[0].has_progress && s_shelf[0].pct==62 && s_shelf[0].chapter==2 && s_shelf[0].recent==700);
    assert(!test_find_row(test_progress[1].path)->has_progress && test_find_row(test_progress[2].path)->pct==4);
    assert(test_find_row(test_progress[3].path)->pct==25);
    assert(test_history_walks==walks+1 && test_progress_reads==lookups);
    assert(author_cache_reads==meta && author_reads==opens);
    // 模拟枚举失败：已合并条目不重读，后续目录条目仍从旧入口退回取值。
    // An interrupted enumeration keeps joined rows and falls back for remaining directory entries.
    s_query[0]=0;test_progress_list_limit=3;scan_shelf(&ctx);
    assert(s_count==624 && test_find_row(test_progress[3].path)->pct==25);
    assert(test_progress_reads==lookups+622 && test_history_walks==walks+2);
    assert(book_shelf_sort(s_shelf,s_count,&(book_shelf_query_t){.root=root,.category_path=nested,.recent_sort=true})==1);
    assert(!strcmp(s_shelf[0].path,test_progress[0].path));
    assert(book_shelf_sort(s_shelf,s_count,&(book_shelf_query_t){.root=root,.recent_sort=true})==624);
    assert(!strcmp(s_shelf[0].path,test_progress[0].path));
    test_progress_count=0;test_progress_list_limit=-1;
    for(int i=0;i<623;++i){snprintf(path,sizeof(path),"%s/title-%03d.epub",i==622?nested:root,i);assert(unlink(path)==0);}
    assert(unlink(test_progress[2].path)==0 && rmdir(nested)==0 && rmdir(root)==0 && rmdir(tmp)==0);
    puts("book_shelf_fast_catalog: PASS (623 EPUBs, off-page search/category, recency, bulk join, size, no author I/O, fallback)");
}
static void test_shelf_services(void){
    char root[96],chain[4][BOOK_STORE_PATH_MAX],path[340];
    snprintf(root,sizeof(root),"/tmp/shelf-service-%d",(int)getpid());assert(mkdir(root,0700)==0);
    strcpy(chain[0],root);
    for(int i=1;i<4;++i){snprintf(chain[i],sizeof(chain[i]),"%s/d",chain[i-1]);assert(mkdir(chain[i],0700)==0);}
    snprintf(path,sizeof(path),"%s/book.txt",chain[3]);test_file(path);
    strcpy(test_roots[0].path,root);app_ctx_t ctx={0};s_view=SHELF;
    // 导航中断必须交还各层目录与NVS，再使缓存失效，允许下次重扫。
    // Navigation cancellation closes every directory and NVS handle, invalidates cache and permits rescanning.
    for(int i=0;i<8;++i){
        test_nav_depth=3;s_shelf_cache_valid=true;scan_shelf(&ctx);
        assert(ctx.request_app && !s_shelf_cache_valid && s_scan_pending);
        assert(!test_open_dirs && !test_nvs_handles && !test_service_live);
        ctx.request_app=NULL;test_nav_depth=0;scan_shelf(&ctx);
        assert(s_count==1 && s_shelf_cache_valid && !test_open_dirs && !test_nvs_handles && !test_service_live);
    }
    book_shelf_scan_t scan=shelf_scan_context(&ctx);scan.cancel=NULL;
    test_frame_oom=1;test_scan_flags(&scan,root,true,false,0);test_frame_oom=0;
    test_read_fault_depth=3;test_scan_flags(&scan,root,false,true,0);
    test_open_fault="/d/d";test_scan_flags(&scan,root,false,true,0);test_open_fault=NULL;
    test_stat_fault="book.txt";test_scan_flags(&scan,root,false,true,0);test_stat_fault=NULL;
    test_scan_flags(&scan,root,false,false,1);
    // 介质消失后的读取错误与根目录不可打开都不得留下句柄。
    // Read failures after media loss and an unavailable root must leave no handles.
    test_read_fault_depth=1;test_scan_flags(&scan,root,false,true,0);
    test_scan_flags(&scan,"/nonexistent-shelf-service-root",false,true,0);
    assert(unlink(path)==0);for(int i=3;i>0;--i)assert(rmdir(chain[i])==0);
    for(int i=0;i<300;++i){snprintf(path,sizeof(path),"%s/%03d.txt",root,i);test_file(path);}
    snprintf(path,sizeof(path),"%s/unsupported.pdf",root);test_file(path);
    free(s_shelf);s_shelf=NULL;s_shelf_capacity=0;s_count=0;
    test_grow_budget=1;test_scan_flags(&scan,root,true,false,64);test_grow_budget=-1;
    test_scan_flags(&scan,root,false,false,300);
    // 历史与旧删除记录增长失败保留已有前缀；同路径重新出现仍保留清理标记。
    // Failed backfill/retry growth retains the prefix; a reappearing path retains its cleanup marker.
    snprintf(path,sizeof(path),"%s/000.txt",root);
    test_progress_count=1;strcpy(test_progress[0].path,path);test_progress[0].value.file_size=1;
    s_count=0;s_shelf_capacity=0;test_grow_budget=0;bool truncated=false;
    assert(!book_shelf_scan_backfill(&scan,&truncated) && truncated && !s_count && !test_nvs_handles);
    book_shelf_retry_t retry={.entry={.removed=true,.selected=true}};strcpy(retry.entry.path,path);
    truncated=false;book_shelf_scan_retries(&scan,&retry,&truncated);assert(truncated && !s_count);
    test_grow_budget=-1;test_scan_flags(&scan,root,false,false,300);
    int before=s_count;book_shelf_scan_retries(&scan,&retry,&truncated);assert(s_count==before);
    const book_shelf_retry_t *found=NULL;
    for(int i=0;i<s_count;++i)if(!strcmp(s_shelf[i].path,path)){
        assert(s_shelf[i].removed && !s_shelf[i].selected);found=&retry;
    }
    assert(found);test_progress_count=0;
    // 双路预留失败绝不调用删除；交还、预留、删除及元数据通知保持原顺序。
    // Both reservation failures must prevent deletion; handoff/reserve/delete/metadata notifications retain order.
    book_shelf_retry_t *retries=NULL;test_trace_retries=&retries;test_trace=true;
    book_shelf_management_t management={&retries,s_path,&s_store_revision,test_manage_close,test_manage_discard};
    book_shelf_entry_t entry={.selected=true};strcpy(entry.path,path);
    strcpy(s_path,path);test_retry_oom=1;bool removed=false;int deletes=test_delete_calls;
    test_events[0]=0;book_shelf_manage_result_t result=book_shelf_manage_one(&management,&entry,true,&removed,test_manage_removed,NULL);
    assert(result.reserve_failed && result.error==ESP_ERR_NO_MEM && !removed && !retries);
    assert(!strcmp(test_events,"CMm") && test_delete_calls==deletes && !s_path[0]);
    s_count=1;s_shelf[0]=entry;test_events[0]=0;
    book_shelf_batch_result_t batch=book_shelf_manage_batch(&management,s_shelf,&s_count,BOOK_SHELF_DELETE,shelf_hidden_save);
    assert(!batch.done && batch.failed==1 && s_count==1 && s_shelf[0].selected && test_delete_calls==deletes);
    assert(!strcmp(test_events,"Mm"));test_retry_oom=0;
    assert(reader_progress_reserve(path));strcpy(s_path,path);test_removed=true;test_delete_error=ESP_FAIL;test_events[0]=0;
    result=book_shelf_manage_one(&management,&entry,true,&removed,test_manage_removed,NULL);
    assert(!result.reserve_failed && result.error==ESP_FAIL && removed && retries && retries->entry.removed);
    assert(!strcmp(test_events,"CMDPNRA") && test_delete_calls==deletes+1);
    test_events[0]=0;test_forget_error=ESP_FAIL;
    result=book_shelf_manage_one(&management,&entry,true,&removed,test_manage_removed,NULL);
    assert(result.error==ESP_FAIL && retries && !strcmp(test_events,"PF") && test_delete_calls==deletes+1);
    test_events[0]=0;test_forget_error=ESP_OK;
    result=book_shelf_manage_one(&management,&entry,true,&removed,test_manage_removed,NULL);
    assert(result.error==ESP_OK && !retries && !strcmp(test_events,"PF") && test_delete_calls==deletes+1);
    assert(!test_service_live);test_trace=false;test_trace_retries=NULL;
    test_delete_calls=0;test_delete_error=0;test_removed=false;test_notify_count=0;s_store_revision=0;
    free(s_shelf);s_shelf=NULL;s_count=0;s_shelf_capacity=0;
    for(int i=0;i<300;++i){snprintf(path,sizeof(path),"%s/%03d.txt",root,i);assert(unlink(path)==0);}
    snprintf(path,sizeof(path),"%s/unsupported.pdf",root);assert(unlink(path)==0);assert(rmdir(root)==0);
    s_query[0]=0;s_scan_pending=false;
    puts("book_shelf_services: PASS (cancel, handles, IO, OOM, retries, order)");
}
'''
