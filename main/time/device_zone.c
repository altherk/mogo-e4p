// 离线换算，不改进程 TZ、系统时钟或 RTC。/ Offline conversion; never mutate process TZ, system clock or RTC.
#include "device_zone.h"
#include <stdatomic.h>

typedef struct { uint16_t first, count; } zone_span_t;
#include "zone_data.inc"
_Static_assert(sizeof(spans) / sizeof(*spans) == ZONE_CITIES, "zone data mismatch");
static atomic_uint selected = ZONE_BEIJING;

bool device_zone_valid(uint8_t id) {
    return id < ZONE_CITIES || (id >= ZONE_FIXED && id <= ZONE_FIXED + (ZONE_MAX - ZONE_MIN) / 15);
}

uint8_t device_zone_current(void) { return atomic_load(&selected); }
void device_zone_apply(uint8_t id) { atomic_store(&selected, device_zone_valid(id) ? id : ZONE_BEIJING); }

int device_zone_minutes(uint8_t id, int64_t utc) {
    if (!device_zone_valid(id)) id = ZONE_BEIJING;
    if (id >= ZONE_FIXED) return ZONE_MIN + (id - ZONE_FIXED) * 15;
    // 高位为 UTC 刻钟，低七位为从 UTC-12 起的刻钟数。/ Upper bits: UTC quarter-hours; low seven: quarters above UTC-12.
    zone_span_t span = spans[id];
    unsigned lo = span.first, hi = lo + span.count;
    const int64_t quarter = utc / 900;
    while (lo + 1 < hi) {
        unsigned mid = (lo + hi) / 2;
        if ((transitions[mid] >> 7) <= quarter) lo = mid;
        else hi = mid;
    }
    return ZONE_MIN + (int)(transitions[lo] & 127) * 15;
}

int64_t device_local_seconds(int64_t utc) {
    return utc + 60 * device_zone_minutes(device_zone_current(), utc);
}

bool device_zone_to_utc(uint8_t id, int64_t civil, int64_t *utc) {
    if (!utc || !device_zone_valid(id) || civil < 1703980800 || civil >= 4102531200LL) return false;
    // 两侧偏移逐一反算并回验，不能把夏令时缺口悄悄归一化。/ Round-trip both offsets without silently normalizing DST gaps.
    for (int side = -1; side <= 1; side += 2) {
        int minutes = device_zone_minutes(id, civil + side * 86400);
        int64_t candidate = civil - minutes * 60;
        if (device_zone_minutes(id, candidate) == minutes) {
            *utc = candidate;
            return true;
        }
    }
    return false;
}
