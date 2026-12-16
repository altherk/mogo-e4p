#!/usr/bin/env python3
"""中文：在模拟时钟、NVS 和租约上运行真实的确认、取消及回执逻辑。
English: Exercise production consent, cancellation and receipt logic with a fake clock, NVS and leases.
"""
from pathlib import Path
import subprocess
import tempfile

from home_cover_cache_host_test import function
from run_reader_baseline import toolchain

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'main/services/log_upload.c'
MODEL = r'''
#include <assert.h>
#include <stdio.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include "network_policy.h"
#include "log_upload.h"
typedef int esp_err_t, nvs_handle_t;
typedef unsigned TickType_t;
typedef struct { network_route_t route; bool cellular_capable; } network_status_t;
typedef struct { bool active; } network_lease_t;
#define ESP_OK 0
#define ESP_ERR_NOT_FOUND -1
#include "memory_peak.h"
#define ESP_ERR_NO_MEM 0x101
#define ESP_LOGW(tag, fmt, stage, err) ((void)(stage))
static bool usb, ota, can_start;
typedef struct { int state; bool network_only; } wifi_transfer_status_t;
static wifi_transfer_status_t wifi_status;
#define WIFI_TRANSFER_STOPPED 0
#define usb_storage_active() usb
#define pico_online_busy() ota
#define wifi_transfer_get_status(out) (*(out)=wifi_status)
#define xTaskCreate(...) can_start
#define pdPASS 1
static esp_err_t lease_error;
bool memory_peak_is_memory_error(esp_err_t err) { return err == ESP_ERR_NO_MEM || err == MEMORY_PEAK_CAPACITY || err == MEMORY_PEAK_FRAGMENT; }
#define pdMS_TO_TICKS(x) (x)
#define portENTER_CRITICAL(x) ((void)0)
#define portEXIT_CRITICAL(x) ((void)0)
#define NVS_READONLY 0
static network_status_t net = {NETWORK_ROUTE_AUTO, true};
static unsigned ticks, wifi_calls, cell_calls, releases;
static bool wifi_ready, consent, abort_wait;
static TickType_t xTaskGetTickCount(void) { return ticks; }
static int64_t esp_timer_get_time(void) { return ticks * 1000LL; }
static void network_service_get_status(network_status_t *out) { *out = net; }
static void network_service_release(network_lease_t *l) { assert(l->active); l->active = false; releases++; }
static void vTaskDelay(unsigned ms);
'''
STUBS = r'''
static receipt_t saved = {.created=1800000000, .code="K7M2-9X4P"};
static time_t clock_now;
#define time(x) clock_now
static int nvs_open(const char *ns,int mode,int *h) { assert(!strcmp(ns,"mogo_diag") && !mode); *h=1; return 0; }
static int nvs_get_blob(int h,const char *key,void *data,size_t *n) {
    assert(h && !strcmp(key,"last") && *n==sizeof(saved)); memcpy(data,&saved,*n); return 0;
}
static void nvs_close(int h) { assert(h); }
static int network_service_acquire(network_use_t use, network_lease_t *l) {
    assert(!l->active);
    if (use == NETWORK_USE_LOG_WIFI) ++wifi_calls;
    else { assert(use == NETWORK_USE_LOG_CELLULAR && consent && cellular); ++cell_calls; }
    if (lease_error) return lease_error;
    l->active=true; return ESP_OK;
}
static bool network_service_wait_ready_cancelable(network_lease_t *l,unsigned ms,bool (*cancel)(void)) {
    assert(l->active && !cancel()); return ms==40000 || wifi_ready;
}
static void vTaskDelay(unsigned ms) {
    ticks+=ms;
    if (ms==50 && consent) log_upload_allow_cellular();
    if (ms==50 && abort_wait) assert(!log_upload_quiesce(0));
}
'''
CASES = r'''
int main(void) {
    char code[10];
    clock_now=saved.created+30*86400-1;
    assert(log_upload_last(code) && !strcmp(code,"K7M2-9X4P"));
    clock_now++; assert(!log_upload_last(code) && !*code);
    clock_now=saved.created-301; assert(!log_upload_last(code));
    clock_now=saved.created; saved.code[0]='0'; assert(!log_upload_last(code));
    active=true; log_upload_allow_cellular(); assert(!cellular);
    network_lease_t l={0};
    assert(connect_network(&l)==LOG_UPLOAD_CANCELLED && ticks==90000 && !cell_calls && releases==1);
    wifi_ready=true;
    assert(connect_network(&l)==LOG_UPLOAD_SENDING && !cell_calls && wifi_calls==2);
    network_service_release(&l);
    net.route=NETWORK_ROUTE_CELLULAR; abort_wait=true;
    assert(connect_network(&l)==LOG_UPLOAD_CANCELLED && !cell_calls && wifi_calls==2);
    stop=false; abort_wait=false; consent=true;
    assert(connect_network(&l)==LOG_UPLOAD_SENDING && cell_calls==1 && wifi_calls==2);
    network_service_release(&l);
    net.route=NETWORK_ROUTE_WIFI; wifi_ready=false; cellular=false;
    assert(connect_network(&l)==LOG_UPLOAD_NETWORK && !l.active && cell_calls==1);
    unsigned before=ticks;
    assert(!log_upload_quiesce(17) && stop && ticks-before==17);
    active=false; assert(log_upload_quiesce(17));
    usb=true; assert(log_upload_start()==LOG_UPLOAD_USB && !active);
    usb=false; ota=true; assert(log_upload_start()==LOG_UPLOAD_OTA && !active);
    ota=false; wifi_status.state=1; assert(log_upload_start()==LOG_UPLOAD_TRANSFER && !active);
    wifi_status.network_only=true;
    assert(log_upload_start()==LOG_UPLOAD_NO_MEMORY && !active);
    can_start=true; assert(log_upload_start()==LOG_UPLOAD_PREPARING && active);
    assert(log_upload_start()==LOG_UPLOAD_BUSY && log_upload_view().state==LOG_UPLOAD_PREPARING);
    net.route=NETWORK_ROUTE_AUTO; lease_error=MEMORY_PEAK_CONFLICT;
    assert(connect_network(&l)==LOG_UPLOAD_BLUETOOTH && !l.active && cell_calls==1);
    lease_error=MEMORY_PEAK_FRAGMENT;
    assert(connect_network(&l)==LOG_UPLOAD_NO_MEMORY && !l.active && cell_calls==1);
    net.route=NETWORK_ROUTE_CELLULAR; lease_error=ESP_ERR_NOT_FOUND;
    assert(connect_network(&l)==LOG_UPLOAD_NETWORK && !l.active && cell_calls==2);
    puts("PASS: upload admission causes, consent, bearer selection, cancellation and receipt expiry");
}
'''


def main():
    src = SOURCE.read_text()
    unit = MODEL + src[src.index('#define NVS_NS'):src.index('static portMUX_TYPE')] + 'static log_upload_view_t view;\n' + STUBS
    for name in ('cancelled', 'log_upload_busy', 'log_upload_view', 'phase', 'log_upload_allow_cellular',
                 'log_upload_quiesce', 'valid_code', 'log_upload_last', 'admission_error', 'connect_network', 'log_upload_start'):
        unit += function(name, SOURCE) + '\n'
    with tempfile.TemporaryDirectory(prefix='log-upload-') as folder:
        work = Path(folder)
        env, compiler = toolchain(work)
        source, binary = work / 'test.c', work / 'test'
        (work / 'esp_err.h').write_text('#pragma once\ntypedef int esp_err_t;\n')
        source.write_text(unit + CASES)
        subprocess.run(compiler + ['-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                                   '-Imain/services', '-Icomponents/memory_peak/include', '-I'+folder, str(source), '-o', str(binary)], cwd=ROOT, env=env, check=True)
        subprocess.run([str(binary)], env=env, check=True)


if __name__ == '__main__':
    main()
