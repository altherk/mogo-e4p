/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：在 TF 卡和电脑之间独占切换 USB 磁盘访问。
 * English: Switch exclusive SD access between firmware and USB host.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t usb_storage_start(void);
esp_err_t usb_storage_stop(void);
bool usb_storage_active(void);

/// 供界面轮询的稳定枚举状态；传入单调毫秒时钟，不影响 USB 或 TF 卡所有权。
/// / Debounced enumeration for UI polling; pass monotonic milliseconds. USB and SD ownership are unchanged.
bool usb_storage_poll_connected(int64_t now_ms);

/// 开机回收串口/JTAG 所需的共享内部 PHY。
/// / Reclaim the shared internal PHY for Serial/JTAG at boot.
void usb_storage_phy_init(void);
