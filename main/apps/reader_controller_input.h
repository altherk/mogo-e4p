/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：阅读控制器的按键与遥控准入契约；不持有页面或设置状态。
 * English: Reader controller admission for keys and remotes, without owning any page or settings state.
 */
#pragma once
#include "settings/settings.h"

typedef enum {
    READER_KEY_IGNORED, ///< 当前阅读状态不接收此手势 / Reader state does not accept this gesture
    READER_KEY_PHYSICAL_TAP, ///< 交给原三键短按（含弹层优先级） / Use the existing three-key tap and its modal priority
    READER_KEY_BYPASS, ///< 触摸恢复或截屏优先于阅读弹层 / Touch recovery or screenshot precedes reader modal state
    READER_KEY_BOUND_ACTION, ///< 验证后可执行已配置的阅读动作 / Run a verified reader binding
} reader_key_route_t;

/// 阅读内按键路由；blocked 表示清理、扫描或横屏提示，up_hidden 表示上键受到可见画面限制。
/// Route keys in the reader; blocked covers cleanup, scan or landscape notice, and up_hidden restricts Up by visible screen state.
reader_key_route_t reader_controller_key_route(unsigned key,app_key_gesture_t gesture,
    app_reader_key_action_t action,bool blocked,bool up_hidden);
/// 蓝牙只允许已定义的阅读动作；书架翻页与开书取消由页面决定。/ BLE admits only defined reader actions; the page owns shelf turns and open cancellation.
bool reader_controller_remote_allowed(app_reader_key_action_t action,bool blocked);
