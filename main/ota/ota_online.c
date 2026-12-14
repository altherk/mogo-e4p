/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：HTTPS 分块下载、完整性校验和可取消升级任务。/ English: streamed HTTPS updates, integrity checks and cancellable workers.
 * 冻结：禁止覆盖当前槽；手动升级离页及锁屏仍确认任务结束。自动查清单离页只通知取消，避免弱网阻塞导航。
 * Frozen: Never overwrite the running slot; manual OTA exit and locking still join. Automatic manifest checks cancel asynchronously on navigation to avoid blocking on weak links.
 * 用户修订：分段擦除并串行化闪存与屏幕推送，启动前检查连续内存，低内存安全失败。
 * User revision: erase incrementally and serialize flash with display output; require memory headroom and fail safely on shortage.
 */
#include "../ui/ui_locale.h"
#include "ota_online.h"
#ifdef CONFIG_MOGO_OTA_SIGNED
#include "ota_receipt.h"
_Static_assert(sizeof(CONFIG_MOGO_OTA_SIGNER_HEX) == 131 && sizeof(CONFIG_MOGO_OTA_BACKUP_HEX) == 131,
               "Signed OTA requires two P-256 public keys");
#endif
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_ota_ops.h"
#include "epdiy.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "wifi_transfer.h"
#include "memory_peak.h"
#ifdef ESP_PLATFORM
#include "network_service.h"
#include "cellular_service.h"
#include "esp_log.h"
#endif
#include "storage_jobs.h"
#include "memory_manager.h"
#include "time_service.h"
#include "weather_service.h"
#include "../diagnostics/network_diagnostics.h"
#include "network_http.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "psa/crypto.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static SemaphoreHandle_t s_mutex, s_done, s_flash_display;
static pico_update_status_t *s_status;
static atomic_bool s_cancel;
static bool s_joinable, s_download;
static const esp_partition_t *s_verified;
static network_http_session_t s_http_session;
#ifdef CONFIG_MOGO_OTA_SIGNED
// 只有 OTA 任务持有线路选择；自动提示不直接安装。/ Route state belongs to the OTA worker, never auto-install.
static ota_decision_t s_decision;
static bool s_from_mirror, s_certificate_error, s_automatic_check;
static int64_t s_checked_at;
static ota_receipt_t s_receipt;
#endif
#ifdef ESP_PLATFORM
static network_lease_t s_network_lease;
static bool s_network_lease_active;
static network_use_t s_network_use;
#endif

// TLS and Wi-Fi need a larger contiguous internal block than the OTA task itself.
// Keep the task stack in internal RAM because flash-cache critical sections inspect it.
static const size_t kOtaStartInternalFree = 49152;
static const size_t kOtaStartInternalBlock = 16384;
static const size_t kOtaStartExternalFree = 524288;
static const size_t kOtaExternalBlock = 32768;
static const size_t kOtaTaskStackBytes = 12288;
static const size_t kOtaNetworkInternalFree = 32768;
static const size_t kOtaNetworkInternalBlock = 8192;
static const size_t kOtaExternalFree = 262144;

static void state(pico_update_state_t value, const char *message);

static int ota_bearer(void) {
#ifdef ESP_PLATFORM
    return s_network_lease_active ? s_network_lease.bearer : NETWORK_BEARER_NONE;
#else
    return 0;
#endif
}

static void http_failure(esp_http_client_handle_t client, const char *phase, long result) {
    if (!atomic_load(&s_cancel))
        network_diagnostics_http_failure("ota", client, phase, result, ota_bearer());
}

static void http_result(bool connected) {
    if (!atomic_load(&s_cancel)) network_http_note_result(&s_http_session, connected);
}

