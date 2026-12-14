/* SPDX-License-Identifier: Apache-2.0
 * 中文：真实 OTA 任务的断流、校验、取消、内存不足及与屏幕扫描的并发互斥。
 * English: Real OTA interruption, verification, cancellation, memory exhaustion and display/flash exclusion. */
#include "common.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include <sched.h>
static unsigned hv_flash_depth;
static bool hv_flash_failure;
bool epd_flash_begin(void) { if (hv_flash_failure) return false; ++hv_flash_depth; return true; }
void epd_flash_end(void) { assert(hv_flash_depth); --hv_flash_depth; }
#include "../main/ota/ota_online.c"
// 与 partitions_16M.csv 的 5 MB 双槽一致；本用例按 CONFIG_IDF_TARGET_ESP32S31 编译。
// Matches the 5 MB dual slots in partitions_16M.csv; this case builds with CONFIG_IDF_TARGET_ESP32S31.
static const esp_partition_t running={0x10000,0x500000},inactive={0x510000,0x500000},metadata={0xd000,0x2000};
static const esp_app_desc_t current={.version="0.3.3-rc78",.project_name="Read_Pico"};
static uint8_t firmware[4096],written[4096];static char feed[1600];
static size_t written_size,limit;static int boot_calls,abort_calls,begin_calls,end_error,fail_task;
static bool bad_layout,same_slot,cancel_read,again;
static size_t drop_at;
static int drops,open_failures,range_requests,http_opens;
static bool wrong_range,ignored_range,primary_down;
static int primary_feeds,unexpected_feeds,feed_status=200;
static wifi_ps_type_t wifi_ps;
static int ps_disabled,ps_restored;
static int offline_polls;
static bool cancel_reconnect;
static void (*pending)(void*);
static int64_t now;
static size_t internal_free=131072,internal_block=65536,external_free=1048576,external_block=524288;
static size_t failed_allocation;
static pthread_mutex_t flash_display_mutex;
static _Thread_local unsigned lock_depth;
static atomic_bool display_active;
static void assert_flash_locked(void) {assert(lock_depth && hv_flash_depth && !atomic_load(&display_active));}

