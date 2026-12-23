/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：卸载本机 FAT 后用 TinyUSB MSC 向电脑共享 TF 卡，退出时重新挂载。
 * English: Unmount local FAT before sharing SD by TinyUSB MSC, then remount on exit.
 * 冻结：固件和电脑绝不同时挂载 TF 卡；主机弹出时也不自动挂载到第二路径；不自动格式化。
 * Frozen: Firmware and host never mount SD together, including host eject; never auto-format.
 */
#include "storage_jobs.h"
#include "lock_style_images.h"
#include "book_lock_collage.h"
#include "usb_storage.h"
#include "reading_journal.h"
#include <stdlib.h>
#include "driver/sdmmc_host.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_private/esp_cache_private.h"
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#include "esp_private/usb_phy.h"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "board_sd.h"
#include "sdmmc_cmd.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_msc.h"
#include "ttf_font.h"

#if defined(CONFIG_IDF_TARGET_ESP32S31)
#define USB_SD_CLK GPIO_NUM_24
#define USB_SD_CMD GPIO_NUM_25
#define USB_SD_D0 GPIO_NUM_20
#define USB_SD_D1 GPIO_NUM_21
#define USB_SD_D2 GPIO_NUM_22
#define USB_SD_D3 GPIO_NUM_23
#define USB_SD_WIDTH 4
#define USB_ANA_SW_GPIO GPIO_NUM_36
#else
#define USB_SD_CLK GPIO_NUM_38
#define USB_SD_CMD GPIO_NUM_42
#define USB_SD_D0 GPIO_NUM_44
#define USB_SD_D1 GPIO_NUM_NC
#define USB_SD_D2 GPIO_NUM_NC
#define USB_SD_D3 GPIO_NUM_NC
#define USB_SD_WIDTH 1
#endif

#define USB_HOST_STATUS_SETTLE_MS 1000

static const char *TAG = "usb_storage";
static sdmmc_card_t *s_card;
static tinyusb_msc_storage_handle_t s_storage;
#if defined(CONFIG_IDF_TARGET_ESP32S3)
static usb_phy_handle_t s_serial_phy;
#endif
static bool s_host_ready, s_usb_ready, s_msc_ready;
static bool s_active;
static bool s_cleanup_pending;
static bool s_host_connected, s_host_status_pending;
static int64_t s_host_status_since_ms;
// S31 的 SDMMC 拒绝 PSRAM 直接 DMA，TinyUSB MSC 的读写缓冲可能落在外部 BSS/PSRAM。
// 必须与 board_sd.c 一样提供常驻 4 KiB 内部 RAM 中转，否则大文件传输途中 READ/WRITE(10)
// 会失败，Windows 表现为速度归零并弹出磁盘。
// S31 SDMMC refuses direct PSRAM DMA while TinyUSB MSC buffers may live in external BSS/PSRAM.
// Stage through a resident 4 KiB internal-RAM relay just like board_sd.c, or READ/WRITE(10)
// fails mid-transfer and the host drops the disk.
static void *s_usb_dma_relay;
static bool usb_dma_relay_check(int slot, const void *buffer, size_t size) {
    return esp_ptr_internal(buffer) && sdmmc_host_check_buffer_alignment(slot, buffer, size);
}
static esp_err_t usb_dma_relay_ensure(void) {
    if (s_usb_dma_relay) return ESP_OK;
    size_t alignment = 0;
    if (esp_cache_get_alignment(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL, &alignment) != ESP_OK || alignment < 4)
        alignment = 4;
    s_usb_dma_relay = heap_caps_aligned_alloc(alignment, 4096, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    return s_usb_dma_relay ? ESP_OK : ESP_ERR_NO_MEM;
}

// MSC 用完内部 PHY 后，把它交还给串口/JTAG，电脑才能再次自动刷写。
// Return the shared internal PHY to Serial/JTAG after MSC so flashing can reconnect.
#if defined(CONFIG_IDF_TARGET_ESP32S3)
static void restore_serial_phy(void) {
    if (s_serial_phy) return;
    const usb_phy_config_t config = {
        .controller = USB_PHY_CTRL_SERIAL_JTAG,
        .target = USB_PHY_TARGET_INT,
    };
    esp_err_t err = usb_new_phy(&config, &s_serial_phy);
    if (err != ESP_OK) ESP_LOGE(TAG, "USB Serial/JTAG restore failed: %s", esp_err_to_name(err));
}

static void release_serial_phy(void) {
    if (!s_serial_phy) return;
    esp_err_t err = usb_del_phy(s_serial_phy);
    if (err != ESP_OK) ESP_LOGW(TAG, "USB Serial/JTAG release failed: %s", esp_err_to_name(err));
    s_serial_phy = NULL;
}
#else
static void restore_serial_phy(void) {}
static void release_serial_phy(void) {}
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S31)
static void ana_sw(bool local_sd) {
    static bool ready;
    if (!ready) {
        gpio_reset_pin(USB_ANA_SW_GPIO);
        gpio_set_direction(USB_ANA_SW_GPIO, GPIO_MODE_OUTPUT);
        ready = true;
    }
    gpio_set_level(USB_ANA_SW_GPIO, local_sd ? 1 : 0);
}
#else
static void ana_sw(bool local_sd) { (void)local_sd; }
#endif

