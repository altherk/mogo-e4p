/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：系统日志纯核心实现：双环队列、格式归一化/脱敏与有界双文件轮转落盘。
 * English: Pure system-log core: dual ring buffers, formatting/redaction and bounded dual-file rotation.
 */
#include "system_log_core.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

bool syslog_is_critical(const char *raw) {
    return raw && (!strncmp(raw, "E (", 3) || (raw[0] == 0x1b && strstr(raw, "mE (")) ||
                   strstr(raw, "[DIAG/"));
}

void syslog_ring_init(syslog_ring_t *r, uint8_t *buf, size_t cap) {
    if (!r) return;
    memset(r, 0, sizeof(*r));
    r->buf = buf;
    r->cap = buf ? cap : 0;
}

void syslog_ring_reset(syslog_ring_t *r) {
    if (!r) return;
    r->head = 0;
    r->len = 0;
}

static uint8_t ring_at(const syslog_ring_t *r, size_t offset) {
    return r->buf[(r->head + offset) % r->cap];
}

static void ring_drop_oldest_line(syslog_ring_t *r) {
    if (!r->len) return;
    size_t drop = 0;
    while (drop < r->len) {
        const uint8_t c = ring_at(r, drop++);
        if (c == '\n') break;
    }
    r->head = (r->head + drop) % r->cap;
    r->len -= drop;
    ++r->dropped_lines;
    r->dropped_bytes += (uint32_t)drop;
}

bool syslog_ring_push(syslog_ring_t *r, const char *data, size_t n) {
    if (!r || !r->buf || r->cap < 2 || !data || n == 0) return false;
    bool truncated = false;
    if (n > r->cap) {
        n = r->cap - 1;
        truncated = true;
    }
    const size_t need = truncated ? n + 1 : n;
    bool dropped = false;
    while (r->cap - r->len < need) {
        ring_drop_oldest_line(r);
        dropped = true;
    }
    const size_t tail = (r->head + r->len) % r->cap;
    const size_t first = n <= r->cap - tail ? n : r->cap - tail;
    memcpy(r->buf + tail, data, first);
    if (n > first) memcpy(r->buf, data + first, n - first);
    r->len += n;
    if (truncated) {
        r->buf[(r->head + r->len) % r->cap] = '\n';
        ++r->len;
    }
    ++r->pushed_lines;
    return dropped;
}

size_t syslog_ring_pop(syslog_ring_t *r, char *out, size_t max_len) {
    if (!r || !r->buf || !out || max_len == 0 || r->len == 0) return 0;
    size_t take = r->len < max_len ? r->len : max_len;
    // 若未取空缓冲，尽量回退到最后一个换行边界，避免跨批次截断单行。
    // When popping a partial chunk, back up to the last newline so flushed chunks stay line-aligned.
    if (take < r->len) {
        size_t nl = take;
        while (nl > 0 && ring_at(r, nl - 1) != '\n') --nl;
        if (nl > 0) take = nl;
    }
    const size_t first = take <= r->cap - r->head ? take : r->cap - r->head;
    memcpy(out, r->buf + r->head, first);
    if (take > first) memcpy(out + first, r->buf, take - first);
    r->head = (r->head + take) % r->cap;
    r->len -= take;
    return take;
}

void syslog_crit_init(syslog_crit_ring_t *c, char (*slots)[SYSLOG_CRIT_LINE_MAX], unsigned cap) {
    if (!c) return;
    memset(c, 0, sizeof(*c));
    c->slots = slots;
    c->cap = slots ? cap : 0;
}

void syslog_crit_reset(syslog_crit_ring_t *c) {
    if (!c) return;
    c->head = 0;
    c->count = 0;
}

bool syslog_crit_push(syslog_crit_ring_t *c, const char *data, size_t n) {
    if (!c || !c->slots || c->cap == 0 || !data || n == 0) return false;
    bool dropped = false;
    if (c->count == c->cap) {
        c->head = (c->head + 1u) % c->cap;
        --c->count;
        ++c->dropped;
        dropped = true;
    }
    char *dst = c->slots[(c->head + c->count++) % c->cap];
    const size_t max_body = SYSLOG_CRIT_LINE_MAX - 2u; // 预留 '\n' 与 '\0' / Reserve '\n' and '\0'
    if (n > max_body) n = max_body;
    memcpy(dst, data, n);
    if (n == 0 || dst[n - 1] != '\n') dst[n++] = '\n';
    dst[n] = '\0';
    ++c->pushed;
    return dropped;
}

