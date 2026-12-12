/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：从阅读页提取硬件采样和意图判定，不负责翻页、旋转事务、设置或推屏。
 * English: Hardware sampling and intent detection extracted from the reader page; no page turns,
 * rotation commits, settings or screen presentation.
 */
#pragma once
#include "reader_orientation.h"
#include "sc7a20h.h"

typedef struct {
    sc7a20h_handle_t sensor; ///< 当前板传感器，可能为空。 / Current board sensor, potentially absent.
    int64_t now_ms, orientation_retry_ms; ///< 当前时刻与旋转失败重试时刻。 / Current time and rotation retry deadline.
    display_orientation_t screen; ///< 当前屏幕方向。 / Current screen orientation.
    bool visible; ///< 页面准许正文或词典态采样。 / The page permits sampling in body or dictionary view.
    bool touched, dictionary_open; ///< 持续触摸或词典冻结旋转。 / Held touch or dictionary freezes rotation.
    bool shake; ///< 用户本次允许晃动翻页。 / Shake-to-turn is currently enabled.
} reader_motion_input_t;

typedef struct {
    bool rotate; ///< 优先执行旋转，而非翻页。 / Rotate instead of turning.
    display_orientation_t orientation; ///< 建议的新方向。 / Requested new orientation.
    int turn; ///< 前一页 -1、下一页 +1，零表示无翻页。 / Previous -1, next +1, zero for no turn.
} reader_motion_action_t;

/// 轮询运动，只更新候选和硬件状态；调用者提交方向和翻页。 / Poll motion and update the candidate and sensor only; the caller commits actions.
reader_motion_action_t reader_motion_poll(reader_motion_input_t in,reader_orientation_t *orientation);
/// 标记触摸边沿，延长晃动静默窗。 / Extend the shake quiet window from a touch edge.
void reader_motion_touch(int64_t now_ms);
/// 清空晃动基线；保留硬件、采样节流和触摸窗口。 / Reset the shake baseline while retaining sensor, cadence and touch state.
void reader_motion_reset_gate(void);
/// 唤醒后重放书内配置，不在锁屏准备阶段写总线。 / Reapply configuration after wake without writing the bus at lock preparation.
void reader_motion_after_sleep(void);
/// 离页静默硬件并重置门槛；保留失败时的真实供电状态。 / Silence hardware and reset on exit, retaining actual power state on failure.
void reader_motion_exit(sc7a20h_handle_t sensor);
/// 轮询音量键按下沿，返回翻页方向或零。 / Poll volume press edges and return turn direction or zero.
int reader_volume_poll(int64_t now_ms,bool enabled,bool reverse);
