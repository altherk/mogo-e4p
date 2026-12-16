#!/usr/bin/env python3
"""中文：验证真实系统日志纯核心（双环、脱敏、轮转、I/O 故障）与 RTC 黑匣子（开机序号、重启原因、浅睡轨迹）。
English: Verify the real system-log core (dual rings, redaction, rotation, I/O faults) and RTC black-box (boot seq, restart note, sleep trace).
"""
from pathlib import Path
import subprocess
import tempfile

from home_cover_cache_host_test import function
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]

UNIT = r'''
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "system_log_core.h"
#include "board_crashlog.h"

static int s_fault;
static size_t test_fwrite(const void *p, size_t s, size_t n, FILE *f);
static int test_fflush(FILE *f);
static int test_fsync(int fd);
static int test_fclose(FILE *f);
static int test_rename(const char *a, const char *b);
#define fwrite test_fwrite
#define fflush test_fflush
#define fsync test_fsync
#define fclose test_fclose
#define rename test_rename
#include "system_log_core.c"
#undef fwrite
#undef fflush
#undef fsync
#undef fclose
#undef rename
#include "log_snapshot.c"

static size_t test_fwrite(const void *p, size_t s, size_t n, FILE *f) {
    return s_fault == 1 ? 0 : fwrite(p, s, n, f);
}
static int test_fflush(FILE *f) {
    int r = fflush(f);
    return s_fault == 2 ? EOF : r;
}
static int test_fsync(int fd) {
    return s_fault == 3 ? -1 : fsync(fd);
}
static int test_fclose(FILE *f) {
    int r = fclose(f);
    return s_fault == 4 ? EOF : r;
}
static int test_rename(const char *a, const char *b) {
    return s_fault == 5 ? -1 : rename(a, b);
}

static int64_t s_now_us = 12345000;
int64_t esp_timer_get_time(void) { return s_now_us; }

static void read_all(const char *path, char *buf, size_t cap) {
    FILE *f = fopen(path, "r");
    assert(f != NULL);
    size_t n = fread(buf, 1, cap - 1, f);
    buf[n] = '\0';
    assert(fclose(f) == 0);
}

static void test_ring(void) {
    uint8_t mem[32];
    syslog_ring_t r;
    syslog_ring_init(&r, mem, sizeof(mem));
    assert(!syslog_ring_push(&r, "line1\n", 6));
    assert(!syslog_ring_push(&r, "line2\n", 6));
    assert(!syslog_ring_push(&r, "line3\n", 6));
    assert(r.len == 18 && r.pushed_lines == 3 && r.dropped_lines == 0);

    // 推入超过剩余容量的行，触发按行边界淘汰旧行。
    // Pushing past free space evicts oldest complete lines cleanly.
    assert(syslog_ring_push(&r, "0123456789abcdef\n", 17));
    assert(r.dropped_lines == 1 && r.dropped_bytes == 6);
    assert(r.len == 29);

    // 部分弹出优先停在换行边界。/ Partial pop stops at newline boundary.
    char out[64];
    size_t n = syslog_ring_pop(&r, out, 10);
    assert(n == 6 && memcmp(out, "line2\n", 6) == 0);
    n = syslog_ring_pop(&r, out, sizeof(out));
    assert(n == 23 && memcmp(out, "line3\n0123456789abcdef\n", 23) == 0);
    assert(r.len == 0);

    // 超长单行截断并补换行。/ Oversized single line truncates cleanly with '\n'.
    char huge[64];
    memset(huge, 'A', sizeof(huge));
    syslog_ring_push(&r, huge, sizeof(huge));
    assert(r.len == sizeof(mem));
    n = syslog_ring_pop(&r, out, sizeof(out));
    assert(n == sizeof(mem) && out[n - 1] == '\n' && out[0] == 'A');
    syslog_ring_reset(&r);
    assert(r.len == 0);
}

static void test_crit_ring(void) {
    char slots[4][SYSLOG_CRIT_LINE_MAX];
    syslog_crit_ring_t c;
    syslog_crit_init(&c, slots, 4);
    assert(!syslog_crit_push(&c, "c0", 2));
    assert(!syslog_crit_push(&c, "c1\n", 3));
    assert(!syslog_crit_push(&c, "c2\n", 3));
    assert(!syslog_crit_push(&c, "c3\n", 3));
    assert(c.count == 4 && c.dropped == 0);

    // 满载后覆写最旧关键槽并计入 dropped。/ Full ring overwrites oldest slot and increments dropped.
    assert(syslog_crit_push(&c, "c4\n", 3));
    assert(c.count == 4 && c.dropped == 1 && c.pushed == 5);

    char out[SYSLOG_CRIT_LINE_MAX];
    assert(syslog_crit_pop(&c, out, sizeof(out)) == 3 && memcmp(out, "c1\n", 3) == 0);
    assert(syslog_crit_pop(&c, out, sizeof(out)) == 3 && memcmp(out, "c2\n", 3) == 0);
    assert(syslog_crit_pop(&c, out, sizeof(out)) == 3 && memcmp(out, "c3\n", 3) == 0);
    assert(syslog_crit_pop(&c, out, sizeof(out)) == 3 && memcmp(out, "c4\n", 3) == 0);
    assert(c.count == 0);

    // 超长关键行截断且以 '\n' 结尾。/ Oversized critical line truncates with trailing '\n'.
    char big[SYSLOG_CRIT_LINE_MAX + 64];
    memset(big, 'Z', sizeof(big));
    assert(!syslog_crit_push(&c, big, sizeof(big)));
    size_t n = syslog_crit_pop(&c, out, sizeof(out));
    assert(n == SYSLOG_CRIT_LINE_MAX - 1 && out[n - 1] == '\n');
}

static void test_formatting_and_redaction(void) {
    char out[512];

    // UTC 2025-11-27 12:00:00 -> 北京时间 UTC+8 2025-11-27 20:00:00
    const int64_t wall = 1764244800LL;
    const char *ansi = "\x1b[0;31mE (420) tag: hello\r\nworld\x1b[0m\n";
    size_t n = syslog_format_line(out, sizeof(out), 420000, wall, ansi, strlen(ansi));
    assert(n > 0 && out[n - 1] == '\n');
    assert(strncmp(out, "2025-11-27 20:00:00 +420ms ", 27) == 0);
    assert(strstr(out, "E (420) tag: hello world") != NULL);
    assert(strchr(out, 0x1b) == NULL);

    // 无效时钟回退为 "---- +<ms>ms "。/ Invalid wall clock falls back to "---- +<ms>ms ".
    n = syslog_format_line(out, sizeof(out), 9876543, -1, "boot ok", 7);
    assert(n > 0 && strcmp(out, "---- +9876ms boot ok\n") == 0);

    // 敏感凭据脱敏：覆盖长值、短值与大小写，且不误伤普通单词（bypass/compass）。
    // Secret redaction covers long/short values and case-insensitivity without hurting bypass/compass.
    const char *sec = "ssid=Home password=hunter2 pass=a token=tok_12345 Authorization: Bearer999 secret=top bypass=1 compass=N";
    n = syslog_format_line(out, sizeof(out), 1000, -1, sec, strlen(sec));
    assert(n > 0);
    assert(strstr(out, "ssid=Home") != NULL);
    assert(strstr(out, "password=***") != NULL && strstr(out, "hunter2") == NULL);
    assert(strstr(out, "pass=***") != NULL);
    assert(strstr(out, "token=***") != NULL && strstr(out, "tok_12345") == NULL);
    assert(strstr(out, "Authorization: ***") != NULL && strstr(out, "Bearer999") == NULL);
    assert(strstr(out, "secret=***") != NULL && strstr(out, "top") == NULL);
    assert(strstr(out, "bypass=1") != NULL && strstr(out, "compass=N") != NULL);

    // 纯空白或纯转义行被忽略。/ Escape-only or whitespace-only lines return 0.
    const char *blank = "\x1b[0m   \r\n";
    assert(syslog_format_line(out, sizeof(out), 1000, -1, blank, strlen(blank)) == 0);
}

static void test_file_rotation_and_faults(void) {
    const char *dir = "logs";
    const char *cur = "logs/sys.log";
    const char *bak = "logs/sys.log.1";
    syslog_file_t f = {.header_needed = true};
    char buf[4096];

    assert(syslog_file_append(&f, dir, cur, bak, 240, 1, "fw=1.0.2 elf=deadbeef", "row1\n", 5));
    assert(!f.header_needed && f.session == 1 && f.current_bytes > 0 && f.backup_bytes == 0);
    read_all(cur, buf, sizeof(buf));
    assert(strstr(buf, "# syslog fmt=1 tz=UTC+8 session=1 fw=1.0.2 elf=deadbeef") != NULL);
    assert(strstr(buf, "row1\n") != NULL);

    // 同一 session 连续追加不重复写会话头。/ Same session does not repeat header.
    assert(syslog_file_append(&f, dir, cur, bak, 240, 1, "fw=1.0.2 elf=deadbeef", "row2\n", 5));
    read_all(cur, buf, sizeof(buf));
    char *first_hdr = strstr(buf, "# syslog fmt=1");
    assert(first_hdr != NULL && strstr(first_hdr + 1, "# syslog fmt=1") == NULL);
    assert(strstr(buf, "row2\n") != NULL);

    // 超过单文件上限触发轮转到 sys.log.1。/ Exceeding limit rotates sys.log to sys.log.1.
    char pad[200];
    memset(pad, 'x', sizeof(pad) - 1);
    pad[sizeof(pad) - 1] = '\n';
    assert(syslog_file_append(&f, dir, cur, bak, 240, 1, "fw=1.0.2 elf=deadbeef", pad, sizeof(pad)));
    uint32_t cur_sz = 0, bak_sz = 0;
    syslog_file_stat(cur, bak, &cur_sz, &bak_sz);
    assert(cur_sz > 0 && bak_sz > 0 && f.current_bytes == cur_sz && f.backup_bytes == bak_sz);
    read_all(bak, buf, sizeof(buf));
    assert(strstr(buf, "row1\n") != NULL && strstr(buf, "row2\n") != NULL);
    read_all(cur, buf, sizeof(buf));
    assert(strstr(buf, "row1\n") == NULL && strstr(buf, "# syslog fmt=1 tz=UTC+8 session=1") != NULL);

    // 注入 fwrite/fflush/fsync/fclose 失败，验证 header_needed 置位并可恢复。
    // Inject fwrite/fflush/fsync/fclose failures and verify recovery.
    for (int fault = 1; fault <= 4; ++fault) {
        s_fault = fault;
        assert(!syslog_file_append(&f, dir, cur, bak, 4096, 1, "fw=1.0.2", "fail\n", 5));
        assert(f.header_needed);
        s_fault = 0;
        assert(syslog_file_append(&f, dir, cur, bak, 4096, 1, "fw=1.0.2", "ok\n", 3));
        assert(!f.header_needed);
    }

    // 注入 rename 失败。/ Inject rotation rename failure.
    s_fault = 5;
    assert(!syslog_file_append(&f, dir, cur, bak, 10, 1, "fw=1.0.2", "rotfail\n", 8));
    assert(f.header_needed);
    s_fault = 0;

    // 切换 session 写入新会话头。/ Session bump emits a new session header.
    assert(syslog_file_append(&f, dir, cur, bak, 4096, 2, "fw=1.0.2 seq=2", "s2\n", 3));
    read_all(cur, buf, sizeof(buf));
    assert(strstr(buf, "# syslog fmt=1 tz=UTC+8 session=2 fw=1.0.2 seq=2") != NULL);

    // 清空删除两份文件并清零缓存字节数。/ Clear removes both files and resets cached sizes.
    assert(syslog_file_clear(&f, cur, bak));
    syslog_file_stat(cur, bak, &cur_sz, &bak_sz);
    assert(cur_sz == 0 && bak_sz == 0 && f.current_bytes == 0 && f.backup_bytes == 0 && f.header_needed);
}

static void test_rtc_blackbox(void) {
    assert(rp_boot_seq() == 0);
    assert(rp_boot_seq_next() == 1);
    assert(rp_boot_seq() == 1);
    assert(rp_boot_seq_next() == 2);

    // 首次显式原因保留：后续 shutdown hook 不覆盖 TPS65185 超时原因。
    // Preserve first explicit cause so a later shutdown hook cannot overwrite TPS65185 timeout.
    rp_restart_note_record(RP_RESTART_TPS_PGOOD, 4, 0x10, 1, 2, "power_on");
    rp_restart_note_record(RP_RESTART_SHUTDOWN_HOOK, 0, 0, 0, 0, "esp_restart");
    rp_restart_note_t note = {0};
    assert(rp_restart_note_take(&note));
    assert(note.boot_seq == 2 && note.cause == RP_RESTART_TPS_PGOOD);
    assert(note.arg0 == 4 && note.arg1 == 0x10 && strcmp(note.detail, "power_on") == 0);
    assert(strcmp(rp_restart_cause_name((rp_restart_cause_t)note.cause), "tps_pgood_timeout") == 0);
    // 单次消费，重复读取返回 false。/ Single-consume semantics.
    assert(!rp_restart_note_take(&note));

    // 浅睡黑匣子：打点计数 + 跨复位捕获 + 二次 USB 复位保留首次复位原因。
    // Light-sleep trace: phase/sleep/tick counts, cross-reset snapshot and preserved first reset reason.
    rp_sleep_trace_t prev = {0};
    int boot_rst = 0;
    rp_sleep_trace_boot(1);
    assert(!rp_sleep_trace_previous(&prev, &boot_rst) && boot_rst == 1);

    rp_sleep_trace_begin();
    rp_sleep_trace_mark(RP_SLEEP_TRACE_PHASE_SLEEP_ENTER, 0);
    rp_sleep_trace_mark(15, 7); // LOCK_TRACE_MPLL_ENTER
    rp_sleep_trace_mark(RP_SLEEP_TRACE_PHASE_CLOCK_SAMPLE, 3);
    rp_sleep_trace_mark(15, -1);

    rp_sleep_trace_boot(4); // 首次异常复位（例如 PANIC）/ First abnormal reset
    assert(rp_sleep_trace_previous(&prev, &boot_rst));
    assert(boot_rst == 4 && prev.reset_reason == 4 && prev.phase == 15);
    assert(prev.sleeps == 1 && prev.ticks == 1 && prev.detail == -1 && prev.sequence == 4);

    rp_sleep_trace_boot(11); // 二次 USB 复位保留首次 reset_reason=4 / Secondary USB reset retains first cause
    assert(rp_sleep_trace_previous(&prev, &boot_rst));
    assert(boot_rst == 11 && prev.reset_reason == 4 && prev.phase == 15);
}

static bool never_stop(void){return false;}
static bool always_stop(void){return true;}
static bool write_snapshot(void *f,const unsigned char *p,size_t n){return fwrite(p,1,n,f)==n;}
static void test_snapshot(void){
    unsigned char buffer[1024];
    FILE *f=fopen("backup.log","wb");assert(f);
    fputs("---- +2ms [DIAG/PREV_PANIC] pc=0x01234567 path=/books/测试.epub\n---- +3ms Authorization: *** leak\n",f);fclose(f);
    f=fopen("active.log","wb");assert(f);
    fputs("---- +4ms WiFi ssid=My Home\n---- +5ms 192.168.0.123 00:12:34:56:78:90 fe80::ac https://x/y?key=secret\n",f);
    fputs("---- +6ms wifi:connected with MyNetwork, aid=1\n---- +7ms {\"accessToken\":\"topsecret\"}\n",f);fclose(f);
    FILE *out=tmpfile();size_t n;assert(out);
    assert(!log_snapshot_write("backup.log","active.log",buffer,sizeof(buffer),write_snapshot,out,always_stop,&n));
    assert(log_snapshot_write("backup.log","active.log",buffer,sizeof(buffer),write_snapshot,out,never_stop,&n));
    char result[1024]={0};rewind(out);assert(n<sizeof(result)&&fread(result,1,n,out)==n);fclose(out);
    assert(strstr(result,"0x01234567 path=/books/测试.epub") && strstr(result,"+2ms")<strstr(result,"+5ms"));
    assert(!strstr(result,"leak")&&!strstr(result,"Home")&&!strstr(result,"192.168")&&!strstr(result,"fe80"));
    assert(!strstr(result,"00:12")&&!strstr(result,"secret")&&!strstr(result,"MyNetwork"));
}
int main(void) {
    test_snapshot();
    test_ring();
    test_crit_ring();
    test_formatting_and_redaction();
    test_file_rotation_and_faults();
    test_rtc_blackbox();
    puts("PASS: system-log dual rings, UTC+8/ANSI/redaction, rotation/IO faults and RTC black-box");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="system-log-host-") as folder:
    work = Path(folder)
    env, compiler = toolchain(work)
    (work / "freertos").mkdir()
    (work / "esp_attr.h").write_text("#pragma once\n#define RTC_NOINIT_ATTR\n#define IRAM_ATTR\n")
    (work / "esp_timer.h").write_text("#pragma once\n#include <stdint.h>\nint64_t esp_timer_get_time(void);\n")
    (work / "freertos/FreeRTOS.h").write_text(
        "#pragma once\n"
        "typedef int portMUX_TYPE;\n"
        "#define portMUX_INITIALIZER_UNLOCKED 0\n"
        "#define portENTER_CRITICAL(m) (void)(m)\n"
        "#define portEXIT_CRITICAL(m) (void)(m)\n"
    )
    (work / "freertos/task.h").write_text("#pragma once\n")
    source, binary = work / "test.c", work / "test"
    source.write_text(UNIT)
    subprocess.run(
        compiler + [
            "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
            "-I" + str(work),
            "-I" + str(ROOT / "main/diagnostics"),
            "-I" + str(ROOT / "components/board_support/include"),
            str(source),
            str(ROOT / "components/board_support/board_crashlog.c"),
            "-o", str(binary),
        ],
        env=env,
        check=True,
    )
    subprocess.run([str(binary)], cwd=work, env=env, check=True)

# 验证真实 wifi_transfer.c 的 logs_download_handler / stream_log_file：
# 即使 s_root 为 /sdcard/books，也必须读取 /sdcard/logs/sys.log.1 + sys.log 并流式拼接输出。
# Verify real wifi_transfer.c logs_download_handler/stream_log_file reads /sdcard/logs/sys.log(.1) even when s_root is /sdcard/books.
HTTP_UNIT_PREFIX = r'''
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

