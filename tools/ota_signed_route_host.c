// 复用真实 OTA 工作任务，密码向量由 ota_signed 套件单测。/ Exercise the real worker; ota_signed covers cryptography.
#define CONFIG_MOGO_OTA_SIGNED 1
#define CONFIG_MOGO_OTA_SIGNER_HEX ((char[131]){0})
#define CONFIG_MOGO_OTA_BACKUP_HEX ((char[131]){0})
#define main legacy_main
#include "ota_online_host_test.c"
#undef main

int esp_http_client_write(esp_http_client_handle_t h,const char *s,int n) {
    (void)h; (void)s; (void)n; abort();
}
esp_err_t esp_http_client_get_and_clear_last_tls_error(esp_http_client_handle_t h,int *tls,int *flags) {
    (void)h; *tls=0; *flags=tls_failure; return ESP_OK;
}
bool ota_signed_verify(const char *wire, size_t len, const char *a, const char *b, int64_t t,
                       ota_decision_t *d, pico_release_t *r) {
    (void)a; (void)b;
    *d=(ota_decision_t){.issued=t-1,.expires=t+3600,.mirror=allow_mirror,.paused=paused};
    return pico_release_parse(wire,len,r)==ESP_OK;
}
bool ota_asset_location(const char *s) {return !strcmp(s,"https://asset.cnb.cool/assets/t/test");}
bool ota_floor_retry(const ota_floor_t *f, int64_t t) {(void)f;(void)t;return false;}
bool ota_floor_commit(const ota_floor_t *f) {(void)f;return true;}
void ota_receipt_init(ota_receipt_t *e,const char *v) {(void)v;strcpy(e->id,"task");}
void ota_receipt_queue(const ota_receipt_t *e) {assert(e->switched==!primary_down);++queued;}
bool ota_receipt_peek(ota_receipt_t *e) {(void)e;return false;}
void ota_receipt_ack(const char *id) {(void)id;abort();}
static void reset(void) {
    fixture();
    range_requests=drops=queued=assets=task_headers=0;
    wrong_range=bad_redirect=tls_failure=paused=false;
    allow_mirror=true;
}
int main(void) {
    reset(); check_download();
    assert(s_status->state==PICO_UPDATE_READY && !assets && !queued && task_headers==1);
    reset(); primary_down=true;
    assert(pico_online_check()==ESP_OK);run();
    assert(primary_feeds==1 && unexpected_feeds==1 && pico_online_download()==ESP_OK);run();
    assert(s_status->state==PICO_UPDATE_READY && assets==1 && queued==1 && !task_headers);
    reset(); drop_at=2867; drops=1; check_download();
    assert(s_status->state==PICO_UPDATE_READY && queued==1 && range_requests==2 && assets==1 && task_headers==1);
    assert(written_size==4096 && !memcmp(firmware,written,4096) && begin_calls==1 && !boot_calls);
    reset(); drop_at=2867; drops=1; wrong_range=true; check_download();
    assert(s_status->state==PICO_UPDATE_FAILED && !queued && abort_calls==1 && !boot_calls);
    reset(); drop_at=100; drops=1; bad_redirect=true; check_download();
    assert(s_status->state==PICO_UPDATE_FAILED && !assets && !queued && !boot_calls);
    reset(); drop_at=100; drops=1; allow_mirror=false; check_download();
    assert(s_status->state==PICO_UPDATE_READY && !assets && !queued && task_headers==2);
    reset(); primary_down=tls_failure=true; check_feed_failure(1);
    reset(); feed_status=403; check_feed_failure(1);
    reset(); paused=true; check_feed_failure(1);
    reset(); strcpy(feed,"{}"); check_feed_failure(1);
    puts("PASS: signed routing, cross-host resume, isolated headers, TLS, pause and bad mirror rejection");
    return 0;
}
