// OTA 独立 NVS，不触碰标定或用户设置。/ Isolated OTA storage, never panel calibration or preferences.
#include "ota_receipt.h"
#include "esp_random.h"
#include "epdiy.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static bool save(const char *key, const void *data, size_t size) {
    bool held = pico_online_display_begin();
    bool ok = false;
    if (held && epd_flash_begin()) {
        nvs_handle_t h;
        if (nvs_open("ota_signed", NVS_READWRITE, &h) == ESP_OK) {
            ok = nvs_set_blob(h, key, data, size) == ESP_OK && nvs_commit(h) == ESP_OK;
            nvs_close(h);
        }
        epd_flash_end();
    }
    pico_online_display_end(held);
    return ok;
}
static bool load(const char *key, void *data, size_t size) {
    nvs_handle_t h;
    memset(data, 0, size);
    esp_err_t err = nvs_open("ota_signed", NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK) return false;
    size_t actual = size;
    err = nvs_get_blob(h, key, data, &actual);
    nvs_close(h);
    return err == ESP_ERR_NVS_NOT_FOUND || (err == ESP_OK && actual == size);
}
bool ota_floor_retry(const ota_floor_t *incoming, int64_t now) {
    ota_floor_t old;
    return load("floor", &old, sizeof(old)) && old.seq > incoming->seq && old.mirror == 1 &&
        now >= old.issued && now < old.expires;
}
bool ota_floor_commit(const ota_floor_t *incoming) {
    ota_floor_t old;
    if (!load("floor", &old, sizeof(old)) || !ota_floor_accepts(&old, incoming)) return false;
    return incoming->seq == old.seq || save("floor", incoming, sizeof(*incoming));
}
void ota_receipt_init(ota_receipt_t *event, const char *version) {
    uint8_t b[16];
    esp_fill_random(b, sizeof(b));
    b[6] = (b[6] & 15) | 64;
    b[8] = (b[8] & 63) | 128;
    memset(event, 0, sizeof(*event));
    snprintf(event->id, sizeof(event->id), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
    snprintf(event->version, sizeof(event->version), "%s", version);
    event->created = time(NULL);
}
// 单一 OTA 工作任务串行访问，最多四条，保留七天。/ Single OTA worker, four entries retained for seven days.
typedef struct { ota_receipt_t items[4]; } receipts_t;
static void shift(receipts_t *q) {
    memmove(q->items, q->items+1, 3*sizeof(q->items[0]));
    memset(&q->items[3], 0, sizeof(q->items[3]));
}
void ota_receipt_queue(const ota_receipt_t *event) {
    receipts_t q;
    if (!load("receipts", &q, sizeof(q))) return;
    if (q.items[3].created) shift(&q);
    for (int i = 0; i < 4; ++i) if (!q.items[i].created) { q.items[i] = *event; break; }
    save("receipts", &q, sizeof(q));
}
bool ota_receipt_peek(ota_receipt_t *out) {
    receipts_t q;
    if (!load("receipts", &q, sizeof(q))) return false;
    bool dirty = false;
    int64_t now = time(NULL);
    while (q.items[0].created && q.items[0].created < now - 7*86400) { shift(&q); dirty = true; }
    if (dirty) save("receipts", &q, sizeof(q));
    *out = q.items[0];
    return out->created > 0 && out->created <= now && out->id[36] == 0 && out->version[32] == 0;
}
void ota_receipt_ack(const char *id) {
    receipts_t q;
    if (!load("receipts", &q, sizeof(q)) || memcmp(id, q.items[0].id, 37)) return;
    shift(&q);
    save("receipts", &q, sizeof(q));
}