typedef int esp_err_t;
typedef struct { int unused; } httpd_req_t;
#define ESP_OK 0
#define ESP_FAIL -1
typedef int portMUX_TYPE;
#define portENTER_CRITICAL(m) (void)(m)
#define portEXIT_CRITICAL(m) (void)(m)

static portMUX_TYPE s_lock;
static bool s_stopping, s_files_disabled, s_upload_active;
static char s_buf_storage[16384];
static char *s_buffer = s_buf_storage;
static struct {
    bool is_flash;
    bool (*syslog_flush_cb)(uint32_t timeout_ms);
} s_cfg;

static bool g_mgmt_ok = true;
static unsigned g_flush_calls;
static uint32_t g_flush_timeout;
static char g_last_status[64];
static char g_last_type[64];
static char g_last_disp[128];
static char g_stream[16384];
static size_t g_stream_len;
static bool g_chunk_terminated;

static bool management_request(httpd_req_t *req) { (void)req; return g_mgmt_ok; }
static bool admission_begin(bool blocked, bool *active) {
    if (blocked || *active) return false;
    *active = true;
    return true;
}
static esp_err_t respond_error(httpd_req_t *req, int code) {
    (void)req;
    snprintf(g_last_status, sizeof(g_last_status), "%d", code);
    return ESP_FAIL;
}
static esp_err_t wifi_response(httpd_req_t *req, const char *status, const char *body) {
    (void)req; (void)body;
    snprintf(g_last_status, sizeof(g_last_status), "%s", status);
    return strncmp(status, "200", 3) == 0 ? ESP_OK : ESP_FAIL;
}
static esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type) {
    (void)req;
    snprintf(g_last_type, sizeof(g_last_type), "%s", type);
    return ESP_OK;
}
static esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *name, const char *val) {
    (void)req;
    if (strcmp(name, "Content-Disposition") == 0) snprintf(g_last_disp, sizeof(g_last_disp), "%s", val);
    return ESP_OK;
}
static esp_err_t httpd_resp_send_chunk(httpd_req_t *req, const char *buf, ssize_t len) {
    (void)req;
    if (len == 0) { g_chunk_terminated = true; return ESP_OK; }
    assert(len > 0 && g_stream_len + (size_t)len < sizeof(g_stream));
    memcpy(g_stream + g_stream_len, buf, (size_t)len);
    g_stream_len += (size_t)len;
    g_stream[g_stream_len] = '\0';
    return ESP_OK;
}

