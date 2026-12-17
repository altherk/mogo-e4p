#pragma once
#include <stdbool.h>
#include <stdint.h>

/// 存储编号：城市从零起，固定时差从 128 起按 15 分钟递增。/ Persistent IDs: cities from zero, fixed quarter-hours from 128.
enum { ZONE_BEIJING = 0, ZONE_CITIES = 32, ZONE_FIXED = 128, ZONE_MIN = -720, ZONE_MAX = 840 };

/// 校验持久化编号。/ Validate a persisted zone ID.
bool device_zone_valid(uint8_t id);
/// 读取当前时区。/ Read the selected zone.
uint8_t device_zone_current(void);
/// 仅供设置加载或提交后发布；非法值回到北京。/ Publish only on load or commit; invalid values fall back to Beijing.
void device_zone_apply(uint8_t id);
/// 指定 UTC 秒对应的有符号分钟偏移（2024–2099）。/ Signed offset in minutes at a given UTC instant.
int device_zone_minutes(uint8_t id, int64_t utc);
/// 本地民用秒仅供拆分日期时间，不作绝对时间戳。/ Civil seconds for display and date arithmetic only, never an instant.
int64_t device_local_seconds(int64_t utc);
/// 手动校时：跳过的时间拒绝，重复时间选第一次。/ Reject gaps and choose the earlier occurrence of repeated wall times.
bool device_zone_to_utc(uint8_t id, int64_t civil, int64_t *utc);
