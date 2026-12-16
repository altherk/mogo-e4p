/* 中文：上传专用的有界逐行脱敏；保留书名、路径及崩溃现场。
 * English: Bounded upload-only redaction preserving book names, paths and crash traces. */
#include "log_snapshot.h"
#include <ctype.h>
#include <errno.h>
#include <string.h>
#include <strings.h>

// 等长覆盖，防止扩大快照或破坏后续字节边界。/ Mask in place without expanding the snapshot.
static void redact(char *s) {
    static const char *const fields[] = {
        "authorization", "cookie", "password", "passwd", "pass", "pwd", "token", "access_token",
        "refresh_token", "api_key", "apikey", "api-key", "secret", "ssid", "bssid", "psk", "mac",
        "signature", "credential", "wifi_password", "client_secret", "auth", "bearer", "connected to",
        "connecting to", "connected with", "disconnected from", "ssid_name", "access_key", "refresh-token",
        "authkey", "passphrase", "accesstoken", "refreshtoken", "devicemac", "device_mac", "wifi_mac",
        "x-api-key", "set-cookie", "proxy-authorization", "clientsecret", "access-token", "sessionid"
    };
    for (char *p = s; *p;) {
        const unsigned char c = (unsigned char)*p;
        if (*p == '?' || (*p == ':' && p[1] == '/' && p[2] == '/')) {
            char *end = p + strcspn(p, " \t\"'");
            memset(p, '*', end - p);
            p = end;
            continue;
        }
        if ((isxdigit(c) || *p == ':') && (p == s || !isxdigit((unsigned char)p[-1]))) {
            char *q = p;
            int dots = 0, colons = 0, hyphens = 0;
            while (*q && (isxdigit((unsigned char)*q) || *q == '.' || *q == ':' || *q == '-')) {
                dots += *q == '.'; colons += *q == ':'; hyphens += *q == '-';
                ++q;
            }
            if (dots >= 3 || colons >= 3 || (colons == 2 && strstr(p, "::") && strstr(p, "::") < q) || hyphens >= 5) {
                memset(p, '*', q - p);
                p = q;
                continue;
            }
        }
        if (!isalpha(c) || (p != s && isalnum((unsigned char)p[-1]))) { ++p; continue; }
        bool found = false;
        for (size_t i = 0; i < sizeof(fields)/sizeof(fields[0]); ++i) {
            if (fields[i][0] != tolower(c)) continue;
            const size_t n = strlen(fields[i]);
            if (strncasecmp(p, fields[i], n)) continue;
            char *v = p + n;
            if (*v == '"' || *v == '\'') ++v;
            if (*v != '=' && *v != ':' && *v != ' ' && *v != '\t') continue;
            // 旧版落盘可能只掩盖 Bearer 或空格前的部分；从敏感字段到行尾一并遮盖。
            // Older writers may mask only Bearer or the first word; hide the entire remainder.
            if (*v == ':' || *v == '=') ++v;
            memset(v, '*', strlen(v));
            found = true;
            break;
        }
        if (found) return;
        ++p;
    }
}

bool log_snapshot_write(const char *backup, const char *current, unsigned char *buffer, size_t capacity,
                        log_snapshot_sink_t sink, void *ctx,
                        bool (*cancelled)(void), size_t *written) {
    const char *const paths[] = {backup, current};
    char line[1024];
    size_t used = 0;
    *written = 0;
    if (!buffer || capacity < sizeof(line) || !sink) return false;
    for (unsigned i = 0; i < 2; ++i) {
        FILE *f = fopen(paths[i], "rb");
        if (!f) {
            if (errno == ENOENT) continue;
            return false;
        }
        bool ok = true;
        while (fgets(line, sizeof(line), f)) {
            size_t n = strlen(line);
            if (cancelled() || !n || n == sizeof(line)-1 || *written + n + 1 > (9u << 20)) { ok = false; break; }
            if (line[n-1] == '\n') --n;
            line[n] = 0;
            // 轮转可能切断一个字段；无记录前缀的残段不上传明文。/ Never expose an unprefixed rotation fragment.
            if (strncmp(line, "# syslog fmt=1 ", sizeof("# syslog fmt=1 ") - 1) == 0) {
                redact(line);
            } else if (n) {
                char *body = strstr(line, "ms ");
                if (!body || body-line > 48 || !memchr(line, '+', body-line)) memset(line, '*', n);
                else redact(body + 3);
            }
            line[n++] = '\n';
            if (used + n > capacity) {
                if (!sink(ctx, buffer, used)) { ok = false; break; }
                used = 0;
            }
            memcpy(buffer + used, line, n);
            used += n;
            *written += n;
        }
        if (ferror(f)) ok = false;
        if (fclose(f) != 0 || !ok) return false;
    }
    return used && !cancelled() && sink(ctx, buffer, used);
}
