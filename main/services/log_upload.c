/* 中文：固定官网 HTTPS 直传，TF 快照、临时网络租约与本机回执均由单任务持有。
 * English: A single worker owns the TF snapshot, temporary bearer and local receipt for official HTTPS uploads. */
#include "log_upload.h"
#include <net/if.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "board_sd.h"
#include "cellular_service.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "log_snapshot.h"
#include "memory_manager.h"
#include "memory_peak.h"
#include "network_service.h"
#include "nvs.h"
#include "ota_online.h"
#include "system_log.h"
#include "usb_storage.h"
#include "wifi_transfer.h"

#define UPLOAD_URL "https://mogo.mantake.shop/api/v2/diagnostic-logs"
#define BLOCK 8192u
#define NVS_NS "mogo_diag"
#define RECEIPT_TTL (30u * 86400u)

typedef struct { uint32_t created; char code[10]; } receipt_t;
static atomic_bool active, stop, cellular;
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static log_upload_view_t view;
static char pending_hash[65], pending_key[33];

static bool cancelled(void) { return atomic_load(&stop); }
bool log_upload_busy(void) { return atomic_load(&active); }
log_upload_view_t log_upload_view(void) {
    portENTER_CRITICAL(&guard);
    log_upload_view_t result = view;
    portEXIT_CRITICAL(&guard);
    return result;
}
static void phase(log_upload_state_t state) {
    portENTER_CRITICAL(&guard);
    view.state = state;
    portEXIT_CRITICAL(&guard);
}
void log_upload_allow_cellular(void) {
    if (log_upload_view().state == LOG_UPLOAD_ASK_4G && log_upload_busy()) atomic_store(&cellular, true);
}
bool log_upload_quiesce(unsigned timeout_ms) {
    if (!log_upload_busy()) return true;
    atomic_store(&stop, true);
    TickType_t start = xTaskGetTickCount();
    while (log_upload_busy() && xTaskGetTickCount() - start < pdMS_TO_TICKS(timeout_ms)) vTaskDelay(1);
    return !log_upload_busy();
}

static bool valid_code(const char *s) {
    if (!s || strlen(s) != 9) return false;
    for (int i = 0; i < 9; ++i)
        if (i == 4 ? s[i] != '-' : !strchr("23456789ABCDEFGHJKLMNPQRSTUVWXYZ", s[i])) return false;
    return true;
}
bool log_upload_last(char code[10]) {
    nvs_handle_t h;
    code[0] = 0;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    receipt_t r = {0};
    size_t n = sizeof(r);
    bool ok = nvs_get_blob(h, "last", &r, &n) == ESP_OK && n == sizeof(r);
    nvs_close(h);
    time_t now = time(NULL);
    if (!ok || r.code[9] || !valid_code(r.code) || now < r.created - 300LL || now >= (int64_t)r.created + RECEIPT_TTL) return false;
    memcpy(code, r.code, 10);
    return true;
}
static bool receive_receipt(char *buf, size_t size) {
    cJSON *json = cJSON_Parse(buf);
    const char *code = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json, "code"));
    double created = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(json, "createdEpoch"));
    bool ok = valid_code(code) && created >= 1704067200 && created < 4102444800.0 &&
        cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(json, "size")) == size;
    if (ok) {
        receipt_t r = {.created = (uint32_t)created};
        memcpy(r.code, code, 10);
        nvs_handle_t h;
        if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
            if (nvs_set_blob(h, "last", &r, sizeof(r)) == ESP_OK) (void)nvs_commit(h);
            nvs_close(h);
        }
        portENTER_CRITICAL(&guard);
        memcpy(view.code, r.code, 10);
        portEXIT_CRITICAL(&guard);
        pending_hash[0] = 0;
    }
    cJSON_Delete(json);
    return ok;
}

static void hex(char *out, const unsigned char *src, size_t n) {
    const char *digits = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2*i] = digits[src[i] >> 4];
        out[2*i+1] = digits[src[i] & 15];
    }
    out[2*n] = 0;
}
// 未收到回执且内容不变时复用请求标识。/ Reuse the key only for an unchanged, unacknowledged snapshot.
static void identify_snapshot(const unsigned char hash[32]) {
    unsigned char nonce[16];
    char digest[65];
    hex(digest, hash, 32);
    if (strcmp(digest, pending_hash)) {
        esp_fill_random(nonce, sizeof(nonce));
        hex(pending_key, nonce, sizeof(nonce));
        memcpy(pending_hash, digest, sizeof(digest));
    }
}

