// 待机壁纸调度，不处理解锁或关机。/ Standby art scheduling, never unlock or shutdown policy.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "epd_highlevel.h"

/// 新锁屏只准备一次；密码重绘不计次。/ Prepare once per new lock, not on PIN repaints.
bool lock_wallpaper_prepare(uint8_t *fb);
/// 仅在推屏成功后提交进度。/ Advance progress only after a successful scan.
void lock_wallpaper_presented(void);
/// 非定时模式返回零。/ Return zero outside timed rotation.
int64_t lock_wallpaper_interval_us(void);
/// 成功换图代次，PIN 仅在变化时重建背景。/ Generation for rebuilding the PIN backdrop only when art changes.
unsigned lock_wallpaper_revision(void);
/// 在浅睡循环中换图，不延长原关机期限。/ Rotate inside locked sleep without extending shutdown.
void lock_wallpaper_tick(EpdiyHighlevelState *hl, int64_t shutdown_us);