bool usb_storage_active(void) { return s_active; }

bool usb_storage_poll_connected(int64_t now_ms) {
    if (!s_active || s_cleanup_pending) return false;
    // 总线复位会暂时清除枚举状态；不要用瞬时状态驱动墨水屏重绘。
    // Bus resets can briefly clear enumeration; don't redraw e-paper on transient states.
    bool mounted = tud_mounted();
    if (mounted == s_host_connected) {
        s_host_status_pending = false;
    } else if (!s_host_status_pending) {
        s_host_status_pending = true;
        s_host_status_since_ms = now_ms;
    } else if (now_ms - s_host_status_since_ms >= USB_HOST_STATUS_SETTLE_MS) {
        s_host_connected = mounted;
        s_host_status_pending = false;
    }
    return s_host_connected;
}

void usb_storage_phy_init(void) {
    restore_serial_phy();
}

static void release_card(void) {
    if (s_card) { free(s_card); s_card = NULL; }
    if (s_host_ready) { sdmmc_host_deinit(); s_host_ready = false; }
}

static void restore_local(void) {
    release_card();
    ana_sw(true);
    esp_err_t err = board_sd_remount();
    if (err != ESP_OK && err != ESP_ERR_NOT_FINISHED) ESP_LOGW(TAG, "SD remount: %s", esp_err_to_name(err));
}

