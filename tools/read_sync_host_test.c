// 独立目录模拟两台设备；测试使用真实交换与内容指纹，不启动无线电。
// Independent directories simulate readers; exercise real exchange and content hashes without radio.
#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "book_progress.h"
#include "book_store.h"
#include "read_sync_exchange.h"

static rs_counts_t counts;
static rs_progress_t last_prog;
static unsigned stage_mask, pause_hits;
static bool saw_expected_book;
static char expected_book[RS_BOOK_NAME_CAP];
static bool fail_ack;
static unsigned fail_write, stop_after_ack, acks;
static bool corrupt_finish;
static bool never(void) { return false; }
static bool always(void) { return true; }
static void report(rs_counts_t c) { counts = c; }
static void valid_utf8_prefix(const char* s) {
    const unsigned char* p = (const unsigned char*)s;
    while (*p) {
        if (*p < 0x80u) { p++; continue; }
        unsigned more = (*p >= 0xc2u && *p <= 0xdfu) ? 1u
                      : (*p >= 0xe0u && *p <= 0xefu) ? 2u
                      : (*p >= 0xf0u && *p <= 0xf4u) ? 3u : 99u;
        assert(more <= 3u);
        p++;
        while (more--) {
            assert((*p & 0xc0u) == 0x80u);
            p++;
        }
    }
}
static void report_prog(const rs_progress_t* p) {
    assert(p != NULL);
    valid_utf8_prefix(p->current_book);
    if (p->stage >= RS_STAGE_SCAN && p->stage <= RS_STAGE_FINISH)
        stage_mask |= 1u << (unsigned)p->stage;
    if (expected_book[0] && p->stage == RS_STAGE_SYNC && !strcmp(p->current_book, expected_book))
        saw_expected_book = true;
    last_prog = *p;
}
static void on_pause(void) { pause_hits++; }
static const rs_exchange_hooks_t test_hooks = {
    .counts = report,
    .progress = report_prog,
    .pause_point = on_pause,
};