// 拿到 IP 早于主循环交还关联名额；只等当前承载收尾，不重连、不重发请求。
// IP readiness can precede the owner poll. Wait only for this bearer, without reconnecting or replaying HTTP.
static esp_err_t wait_upload_peak(network_bearer_t bearer, memory_peak_token_t *peak) {
    const esp_err_t handoff = MEMORY_PEAK_BUSY_OWNER_BASE +
        (bearer == NETWORK_BEARER_WIFI ? MEMORY_PEAK_WIFI_CONNECT : MEMORY_PEAK_CELLULAR);
    const int64_t deadline = esp_timer_get_time() + 2000000LL;
    while (!cancelled()) {
        esp_err_t err = memory_peak_try_begin(MEMORY_PEAK_LOG_UPLOAD, peak);
        if (err != handoff || esp_timer_get_time() >= deadline) return err;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return ESP_ERR_INVALID_STATE;
}

static log_upload_state_t admission_error(const char *stage, esp_err_t err) {
    if (cancelled()) return LOG_UPLOAD_CANCELLED;
    ESP_LOGW("log_upload", "admission stage=%s err=0x%x", stage, (unsigned)err);
    if (memory_peak_is_memory_error(err)) return LOG_UPLOAD_NO_MEMORY;
    if (err == MEMORY_PEAK_CONFLICT || err == MEMORY_PEAK_BUSY_OWNER_BASE + MEMORY_PEAK_BLE ||
        err == MEMORY_PEAK_BUSY_OWNER_BASE + MEMORY_PEAK_BLE_CONNECT) return LOG_UPLOAD_BLUETOOTH;
    if (err == MEMORY_PEAK_BUSY_OWNER_BASE + MEMORY_PEAK_OTA_CHECK) return LOG_UPLOAD_OTA;
    return memory_peak_is_busy(err) ? LOG_UPLOAD_BUSY : LOG_UPLOAD_NETWORK;
}

static log_upload_state_t connect_network(network_lease_t *lease) {
    phase(LOG_UPLOAD_CONNECTING);
    network_status_t status;
    network_service_get_status(&status);
    esp_err_t err = ESP_ERR_NOT_FOUND;
    if (status.route != NETWORK_ROUTE_CELLULAR) {
        err = network_service_acquire(NETWORK_USE_LOG_WIFI, lease);
        if (err == ESP_OK && network_service_wait_ready_cancelable(lease, 25000, cancelled)) return LOG_UPLOAD_SENDING;
        if (lease->active) network_service_release(lease);
        if (memory_peak_is_busy(err) || err == MEMORY_PEAK_CONFLICT || memory_peak_is_memory_error(err))
            return admission_error("wifi", err);
    }
    network_service_get_status(&status);
    if (cancelled()) return LOG_UPLOAD_CANCELLED;
    if (!status.cellular_capable || status.route == NETWORK_ROUTE_WIFI)
        return err == ESP_ERR_NOT_FOUND ? LOG_UPLOAD_WIFI : LOG_UPLOAD_NETWORK;
    phase(LOG_UPLOAD_ASK_4G);
    const int64_t end = esp_timer_get_time() + 90000000LL;
    while (!cancelled() && !atomic_load(&cellular) && esp_timer_get_time() < end) vTaskDelay(pdMS_TO_TICKS(50));
    if (cancelled() || !atomic_load(&cellular)) return LOG_UPLOAD_CANCELLED;
    phase(LOG_UPLOAD_CONNECTING);
    err = network_service_acquire(NETWORK_USE_LOG_CELLULAR, lease);
    if (err != ESP_OK) return admission_error("cellular", err);
    return network_service_wait_ready_cancelable(lease, 40000, cancelled) ? LOG_UPLOAD_SENDING : LOG_UPLOAD_NETWORK;
}

static log_upload_state_t post_snapshot(FILE *f, size_t size, unsigned char *buf, network_lease_t *lease) {
    esp_netif_t *netif = lease->bearer == NETWORK_BEARER_WIFI ? wifi_transfer_netif() : cellular_service_netif();
    struct ifreq iface = {0};
    if (!netif || esp_netif_get_netif_impl_name(netif, iface.ifr_name) != ESP_OK) return LOG_UPLOAD_NETWORK;
    esp_http_client_config_t cfg = {.url = UPLOAD_URL, .method = HTTP_METHOD_POST, .if_name = &iface,
        .disable_auto_redirect = true, .crt_bundle_attach = esp_crt_bundle_attach, .timeout_ms = 8000};
    esp_http_client_handle_t http = esp_http_client_init(&cfg);
    if (!http) return admission_error("http_init", ESP_FAIL);
    log_upload_state_t result = LOG_UPLOAD_NETWORK;
    if (esp_http_client_set_header(http, "Content-Type", "application/octet-stream") != ESP_OK ||
        esp_http_client_set_header(http, "X-Mogo-Device", "mogo-e4p") != ESP_OK ||
        esp_http_client_set_header(http, "X-Mogo-Firmware", esp_app_get_description()->version) != ESP_OK ||
        esp_http_client_set_header(http, "X-Mogo-Consent", "1") != ESP_OK ||
        esp_http_client_set_header(http, "X-Content-SHA256", pending_hash) != ESP_OK ||
        esp_http_client_set_header(http, "Idempotency-Key", pending_key) != ESP_OK ||
        cancelled() || esp_http_client_open(http, (int)size) != ESP_OK) goto done;
    phase(LOG_UPLOAD_SENDING);
    const int64_t deadline = esp_timer_get_time() + 175000000LL;
    size_t sent = 0;
    while (sent < size) {
        if (cancelled() || esp_timer_get_time() > deadline) goto done;
        const size_t take = size - sent > BLOCK ? BLOCK : size - sent;
        if (fread(buf, 1, take, f) != take) { result = LOG_UPLOAD_NO_CARD; goto done; }
        for (size_t off = 0; off < take;) {
            if (cancelled()) goto done;
            int n = esp_http_client_write(http, (const char *)buf + off, take - off);
            // 网关可能在请求体发完前限流；尝试读取拒绝原因。/ A gateway can reject a partial request early.
            if (n <= 0) goto response;
            off += n;
        }
        sent += take;
        portENTER_CRITICAL(&guard);
        view.sent = sent;
        portEXIT_CRITICAL(&guard);
    }
response:
    if (cancelled() || esp_http_client_fetch_headers(http) < 0) goto done;
    int status = esp_http_client_get_status_code(http);
    if (status == 201 || status == 200) {
        if (sent != size) goto done;
        int got = esp_http_client_read_response(http, (char *)buf, 1023);
        if (got > 0 && got < 1023 && esp_http_client_is_complete_data_received(http)) {
            buf[got] = 0;
            result = receive_receipt((char *)buf, size) ? LOG_UPLOAD_DONE : LOG_UPLOAD_INVALID;
        }
    } else if (status == 429) result = LOG_UPLOAD_LIMIT;
    else if (status == 400 || status == 409 || status == 413) result = LOG_UPLOAD_INVALID;
    else result = LOG_UPLOAD_SERVER;
done:
    esp_http_client_cleanup(http);
    return result;
}

static void worker(void *arg) {
    (void)arg;
    log_upload_state_t result = LOG_UPLOAD_NO_CARD;
    network_lease_t lease = {0};
    memory_peak_token_t peak = 0;
    FILE *f = NULL;
    unsigned char *buf = NULL;
    board_sd_info_t card = {0};
    size_t size = 0;
    system_log_status_t stats;
    system_log_get_status(&stats);
    if (!stats.sd_ready || board_sd_refresh_space() != ESP_OK || board_sd_get_info(&card) != ESP_OK || !card.space_valid) goto done;
    if (card.free_bytes < (uint64_t)stats.current_bytes + stats.backup_bytes + 65536) { result = LOG_UPLOAD_NO_SPACE; goto done; }
    unsigned char hash[32];
    buf = mm_alloc(MM_OWNER_NETWORK, MM_POOL_PSRAM, BLOCK, 0, 0);
    if (!buf) { result = admission_error("buffer", ESP_ERR_NO_MEM); goto done; }
    if (!system_log_snapshot(cancelled, buf, BLOCK, &size, hash)) goto done;
    identify_snapshot(hash);
    portENTER_CRITICAL(&guard);
    view.size = size;
    portEXIT_CRITICAL(&guard);
    f = fopen(LOG_UPLOAD_TMP, "rb");
    if (!f || cancelled()) goto done;
    result = connect_network(&lease);
    if (result != LOG_UPLOAD_SENDING || cancelled()) goto done;
    esp_err_t err = wait_upload_peak(lease.bearer, &peak);
    if (err != ESP_OK) { result = admission_error("peak", err); goto done; }
    result = post_snapshot(f, size, buf, &lease);
done:
    if (peak) memory_peak_finish(peak);
    if (lease.active) network_service_release(&lease);
    if (f) fclose(f);
    if (buf) (void)mm_free(buf);
    (void)remove(LOG_UPLOAD_TMP);
    phase(cancelled() && result != LOG_UPLOAD_DONE ? LOG_UPLOAD_CANCELLED : result);
    atomic_store(&active, false);
    vTaskDelete(NULL);
}

log_upload_state_t log_upload_start(void) {
    wifi_transfer_status_t wifi;
    wifi_transfer_get_status(&wifi);
    if (usb_storage_active()) return LOG_UPLOAD_USB;
    if (pico_online_busy()) return LOG_UPLOAD_OTA;
    if (wifi.state != WIFI_TRANSFER_STOPPED && !wifi.network_only) return LOG_UPLOAD_TRANSFER;
    if (atomic_exchange(&active, true)) return LOG_UPLOAD_BUSY;
    atomic_store(&stop, false);
    atomic_store(&cellular, false);
    portENTER_CRITICAL(&guard);
    view = (log_upload_view_t){.state = LOG_UPLOAD_PREPARING};
    portEXIT_CRITICAL(&guard);
    if (xTaskCreate(worker, "log_upload", 10240, NULL, 3, NULL) == pdPASS) return LOG_UPLOAD_PREPARING;
    log_upload_state_t error = admission_error("task", ESP_ERR_NO_MEM);
    phase(error);
    atomic_store(&active, false);
    return error;
}
