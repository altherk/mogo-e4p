// 只验证官方签名，不从清单添加信任域。/ Authenticate official decisions without importing new origins.
#include "ota_signed.h"
#include "cJSON.h"
#include "psa/crypto.h"
#include <stdlib.h>
#include <string.h>

bool ota_asset_location(const char *url) {
    static const char prefix[] = "https://asset.cnb.cool/assets/t/";
    if (!url || strncmp(url, prefix, sizeof(prefix)-1)) return false;
    const char *id = url + sizeof(prefix)-1;
    size_t len = strspn(id, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
    return len && len <= 256 && !id[len];
}

bool ota_floor_accepts(const ota_floor_t *stored, const ota_floor_t *incoming) {
    return incoming->seq && incoming->issued >= stored->issued && (incoming->seq > stored->seq ||
        (incoming->seq == stored->seq && !memcmp(incoming->digest, stored->digest, sizeof(stored->digest))));
}

static bool unique(const cJSON *object, int expected) {
    if (!cJSON_IsObject(object) || cJSON_GetArraySize(object) != expected) return false;
    for (const cJSON *a = object->child; a; a = a->next)
        for (const cJSON *b = a->next; b; b = b->next)
            if (!strcmp(a->string, b->string)) return false;
    return true;
}
static const cJSON *get(const cJSON *j, const char *name) { return cJSON_GetObjectItemCaseSensitive(j, name); }
static const char *text(const cJSON *j, const char *name) {
    const cJSON *v = get(j, name);
    return cJSON_IsString(v) ? v->valuestring : "";
}
static int64_t number(const cJSON *j, const char *name) {
    const cJSON *v = get(j, name);
    if (!cJSON_IsNumber(v) || !(v->valuedouble >= 1 && v->valuedouble <= 9007199254740991.0)) return 0;
    int64_t n = (int64_t)v->valuedouble;
    return (double)n == v->valuedouble ? n : 0;
}
static cJSON *parse(const char *s, size_t n) {
    // 两层结构均有界，拒绝截断、嵌入零字符和深嵌套。/ Bound nesting and reject truncation or embedded NULs.
    if (!n || memchr(s, 0, n)) return NULL;
    unsigned depth = 0;
    bool string = false;
    for (size_t i = 0; i < n; ++i) {
        if (s[i] == '\\' && string) {
            if (i+6 <= n && !memcmp(s+i, "\\u0000", 6)) return NULL;
            ++i;
        } else if (s[i] == '"') string = !string;
        else if (!string && (s[i] == '[' || (s[i] == '{' && ++depth > 2))) return NULL;
        else if (!string && s[i] == '}' && !depth--) return NULL;
    }
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(s, n, &end, false);
    if (end != s+n) { cJSON_Delete(root); return NULL; }
    return root;
}
static size_t decode(const char *s, uint8_t *out, size_t capacity) {
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    unsigned bits = 0, value = 0;
    size_t used = 0;
    for (; *s; ++s) {
        const char *p = strchr(alphabet, *s);
        if (!p) return 0;
        value = (value << 6) | (unsigned)(p - alphabet);
        bits += 6;
        if (bits >= 8) {
            if (used == capacity) return 0;
            bits -= 8;
            out[used++] = (uint8_t)(value >> bits);
        }
    }
    return bits == 6 || (value & ((1u << bits)-1)) ? 0 : used;
}
static bool signature(const char *hex, const uint8_t *message, size_t size, const uint8_t sig[64], uint8_t digest[32]) {
    static const char digits[] = "0123456789abcdef";
    uint8_t point[65];
    size_t n = 0;
    if (!hex || strlen(hex) != 130 || psa_crypto_init() != PSA_SUCCESS) return false;
    for (size_t i = 0; i < sizeof(point); ++i) {
        const char *hi = strchr(digits, hex[2*i]), *lo = strchr(digits, hex[2*i+1]);
        if (!hi || !lo) return false;
        point[i] = (uint8_t)((hi-digits)*16 + (lo-digits));
    }
    if (point[0] != 4 || psa_hash_compute(PSA_ALG_SHA_256, message, size, digest, 32, &n) != PSA_SUCCESS || n != 32)
        return false;
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t key = 0;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attr, 256);
    psa_set_key_algorithm(&attr, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_VERIFY_HASH);
    psa_status_t result = psa_import_key(&attr, point, sizeof(point), &key);
    psa_reset_key_attributes(&attr);
    if (result != PSA_SUCCESS) return false;
    result = psa_verify_hash(key, PSA_ALG_ECDSA(PSA_ALG_SHA_256), digest, 32, sig, 64);
    psa_destroy_key(key);
    return result == PSA_SUCCESS;
}

