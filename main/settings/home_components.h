/*
 * 中文：首页上下区域的独立组件偏好，不改变旧设置备份布局。
 * English: Independent Home-region preferences without changing legacy settings backups.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    APP_HOME_WIDGET_READING,
    APP_HOME_WIDGET_WEATHER,
    APP_HOME_WIDGET_EMPTY,
    APP_HOME_WIDGET_JOURNAL,
    APP_HOME_WIDGET_MINI_LIBRARY
} app_home_widget_t;
enum { APP_HOME_SLOT_TOP, APP_HOME_SLOT_BOTTOM, APP_HOME_SLOT_COUNT };

/// 首次无新偏好时使用默认槽位；天气组件已退役，旧槽位值显示为留白。/ Initialize default slots; the retired weather widget renders as empty.
void app_home_components_init(bool legacy_weather_enabled);
/// 无效槽位返回留白。/ Invalid slots return Empty.
app_home_widget_t app_home_component_at(unsigned slot);
/// 实际组件唯一，重复选择自动对调；失败不改变两槽。/ Real widgets are unique and swap on selection; failures preserve both slots.
bool app_home_component_set(unsigned slot, app_home_widget_t widget);
/// 判断任一槽位是否使用组件。/ Check whether either slot uses a widget.
bool app_home_has_widget(app_home_widget_t widget);
/// 带版本的完整两槽值，用于同事务设置备份恢复。/ Versioned two-slot value for same-transaction settings backup/restore.
uint8_t app_home_components_value(void);
bool app_home_components_value_valid(uint8_t value);
/// 设置恢复提交成功后更新内存，不另写NVS；忽略非法值。/ Apply after settings restore commits, without another NVS write; ignore invalid values.
void app_home_components_apply(uint8_t value);
/// 默认显示题头打卡，不占上下组件槽。/ The streak is visible by default and uses neither Home slot.
bool app_home_streak_visible(void);
/// 仅提交成功时改变显隐，不更改手账记录。/ Change visibility only after commit; never touch journal data.
bool app_home_set_streak_visible(bool visible);
/// 迷你书库模式和两槽布局同事务保存，并随既有版本化尾块备份。/ Persist the library mode with both slots and back it up in the versioned tail.
bool app_home_library_recent(void);
bool app_home_library_set_recent(bool recent);

/// 整体提交引导布局。/ Commit both wizard slots together.
bool app_home_components_save_pair(app_home_widget_t top, app_home_widget_t bottom);
/// 首页阅读统计卡片样式（0热力图/1柱状图/2趋势图），独立存入 NVS read_pico/stats_style。
/// Home reading-stats widget style (0 heatmap / 1 bar / 2 curve), persisted in NVS read_pico/stats_style.
uint8_t app_home_stats_style(void);
bool app_home_set_stats_style(uint8_t style);
void app_home_stats_style_apply(uint8_t style);

/// 首页最近阅读卡片样式（0简洁/1画廊/2叠层），独立存入 NVS read_pico/reading_style；旧书刊编码0沿用为简洁。
/// Home recent-reading widget style (0 simple / 1 gallery / 2 layered), persisted in NVS read_pico/reading_style; legacy value 0 now renders simple.
typedef enum {
    APP_HOME_READING_STYLE_SIMPLE = 0,    ///< 简洁样式 / Minimal reading card
    APP_HOME_READING_STYLE_GALLERY = 1,   ///< 画廊样式 / Cover-first gallery
    APP_HOME_READING_STYLE_LAYERED = 2,   ///< 叠层样式 / Overlapping ink band
    APP_HOME_READING_STYLE_COUNT = 3,
} app_home_reading_style_t;

uint8_t app_home_reading_style(void);
bool app_home_set_reading_style(uint8_t style);
void app_home_reading_style_apply(uint8_t style);