static bool initialize(void) {
    if (!s_status) s_status = heap_caps_calloc(1, sizeof(*s_status), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_mutex) s_mutex = xSemaphoreCreateMutex();
    if (!s_done) s_done = xSemaphoreCreateBinary();
    if (!s_flash_display) s_flash_display = xSemaphoreCreateRecursiveMutex();
    return s_status && s_mutex && s_done && s_flash_display;
}
bool pico_online_display_begin(void) {
    return s_flash_display && xSemaphoreTakeRecursive(s_flash_display, portMAX_DELAY) == pdTRUE;
}
void pico_online_display_end(bool held) {
    if (held) xSemaphoreGiveRecursive(s_flash_display);
}
static const char *memory_check_pool(mm_pool_t pool, size_t min_free, size_t min_block) {
    const mm_failure_t result = mm_check_capacity(pool, min_free, min_block);
    if (result == MM_FAIL_NONE) return NULL;
    if (pool == MM_POOL_INTERNAL)
        return result == MM_FAIL_FRAGMENTED ? "片内连续内存不足，请稍后重试" : "片内可用内存不足，请稍后重试";
    return result == MM_FAIL_FRAGMENTED ? "PSRAM 连续内存不足，请稍后重试" : "PSRAM 可用内存不足，请稍后重试";
}
static const char *memory_check(size_t internal_min, size_t internal_block, size_t external_min) {
    const char *error = memory_check_pool(MM_POOL_INTERNAL, internal_min, internal_block);
    return error ? error : memory_check_pool(MM_POOL_PSRAM, external_min, kOtaExternalBlock);
}
static bool release_nonessential_resources(void) {
    app_weather_cancel_join();
    app_time_service_cancel();
    if (!storage_jobs_quiesce(2000)) {
        state(PICO_UPDATE_FAILED, "后台资源仍在使用，请稍后重试");
        return false;
    }
    return true;
}
// 锁只覆盖闪存操作，不覆盖网络等待、状态互斥锁或任务收尾，避免取消/刷屏互相等待。
// Lock flash operations only, excluding network waits, status locks and joins to avoid cancellation/display deadlocks.
static esp_err_t flash_begin(const esp_partition_t *target, esp_ota_handle_t *handle) {
    bool held = pico_online_display_begin();
    if (!epd_flash_begin()) {
        pico_online_display_end(held);
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t error = esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, handle);
    epd_flash_end();
    pico_online_display_end(held);
    return error;
}
static esp_err_t flash_write(esp_ota_handle_t handle, const void *data, size_t size) {
    bool held = pico_online_display_begin();
    if (!epd_flash_begin()) {
        pico_online_display_end(held);
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t error = esp_ota_write(handle, data, size);
    epd_flash_end();
    pico_online_display_end(held);
    return error;
}
static esp_err_t flash_finish(esp_ota_handle_t handle, bool aborting) {
    bool held = pico_online_display_begin();
    if (!epd_flash_begin()) {
        pico_online_display_end(held);
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t error = aborting ? esp_ota_abort(handle) : esp_ota_end(handle);
    epd_flash_end();
    pico_online_display_end(held);
    return error;
}
static void state(pico_update_state_t value, const char *message) {
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_status->state = value;
    snprintf(s_status->message, sizeof(s_status->message), "%s", ui_tr(message));
    ++s_status->revision;
    xSemaphoreGive(s_mutex);
}
bool pico_online_busy(void) {
    if (!s_status || !s_mutex) return false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool busy = s_status->busy;
    xSemaphoreGive(s_mutex); return busy;
}
void pico_online_get_status(pico_update_status_t *status) {
    if (!status) return;
    memset(status, 0, sizeof(*status));
    if (!s_status || !s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(status, s_status, sizeof(*status));
    xSemaphoreGive(s_mutex);
}
static bool layout_valid(void) {
    const esp_partition_t *a = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    const esp_partition_t *b = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
    const esp_partition_t *data = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, NULL);
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    // Metalio 16 MB：5 MB OTA x2 + otadata @0xD000。
    // Metalio 16 MB: 5 MB OTA slots plus otadata at 0xD000.
    return a && b && data && a->address == 0x10000 && b->address == 0x510000 &&
        a->size == 0x500000 && b->size == 0x500000 && data->address == 0xd000 && data->size == 0x2000;
#else
    return a && b && data && a->address == 0x10000 && b->address == 0x910000 &&
        a->size == 0x400000 && b->size == 0x400000 && data->address == 0xd10000 && data->size == 0x2000;
#endif
}
#ifdef ESP_PLATFORM
static const char *network_unavailable_notice(esp_err_t error) {
    const char *hint = memory_peak_hint(error);
    if (hint) return hint;
    if (error == ESP_ERR_NO_MEM) return "网络启动内存不足，请稍后重试";
    network_status_t network;
    network_service_get_status(&network);
    if (network.route == NETWORK_ROUTE_CELLULAR) {
        if (!network.cellular_capability_known) return "正在检测移动网络，请稍后重试";
        if (!network.cellular_capable) return "未检测到4G模块，请选择Wi-Fi联网";
        if (s_network_use == NETWORK_USE_OTA && !network.cellular_enabled) return "已选择4G，请先开启移动网络";
        switch (network.cellular_state) {
            case CELLULAR_SERVICE_NO_SIM: return "未检测到SIM卡，请检查移动网络";
            case CELLULAR_SERVICE_SIM_NOT_READY: return "SIM卡未就绪，请检查移动网络";
            case CELLULAR_SERVICE_NO_REGISTRATION: return "移动网络注册失败，请检查网络设置";
            case CELLULAR_SERVICE_ERROR: return "移动网络连接失败，请稍后重试";
            default: break;
        }
    } else {
        wifi_transfer_status_t wifi;
        wifi_transfer_get_status(&wifi);
        if (wifi.mode == WIFI_TRANSFER_MODE_AP && wifi.state != WIFI_TRANSFER_STOPPED)
            return "设备热点不能联网，请退出热点后重试";
        if (network.route == NETWORK_ROUTE_WIFI || !network.cellular_enabled || !network.cellular_capable) {
            char ssid[33]; bool configured = false;
            if (wifi_transfer_get_saved_wifi(ssid, &configured) == ESP_OK && !configured)
                return "尚未保存Wi-Fi，请先在网络设置中配网";
        }
    }
    if (error == ESP_ERR_INVALID_STATE) return "网络正在使用或切换，请稍后重试";
    if (error == ESP_ERR_TIMEOUT) return "网络连接超时，请重试";
    return "联网失败，请检查所选网络后重试";
}
#endif
static bool ota_cancelled(void) { return atomic_load(&s_cancel); }

static bool online(bool *owned) {
#ifdef ESP_PLATFORM
    (void)owned;
    // OTA owns one route for the complete check/download, including range retries.
    // The selected route is never silently replaced by the other bearer.
    memset(&s_network_lease, 0, sizeof(s_network_lease));
    esp_err_t error = network_service_acquire(s_network_use, &s_network_lease);
    if (error != ESP_OK) {
        ESP_LOGW("ota", "network acquire failed error=%s", esp_err_to_name(error));
        network_diagnostics_snapshot("ota", NETWORK_BEARER_NONE);
        state(PICO_UPDATE_FAILED, network_unavailable_notice(error));
        return false;
    }
    s_network_lease_active = true;
    if (!network_service_wait_ready_cancelable(&s_network_lease, 30000, ota_cancelled)) {
        const char *notice = network_unavailable_notice(ESP_ERR_TIMEOUT);
        network_service_release(&s_network_lease);
        s_network_lease_active = false;
        state(PICO_UPDATE_FAILED, notice);
        return false;
    }
    if (time(NULL) < 1704067200) {
        uint32_t utc = 0;
        if (network_service_sync_time_on_lease(&s_network_lease, &utc, ota_cancelled) != ESP_OK) {
            state(PICO_UPDATE_FAILED, "网络对时失败，请对时后重试");
            return false;
        }
        app_time_service_note_success(utc);
    }
    network_diagnostics_snapshot("ota", ota_bearer());
    return !atomic_load(&s_cancel);
#else
    // 升级独占无线：在途的后台对时先取消，下面停服/起服才不会被它拖住。
    // The updater owns the radio: an in-flight background sync cancels first, so the stop/start
    // below is never held up by it.
    wifi_transfer_status_t status;
    wifi_transfer_get_status(&status);
    if (!(status.mode == WIFI_TRANSFER_MODE_STA && status.network_ready)) {
        char ssid[33]; bool saved = false;
        if (wifi_transfer_get_saved_wifi(ssid, &saved) != ESP_OK || !saved) {
            state(PICO_UPDATE_FAILED, "请先在网络设置中启用可用的联网方式"); return false;
        }
        wifi_transfer_stop();
        wifi_transfer_cfg_t cfg = {.mode = WIFI_TRANSFER_MODE_STA, .network_only = true};
        *owned = true;
        if (wifi_transfer_start(&cfg) != ESP_OK) {
            state(PICO_UPDATE_FAILED, "WiFi 连接失败，请重试"); return false;
        }
    }
    int64_t deadline = esp_timer_get_time() + 30000000;
    while (!atomic_load(&s_cancel)) {
        wifi_transfer_service_poll();
        wifi_transfer_get_status(&status);
        if (status.mode == WIFI_TRANSFER_MODE_STA && status.network_ready) {
            if (time(NULL) < 1704067200) {
                uint32_t utc;
                if (wifi_transfer_sync_time_online(&utc) != ESP_OK) {
                    state(PICO_UPDATE_FAILED, "网络对时失败，请对时后重试"); return false;
                }
                // 主机时钟已准，后台对时不必为了同一件事再开一次无线。
                // The host clock is accurate now, so background sync need not open the radio for
                // the same thing.
                app_time_service_note_success(utc);
            }
            return !atomic_load(&s_cancel);
        }
        if (status.state == WIFI_TRANSFER_ERROR || esp_timer_get_time() >= deadline) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!atomic_load(&s_cancel)) state(PICO_UPDATE_FAILED, "网络连接超时，请重试");
    return false;
#endif
}
typedef struct {
    uint32_t start, end, size;
    bool valid, range_seen, invalid;
#ifdef CONFIG_MOGO_OTA_SIGNED
    char location[320];
#endif
} download_range_t;
static esp_err_t range_header(esp_http_client_event_t *event) {
    download_range_t *range = event->user_data;
    if (!range || event->event_id != HTTP_EVENT_ON_HEADER || !event->header_key || !event->header_value)
        return ESP_OK;
    if (!strcasecmp(event->header_key, "Content-Encoding") && strcasecmp(event->header_value, "identity"))
        range->invalid = true;
#ifdef CONFIG_MOGO_OTA_SIGNED
    if (!strcasecmp(event->header_key, "Location")) {
        if (range->location[0] || !ota_asset_location(event->header_value)) range->invalid = true;
        else strcpy(range->location, event->header_value);
    }
#endif
    if (!strcasecmp(event->header_key, "Content-Range")) {
        if (range->range_seen) range->invalid = true;
        range->range_seen = true;
        unsigned long start, end, size; char tail;
        range->valid = strnlen(event->header_value, 96) < 96 &&
            sscanf(event->header_value, "bytes %lu-%lu/%lu%c", &start, &end, &size, &tail) == 3 &&
            start <= end && end < size && size <= UINT32_MAX;
        if (range->valid) { range->start = start; range->end = end; range->size = size; }
    }
    return ESP_OK;
}
static esp_http_client_handle_t open_http_range(const char *url, uint32_t offset,
        download_range_t *range, int *status, int64_t *length) {
    if (range) memset(range, 0, sizeof(*range));
    esp_http_client_config_t cfg = {.url = url, .timeout_ms = 15000, .buffer_size = 2048,
        .buffer_size_tx = 1024, .crt_bundle_attach = esp_crt_bundle_attach,
        .disable_auto_redirect = true, .keep_alive_enable = true,
        .event_handler = range_header, .user_data = range};
#if defined(CONFIG_MBEDTLS_DYNAMIC_BUFFER) && CONFIG_MBEDTLS_DYNAMIC_BUFFER
    cfg.tls_dyn_buf_strategy = HTTP_TLS_DYN_BUF_RX_STATIC;
#endif
#ifdef CONFIG_MOGO_OTA_SIGNED
    s_certificate_error = false;
    if (!range) cfg.timeout_ms = !strncmp(url, OTA_V2_PRIMARY, sizeof(OTA_V2_PRIMARY)-1) ? 8000 : 10000;
#endif
    esp_err_t init_error;
    esp_http_client_handle_t client = network_http_client_init(&cfg, ota_bearer(), &s_http_session, &init_error);
    if (!client) {
        http_failure(NULL, "init", init_error);
        return NULL;
    }
    const char *phase = "range-header";
    long result = ESP_OK;
    esp_http_client_set_header(client, "User-Agent", PICO_OTA_CAPABILITY);
    esp_http_client_set_header(client, "Accept-Encoding", "identity");
    esp_http_client_set_header(client, "Cache-Control", "no-cache");
#ifdef CONFIG_MOGO_OTA_SIGNED
    static const char origin[] = "https://mogo.mantake.shop/files/firmware/ota/";
    if (range && !strncmp(url, origin, sizeof(origin)-1) &&
        esp_http_client_set_header(client, "X-Mogo-Ota-Task", s_receipt.id) != ESP_OK) goto fail;
#endif
    if (offset) {
        char value[48]; snprintf(value, sizeof(value), "bytes=%lu-", (unsigned long)offset);
        result = esp_http_client_set_header(client, "Range", value);
        if (result != ESP_OK) goto fail;
    }
    phase = "open";
    result = esp_http_client_open(client, 0);
    if (result != ESP_OK || atomic_load(&s_cancel)) goto fail;
    phase = "headers";
    *length = esp_http_client_fetch_headers(client);
    result = (long)*length;
    if (*length < 0 || atomic_load(&s_cancel)) goto fail;
    *status = esp_http_client_get_status_code(client);
    esp_http_client_set_timeout_ms(client, 1000);
    return client;
fail:
    if (!strcmp(phase, "open") || !strcmp(phase, "headers")) http_result(false);
#ifdef CONFIG_MOGO_OTA_SIGNED
    int tls = 0, flags = 0;
    esp_http_client_get_and_clear_last_tls_error(client, &tls, &flags);
    s_certificate_error = flags != 0;
#endif
    http_failure(client, phase, result);
    esp_http_client_cleanup(client);
    return NULL;
}
static esp_http_client_handle_t open_http(const char *url, int *status, int64_t *length) {
    return open_http_range(url, 0, NULL, status, length);
}
// 复用连接管理器等待短暂断网恢复，允许取消，不重启整个无线服务。
// Wait for the connection manager to recover a short outage, with cancellation and no radio restart.
static bool wait_network(void) {
#ifdef ESP_PLATFORM
    if (!s_network_lease_active || atomic_load(&s_cancel)) return false;
    return network_service_wait_ready_cancelable(&s_network_lease, 30000, ota_cancelled);
#else
    int64_t deadline = esp_timer_get_time() + 30000000;
    while (!atomic_load(&s_cancel) && esp_timer_get_time() < deadline) {
        wifi_transfer_service_poll();
        wifi_transfer_status_t status;
        wifi_transfer_get_status(&status);
        if (status.mode == WIFI_TRANSFER_MODE_STA && status.network_ready) return true;
        if (status.state == WIFI_TRANSFER_ERROR) return false;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return false;
#endif
}
// 读超时可重试；每次收到数据续期，避免慢速网络被总时长截断。
// Retry temporary read timeouts and renew the idle deadline after each chunk.
static int read_chunk(esp_http_client_handle_t client, uint8_t *buffer, int cap, int64_t *idle, int64_t deadline) {
    while (!atomic_load(&s_cancel) && esp_timer_get_time() < *idle && esp_timer_get_time() < deadline) {
#ifdef ESP_PLATFORM
        network_service_poll();
#else
        wifi_transfer_service_poll();
#endif
        int n = esp_http_client_read(client, (char *)buffer, cap);
        if (n > 0) { *idle = esp_timer_get_time() + 30000000; return n; }
        if (!n && esp_http_client_is_complete_data_received(client)) {
            http_result(true);
            return 0;
        }
        if (n < 0 && n != -ESP_ERR_HTTP_EAGAIN) {
            http_result(false);
            http_failure(client, "body", n);
            return -1;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    http_result(false);
    http_failure(client, "body-timeout", ESP_ERR_TIMEOUT);
    return -1;
}
#ifdef CONFIG_MOGO_OTA_SIGNED
static bool retryable_status(int code) {
    return code == 408 || code == 429 || (code >= 500 && code <= 599);
}
static void flush_receipt(void) {
    ota_receipt_t event;
    if (atomic_load(&s_cancel) || !ota_receipt_peek(&event)) return;
    char body[212];
    int size = snprintf(body, sizeof(body),
        "{\"eventId\":\"%s\",\"deviceSlug\":\"mogo-e4p\",\"version\":\"%s\",\"source\":\"%s\"}",
        event.id, event.version, event.switched ? "OFFICIAL_CNB" : "CNB");
    if (size <= 0 || size >= (int)sizeof(body)) return;
    esp_http_client_config_t cfg = {.url="https://mogo.mantake.shop/api/v2/statistics/ota-events",
        .method=HTTP_METHOD_POST, .timeout_ms=2500, .disable_auto_redirect=true, .crt_bundle_attach=esp_crt_bundle_attach};
    esp_err_t err;
    esp_http_client_handle_t c = network_http_client_init(&cfg, ota_bearer(), &s_http_session, &err);
    if (!c) return;
    int code = 0;
    if (esp_http_client_set_header(c, "Content-Type", "application/json") == ESP_OK &&
        esp_http_client_open(c, size) == ESP_OK && !atomic_load(&s_cancel) &&
        esp_http_client_write(c, body, size) == size && esp_http_client_fetch_headers(c) >= 0)
        code = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    if (code == 204 || code == 400) ota_receipt_ack(event.id);
}
#endif

static bool check_feed(void) {
    char *json = heap_caps_malloc(8193, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    pico_release_t *release = heap_caps_calloc(1, sizeof(*release), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!json || !release) {
        state(PICO_UPDATE_FAILED, "PSRAM 分配失败，无法检查更新");
        goto failed;
    }
    bool valid = false;
    int64_t deadline = INT64_MAX;
    for (int i = 0; i < 2 && !atomic_load(&s_cancel); ++i) {
        const char *source = PICO_OTA_FEED_URL;
#ifdef CONFIG_MOGO_OTA_SIGNED
        source = i ? OTA_V2_BACKUP : OTA_V2_PRIMARY;
#endif
        char url[192];
        int len = snprintf(url, sizeof(url), "%s?t=%lld", source, (long long)time(NULL));
        if (len <= 0 || len >= (int)sizeof(url)) break;
        int code = -1;
        int64_t length = -1;
        if (!wait_network()) break;
#ifdef CONFIG_MOGO_OTA_SIGNED
        // 限制慢速清单，BIN 仍按空闲时间续期。/ Cap slow feeds while keeping idle-based BIN retries.
        deadline = esp_timer_get_time() + (i ? 10000000 : 8000000);
#endif
        esp_http_client_handle_t client = open_http(url, &code, &length);
        if (!client) {
#ifdef CONFIG_MOGO_OTA_SIGNED
            if (s_certificate_error) break;
#endif
            vTaskDelay(pdMS_TO_TICKS(250));
            continue;
        }
        if (code != 200 || length > 8192
#ifdef CONFIG_MOGO_OTA_SIGNED
                || (!i && length <= 0)
#endif
        ) {
            http_result(true);
            http_failure(client, code != 200 ? "feed-status" : "feed-size", code != 200 ? code : (long)length);
            esp_http_client_cleanup(client);
#ifdef CONFIG_MOGO_OTA_SIGNED
            if (retryable_status(code)) continue;
#endif
            break;
        }
        size_t received = 0;
        int64_t idle = esp_timer_get_time() + 30000000;
        int n = -1;
        while (received < 8193 && (n = read_chunk(client, (uint8_t *)json + received, (int)(8193-received), &idle, deadline)) > 0)
            received += n;
        bool complete = n >= 0 && esp_http_client_is_complete_data_received(client);
        http_result(n >= 0 && complete);
        if (complete) network_diagnostics_http_response("ota", client, received);
        else if (n >= 0) http_failure(client, "feed-incomplete", n);
        esp_http_client_cleanup(client);
        if (received > 8192 || atomic_load(&s_cancel)) break;
#ifdef CONFIG_MOGO_OTA_SIGNED
        if (!complete || (length > 0 && (int64_t)received != length)) continue;
        ota_decision_t decision;
        if (!ota_signed_verify(json, received, CONFIG_MOGO_OTA_SIGNER_HEX, CONFIG_MOGO_OTA_BACKUP_HEX,
                time(NULL), &decision, release)) break;
        if (!ota_floor_commit(&decision.floor)) {
            if (!i && ota_floor_retry(&decision.floor, time(NULL))) continue;
            break;
        }
        if (!i) flush_receipt();
        if (decision.paused || (i && !decision.mirror)) break;
        s_decision = decision;
        s_from_mirror = i != 0;
        s_checked_at = esp_timer_get_time();
        valid = true;
#else
        valid = complete && pico_release_parse(json, received, release) == ESP_OK;
#endif
        break;
    }
    if (!valid) goto invalid_feed;
    const esp_app_desc_t *running = esp_app_get_description();
    if (strcmp(release->project, running->project_name) || !layout_valid() ||
        pico_version_compare(running->version, release->minimum_base_version) < 0) {
        state(PICO_UPDATE_FAILED, "基础包不兼容，请先通过官网完整刷机"); goto failed;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(&s_status->release, release, sizeof(*release));
    xSemaphoreGive(s_mutex);
    state(pico_version_compare(release->version, running->version) > 0 ? PICO_UPDATE_AVAILABLE : PICO_UPDATE_LATEST,
          pico_version_compare(release->version, running->version) > 0 ? "发现新版本，可下载安装" : "当前已是最新版本");
    heap_caps_free(json); heap_caps_free(release);
    return true;
invalid_feed:
    state(PICO_UPDATE_FAILED, "更新服务器连接失败或清单无效，请稍后重试");
failed:
    heap_caps_free(json); heap_caps_free(release);
    return false;
}
static bool header_valid(const uint8_t *data, const pico_release_t *release) {
    const esp_image_header_t *header = (const esp_image_header_t *)data;
    const esp_app_desc_t *desc = (const esp_app_desc_t *)(data + sizeof(*header) + sizeof(esp_image_segment_header_t));
    const esp_app_desc_t *current = esp_app_get_description();
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    const uint32_t expected_chip = ESP_CHIP_ID_ESP32S31;
#else
    const uint32_t expected_chip = ESP_CHIP_ID_ESP32S3;
#endif
    return header->magic == ESP_IMAGE_HEADER_MAGIC && header->chip_id == expected_chip &&
        desc->magic_word == ESP_APP_DESC_MAGIC_WORD &&
        memchr(desc->project_name, 0, sizeof(desc->project_name)) && memchr(desc->version, 0, sizeof(desc->version)) &&
        !strcmp(desc->project_name, current->project_name) && !strcmp(desc->version, release->version);
}
static bool download(void) {
    pico_release_t *release = heap_caps_malloc(sizeof(*release), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *buffer = heap_caps_malloc(4096, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint8_t *header = heap_caps_malloc(288, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!release || !buffer || !header) {
        state(PICO_UPDATE_FAILED, "内存分配失败，无法下载升级包");
        goto failed;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY); *release = s_status->release; xSemaphoreGive(s_mutex);
#ifdef CONFIG_MOGO_OTA_SIGNED
    // 延迟提示和长时间停留必须重查，目标变化就交还页面重新确认。/ Refresh deferred offers and require consent for changed targets.
    if (s_automatic_check || time(NULL) >= s_decision.expires || esp_timer_get_time() - s_checked_at > 600000000LL) {
        if (!check_feed()) goto failed;
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        bool same = s_status->state == PICO_UPDATE_AVAILABLE && !memcmp(release, &s_status->release, sizeof(*release));
        xSemaphoreGive(s_mutex);
        if (!same) goto failed;
        state(PICO_UPDATE_DOWNLOADING, "正在下载，短暂断网会自动重连");
    }
    bool mirror = s_from_mirror, queued = false;
    ota_receipt_init(&s_receipt, release->version);
    char backup_url[224];
    snprintf(backup_url, sizeof(backup_url), OTA_CNB_ROOT "releases/download/v%s/mogo-e4p-update-%s.bin",
             release->version, release->version);
#endif
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    if (!layout_valid() || !target || target == esp_ota_get_running_partition() || release->size > target->size) {
        state(PICO_UPDATE_FAILED, "基础包不兼容，请通过官网完整刷机"); goto failed;
    }
    int code = -1; int64_t length = -1;
    esp_http_client_handle_t client = NULL;
    download_range_t range;
    esp_ota_handle_t handle = 0;
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    bool begun = false;
    esp_err_t error = ESP_OK;
    if (psa_crypto_init() != PSA_SUCCESS || psa_hash_setup(&hash, PSA_ALG_SHA_256) != PSA_SUCCESS) error = ESP_FAIL;
    size_t total = 0, header_size = 0;
    int64_t idle = esp_timer_get_time() + 30000000;
    int n = -1;
    unsigned retries = 0;
    bool complete = false;
    while (error == ESP_OK && !atomic_load(&s_cancel)) {
        if (!client) {
            const char *url = release->url;
#ifdef CONFIG_MOGO_OTA_SIGNED
            if (retries && s_decision.mirror) mirror = true;
            if (mirror) url = backup_url;
#endif
            if (wait_network()) client = open_http_range(url, total, &range, &code, &length);
#ifdef CONFIG_MOGO_OTA_SIGNED
            if (client && mirror && code == 302 && !range.invalid && range.location[0]) {
                char asset[sizeof(range.location)];
                strcpy(asset, range.location);
                esp_http_client_cleanup(client);
                client = atomic_load(&s_cancel) ? NULL : open_http_range(asset, total, &range, &code, &length);
            }
            if (client && retryable_status(code) && !mirror && s_decision.mirror) {
                esp_http_client_cleanup(client);
                client = NULL;
            }
            if (!client && s_certificate_error) { error = ESP_FAIL; break; }
#endif
            if (!client) {
                if (atomic_load(&s_cancel) || retries++ >= 3) { error = ESP_FAIL; break; }
                vTaskDelay(pdMS_TO_TICKS(250 * retries)); continue;
            }
            // 续传必须严格匹配起点与全文件长度；最终仍验证整本镜像的 SHA256。
            // Resumed responses must match their offset and full length; the whole image still gets SHA256 verification.
            bool response_ok = total ? code == 206 && range.valid && range.start == total &&
                range.size == release->size && range.end == release->size - 1 : code == 200;
            if (range.invalid || !response_ok || (length > 0 && (uint64_t)length != release->size - total)) {
                http_result(true);
                http_failure(client, "range-response", ESP_ERR_INVALID_RESPONSE);
                error = ESP_ERR_INVALID_RESPONSE; break;
            }
#ifdef CONFIG_MOGO_OTA_SIGNED
            if (mirror && !queued) {
                s_receipt.switched = !s_from_mirror;
                ota_receipt_queue(&s_receipt);
                queued = true;
            }
#endif
            idle = esp_timer_get_time() + 30000000;
        }
        n = read_chunk(client, buffer, 4096, &idle, INT64_MAX);
        if (n <= 0) {
            complete = esp_http_client_is_complete_data_received(client);
            esp_http_client_cleanup(client); client = NULL;
            if (n == 0 && complete && total == release->size) break;
            complete = false;
            if (total >= release->size || atomic_load(&s_cancel) || retries++ >= 3) { error = ESP_FAIL; break; }
            vTaskDelay(pdMS_TO_TICKS(250 * retries));
            continue;
        }
        if (total + n > release->size) { error = ESP_ERR_INVALID_SIZE; break; }
        size_t used = 0;
        if (!begun) {
            size_t needed = 288 - header_size;
            used = (size_t)n < needed ? (size_t)n : needed;
            memcpy(header + header_size, buffer, used); header_size += used;
            if (header_size == 288) {
                if (!header_valid(header, release)) { error = ESP_ERR_INVALID_RESPONSE; break; }
                error = flash_begin(target, &handle);
                begun = error == ESP_OK;
                if (begun) error = flash_write(handle, header, header_size);
            }
        }
        if (error == ESP_OK && begun && (size_t)n > used) error = flash_write(handle, buffer + used, n - used);
        if (error != ESP_OK || psa_hash_update(&hash, buffer, n) != PSA_SUCCESS) { error = ESP_FAIL; break; }
        total += n;
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_status->received = total; ++s_status->revision;
        xSemaphoreGive(s_mutex);
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    if (client) {
        http_result(true);
        esp_http_client_cleanup(client);
    }
    uint8_t digest[32]; size_t digest_size = 0; char hex[65];
#ifdef CONFIG_MOGO_OTA_SIGNED
    if (time(NULL) < s_decision.issued || time(NULL) >= s_decision.expires) error = ESP_FAIL;
#endif
    if (error == ESP_OK && (!begun || n < 0 || !complete || total != release->size || atomic_load(&s_cancel))) error = ESP_FAIL;
    if (error == ESP_OK && psa_hash_finish(&hash, digest, sizeof(digest), &digest_size) != PSA_SUCCESS) error = ESP_FAIL;
    psa_hash_abort(&hash);
    if (error == ESP_OK) {
        for (unsigned i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
        if (digest_size != 32 || strcasecmp(hex, release->sha256)) error = ESP_ERR_INVALID_RESPONSE;
    }
    if (error != ESP_OK) {
        if (begun) flash_finish(handle, true);
        state(PICO_UPDATE_FAILED, "下载中断或校验失败，当前版本保持不变"); goto failed;
    }
    error = flash_finish(handle, false);
    if (error != ESP_OK) { state(PICO_UPDATE_FAILED, "固件校验失败，当前版本保持不变"); goto failed; }
    // 后台仅验证镜像；主线程处理最终启动切换，取消时不影响当前槽。
    // The worker verifies only; the main task commits boot, so cancellation cannot change the running slot.
    xSemaphoreTake(s_mutex, portMAX_DELAY); s_verified = target; xSemaphoreGive(s_mutex);
    state(PICO_UPDATE_READY, "校验通过，即将重启安装");
    heap_caps_free(release); heap_caps_free(buffer); heap_caps_free(header);
    return true;
failed:
    heap_caps_free(release); heap_caps_free(buffer); heap_caps_free(header);
    return false;
}
static void worker(void *arg) {
    // 已分配任务栈，释放启动名额再申请无线。/ The stack exists; release startup admission before acquiring a radio.
    memory_peak_finish((memory_peak_token_t)(uintptr_t)arg);
    bool owned = false;
    wifi_ps_type_t previous_ps = WIFI_PS_MIN_MODEM;
    bool restore_ps = false;
    if (!ota_cancelled() && online(&owned) && !ota_cancelled()) {
        // 更新期间关闭无线省电；完成、取消和失败均恢复原策略。
        // Disable radio power saving for updates, then restore it on success, cancellation or failure.
        restore_ps = esp_wifi_get_ps(&previous_ps) == ESP_OK && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK;
        const char *error = memory_check(kOtaNetworkInternalFree, kOtaNetworkInternalBlock, kOtaExternalFree);
        if (error) state(PICO_UPDATE_FAILED, error);
        else if (s_download) (void)download(); else (void)check_feed();
    }
    if (restore_ps) (void)esp_wifi_set_ps(previous_ps);
#ifdef ESP_PLATFORM
    if (s_network_lease_active) {
        network_service_release(&s_network_lease);
        s_network_lease_active = false;
    }
#else
    if (owned) wifi_transfer_stop();
#endif
    if (atomic_load(&s_cancel)) state(PICO_UPDATE_CANCELLED, "已取消，当前版本保持不变");
    xSemaphoreTake(s_mutex, portMAX_DELAY); s_status->busy = false; ++s_status->revision; xSemaphoreGive(s_mutex);
    xSemaphoreGive(s_done);
    vTaskDelete(NULL);
}
static esp_err_t start(bool downloading, bool automatic) {
    memory_peak_token_t peak = 0;
    if (automatic) {
        // 自动任务不驱逐文件任务或等待其他业务。/ Automatic checks neither evict file jobs nor wait for other work.
        if (app_weather_busy() || app_time_service_busy() || pico_online_busy()) return MEMORY_PEAK_BUSY;
        const esp_err_t admitted = memory_peak_try_begin(MEMORY_PEAK_OTA_CHECK, &peak);
        if (admitted != ESP_OK) return admitted;
        if (memory_check(kOtaStartInternalFree, kOtaStartInternalBlock, kOtaStartExternalFree)) {
            memory_peak_finish(peak);
            return ESP_ERR_NO_MEM;
        }
    }
    if (!initialize()) {
        memory_peak_finish(peak);
        return ESP_ERR_NO_MEM;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool busy = s_status->busy;
    bool available = s_status->state == PICO_UPDATE_AVAILABLE;
    xSemaphoreGive(s_mutex);
    if (busy || (downloading && !available)) {
        memory_peak_finish(peak);
        return automatic ? MEMORY_PEAK_BUSY : ESP_ERR_INVALID_STATE;
    }
    if (s_joinable) {
        if (xSemaphoreTake(s_done, automatic ? 0 : portMAX_DELAY) != pdTRUE) {
            memory_peak_finish(peak);
            return MEMORY_PEAK_BUSY;
        }
        s_joinable = false;
    }
    if (!automatic) {
        if (!release_nonessential_resources()) return ESP_ERR_INVALID_STATE;
        const esp_err_t admitted = memory_peak_try_begin(MEMORY_PEAK_OTA_CHECK, &peak);
        if (admitted != ESP_OK) {
            const char *hint = memory_peak_hint(admitted);
            if (hint) state(PICO_UPDATE_FAILED, hint);
            return admitted;
        }
    }
    const char *error = memory_check(kOtaStartInternalFree, kOtaStartInternalBlock, kOtaStartExternalFree);
    if (error) {
        if (!automatic) state(PICO_UPDATE_FAILED, error);
        memory_peak_finish(peak);
        return ESP_ERR_NO_MEM;
    }
    atomic_store(&s_cancel, false);
    s_download = downloading; s_verified = NULL;
#ifdef CONFIG_MOGO_OTA_SIGNED
    if (!downloading) s_automatic_check = automatic;
#endif
#ifdef ESP_PLATFORM
    s_network_use = automatic ? NETWORK_USE_OTA : NETWORK_USE_OTA_MANUAL;
#endif
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_status->busy = true; s_status->received = 0;
    xSemaphoreGive(s_mutex);
    state(downloading ? PICO_UPDATE_DOWNLOADING : PICO_UPDATE_CHECKING,
          downloading ? "正在下载，短暂断网会自动重连" : "正在连接并检查更新");
    BaseType_t task_result = xTaskCreate(worker, "mogo_ota", kOtaTaskStackBytes, (void *)(uintptr_t)peak, 4, NULL);
    if (task_result != pdPASS) {
        memory_peak_finish(peak);
        xSemaphoreTake(s_mutex, portMAX_DELAY); s_status->busy = false; xSemaphoreGive(s_mutex);
        state(PICO_UPDATE_FAILED, "内存不足，无法创建更新任务"); return ESP_ERR_NO_MEM;
    }
    s_joinable = true;
    return ESP_OK;
}
esp_err_t pico_online_check(void) { return start(false, false); }
esp_err_t pico_online_check_auto(void) { return start(false, true); }
esp_err_t pico_online_download(void) { return start(true, false); }
void pico_online_request_cancel(void) { atomic_store(&s_cancel, true); }
void pico_online_cancel_join(void) {
    if (s_joinable) {
        pico_online_request_cancel();
        xSemaphoreTake(s_done, portMAX_DELAY); s_joinable = false;
    }
    s_verified = NULL;
    if (s_status && s_status->state == PICO_UPDATE_READY) state(PICO_UPDATE_CANCELLED, "已取消，当前版本保持不变");
}
esp_err_t pico_online_commit(void) {
    if (s_joinable) { xSemaphoreTake(s_done, portMAX_DELAY); s_joinable = false; }
    if (!s_verified || atomic_load(&s_cancel)) return ESP_ERR_INVALID_STATE;
#ifdef CONFIG_MOGO_OTA_SIGNED
    if (time(NULL) < s_decision.issued || time(NULL) >= s_decision.expires) {
        s_verified = NULL;
        state(PICO_UPDATE_FAILED, "启动切换失败，当前版本保持不变");
        return ESP_ERR_INVALID_STATE;
    }
#endif
    bool held = pico_online_display_begin();
    if (!epd_flash_begin()) {
        pico_online_display_end(held);
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t error = esp_ota_set_boot_partition(s_verified);
    epd_flash_end();
    pico_online_display_end(held);
    s_verified = NULL;
    if (error != ESP_OK) state(PICO_UPDATE_FAILED, "启动切换失败，当前版本保持不变");
    return error;
}