#ifdef CONFIG_MOGO_OTA_SIGNED
static bool bad_redirect, tls_failure, allow_mirror, paused;
static int queued, assets, task_headers;
#endif
struct FakeHttp {const uint8_t *data;size_t size,at,offset;bool firmware,primary,redirect,asset;int (*event_handler)(esp_http_client_event_t*);void *user_data;};
void *heap_caps_malloc(size_t n,int c){(void)c;return n==failed_allocation?NULL:malloc(n);}
void *heap_caps_calloc(size_t n,size_t s,int c){(void)c;return calloc(n,s);}
void heap_caps_free(void *p){free(p);}
size_t heap_caps_get_free_size(unsigned c){return c&MALLOC_CAP_INTERNAL?internal_free:external_free;}
size_t heap_caps_get_largest_free_block(unsigned c){return c&MALLOC_CAP_INTERNAL?internal_block:external_block;}
mm_failure_t mm_check_capacity(mm_pool_t pool,size_t minimum,size_t block){
 unsigned caps=(pool==MM_POOL_INTERNAL?MALLOC_CAP_INTERNAL:MALLOC_CAP_SPIRAM)|MALLOC_CAP_8BIT;
 return heap_caps_get_free_size(caps)<minimum?MM_FAIL_CAPACITY:
        heap_caps_get_largest_free_block(caps)<block?MM_FAIL_FRAGMENTED:MM_FAIL_NONE;
}
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void){
 pthread_mutexattr_t attr;assert(!pthread_mutexattr_init(&attr));
 assert(!pthread_mutexattr_settype(&attr,PTHREAD_MUTEX_RECURSIVE));
 assert(!pthread_mutex_init(&flash_display_mutex,&attr));assert(!pthread_mutexattr_destroy(&attr));return (void*)3;
}
int xSemaphoreTakeRecursive(SemaphoreHandle_t s,uint32_t wait){assert(s==(void*)3&&wait==portMAX_DELAY);assert(!pthread_mutex_lock(&flash_display_mutex));++lock_depth;return pdTRUE;}
int xSemaphoreGiveRecursive(SemaphoreHandle_t s){assert(s==(void*)3&&lock_depth);--lock_depth;assert(!pthread_mutex_unlock(&flash_display_mutex));return pdTRUE;}
SemaphoreHandle_t xSemaphoreCreateMutex(void){return (void*)1;}
SemaphoreHandle_t xSemaphoreCreateBinary(void){return (void*)2;}
static void run(void){assert(pending);void(*f)(void*)=pending;pending=NULL;f(NULL);}
int xSemaphoreTake(SemaphoreHandle_t s,uint32_t wait){(void)wait;if(s==(void*)2&&pending)run();return 1;}
int xSemaphoreGive(SemaphoreHandle_t s){(void)s;return 1;}
int xTaskCreate(void(*f)(void*),const char*n,unsigned stack,void*a,unsigned p,void*t){(void)n;(void)a;(void)p;(void)t;assert(stack==12288);if(fail_task)return 0;pending=f;return pdPASS;}
void vTaskDelete(void *p){(void)p;}
void vTaskDelay(unsigned ms){now+=(int64_t)ms*1000;}
int64_t esp_timer_get_time(void){return now+=1000;}
const esp_app_desc_t *esp_app_get_description(void){return &current;}
const esp_partition_t *esp_partition_find_first(int type,int sub,const char *label){(void)label;if(bad_layout)return NULL;if(type==1)return &metadata;return sub==16?&running:&inactive;}
const esp_partition_t *esp_ota_get_running_partition(void){return &running;}
const esp_partition_t *esp_ota_get_next_update_partition(void*p){(void)p;return same_slot?&running:&inactive;}
esp_err_t esp_ota_begin(const esp_partition_t*p,size_t n,esp_ota_handle_t*h){assert_flash_locked();assert(p==&inactive&&n==OTA_WITH_SEQUENTIAL_WRITES);++begin_calls;written_size=0;*h=7;return ESP_OK;}
esp_err_t esp_ota_write(esp_ota_handle_t h,const void *p,size_t n){assert_flash_locked();sched_yield();assert(!atomic_load(&display_active));assert(h==7&&written_size+n<=sizeof(written));memcpy(written+written_size,p,n);written_size+=n;return ESP_OK;}
esp_err_t esp_ota_abort(esp_ota_handle_t h){assert_flash_locked();assert(h==7);++abort_calls;return ESP_OK;}
esp_err_t esp_ota_end(esp_ota_handle_t h){assert_flash_locked();assert(h==7);return end_error;}
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *p){assert_flash_locked();assert(p==&inactive);++boot_calls;return ESP_OK;}
void wifi_transfer_get_status(wifi_transfer_status_t*s){*s=(wifi_transfer_status_t){.mode=1,.network_ready=offline_polls==0};}
esp_err_t wifi_transfer_get_saved_wifi(char*s,bool*b){strcpy(s,"test");*b=true;return ESP_OK;}
void wifi_transfer_stop(void){}
// 联网升级与自动对时互斥：升级路径只取消自动对时并登记成功，本用例不验证对时本身。
// Online updates and auto time sync are mutually exclusive; the update path only cancels the
// sync and records success, which this case does not exercise.
static bool weather_busy, time_busy;
static int handoffs;
bool app_weather_busy(void){return weather_busy;}
bool app_time_service_busy(void){return time_busy;}
void app_weather_cancel_join(void){++handoffs;}
void app_time_service_cancel(void){++handoffs;}
void app_time_service_note_success(uint32_t utc_seconds){(void)utc_seconds;}
esp_err_t wifi_transfer_start(const wifi_transfer_cfg_t*c){(void)c;return ESP_OK;}
void wifi_transfer_service_poll(void){if(offline_polls){--offline_polls;if(cancel_reconnect)atomic_store(&s_cancel,true);}}
esp_err_t esp_wifi_get_ps(wifi_ps_type_t*p){*p=wifi_ps;return ESP_OK;}
esp_err_t esp_wifi_set_ps(wifi_ps_type_t p){wifi_ps=p;if(p==WIFI_PS_NONE)++ps_disabled;else ++ps_restored;return ESP_OK;}
esp_err_t wifi_transfer_sync_time_online(uint32_t*p){*p=1791200000;return ESP_OK;}
int esp_crt_bundle_attach(void*p){(void)p;return ESP_OK;}
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t*c){
 assert(c->disable_auto_redirect&&c->crt_bundle_attach);
 struct FakeHttp*h=calloc(1,sizeof(*h));
#ifdef CONFIG_MOGO_OTA_SIGNED
 h->firmware=!strstr(c->url,"stable.json");
 h->primary=!strncmp(c->url,OTA_V2_PRIMARY,strlen(OTA_V2_PRIMARY));
 h->redirect=strstr(c->url,OTA_CNB_ROOT "releases/download/")!=NULL;
 h->asset=!strcmp(c->url,"https://asset.cnb.cool/assets/t/test");
 if(h->asset) ++assets;
 assert(c->timeout_ms==(h->firmware?15000:h->primary?8000:10000));
#else
 assert(c->timeout_ms==15000);
 h->firmware=!strstr(c->url,"update.json");
 h->primary=!strncmp(c->url,PICO_OTA_FEED_URL,strlen(PICO_OTA_FEED_URL));
#endif
 if(!h->firmware){if(h->primary)++primary_feeds;else ++unexpected_feeds;}h->data=h->firmware?firmware:(const uint8_t*)feed;h->size=h->firmware?sizeof(firmware):strlen(feed);h->event_handler=c->event_handler;h->user_data=c->user_data;return h;}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t h,const char*k,const char*v){
#ifdef CONFIG_MOGO_OTA_SIGNED
 if(!strcmp(k,"X-Mogo-Ota-Task")){assert(h->firmware&&!h->asset&&!h->redirect&&!strcmp(v,"task"));++task_headers;}
#endif
 if(!strcmp(k,"Range")){unsigned long at=0;assert(sscanf(v,"bytes=%lu-",&at)==1);h->offset=at;h->at=ignored_range?0:at;++range_requests;}return ESP_OK;}