bool ota_signed_verify(const char *wire, size_t length, const char *primary, const char *backup,
                       int64_t now, ota_decision_t *d, pico_release_t *release) {
    memset(d, 0, sizeof(*d));
    memset(release, 0, sizeof(*release));
    if (!wire || length > 8192) return false;
    cJSON *outer = parse(wire, length), *body = NULL;
    uint8_t sig[64], *message = NULL;
    char *inner = NULL;
    bool ok = false;
    if (!unique(outer, 4) || number(outer, "schema") != 2 || decode(text(outer,"sig"), sig, 64) != 64) goto done;
    const char *kid = text(outer,"kid");
    const char *key = !strcmp(kid,"primary") ? primary : !strcmp(kid,"backup") ? backup : NULL;
    if (!key) goto done;
    static const char domain[] = "mogo-ota-v2";
    size_t prefix = sizeof(domain) + strlen(kid) + 1;
    message = malloc(prefix + length);
    if (!message) goto done;
    memcpy(message, domain, sizeof(domain));
    memcpy(message+sizeof(domain), kid, strlen(kid)+1);
    size_t n = decode(text(outer,"payload"), message+prefix, length);
    if (!n || !signature(key, message, prefix+n, sig, d->floor.digest)) goto done;
    body = parse((const char *)message+prefix, n);
    d->paused = !strcmp(text(body,"state"), "paused");
    d->issued = number(body,"issued_at");
    d->expires = number(body,"expires_at");
    d->floor.seq = number(body,"seq");
    if (!unique(body, d->paused ? 6 : 8) || strcmp(text(body,"device"), "mogo-e4p") ||
        strcmp(text(body,"channel"), "stable") || !d->floor.seq || !d->issued || now < d->issued ||
        now >= d->expires || d->expires - d->issued > 72*3600) goto done;
    d->floor.issued = d->issued;
    d->floor.expires = d->expires;
    if (d->paused) { ok = true; goto done; }
    const cJSON *app = get(body,"release");
    if (strcmp(text(body,"state"), "active") || !cJSON_IsBool(get(body,"cnb_enabled")) || !unique(app,10)) goto done;
    d->mirror = cJSON_IsTrue(get(body,"cnb_enabled"));
    d->floor.mirror = d->mirror;
    inner = cJSON_PrintUnformatted(app);
    static const char origin[] = "https://mogo.mantake.shop/files/firmware/ota/";
    ok = inner && pico_release_parse(inner, strlen(inner), release) == ESP_OK &&
        !strcmp(release->project,"Read_Pico") && !strchr(release->version,'-') &&
        !strncmp(release->url, origin, sizeof(origin)-1);
    if (ok) {
        const char *name = release->url + sizeof(origin)-1;
        ok = !strncmp(name, release->sha256, 64) && !strncmp(name+64, "-v", 2);
        if (ok) {
            size_t digits = strspn(name+66, "0123456789");
            ok = digits && digits <= 19 && name[66] != '0' && !strcmp(name+66+digits, ".bin");
        }
    }
done:
    cJSON_free(inner);
    cJSON_Delete(body);
    cJSON_Delete(outer);
    free(message);
    return ok;
}