esp_err_t book_store_existing_roots(book_store_root_t out[BOOK_STORE_ROOT_MAX], int* n) {
    *n = 1;
    strcpy(out[0].path, "books");
    return ESP_OK;
}
esp_err_t book_progress_list(book_progress_visit_fn fn, void* ctx) {
    (void)fn;
    (void)ctx;
    return ESP_OK;
}
static FILE* progress_file(const char* book, const char* mode) {
    char path[BOOK_STORE_PATH_MAX + 12];
    int len = snprintf(path, sizeof(path), "%s.progress", book);
    assert(len > 0 && (size_t)len < sizeof(path));
    return fopen(path, mode);
}
esp_err_t book_progress_sync_read(const char* book, uint32_t size, book_progress_t* p) {
    FILE* f = progress_file(book, "rb");
    if (!f) return errno == ENOENT ? ESP_ERR_NOT_FOUND : ESP_FAIL;
    assert(fread(p, sizeof(*p), 1, f) == 1 && !fclose(f));
    return p->file_size == size ? ESP_OK : ESP_ERR_NOT_FOUND;
}
esp_err_t book_progress_import(const char* book, const book_progress_t* p) {
    if (fail_write && !--fail_write) return ESP_FAIL;
    FILE* f = progress_file(book, "wb");
    assert(f && fwrite(p, sizeof(*p), 1, f) == 1);
    return fclose(f) ? ESP_FAIL : ESP_OK;
}
bool rs_message(rs_link_t* l, void* buf, size_t n, bool send) {
    if (send && fail_ack && n == 1) return false;
    if (send && n == 1 && stop_after_ack && ++acks == stop_after_ack) {
        // 模拟发送已被网络接受、但停网使对端读不到该帧。/ Accept the send, then lose its delivery when the link goes down.
        assert(!shutdown(l->fd, SHUT_WR));
        return true;
    }
    uint8_t wrong = 0;
    if (send && n == 1 && corrupt_finish) buf = &wrong;
    char* p = buf;
    while (n) {
        ssize_t k = send ? write(l->fd, p, n) : read(l->fd, p, n);
        if (k <= 0) return false;
        p += k;
        n -= k;
    }
    return true;
}
static void wait_ok(pid_t child) {
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}
static void sync_pair(const char* a, const char* b, bool drop, unsigned failure,
                      unsigned updates_a, unsigned updates_b, unsigned skipped_a) {
    int fd[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd));
    pid_t kids[2];
    for (int i = 0; i < 2; i++) {
        kids[i] = fork();
        assert(kids[i] >= 0);
        if (kids[i]) continue;
        close(fd[1 - i]);
        assert(!chdir(i ? b : a));
        rs_link_t l = { .fd = fd[i] };
        fail_ack = i && drop;
        fail_write = i ? failure : 0;
        stage_mask = pause_hits = 0;
        saw_expected_book = false;
        expected_book[0] = 0;
        bool ok = rs_exchange(&l, !i, never, &test_hooks) && rs_exchange_finish(&l, !i);
        close(l.fd);
        assert(ok == !(drop || failure) && !counts.incompatible);
        assert(counts.total == 1 && counts.completed == (unsigned)ok);
        assert(counts.updated == (i ? updates_b : updates_a));
        assert(counts.skipped == (i ? 0 : skipped_a));
        assert((stage_mask & (1u << RS_STAGE_SCAN)) && (stage_mask & (1u << RS_STAGE_HASH)) &&
               (stage_mask & (1u << RS_STAGE_MATCH)) && (stage_mask & (1u << RS_STAGE_SYNC)));
        assert(pause_hits > 0 && last_prog.hash_total > 0 && last_prog.hash_done == last_prog.hash_total);
        assert(last_prog.sync_total == 1 && last_prog.sync_done == (unsigned)ok);
        if (ok) assert(last_prog.stage == RS_STAGE_FINISH);
        _exit(0);
    }
    close(fd[0]);
    close(fd[1]);
    wait_ok(kids[0]);
    wait_ok(kids[1]);
}
static void test_version(bool host, bool obsolete) {
    int fd[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd));
    pid_t peer = fork();
    assert(peer >= 0);
    if (!peer) {
        close(fd[0]);
        rs_link_t l = { .fd = fd[1] };
        uint32_t send = obsolete ? UINT32_C(0x52530102) : RS_PROGRESS_VERSION, received = 0;
        if (host) assert(rs_message(&l, &send, sizeof(send), true));
        assert(rs_message(&l, &received, sizeof(received), false) && received == RS_PROGRESS_VERSION);
        if (!host) assert(rs_message(&l, &send, sizeof(send), true));
        char extra;
        assert(read(l.fd, &extra, 1) == 0);
        close(l.fd);
        _exit(0);
    }
    close(fd[1]);
    rs_link_t l = { .fd = fd[0] };
    assert(!rs_exchange(&l, host, always, &test_hooks));
    assert(counts.incompatible == obsolete && !counts.total && !counts.updated);
    close(l.fd);
    wait_ok(peer);
}
static void put(const char* path, const char* data) {
    FILE* f = fopen(path, "wb");
    assert(f && fputs(data, f) >= 0 && !fclose(f));
}
static void expect(const char* path, const char* data) {
    FILE* f = fopen(path, "rb");
    char bytes[64];
    size_t len = strlen(data);
    assert(f && len < sizeof(bytes) && fread(bytes, 1, sizeof(bytes), f) == len);
    assert(!ferror(f) && !fclose(f) && !memcmp(bytes, data, len));
}
static void seed(const char* path, uint32_t size, uint16_t chapter, uint32_t offset) {
    book_progress_t p = { .file_size = size, .chapter = chapter, .byte_off = offset, .pct = 60 };
    assert(!book_progress_import(path, &p));
}
static void position(const char* path, uint32_t size, uint16_t chapter, uint32_t offset) {
    book_progress_t p;
    assert(!book_progress_sync_read(path, size, &p) && p.chapter == chapter && p.byte_off == offset);
}
static void unread(const char* path, uint32_t size) {
    book_progress_t p;
    assert(book_progress_sync_read(path, size, &p) == ESP_ERR_NOT_FOUND);
}
static void setup(const char* device, const char* copy) {
    assert(!mkdir(device, 0700) && !chdir(device) && !mkdir("books", 0700));
    put(copy, "abc");
    assert(!chdir(".."));
}
static void finish_pair(bool lose_last_ack) {
    const char* devices[] = { "ap", "sta" };
    char path[64], data[24];
    int fds[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fds));
    pid_t kids[2];
    for (int i = 0; i < 2; i++) {
        kids[i] = fork();
        assert(kids[i] >= 0);
        if (kids[i]) continue;
        close(fds[1 - i]);
        assert(!chdir(devices[i]));
        rs_link_t link = { .fd = fds[i] };
        stop_after_ack = !i && lose_last_ack ? 6 : 0;
        stage_mask = pause_hits = 0;
        saw_expected_book = false;
        strcpy(expected_book, "book-5");
        bool books_ok = rs_exchange(&link, !i, never, &test_hooks);
        bool ok = books_ok && rs_exchange_finish(&link, !i);
        close(link.fd);
        // 旧版会把 books_ok 当作创建方的成功。/ Previously books_ok alone made the host report success.
        assert(books_ok == (!i || !lose_last_ack) && ok == !lose_last_ack);
        assert(counts.total == 6u && counts.completed == (i && lose_last_ack ? 5u : 6u));
        assert(counts.updated == (i && lose_last_ack ? 6u : 0u));
        assert(last_prog.scanned == 6u && last_prog.hash_total == 6u && last_prog.hash_done == 6u);
        assert(last_prog.sync_total == 6u && saw_expected_book && pause_hits >= 12u);
        _exit(0);
    }
    close(fds[0]);
    close(fds[1]);
    wait_ok(kids[0]);
    wait_ok(kids[1]);
    assert(!chdir("sta"));
    for (unsigned j = 0; j < 6; j++) {
        snprintf(path, sizeof(path), "books/book-%u.txt", j);
        snprintf(data, sizeof(data), "book-%u", j);
        position(path, strlen(data), 1, 2);
    }
    assert(!chdir(".."));
}
static void finish_cases(void) {
    for (unsigned i = 0; i < 2; i++) {
        const char* dir = i ? "sta" : "ap";
        assert(!mkdir(dir, 0700) && !chdir(dir) && !mkdir("books", 0700));
        for (unsigned j = 0; j < 6; j++) {
            char path[64], data[24];
            snprintf(path, sizeof(path), "books/book-%u.txt", j);
            snprintf(data, sizeof(data), "book-%u", j);
            put(path, data);
            if (!i) seed(path, strlen(data), 1, 2);
        }
        assert(!chdir(".."));
    }
    finish_pair(true);
    finish_pair(false);
}
static void reject_bad_finish(bool host) {
    int fds[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fds));
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
        close(fds[0]);
        rs_link_t peer = { .fd = fds[1] };
        corrupt_finish = true;
        assert(rs_exchange_finish(&peer, !host) == !host);
        close(peer.fd);
        _exit(0);
    }
    close(fds[1]);
    rs_link_t link = { .fd = fds[0] };
    assert(!rs_exchange_finish(&link, host));
    close(link.fd);
    wait_ok(child);
}
static void progress_and_utf8_cases(void) {
    // 验证大文件 64KiB 哈希让位检查点、超长 UTF-8 中文书名截断与 0 本共有书边界。
    // Verify 64 KiB hash pause checkpoints, long UTF-8 title truncation and zero-shared-book handling.
    const char* long_title =
        "books/三体全集典藏版之地球往事黑暗森林死神永生超长中文书名截断边界测试第一卷第二卷第三卷.epub";
    char big[70000];
    memset(big, 'Z', sizeof(big));
    for (int i = 0; i < 2; i++) {
        const char* dir = i ? "utf8_b" : "utf8_a";
        assert(!mkdir(dir, 0700) && !chdir(dir) && !mkdir("books", 0700));
        FILE* f = fopen(long_title, "wb");
        assert(f && fwrite(big, 1, sizeof(big), f) == sizeof(big) && !fclose(f));
        if (!i) seed(long_title, sizeof(big), 3, 42);
        assert(!chdir(".."));
    }
    int fds[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fds));
    pid_t kids[2];
    for (int i = 0; i < 2; i++) {
        kids[i] = fork();
        assert(kids[i] >= 0);
        if (kids[i]) continue;
        close(fds[1 - i]);
        assert(!chdir(i ? "utf8_b" : "utf8_a"));
        rs_link_t l = { .fd = fds[i] };
        stage_mask = pause_hits = 0;
        expected_book[0] = 0;
        bool ok = rs_exchange(&l, !i, never, &test_hooks) && rs_exchange_finish(&l, !i);
        close(l.fd);
        assert(ok && counts.total == 1 && counts.completed == 1);
        assert(last_prog.stage == RS_STAGE_FINISH && last_prog.hash_total == 1 && last_prog.hash_done == 1);
        assert(pause_hits >= 4u);
        _exit(0);
    }
    close(fds[0]);
    close(fds[1]);
    wait_ok(kids[0]);
    wait_ok(kids[1]);

    // 0 本共有书（两端目录均为空）。/ Zero shared books (empty libraries on both sides).
    for (int i = 0; i < 2; i++) {
        const char* dir = i ? "empty_b" : "empty_a";
        assert(!mkdir(dir, 0700) && !chdir(dir) && !mkdir("books", 0700));
        assert(!chdir(".."));
    }
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, fds));
    for (int i = 0; i < 2; i++) {
        kids[i] = fork();
        assert(kids[i] >= 0);
        if (kids[i]) continue;
        close(fds[1 - i]);
        assert(!chdir(i ? "empty_b" : "empty_a"));
        rs_link_t l = { .fd = fds[i] };
        stage_mask = pause_hits = 0;
        expected_book[0] = 0;
        bool ok = rs_exchange(&l, !i, never, &test_hooks) && rs_exchange_finish(&l, !i);
        close(l.fd);
        assert(ok && counts.total == 0 && counts.completed == 0);
        assert((stage_mask & (1u << RS_STAGE_SCAN)) && !(stage_mask & (1u << RS_STAGE_HASH)) &&
               (stage_mask & (1u << RS_STAGE_FINISH)) && last_prog.stage == RS_STAGE_FINISH);
        _exit(0);
    }
    close(fds[0]);
    close(fds[1]);
    wait_ok(kids[0]);
    wait_ok(kids[1]);
}
static void structural_pair(const char *a, const char *b, bool offer_a, bool offer_b) {
    bool offers[2]={offer_a,offer_b};const char *dirs[2]={a,b};
    int fd[2];assert(!socketpair(AF_UNIX,SOCK_STREAM,0,fd));pid_t kids[2];
    for(unsigned i=0;i<2;++i){
        kids[i]=fork();assert(kids[i]>=0);if(kids[i])continue;
        close(fd[1-i]);assert(!chdir(dirs[i]));
        rs_link_t link={.fd=fd[i],.offer_structural_positions=offers[i]};
        assert(rs_exchange(&link,i==0,never,NULL)&&rs_exchange_finish(&link,i==0));
        close(fd[i]);_exit(0);
    }
    close(fd[0]);close(fd[1]);wait_ok(kids[0]);wait_ok(kids[1]);
}
static void structural_cases(void) {
    const char *left="books/source.mobi",*right="books/other.mobi";
    setup("xp-host",left);setup("xp-joiner",right);
    assert(!chdir("xp-host"));
    book_progress_t xp={.file_size=3,.chapter=7,.byte_off=1801,.pct=77,.has_position=true,
        .position={.fragment=18,.path_len=2,.path={1,2},.offset=1,.text_off_hint=1793}};
    assert(re_xpointer_pack_hybrid(&xp.position,7));
    assert(!book_progress_import(left,&xp)&&!chdir(".."));
    structural_pair("xp-host","xp-joiner",true,false);
    assert(!chdir("xp-joiner"));
    book_progress_t got;
    assert(!book_progress_sync_read(right,3,&got)&&!got.has_position&&got.byte_off==1801&&got.chapter==7&&!chdir(".."));
    structural_pair("xp-host","xp-joiner",true,true);
    assert(!chdir("xp-joiner"));
    assert(!book_progress_sync_read(right,3,&got)&&got.has_position&&got.pct==77&&got.byte_off==1801&&
           !memcmp(&got.position,&xp.position,sizeof(xp.position)));
    re_xpointer_t actual;
    assert(re_xpointer_unpack_hybrid(&got.position,7,18,&actual) && actual.fragment==18);
    xp.chapter=8;
    assert(re_xpointer_pack_hybrid(&actual,8)); xp.position=actual;
    assert(!book_progress_import(right,&xp)&&!chdir(".."));
    structural_pair("xp-host","xp-joiner",false,true);
    assert(!chdir("xp-host"));
    assert(!book_progress_sync_read(left,3,&got)&&!got.has_position&&got.chapter==8&&!chdir(".."));
    puts("reading sync: structural capability both ways; mixed peers receive exactly the legacy hint");
}

