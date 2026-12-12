// 仅交换阅读位置；固定宽度小端字段只在配对后的兼容设备间传递。
// Exchange reading positions only, using fixed-width little-endian fields between paired, compatible readers.
#include "read_sync_exchange.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "book_file_path.h"
#include "book_store.h"
#include "book_progress.h"
#include "psa/crypto.h"
#include "settings.h"

#define MAX_BOOKS 65536u
typedef struct {
    uint8_t id[32];
    uint32_t size, has_progress;
} identity_t;
typedef struct {
    identity_t item;
    char* path;
} file_t;
typedef struct {
    file_t* v;
    size_t n, cap;
} inventory_t;
typedef struct {
    uint32_t offset;
    uint16_t chapter;
    uint8_t progress, pct;
} summary_t;
typedef struct { summary_t legacy; re_xpointer_t pos; bool has_pos; } checkpoint_t;
_Static_assert(
    sizeof(identity_t) == 40 && sizeof(summary_t) == 8 &&
        __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__,
    "sync wire layout");
static bool add_file(inventory_t* v, const char* path, uint32_t size) {
    if (v->n == v->cap) {
        size_t n = v->cap ? v->cap * 2 : 32;
        void* p = n <= MAX_BOOKS ? realloc(v->v, n * sizeof(*v->v)) : NULL;
        if (!p) return false;
        v->v = p;
        v->cap = n;
    }
    char* p = strdup(path);
    if (!p) return false;
    v->v[v->n++] = (file_t){ .path = p, .item.size = size };
    return true;
}
static void emit_counts(const rs_exchange_hooks_t* hooks, rs_counts_t s) {
    if (hooks && hooks->counts) hooks->counts(s);
}
static void emit_progress(const rs_exchange_hooks_t* hooks, const rs_progress_t* p) {
    if (hooks && hooks->progress) hooks->progress(p);
}
static void maybe_pause(const rs_exchange_hooks_t* hooks) {
    if (hooks && hooks->pause_point) hooks->pause_point();
}
// 提取去扩展名的显示书名并按 UTF-8 边界截断，不读写 NVS 或磁盘。
// Extract a stem display title trimmed at UTF-8 boundaries without NVS or disk I/O.
static void book_display_name(const char* path, char out[RS_BOOK_NAME_CAP]) {
    out[0] = 0;
    if (!path || !path[0]) return;
    const char* base = strrchr(path, '/');
    base = base ? base + 1 : path;
    size_t len = strlen(base);
    const char* dot = strrchr(base, '.');
    if (dot && dot != base) len = (size_t)(dot - base);
    if (!len) len = strlen(base);
    if (len >= RS_BOOK_NAME_CAP) {
        len = RS_BOOK_NAME_CAP - 1;
        while (len && ((unsigned char)base[len] & 0xc0u) == 0x80u) --len;
    }
    memcpy(out, base, len);
    out[len] = 0;
}
typedef struct {
    inventory_t* v;
    book_store_root_t* roots;
    int nr;
    bool (*cancel)(void);
    const rs_exchange_hooks_t* hooks;
    rs_progress_t* prog;
    bool ok;
} history_walk_t;
static bool add_history(const char* path, const book_progress_t* p, void* ctx) {
    history_walk_t* w = ctx;
    if (w->cancel()) return w->ok = false;
    maybe_pause(w->hooks);
    if (!book_file_path_supported(path)) return true;
    // 书根内已扫描；卡外或已删除的历史路径不作占位。/ Roots are already indexed; do not create placeholders for missing media or books.
    for (int i = 0; i < w->nr; i++) {
        size_t n = strlen(w->roots[i].path);
        if (!strncmp(w->roots[i].path, path, n) && path[n] == '/') return true;
    }
    if (strncmp(path, "/sdcard/", 8) && strncmp(path, "/flash/", 7)) return true;
    struct stat st;
    if (stat(path, &st)) return w->ok = errno == ENOENT || errno == ENOTDIR;
    if (!S_ISREG(st.st_mode) || !p->file_size || st.st_size != p->file_size) return true;
    w->ok = add_file(w->v, path, p->file_size);
    if (w->ok && w->prog) {
        w->prog->scanned = (unsigned)w->v->n;
        book_display_name(path, w->prog->current_book);
        emit_progress(w->hooks, w->prog);
    }
    return w->ok;
}
static bool scan(
    inventory_t* v, const char* dir, bool (*cancel)(void), const rs_exchange_hooks_t* hooks,
    rs_progress_t* prog) {
    // 目录栈用堆；读取子目录前关闭父目录。/ Heap directory stack; close each parent before opening a child.
    typedef struct node {
        struct node* next;
        char path[BOOK_STORE_PATH_MAX];
    } node_t;
    node_t* head = malloc(sizeof(*head));
    if (!head) return false;
    head->next = NULL;
    strcpy(head->path, dir);
    bool ok = true;
    while (ok && head) {
        node_t* d = head;
        head = d->next;
        DIR* fp = opendir(d->path);
        if (!fp) ok = false;
        while (ok) {
            errno = 0;
            struct dirent* ent = readdir(fp);
            if (!ent) {
                ok = !errno;
                break;
            }
            if (cancel()) {
                ok = false;
                break;
            }
            maybe_pause(hooks);
            if (ent->d_name[0] == '.') continue;
            char path[BOOK_STORE_PATH_MAX];
            if (snprintf(path, sizeof(path), "%s/%s", d->path, ent->d_name) >= (int)sizeof(path))
                continue;
            struct stat st;
            if (stat(path, &st)) {
                ok = false;
                break;
            }
            if (S_ISDIR(st.st_mode)) {
                node_t* n = malloc(sizeof(*n));
                if (!n) {
                    ok = false;
                    break;
                }
                strcpy(n->path, path);
                n->next = head;
                head = n;
            } else if (
                S_ISREG(st.st_mode) && st.st_size > 0 && (uint64_t)st.st_size <= UINT32_MAX &&
                book_file_path_supported(path)) {
                ok = add_file(v, path, st.st_size);
                if (ok && prog) {
                    prog->scanned = (unsigned)v->n;
                    book_display_name(path, prog->current_book);
                    emit_progress(hooks, prog);
                }
            }
        }
        if (fp) closedir(fp);
        free(d);
    }
    while (head) {
        node_t* n = head->next;
        free(head);
        head = n;
    }
    return ok;
}
// 仅在明确发起的同步会话中扫描大小匹配的原文件。/ Hash size-matched source files only during an explicit sync.
static bool hash_book(file_t* f, bool (*cancel)(void), const rs_exchange_hooks_t* hooks) {
    FILE* fp = fopen(f->path, "rb");
    if (!fp) return false;
    uint8_t* buf = malloc(8192);
    size_t got, len = 0;
    uint64_t total = 0;
    unsigned chunks = 0;
    psa_hash_operation_t h = PSA_HASH_OPERATION_INIT;
    bool ok = buf && psa_crypto_init() == PSA_SUCCESS &&
              psa_hash_setup(&h, PSA_ALG_SHA_256) == PSA_SUCCESS;
    while (ok && !cancel() && (got = fread(buf, 1, 8192, fp))) {
        total += got;
        ok = psa_hash_update(&h, buf, got) == PSA_SUCCESS;
        if (ok && (++chunks & 7u) == 0u) maybe_pause(hooks);
    }
    ok = ok && !cancel() && !ferror(fp) && total == f->item.size &&
         psa_hash_finish(&h, f->item.id, sizeof(f->item.id), &len) == PSA_SUCCESS &&
         len == sizeof(f->item.id);
    psa_hash_abort(&h);
    if (fclose(fp)) ok = false;
    free(buf);
    return ok;
}
static int by_id(const void* a, const void* b) {
    return memcmp(a, b, 32);
}
static int by_size(const void* a, const void* b) {
    uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b;
    return (x > y) - (x < y);
}
static bool array(rs_link_t* l, void* data, size_t n, size_t width, bool send) {
    uint8_t* p = data;
    while (n) {
        size_t m = n > RS_FRAME / width ? RS_FRAME / width : n;
        if (!rs_message(l, p, m * width, send)) return false;
        p += m * width;
        n -= m;
    }
    return true;
}
static bool list(rs_link_t* l, bool send, void** items, uint32_t* count, size_t width) {
    if (!rs_message(l, count, 4, send) || *count > MAX_BOOKS) return false;
    if (!send && *count) {
        *items = calloc(*count, width);
        if (!*items) return false;
    }
    return array(l, *items, *count, width, send);
}
static bool swap_list(
    rs_link_t* l, bool host, void* mine, uint32_t n, void** other, uint32_t* count, size_t width) {
    return host ? (list(l, false, other, count, width) && list(l, true, &mine, &n, width))
                : (list(l, true, &mine, &n, width) && list(l, false, other, count, width));
}
static bool state(rs_link_t *l, bool send, bool structural, checkpoint_t *checkpoint) {
    summary_t *s = &checkpoint->legacy;
    if (!rs_message(l,s,sizeof(*s),send) || s->progress > 1 || s->pct > 100) return false;
    if (!structural) return true;
    uint8_t raw[RE_XP_WIRE_BYTES] = {0};
    if (send && checkpoint->has_pos && !re_xpointer_encode(&checkpoint->pos,raw)) return false;
    if (!rs_message(l,raw,sizeof(raw),send)) return false;
    if (!send) {
        uint8_t zeros[RE_XP_WIRE_BYTES] = {0};
        if (!memcmp(raw,zeros,sizeof(raw))) return true;
        re_xpointer_t *pos = &checkpoint->pos;
        if (!s->progress || !re_xpointer_decode(raw,sizeof(raw),pos) || pos->fragment != s->chapter) return false;
        checkpoint->has_pos = true;
    }
    return true;
}
static bool later(uint16_t chapter, uint32_t offset, uint16_t old_chapter, uint32_t old_offset) {
    return chapter > old_chapter || (chapter == old_chapter && offset > old_offset);
}
static bool collect(const file_t *f, checkpoint_t *checkpoint) {
    book_progress_t p;
    esp_err_t e = book_progress_sync_read(f->path, f->item.size, &p);
    if (e == ESP_ERR_NOT_FOUND) return true;
    if (e != ESP_OK) return false;
    summary_t *s = &checkpoint->legacy;
    if (!s->progress || later(p.chapter,p.byte_off,s->chapter,s->offset) ||
        (p.chapter==s->chapter && p.byte_off==s->offset && p.has_position && !checkpoint->has_pos)) {
        *s = (summary_t){.offset=p.byte_off,.chapter=p.chapter,.progress=1,.pct=p.pct};
        checkpoint->has_pos=p.has_position;
        checkpoint->pos=p.position;
    }
    return true;
}
static bool one(rs_link_t *l, bool host, bool structural, file_t *files, size_t count,
                rs_counts_t *stats, bool (*cancel)(void)) {
    checkpoint_t a={0}, b={0};
    for (size_t j=0;j<count;++j) if (cancel() || !collect(files+j,&a)) return false;
    if (!(host ? (state(l,false,structural,&b) && state(l,true,structural,&a))
               : (state(l,true,structural,&a) && state(l,false,structural,&b)))) return false;
    if (b.legacy.progress && (!a.legacy.progress || later(b.legacy.chapter,b.legacy.offset,a.legacy.chapter,a.legacy.offset) ||
        (b.legacy.chapter==a.legacy.chapter && b.legacy.offset==a.legacy.offset && b.has_pos && !a.has_pos))) a=b;
    const summary_t *s=&a.legacy;
    bool changed=false;
    for (size_t j=0;j<count&&s->progress;++j) {
        if (cancel()) return false;
        book_progress_t p;
        esp_err_t e=book_progress_sync_read(files[j].path,files[j].item.size,&p);
        if (e!=ESP_OK&&e!=ESP_ERR_NOT_FOUND) return false;
        if (e==ESP_ERR_NOT_FOUND || later(s->chapter,s->offset,p.chapter,p.byte_off) ||
            (s->chapter==p.chapter&&s->offset==p.byte_off&&a.has_pos&&!p.has_position)) {
            p=(book_progress_t){.file_size=files[j].item.size,.chapter=s->chapter,.byte_off=s->offset,
                .pct=s->pct,.px=app_settings_book_px(),.position=a.pos,.has_position=a.has_pos};
            if (book_progress_import(files[j].path,&p)!=ESP_OK) return false;
            // 同书多副本只计一次；即使后续副本或对端确认失败也保留计数。
            // Count a content group once, even if a later alias or acknowledgement fails.
            if (!changed) { ++stats->updated; changed=true; }
        }
    }
    uint8_t ack=1;
    return !cancel() && rs_message(l,&ack,1,!host) && ack==1 && rs_message(l,&ack,1,host) && ack==1;
}
bool rs_exchange(rs_link_t* l, bool host, bool (*cancel)(void), const rs_exchange_hooks_t* hooks) {
    uint32_t version = RS_PROGRESS_VERSION, peer = version;
    bool ok = false;
    inventory_t v = { 0 };
    rs_counts_t stats = { 0 };
    rs_progress_t prog = { 0 };
    uint32_t *sizes = NULL, *other_sizes = NULL, on = 0;
    identity_t *ids = NULL, *remote = NULL;
    uint32_t n = 0, rn = 0;
    book_store_root_t roots[BOOK_STORE_ROOT_MAX];
    int nr = 0;
    if (host ? (!rs_message(l, &peer, 4, false) || !rs_message(l, &version, 4, true))
             : (!rs_message(l, &version, 4, true) || !rs_message(l, &peer, 4, false)))
        goto end;
    if (peer != version) {
        stats.incompatible = true;
        goto end;
    }
    prog.stage = RS_STAGE_SCAN;
    emit_progress(hooks, &prog);
    if (cancel() || book_store_existing_roots(roots, &nr) != ESP_OK) goto end;
    for (int i = 0; i < nr; i++)
        if (!scan(&v, roots[i].path, cancel, hooks, &prog)) goto end;
    history_walk_t w = { &v, roots, nr, cancel, hooks, &prog, true };
    if (book_progress_list(add_history, &w) != ESP_OK || !w.ok) goto end;
    sizes = calloc(v.n + 1, 4);
    ids = calloc(v.n + 1, sizeof(*ids));
    if (!sizes || !ids) goto end;
    for (size_t i = 0; i < v.n; i++) sizes[i] = v.v[i].item.size;
    maybe_pause(hooks);
    // 0 不可能为合法书籍大小。旧端只对正文件大小做匹配，因此会安全忽略这个扩展标志。
    // Zero cannot be a book size. Legacy peers only search for positive file sizes, so ignore this capability marker.
    const bool offer = l->offer_structural_positions && v.n < MAX_BOOKS;
    if (!swap_list(l, host, sizes, (uint32_t)v.n + offer, (void**)&other_sizes, &on, 4)) goto end;
    if (on) qsort(other_sizes, on, 4, by_size);
    const bool structural = offer && on && other_sizes[0] == 0;
    // 预统计大小匹配的候选书总数，使耗时最长的指纹校验阶段有准确百分比。
    // Pre-count size-matched candidates so the lengthy hashing stage reports an accurate percentage.
    unsigned hash_total = 0;
    if (on) {
        for (size_t i = 0; i < v.n; i++) {
            if (bsearch(&v.v[i].item.size, other_sizes, on, 4, by_size)) hash_total++;
        }
    }
    prog.hash_total = hash_total;
    prog.hash_done = 0;
    prog.current_book[0] = 0;
    if (hash_total) {
        prog.stage = RS_STAGE_HASH;
        emit_progress(hooks, &prog);
    }
    for (size_t i = 0; i < v.n; i++) {
        if (cancel()) goto end;
        maybe_pause(hooks);
        file_t* f = v.v + i;
        checkpoint_t s = {0};
        if (!collect(f, &s)) goto end;
        bool candidate = on && bsearch(&f->item.size, other_sizes, on, 4, by_size);
        // 不匹配的文件只在本机计入跳过项，不发送路径或书名。/ Count unmatched progress locally without sending a path or title.
        if (!candidate) {
            stats.skipped += s.legacy.progress;
            free(f->path);
            f->path = NULL;
            continue;
        }
        book_display_name(f->path, prog.current_book);
        emit_progress(hooks, &prog);
        if (!hash_book(f, cancel, hooks)) goto end;
        f->item.has_progress = s.legacy.progress;
        ids[n++] = f->item;
        prog.hash_done++;
        emit_progress(hooks, &prog);
    }
    size_t keep = 0;
    for (size_t i = 0; i < v.n; i++)
        if (v.v[i].path) v.v[keep++] = v.v[i];
    v.n = keep;
    prog.stage = RS_STAGE_MATCH;
    prog.current_book[0] = 0;
    emit_progress(hooks, &prog);
    maybe_pause(hooks);
    if (!swap_list(l, host, ids, n, (void**)&remote, &rn, sizeof(*ids))) goto end;
    if (rn) qsort(remote, rn, sizeof(*ids), by_id);
    if (v.n) qsort(v.v, v.n, sizeof(*v.v), by_id);
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {
            emit_counts(hooks, stats);
            prog.sync_total = stats.total;
            prog.sync_done = 0;
            prog.updated = stats.updated;
            prog.current_book[0] = 0;
            prog.stage = stats.total ? RS_STAGE_SYNC : RS_STAGE_FINISH;
            emit_progress(hooks, &prog);
        }
        for (size_t i = 0; i < v.n;) {
            size_t j = i + 1;
            bool hist = v.v[i].item.has_progress;
            while (j < v.n && !by_id(&v.v[i], &v.v[j])) hist |= v.v[j++].item.has_progress;
            identity_t* r = rn ? bsearch(&v.v[i].item, remote, rn, sizeof(*ids), by_id) : NULL;
            if (r) {
                while (r > remote && !by_id(r, r - 1)) r--;
                for (; r < remote + rn && !by_id(r, &v.v[i]); r++) {
                    if (r->size != v.v[i].item.size || r->has_progress > 1) goto end;
                    hist |= r->has_progress;
                }
                if (hist) {
                    if (!pass)
                        stats.total++;
                    else {
                        maybe_pause(hooks);
                        book_display_name(v.v[i].path, prog.current_book);
                        prog.sync_done = stats.completed;
                        prog.updated = stats.updated;
                        emit_progress(hooks, &prog);
                        if (cancel() || !one(l, host, structural, &v.v[i], j - i, &stats, cancel)) goto end;
                        stats.completed++;
                        prog.sync_done = stats.completed;
                        prog.updated = stats.updated;
                        emit_counts(hooks, stats);
                        emit_progress(hooks, &prog);
                        maybe_pause(hooks);
                    }
                }
            } else if (!pass && hist)
                stats.skipped++;
            i = j;
        }
    }
    prog.stage = RS_STAGE_FINISH;
    prog.sync_done = stats.completed;
    prog.sync_total = stats.total;
    prog.updated = stats.updated;
    prog.current_book[0] = 0;
    emit_progress(hooks, &prog);
    ok = true;
end:
    prog.sync_done = stats.completed;
    prog.sync_total = stats.total;
    prog.updated = stats.updated;
    emit_counts(hooks, stats);
    emit_progress(hooks, &prog);
    for (size_t i = 0; i < v.n; i++) free(v.v[i].path);
    free(v.v);
    free(ids);
    free(remote);
    free(sizes);
    free(other_sizes);
    return ok;
}


bool rs_exchange_finish(rs_link_t* link, bool host) {
    enum { JOIN_DONE = 0x4a, HOST_DONE = 0x48 };
    uint8_t join = JOIN_DONE, creator = HOST_DONE;
    if (host)
        return rs_message(link, &join, sizeof(join), false) && join == JOIN_DONE &&
               rs_message(link, &creator, sizeof(creator), true);
    return rs_message(link, &join, sizeof(join), true) &&
           rs_message(link, &creator, sizeof(creator), false) && creator == HOST_DONE;
}