esp_err_t esp_http_client_open(esp_http_client_handle_t h,int n){(void)n;++http_opens;assert(wifi_ps==WIFI_PS_NONE);if(!h->firmware&&h->primary&&primary_down)return ESP_FAIL;if(h->firmware&&open_failures){--open_failures;return ESP_FAIL;}return ESP_OK;}
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h){
#ifdef CONFIG_MOGO_OTA_SIGNED
 if(h->redirect){
  esp_http_client_event_t e={.event_id=HTTP_EVENT_ON_HEADER,.user_data=h->user_data,.header_key="Location",
      .header_value=bad_redirect?"https://wrong.invalid/":"https://asset.cnb.cool/assets/t/test"};
  assert(h->event_handler(&e)==ESP_OK);return 0;
 }
#endif
 if(h->offset&&!ignored_range){char value[96];snprintf(value,sizeof(value),"bytes %lu-%lu/%lu",(unsigned long)(h->offset+(wrong_range?1:0)),(unsigned long)h->size-1,(unsigned long)h->size);esp_http_client_event_t event={.event_id=HTTP_EVENT_ON_HEADER,.user_data=h->user_data,.header_key="Content-Range",.header_value=value};assert(h->event_handler(&event)==ESP_OK);}return h->size-(ignored_range?0:h->offset);}