int main(int argc, char** argv) {
    assert(argc == 2 && !chdir(argv[1]));
    signal(SIGPIPE, SIG_IGN);
    finish_cases();
    structural_cases();
    progress_and_utf8_cases();
    reject_bad_finish(true);
    reject_bad_finish(false);
    test_version(true, true);
    test_version(false, true);
    test_version(true, false);
    const char *a = "books/one.txt", *b = "books/renamed.txt", *alias = "books/alias.txt";
    setup("a", a);
    setup("b", b);
    assert(!chdir("a"));
    seed(a, 3, 1, 9);
    put("books/same-title.txt", "abe");
    seed("books/same-title.txt", 3, 0, 1);
    put("books/absent.txt", "longer");
    seed("books/absent.txt", 6, 0, 1);
    put("books/marks-only.txt", "bookmarks only");
    put("books/local-only.txt", "local bookmarks with no progress");
    put("books/one.txt.marks", "local bookmark A");
    put("books/marks-only.txt.marks", "do not synchronize");
    put("books/local-only.txt.marks", "do not count as skipped");
    assert(!chdir("../b"));
    put(alias, "abc");
    put("books/same-title.txt", "abd");
    put("books/marks-only.txt", "bookmarks only");
    put("books/renamed.txt.marks", "different local bookmark B");
    assert(!chdir(".."));

    // 未读、同书改名和多副本可续读；提交部分副本或丢失确认不能算完成。
    // Import unread or renamed copies and aliases; a partial write or lost ack never counts as complete.
    sync_pair("a", "b", false, 1, 0, 0, 2);
    sync_pair("a", "b", false, 2, 0, 1, 2);
    sync_pair("a", "b", true, 0, 0, 1, 2);
    sync_pair("a", "b", false, 0, 0, 0, 2);
    assert(!chdir("b"));
    position(b, 3, 1, 9);
    position(alias, 3, 1, 9);
    unread("books/same-title.txt", 3);
    unread("books/marks-only.txt", 14);
    assert(access("books/absent.txt", F_OK) < 0 && access("books/marks-only.txt.marks", F_OK) < 0);
    seed(alias, 3, 2, 1);
    assert(!chdir(".."));
    sync_pair("a", "b", false, 0, 1, 1, 2);
    assert(!chdir("a"));
    position(a, 3, 2, 1);
    expect("books/one.txt.marks", "local bookmark A");
    expect("books/marks-only.txt.marks", "do not synchronize");
    expect("books/local-only.txt.marks", "do not count as skipped");
    assert(!chdir("../b"));
    position(b, 3, 2, 1);
    expect("books/renamed.txt.marks", "different local bookmark B");
    assert(access("books/alias.txt.marks", F_OK) < 0 && access("rsync", F_OK) < 0);
    puts("reading sync: progress only, renamed/unread/alias, full content match, partial writes, final book ack loss (6/6 vs 5/6 cannot report success), invalid finish markers, retry, cancellation and wire version passed");
    return 0;
}