esp_err_t usb_storage_start(void) {
    lock_images_close();
    book_lock_collage_invalidate();
    if (!storage_jobs_quiesce(2000)) return ESP_ERR_NOT_FINISHED;
    if (s_cleanup_pending) return ESP_ERR_INVALID_STATE;
    if (s_active) return ESP_OK;
    board_sd_info_t info = {0};
    if (board_sd_get_info(&info) != ESP_OK || !info.mounted) return ESP_ERR_INVALID_STATE;
    // 字体文件在 SD 上，先关闭句柄再卸载。/ Close the SD-backed font before unmounting.
    if (!ttf_font_is_builtin()) ttf_font_open_builtin();
    if (!app_reading_journal_flush()) return ESP_FAIL;
    esp_err_t err = board_sd_sync();
    if (err != ESP_OK) return err;
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    // USB export uses the same bus as the card; S31 runs 4-bit at 20 MHz.
    host.max_freq_khz = SDMMC_FREQ_DEFAULT;
    err = usb_dma_relay_ensure();
    if (err != ESP_OK) return err;
    host.dma_aligned_buffer = s_usb_dma_relay;
    host.check_buffer_alignment = usb_dma_relay_check;
    host.unaligned_multi_block_rw_max_chunk_size = 4096 / 512;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = USB_SD_WIDTH;
    slot.clk = USB_SD_CLK; slot.cmd = USB_SD_CMD; slot.d0 = USB_SD_D0;
    slot.d1 = USB_SD_D1; slot.d2 = USB_SD_D2; slot.d3 = USB_SD_D3;
    slot.cd = slot.wp = GPIO_NUM_NC;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    // 交出 TF 前丢弃已提交的本机快照；重新挂载后必须从卡读取。
    // Discard the committed local snapshot before export; reload it from the card after remount.
    app_reading_journal_on_media_lost();
    ana_sw(false);
    err = sdmmc_host_init();
    if (err != ESP_OK) goto fail;
    s_host_ready = true;
    err = sdmmc_host_init_slot(host.slot, &slot);
    if (err != ESP_OK) goto fail;
    s_card = calloc(1, sizeof(*s_card));
    if (!s_card) { err = ESP_ERR_NO_MEM; goto fail; }
    err = sdmmc_card_init(&host, s_card);
    if (err != ESP_OK) goto fail;
    // 电脑弹出磁盘时不可让 MSC 驱动自动挂载 /data；本机只通过 board_support_sd 恢复 /sdcard。
    // Never auto-mount /data on host eject; only board_support_sd may restore /sdcard.
    tinyusb_msc_driver_config_t msc = {.user_flags.auto_mount_off = 1};
    err = tinyusb_msc_install_driver(&msc);
    if (err != ESP_OK) goto fail;
    s_msc_ready = true;
    tinyusb_msc_storage_config_t storage = {
        .medium.card = s_card,
        .mount_point = TINYUSB_MSC_STORAGE_MOUNT_USB,
        .fat_fs = { .do_not_format = true, .config.max_files = 4 },
    };
    err = tinyusb_msc_new_storage_sdmmc(&storage, &s_storage);
    if (err != ESP_OK) goto fail;
    tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG();
    release_serial_phy();
    err = tinyusb_driver_install(&usb);
    if (err != ESP_OK) goto fail;
    s_usb_ready = true;
    s_host_connected = false;
    s_host_status_pending = false;
    s_active = true;
    ESP_LOGI(TAG, "TF card exposed as USB MSC");
    return ESP_OK;
fail:
    ESP_LOGE(TAG, "USB start failed: %s", esp_err_to_name(err));
    // 启动失败也走同一个收尾路径，失败的存储句柄必须保留供重试。
    // Failed starts use the same teardown; retain any storage handle that still needs cleanup.
    s_active = true;
    (void)usb_storage_stop();
    return err;
}

esp_err_t usb_storage_stop(void) {
    if (!s_active && !s_storage && !s_usb_ready && !s_msc_ready && !s_host_ready) {
        restore_serial_phy();
        return ESP_OK;
    }
    s_cleanup_pending = true;
    // 先断开电脑并等待同步写回调结束，再释放 USB 存储对象。
    // Disconnect and let the synchronous write callback finish before freeing USB storage.
    if (s_usb_ready) {
        tud_disconnect();
        vTaskDelay(pdMS_TO_TICKS(150));
    }
    esp_err_t err = ESP_OK;
    for (int attempt = 0; s_storage && attempt < 20; ++attempt) {
        err = tinyusb_msc_delete_storage(s_storage);
        if (err == ESP_OK) { s_storage = NULL; break; }
        if (err != ESP_ERR_INVALID_STATE) goto cleanup;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (s_storage) goto cleanup;
    if (s_usb_ready) {
        err = tinyusb_driver_uninstall();
        if (err != ESP_OK) goto cleanup;
        s_usb_ready = false;
    }
    if (s_msc_ready) {
        err = tinyusb_msc_uninstall_driver();
        if (err != ESP_OK) goto cleanup;
        s_msc_ready = false;
    }

cleanup:
    // 所有退出路径都尝试归还串口；只有 USB/MSC 完全退出后才释放卡和恢复本机挂载。
    // Reclaim the console on every exit; free the card and remount only after USB/MSC fully stop.
    restore_serial_phy();
    if (s_storage || s_usb_ready || s_msc_ready) {
        // 暂停主循环的卡访问与自动休眠，保留句柄供“结束 USB 读卡”再次收尾。
        // Keep card access and idle sleep paused until End USB retries the retained handles.
        s_active = true;
        return err == ESP_OK ? ESP_ERR_INVALID_STATE : err;
    }
    s_active = false;
    s_cleanup_pending = false;
    restore_local();
    return ESP_OK;
}
