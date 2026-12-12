/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页提取硬件采样和意图判定，不负责翻页、旋转事务、设置或推屏。
 * English: Hardware sampling and intent detection extracted from the reader page; no page turns,
 * rotation commits, settings or screen presentation.
 */
#include "reader_motion.h"
#include "board_init.h"
#include "board_hardware.h"
#include "book_policy.h"

static struct {
    book_shake_gate_t gate;
    int64_t touch_ms, poll_ms, cfg_fail_ms, sleep_retry_ms;
    bool sensor_on, cfg_pending;
} s_motion={.cfg_pending=true};

void reader_motion_touch(int64_t now_ms) { s_motion.touch_ms=now_ms; }
void reader_motion_reset_gate(void) { s_motion.gate=(book_shake_gate_t){0}; }
void reader_motion_after_sleep(void) { s_motion.cfg_pending=true; }

void reader_motion_exit(sc7a20h_handle_t sensor) {
    if (s_motion.sensor_on && sensor) board_sensor_sleep(sensor);
    s_motion.sensor_on=sensor && sc7a20h_powered(sensor);
    reader_motion_after_sleep();
    reader_motion_reset_gate();
    reader_motion_touch(0);
}

// 屏轴映射：基准为倒置竖屏，整机 X（board_accel_to_device 已转换）为屏幕短边横轴，
// Y 为长边、Z 出屏。sx 符号已按真机校准（2026-10-31）：整机 x 与屏幕右向相反，取负号，
// 右晃为下一页；若换装或面板方向变更需重新校准。
// Screen-axis mapping: the baseline is inverted portrait; device X (already converted by
// board_accel_to_device) is the screen's short-edge horizontal axis, Y the long edge and Z out
// of the screen. The sx sign is device-calibrated (2026-10-31): device x opposes the screen's
// rightward direction, so it is negated to make a right shake turn forward. Recalibrate if the
// board mounting changes. Reading rotation then remaps both screen axes.
static void reader_shake_screen_axes(display_orientation_t screen, const sc7a20h_sample_t* sample, int* sx, int* sy, int* sz) {
    *sx = -sample->x_mg;
    *sy = sample->y_mg;
    *sz = sample->z_mg;
    const int x = *sx, y = *sy;
    switch (screen) {
        case DISPLAY_ORIENTATION_RIGHT: *sx = y; *sy = -x; break;
        case DISPLAY_ORIENTATION_INVERTED: *sx = -x; *sy = -y; break;
        case DISPLAY_ORIENTATION_LEFT: *sx = -y; *sy = x; break;
        default: break;
    }
}
// 横晃门槛和旋转候选共用一次硬件采样；不从采样模块执行页面动作。
// Shake and rotation share one hardware sample; this module does not execute page actions.
// 轮询周期必须不小于传感器出数周期（25Hz 即 40ms）：30ms 会把同一样本读两次，重复样本的
// jerk=0 会被策略当作静止而打开重力跟踪，基准在甩动中途被拖走，门槛从此无法重臂。
// The poll period must not go below the sensor's output period (40ms at 25Hz): polling faster
// feeds the gate the same sample twice, whose zero jerk reads as rest and opens gravity
// tracking mid-swing, dragging the baseline away until nothing re-arms.
#define READER_SHAKE_POLL_MS 50
#define READER_SHAKE_TOUCH_QUIET_MS 600
#define READER_SHAKE_CFG_BACKOFF_MS 2000
static const sc7a20h_sensor_config_t READER_SHAKE_SENSOR_CONFIG = {
    .odr = SC7A20H_ODR_25, .fs = SC7A20H_FS_2G, .mode = SC7A20H_MODE_HR,
    .osr = SC7A20H_OSR_OFF, .dlpf = SC7A20H_DLPF_OFF, .hpf = SC7A20H_HPF_OFF,
    .axis_mask = SC7A20H_AXIS_XYZ,
};
reader_motion_action_t reader_motion_poll(reader_motion_input_t in,reader_orientation_t *orientation) {
    if (in.touched) reader_motion_touch(in.now_ms);
    const bool active=(in.shake || orientation->automatic) && in.visible && in.sensor;
    if (!active) {
        reader_orientation_cancel(orientation);
        if (s_motion.sensor_on && in.sensor && in.now_ms >= s_motion.sleep_retry_ms) {
            board_sensor_sleep(in.sensor);
            s_motion.sensor_on = sc7a20h_powered(in.sensor);
            s_motion.sleep_retry_ms = s_motion.sensor_on ? in.now_ms + READER_SHAKE_CFG_BACKOFF_MS : 0;
            s_motion.cfg_pending = true;
        }
        return (reader_motion_action_t){0};
    }
    s_motion.sleep_retry_ms = 0;
    if (in.now_ms - s_motion.poll_ms < READER_SHAKE_POLL_MS) return (reader_motion_action_t){0};
    s_motion.poll_ms = in.now_ms;
    if (!sc7a20h_powered(in.sensor) || s_motion.cfg_pending) {
        if (in.now_ms - s_motion.cfg_fail_ms < READER_SHAKE_CFG_BACKOFF_MS) return (reader_motion_action_t){0};
        // apply_config 本身会置起供电；失败退避 2s 再试，不给坏总线刷 I2C。
        // apply_config powers the sensor up itself; back off 2s on failure instead of
        // hammering a broken bus.
        if (sc7a20h_apply_config(in.sensor, &READER_SHAKE_SENSOR_CONFIG) != ESP_OK) {
            s_motion.cfg_fail_ms = in.now_ms;
            return (reader_motion_action_t){0};
        }
        s_motion.cfg_pending = false;
        s_motion.sensor_on = true;
    }
    sc7a20h_sample_t sample;
    if (board_accel_read(in.sensor, &sample) != ESP_OK) {
        reader_orientation_cancel(orientation);
        return (reader_motion_action_t){0};
    }
    const bool quiet=in.now_ms-s_motion.touch_ms<READER_SHAKE_TOUCH_QUIET_MS;
    display_orientation_t next;
    if (orientation->automatic && in.now_ms>=in.orientation_retry_ms &&
        reader_orientation_feed(orientation,sample.x_mg,sample.y_mg,sample.z_mg,
                                quiet || in.dictionary_open,in.now_ms,&next)) {
        reader_motion_reset_gate();
        return (reader_motion_action_t){.rotate=true,.orientation=next};
    }
    // 候选换向期间不把转动解释为晃动翻页。 / Never interpret an in-progress orientation change as a shake turn.
    if (!in.shake || orientation->candidate) {
        reader_motion_reset_gate();
        return (reader_motion_action_t){0};
    }
    int sx,sy,sz;
    reader_shake_screen_axes(in.screen,&sample,&sx,&sy,&sz);
    return (reader_motion_action_t){.turn=book_shake_feed(&s_motion.gate,sx,sy,sz,quiet,in.now_ms)};
}

// 音量键翻页只取按下沿，一次按下翻一页；关闭触摸时阅读弹层仍响应，书架不响应。
// Volume-key turns: the side keys read low when pressed; only the press edge counts, one turn per
// press; locked reader panels retain turns while the shelf stays inert.
#define READER_VOLUME_POLL_MS 30
int reader_volume_poll(int64_t now_ms,bool enabled,bool reverse) {
    static int64_t poll_ms;
    static uint8_t last_keys = 0xff;
    if (!enabled) {
        last_keys = 0xff;
        return 0;
    }
    if (now_ms - poll_ms < READER_VOLUME_POLL_MS) return 0;
    poll_ms = now_ms;
    uint8_t keys = 0;
    if (board_read_volume_keys(&keys) != ESP_OK) {
        last_keys = 0xff;
        return 0;
    }
    uint8_t edges = (uint8_t)(keys & ~last_keys);
    last_keys = keys;
    if (!edges) return 0;
    const int dir = (edges & BOARD_VOLUME_UP) ? -1 : 1;
    return reverse ? -dir : dir;
}