size_t syslog_crit_pop(syslog_crit_ring_t *c, char *out, size_t cap) {
    if (!c || !c->slots || !out || cap == 0 || c->count == 0) return 0;
    const char *src = c->slots[c->head];
    size_t len = strlen(src);
    if (len > cap) len = cap;
    memcpy(out, src, len);
    c->head = (c->head + 1u) % c->cap;
    --c->count;
    return len;
}

static bool match_secret_key(const char *buf, size_t len, size_t pos, size_t *value_start) {
    static const char *const keys[] = {
        "password=", "passwd=", "pass=", "authorization:", "token=", "secret=",
    };
    // 键名必须位于行首或分隔符之后，避免误伤普通英文单词。
    // Require a delimiter before the key name to avoid false positives inside ordinary words.
    if (pos > 0) {
        const unsigned char prev = (unsigned char)buf[pos - 1];
        if (isalnum(prev) || prev == '_') return false;
    }
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k) {
        const char *key = keys[k];
        const size_t klen = strlen(key);
        if (pos + klen > len) continue;
        bool eq = true;
        for (size_t i = 0; i < klen; ++i) {
            if (tolower((unsigned char)buf[pos + i]) != (unsigned char)key[i]) {
                eq = false;
                break;
            }
        }
        if (eq) {
            size_t vs = pos + klen;
            while (vs < len && (buf[vs] == ' ' || buf[vs] == '\t' || buf[vs] == '"')) ++vs;
            *value_start = vs;
            return true;
        }
    }
    return false;
}

size_t syslog_format_line(char *out, size_t cap, int64_t up_us, int64_t wall_sec,
                          const char *raw, size_t raw_len) {
    if (!out || cap < 4) return 0;
    if (up_us < 0) up_us = 0;
    const unsigned long long up_ms = (unsigned long long)(up_us / 1000);
    int prefix = 0;
    if (wall_sec >= 1704067200LL && wall_sec <= 4102444799LL) {
        // 统一输出北京时间（UTC+8），保持日志协议不随设备时区变化，不依赖进程 TZ。
        // Format in Beijing time (UTC+8) for a stable log format independently of process TZ.
        const time_t bj = (time_t)(wall_sec + 8LL * 3600LL);
        struct tm tmv;
        if (gmtime_r(&bj, &tmv) != NULL) {
            prefix = snprintf(out, cap - 1, "%04d-%02d-%02d %02d:%02d:%02d +%llums ",
                              tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                              tmv.tm_hour, tmv.tm_min, tmv.tm_sec, up_ms);
        }
    }
    if (prefix <= 0 || (size_t)prefix >= cap - 1) {
        prefix = snprintf(out, cap - 1, "---- +%llums ", up_ms);
        if (prefix < 0) prefix = 0;
        if ((size_t)prefix >= cap - 1) prefix = (int)(cap - 2);
    }

    // 剥离 ANSI 颜色转义，并去除尾部多余的 CR/LF；单条输出保持单行。
    // Strip ANSI color escapes and trailing CR/LF so every formatted record stays one clean line.
    size_t dst = (size_t)prefix;
    const size_t body_start = dst;
    const size_t limit = cap - 2; // 留出 '\n' 和 '\0' / Leave room for '\n' and '\0'
    bool in_esc = false;
    for (size_t i = 0; i < raw_len && dst < limit; ++i) {
        const unsigned char c = (unsigned char)raw[i];
        if (in_esc) {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) in_esc = false;
            continue;
        }
        if (c == 0x1b && i + 1 < raw_len && raw[i + 1] == '[') {
            in_esc = true;
            ++i;
            continue;
        }
        if (c == '\r' || c == '\n') {
            if (i + 1 < raw_len && raw[i + 1] != '\r' && raw[i + 1] != '\n') out[dst++] = ' ';
            continue;
        }
        if (c < 0x20 && c != '\t') continue;
        out[dst++] = (char)c;
    }
    while (dst > body_start && (out[dst - 1] == ' ' || out[dst - 1] == '\t')) --dst;

    // 兜底敏感凭证脱敏：绝不把密码或令牌原文写入 TF 卡。
    // Safety-net secret redaction: never persist raw passwords or tokens to the card.
    size_t scan = body_start;
    while (scan < dst) {
        size_t vs = 0;
        if (!match_secret_key(out, dst, scan, &vs)) {
            ++scan;
            continue;
        }
        size_t ve = vs;
        while (ve < dst && out[ve] != ' ' && out[ve] != '\t' && out[ve] != ',' &&
               out[ve] != ';' && out[ve] != '&' && out[ve] != '"' && out[ve] != '\'') {
            ++ve;
        }
        const size_t old_vlen = ve - vs;
        const size_t rep_len = 3; // "***"
        size_t new_vlen = old_vlen;
        if (old_vlen > 0) {
            if (rep_len <= old_vlen) {
                memcpy(out + vs, "***", rep_len);
                memmove(out + vs + rep_len, out + ve, dst - ve);
                dst -= (old_vlen - rep_len);
                new_vlen = rep_len;
            } else if (dst + (rep_len - old_vlen) <= limit) {
                const size_t grow = rep_len - old_vlen;
                memmove(out + ve + grow, out + ve, dst - ve);
                memcpy(out + vs, "***", rep_len);
                dst += grow;
                new_vlen = rep_len;
            } else {
                for (size_t j = vs; j < ve; ++j) out[j] = '*';
            }
        }
        scan = vs + new_vlen;
    }

    if (dst == body_start) return 0; // 纯空白或纯转义行不写入 / Skip empty or escape-only lines
    out[dst++] = '\n';
    out[dst] = '\0';
    return dst;
}