int esp_http_client_get_status_code(esp_http_client_handle_t h){return h->redirect?302:!h->firmware?feed_status:h->offset&&!ignored_range?206:200;}
esp_err_t esp_http_client_set_timeout_ms(esp_http_client_handle_t h,int ms){(void)h;(void)ms;return ESP_OK;}
int esp_http_client_read(esp_http_client_handle_t h,char*p,int cap){if(again){again=false;return -ESP_ERR_HTTP_EAGAIN;}if(h->firmware&&drops&&h->at>=drop_at){--drops;offline_polls=5;return -1;}size_t end=h->firmware?limit:h->size;if(h->at>=end)return 0;size_t n=end-h->at;if(n>37)n=37;if(n>(size_t)cap)n=cap;memcpy(p,h->data+h->at,n);h->at+=n;if(cancel_read&&h->firmware&&h->at>500)atomic_store(&s_cancel,true);return (int)n;}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t h){return h->at==h->size;}
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t h){free(h);return ESP_OK;}
int psa_crypto_init(void){return PSA_SUCCESS;}
int psa_hash_setup(psa_hash_operation_t*h,int alg){assert(alg==PSA_ALG_SHA_256);h->bytes=0;return PSA_SUCCESS;}
int psa_hash_update(psa_hash_operation_t*h,const void*p,size_t n){(void)p;h->bytes+=n;return PSA_SUCCESS;}
int psa_hash_finish(psa_hash_operation_t*h,uint8_t*p,size_t cap,size_t*n){assert(cap==32&&h->bytes==4096);memset(p,0,32);*n=32;return PSA_SUCCESS;}
int psa_hash_abort(psa_hash_operation_t*h){(void)h;return PSA_SUCCESS;}
static void fixture(void){pico_online_cancel_join();primary_down=false;primary_feeds=unexpected_feeds=0;feed_status=200;internal_free=131072;internal_block=65536;external_free=1048576;external_block=524288;failed_allocation=0;memset(firmware,0,sizeof(firmware));esp_image_header_t header={.magic=0xe9,.chip_id=ESP_CHIP_ID_ESP32S31};memcpy(firmware,&header,sizeof(header));esp_app_desc_t desc={.magic_word=ESP_APP_DESC_MAGIC_WORD,.version="0.3.3-rc79",.project_name="Read_Pico"};memcpy(firmware+32,&desc,sizeof(desc));snprintf(feed,sizeof(feed),"{\"schema\":1,\"version\":\"0.3.3-rc79\",\"project\":\"Read_Pico\",\"board\":\"METALIO-EINK4P\",\"layout\":\"mogo-e4p-dual-5m-v1\",\"minimum_base_version\":\"0.3.3-rc72\",\"url\":\"https://mogo.mantake.shop/files/firmware/ota/0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef.bin\",\"sha256\":\"%064d\",\"notes\":\"test\",\"size\":4096}",0);limit=4096;bad_layout=same_slot=cancel_read=again=false;written_size=0;boot_calls=abort_calls=begin_calls=end_error=fail_task=0;}
static void check_download(void){wifi_ps=WIFI_PS_MIN_MODEM;ps_disabled=ps_restored=0;assert(pico_online_check()==ESP_OK);assert(pico_online_busy());run();assert(s_status->state==PICO_UPDATE_AVAILABLE&&!pico_online_busy()&&primary_feeds==1&&unexpected_feeds==0);assert(wifi_ps==WIFI_PS_MIN_MODEM&&ps_disabled==1&&ps_restored==1);assert(pico_online_download()==ESP_OK);run();assert(wifi_ps==WIFI_PS_MIN_MODEM&&ps_disabled==2&&ps_restored==2);}
static void check_feed_failure(int attempts){
 wifi_ps=WIFI_PS_MIN_MODEM;ps_disabled=ps_restored=0;
 assert(pico_online_check()==ESP_OK);run();
 assert(s_status->state==PICO_UPDATE_FAILED&&!pico_online_busy());
 assert(primary_feeds==attempts&&unexpected_feeds==0&&!begin_calls&&!boot_calls);
 assert(wifi_ps==WIFI_PS_MIN_MODEM&&ps_disabled==1&&ps_restored==1);
}
// 两个真实线程交错写闪存与推屏，重复验证锁和递归路径。
// Interleave flash writes and display scans on real threads, including recursive acquisition.
static void *display_thread(void *arg){(void)arg;for(unsigned i=0;i<1000;++i){
 bool held=pico_online_display_begin();assert(held&&lock_depth==1);
 bool nested=pico_online_display_begin();assert(nested&&lock_depth==2);
 atomic_store(&display_active,true);sched_yield();atomic_store(&display_active,false);
 pico_online_display_end(nested);pico_online_display_end(held);assert(!lock_depth);
}return NULL;}
static void *flash_thread(void *arg){(void)arg;for(unsigned i=0;i<1000;++i){assert(flash_write(7,firmware,0)==ESP_OK);assert(!lock_depth);}return NULL;}
int main(void){
 hv_flash_failure=true;
 assert(flash_write(7,firmware,1)==ESP_ERR_INVALID_STATE && !hv_flash_depth && !written_size && !lock_depth);
 hv_flash_failure=false;

 _Static_assert(sizeof(esp_image_header_t)==24&&sizeof(esp_app_desc_t)==256,"real header sizes");
 fixture();primary_down=true;check_feed_failure(2);
 fixture();feed_status=503;check_feed_failure(1);
 fixture();strcpy(feed,"{}");check_feed_failure(1);
 fixture();again=true;check_download();assert(s_status->state==PICO_UPDATE_READY&&written_size==4096&&!memcmp(firmware,written,4096)&&!boot_calls);assert(pico_online_commit()==ESP_OK&&boot_calls==1);
 fixture();limit=1024;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&abort_calls==1&&!boot_calls&&range_requests==3);assert(pico_online_commit()!=ESP_OK);range_requests=0;
 fixture();drop_at=100;drops=1;check_download();assert(s_status->state==PICO_UPDATE_READY&&written_size==4096&&!memcmp(firmware,written,4096)&&begin_calls==1&&range_requests==1);range_requests=0;
 fixture();drop_at=1000;drops=2;check_download();assert(s_status->state==PICO_UPDATE_READY&&written_size==4096&&!memcmp(firmware,written,4096)&&begin_calls==1&&range_requests==2);range_requests=0;
 fixture();drop_at=1000;drops=1;cancel_reconnect=true;check_download();assert(s_status->state==PICO_UPDATE_CANCELLED&&abort_calls==1&&!boot_calls);cancel_reconnect=false;offline_polls=0;
 fixture();open_failures=2;check_download();assert(s_status->state==PICO_UPDATE_READY&&written_size==4096);
 fixture();drop_at=1000;drops=1;wrong_range=true;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&abort_calls==1&&!boot_calls);wrong_range=false;range_requests=0;
 fixture();drop_at=1000;drops=1;ignored_range=true;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&abort_calls==1&&!boot_calls);ignored_range=false;range_requests=0;
 fixture();drop_at=1000;drops=20;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&abort_calls==1&&!boot_calls&&range_requests==3);drops=range_requests=0;
 fixture();cancel_read=true;check_download();assert(s_status->state==PICO_UPDATE_CANCELLED&&!boot_calls&&abort_calls==1);
 fixture();check_download();pico_online_cancel_join();assert(pico_online_commit()!=ESP_OK&&!boot_calls);
 fixture();char *sha=strstr(feed,"0000000000");assert(sha);sha[0]='1';check_download();assert(s_status->state==PICO_UPDATE_FAILED&&abort_calls==1&&!boot_calls);
 fixture();firmware[80]='X';check_download();assert(s_status->state==PICO_UPDATE_FAILED&&!begin_calls&&!boot_calls);
 fixture();same_slot=true;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&!begin_calls);
 fixture();end_error=ESP_FAIL;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&!boot_calls);
 fixture();bad_layout=true;assert(pico_online_check()==ESP_OK);run();assert(s_status->state==PICO_UPDATE_FAILED&&!begin_calls&&wifi_ps==WIFI_PS_MIN_MODEM);
 fixture();assert(pico_online_check()==ESP_OK);pico_online_cancel_join();assert(!pico_online_busy()&&s_status->state==PICO_UPDATE_CANCELLED&&primary_feeds==0&&unexpected_feeds==0);
 fixture();fail_task=1;assert(pico_online_check()==ESP_ERR_NO_MEM&&!pico_online_busy());
 assert(!strcmp(s_status->message,"内存不足，无法创建更新任务"));
 fixture();weather_busy=true;handoffs=0;
 assert(pico_online_check_auto()==MEMORY_PEAK_BUSY&&!handoffs&&!pending);
 weather_busy=false;time_busy=true;
 assert(pico_online_check_auto()==MEMORY_PEAK_BUSY&&!handoffs&&!pending);
 time_busy=false;internal_block=16383;
 assert(pico_online_check_auto()==ESP_ERR_NO_MEM&&!handoffs&&!pending);
 internal_block=65536;
 assert(pico_online_check_auto()==ESP_OK&&!handoffs&&pending);
 pico_online_request_cancel();assert(pico_online_busy()&&pending);
 run();assert(!pico_online_busy()&&s_status->state==PICO_UPDATE_CANCELLED&&!primary_feeds);
 // 普通 STA 实测同量级：片内连续块足够，但总量不达启动门槛；不得误报传书。
 // Network-only STA sample: enough contiguous RAM, but total below startup policy; do not blame transfers.
 fixture();internal_free=47307;internal_block=30720;external_free=9442616;external_block=9175040;
 assert(pico_online_check()==ESP_ERR_NO_MEM&&!pending&&!pico_online_busy()&&s_status->state==PICO_UPDATE_FAILED&&!begin_calls);
 assert(!strcmp(s_status->message,"片内可用内存不足，请稍后重试")&&!primary_feeds);
 fixture();internal_block=16383;assert(pico_online_check()==ESP_ERR_NO_MEM&&!pending&&!begin_calls);
 assert(!strcmp(s_status->message,"片内连续内存不足，请稍后重试"));
 fixture();external_free=524287;assert(pico_online_check()==ESP_ERR_NO_MEM&&!pending&&!begin_calls);
 assert(!strcmp(s_status->message,"PSRAM 可用内存不足，请稍后重试"));
 fixture();external_block=32767;assert(pico_online_check()==ESP_ERR_NO_MEM&&!pending&&!begin_calls);
 assert(!strcmp(s_status->message,"PSRAM 连续内存不足，请稍后重试"));
 fixture();assert(pico_online_check()==ESP_OK);internal_free=32767;int opens=http_opens;run();
 assert(s_status->state==PICO_UPDATE_FAILED&&!pico_online_busy()&&http_opens==opens&&!begin_calls&&wifi_ps==WIFI_PS_MIN_MODEM);
 assert(!strcmp(s_status->message,"片内可用内存不足，请稍后重试"));
 fixture();failed_allocation=8193;wifi_ps=WIFI_PS_MIN_MODEM;
 assert(pico_online_check()==ESP_OK);run();assert(s_status->state==PICO_UPDATE_FAILED&&!primary_feeds);
 assert(!strcmp(s_status->message,"PSRAM 分配失败，无法检查更新"));
 fixture();failed_allocation=4096;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&!begin_calls&&!boot_calls);
 fixture();failed_allocation=288;check_download();assert(s_status->state==PICO_UPDATE_FAILED&&!begin_calls&&!boot_calls);
 fixture();pthread_t display_job,flash_job;
 assert(!pthread_create(&display_job,NULL,display_thread,NULL));assert(!pthread_create(&flash_job,NULL,flash_thread,NULL));
 assert(!pthread_join(display_job,NULL));assert(!pthread_join(flash_job,NULL));assert(!lock_depth);
 assert(!pthread_mutex_destroy(&flash_display_mutex));
 free(s_status);s_status=NULL;
 puts("PASS: only the official manifest is requested; connection failures keep two attempts, HTTP/schema failures stop, cancellation sends no request");
 puts("PASS: low/fragmented memory and allocation failures keep the current slot; 2000 concurrent display/flash operations remain exclusive; sequential erases");
 puts("PASS: OTA split headers, EAGAIN, bounded Range resume, rejected wrong/ignored ranges, radio power-save restoration, hash/project checks, cancellation, inactive slot and explicit boot commit");
 return 0;
}