static void map_sd_path(const char *path, char *out, size_t cap) {
    // 严格要求访问 /sdcard/logs/...，禁止误拼 /sdcard/books/logs/...
    // Strictly require /sdcard/logs/... and reject any misrouted /sdcard/books/logs/...
    assert(strncmp(path, "/sdcard/logs/", 13) == 0);
    snprintf(out, cap, "sdcard/%s", path + 8);
}
static int mapped_stat(const char *path, struct stat *st) {
    char mapped[256];
    map_sd_path(path, mapped, sizeof(mapped));
    return stat(mapped, st);
}
static FILE *mapped_fopen(const char *path, const char *mode) {
    char mapped[256];
    map_sd_path(path, mapped, sizeof(mapped));
    return fopen(mapped, mode);
}
#define stat(p, s) mapped_stat((p), (s))
#define fopen(p, m) mapped_fopen((p), (m))
'''

HTTP_UNIT_SUFFIX = r'''
#undef stat
#undef fopen

static bool fake_flush(uint32_t ms) { ++g_flush_calls; g_flush_timeout = ms; return true; }

static void write_text(const char *path, const char *s) {
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    assert(fwrite(s, 1, strlen(s), f) == strlen(s));
    assert(fclose(f) == 0);
}

int main(void) {
    httpd_req_t req = {0};
    s_cfg.syslog_flush_cb = fake_flush;
    assert(mkdir("sdcard", 0755) == 0);
    assert(mkdir("sdcard/logs", 0755) == 0);

    // 1. 无文件返回 404 且释放 s_upload_active。/ Missing files return 404 and clear s_upload_active.
    assert(logs_download_handler(&req) == ESP_FAIL);
    assert(strncmp(g_last_status, "404", 3) == 0 && !s_upload_active && g_flush_calls == 1 && g_flush_timeout == 1000);

    // 2. sys.log.1 + sys.log 均存在时按时间先后顺序流式拼接下载。
    // 2. Stream sys.log.1 followed by sys.log in order with attachment headers.
    write_text("sdcard/logs/sys.log.1", "OLD-ROTATED\n");
    write_text("sdcard/logs/sys.log", "NEW-ACTIVE\n");
    g_stream_len = 0; g_stream[0] = '\0'; g_chunk_terminated = false;
    assert(logs_download_handler(&req) == ESP_OK);
    assert(!s_upload_active && g_chunk_terminated && g_flush_calls == 2);
    assert(strcmp(g_last_type, "text/plain; charset=utf-8") == 0);
    assert(strstr(g_last_disp, "mogo-syslog.log") != NULL);
    assert(strcmp(g_stream, "OLD-ROTATED\nNEW-ACTIVE\n") == 0);

    // 3. s_buffer 为空返回 503 且释放锁标记。/ Null buffer returns 503 and clears s_upload_active.
    s_buffer = NULL;
    assert(logs_download_handler(&req) == ESP_FAIL);
    assert(strncmp(g_last_status, "503", 3) == 0 && !s_upload_active);
    s_buffer = s_buf_storage;

    // 4. is_flash 返回 503。/ Flash-only mode returns 503.
    s_cfg.is_flash = true;
    assert(logs_download_handler(&req) == ESP_FAIL);
    assert(strncmp(g_last_status, "503", 3) == 0 && !s_upload_active);

    puts("PASS: real wifi_transfer logs_download_handler streams /sdcard/logs/sys.log.1 + sys.log");
    return 0;
}
'''

with tempfile.TemporaryDirectory(prefix="system-log-http-") as folder:
    work = Path(folder)
    env, compiler = toolchain(work)
    wt = ROOT / "components/wifi_transfer/wifi_transfer.c"
    unit = (
        HTTP_UNIT_PREFIX
        + function("stream_log_file", wt) + "\n"
        + function("logs_download_handler", wt) + "\n"
        + HTTP_UNIT_SUFFIX
    )
    source, binary = work / "http_test.c", work / "http_test"
    source.write_text(unit)
    subprocess.run(
        compiler + [
            "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
            str(source), "-o", str(binary),
        ],
        env=env,
        check=True,
    )
    subprocess.run([str(binary)], cwd=work, env=env, check=True)