void syslog_file_stat(const char *path, const char *backup,
                      uint32_t *current_bytes, uint32_t *backup_bytes) {
    struct stat st;
    if (current_bytes) {
        *current_bytes = (path && stat(path, &st) == 0 && st.st_size > 0)
            ? (uint32_t)st.st_size : 0u;
    }
    if (backup_bytes) {
        *backup_bytes = (backup && stat(backup, &st) == 0 && st.st_size > 0)
            ? (uint32_t)st.st_size : 0u;
    }
}

bool syslog_file_append(syslog_file_t *file, const char *dir, const char *path, const char *backup,
                        long limit, uint32_t session, const char *metadata,
                        const char *data, size_t data_len) {
    if (!file || !path || !backup || !data || data_len == 0 || limit <= 0) return false;
    file->retry_safe = true;
    if (dir && mkdir(dir, 0777) != 0 && errno != EEXIST) {
        file->header_needed = true;
        return false;
    }
    struct stat st;
    bool empty = false;
    if (stat(path, &st) != 0) {
        if (errno != ENOENT) {
            file->header_needed = true;
            return false;
        }
        empty = true;
        file->current_bytes = 0;
    } else if (st.st_size > 0 && st.st_size + (off_t)data_len > limit) {
        if (remove(backup) != 0 && errno != ENOENT) {
            file->header_needed = true;
            return false;
        }
        if (rename(path, backup) != 0) {
            file->header_needed = true;
            return false;
        }
        file->backup_bytes = (uint32_t)st.st_size;
        file->current_bytes = 0;
        empty = true;
    } else {
        empty = st.st_size == 0;
        file->current_bytes = (uint32_t)st.st_size;
    }

    FILE *f = fopen(path, "a");
    if (!f) {
        file->header_needed = true;
        return false;
    }
    bool ok = true;
    if (empty || file->header_needed || file->session != session) {
        const int hdr = fprintf(f, "\n# syslog fmt=1 tz=UTC+8 session=%u %s\n",
                                (unsigned)session, metadata ? metadata : "");
        if (hdr <= 0) ok = false;
        else file->current_bytes += (uint32_t)hdr;
    }
    if (ok) {
        const size_t accepted = fwrite(data, 1, data_len, f);
        file->retry_safe = accepted == 0;
        if (accepted != data_len) ok = false;
        else file->current_bytes += (uint32_t)data_len;
    }
    if (fflush(f) != 0) ok = false;
    if (fsync(fileno(f)) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    file->header_needed = !ok;
    if (ok) {
        file->session = session;
        syslog_file_stat(path, backup, &file->current_bytes, &file->backup_bytes);
    }
    return ok;
}

bool syslog_file_clear(syslog_file_t *file, const char *path, const char *backup) {
    bool ok = true;
    if (path && remove(path) != 0 && errno != ENOENT) ok = false;
    if (backup && remove(backup) != 0 && errno != ENOENT) ok = false;
    if (file) {
        file->header_needed = true;
        file->current_bytes = 0;
        file->backup_bytes = 0;
        if (!ok) syslog_file_stat(path, backup, &file->current_bytes, &file->backup_bytes);
    }
    return ok;
}
