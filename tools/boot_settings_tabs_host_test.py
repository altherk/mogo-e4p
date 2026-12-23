#!/usr/bin/env python3
"""复用开机标记测试，验证系统分页的维护入口。/ Check boot marks and maintenance on the System tab."""
import ast
from pathlib import Path
import re
import subprocess
import tempfile

from home_cover_cache_host_test import function

ROOT = Path(__file__).resolve().parents[1]
BOARD = ROOT / 'components/board_support'
SETTINGS = ROOT / 'main/apps/app_device_settings.c'


def boot_unit():
    # 只读原夹具的完整 RTC 测试，不执行已退役的滚动列表提取逻辑。
    # Read the original RTC test intact without running its retired scrolling-list extractor.
    path = Path(__file__).with_name('boot_panel_actions_host_test.py')
    unit, = [ast.literal_eval(node.value) for node in ast.parse(path.read_text()).body
             if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == 'BOOT' for t in node.targets)]
    return unit


def system_unit():
    render = re.sub(r'\s+', '', function('render', SETTINGS))
    root = render[render.index('paint_main_tab(fb);'):]
    assert root.index('ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,160},UI_GRAY_WHITE,fb);') < root.index('if(s_notice[0])')
    tab = re.sub(r'\s+', '', function('paint_main_tab', SETTINGS))
    # 貉在 Where：系统升级入口已去除，系统页保留语言/引导/恢复/词典四项。
    # Where removed the system-update entry; system tab keeps language, setup, restore and dictionary rows.
    assert 'g1_labels[]={"系统语言","开机引导","保存与恢复","词典"};' in tab
    assert re.search(r'settings_ios_group\(fb,\d+,"通用与维护",SETTINGS_SYS_CARD1_Y,SETTINGS_SYS_ROW_H,'
                     r'g1_icons,g1_labels,g1_values,NULL,SETTINGS_SYS_GROUP1_ROWS\);', tab)
    source = SETTINGS.read_text()
    geometry = '\n'.join(re.findall(r'^\s*SETTINGS_SYS_(?:CARD1_Y|ROW_H)\s*=\s*\d+,', source, re.M))
    rows = re.search(r'^#define SETTINGS_SYS_GROUP1_ROWS \d+$', source, re.M).group()
    gesture = function('on_gesture', SETTINGS)
    group = gesture[gesture.index('if (y >= SETTINGS_SYS_CARD1_Y'):gesture.index('if (y >= SETTINGS_SYS_CARD2_Y')]
    return r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
enum { SETTINGS_MAIN, SETTINGS_CONFIG, SETTINGS_UPGRADE, SETTINGS_DICTIONARY };
enum { APP_SETUP_LANGUAGE_ONLY = 1, APP_SETUP_REPLAY };
enum { APP_REDRAW_NONE, APP_REDRAW_PAGE };
enum {
''' + geometry + '\n};\n' + rows + r'''
static int s_page, upgrade_opens, s_dict_page;
static bool s_config_confirm, s_config_save_confirm;
static char s_notice[96];
static struct { int request_app; } state, *ctx = &state;
static int app_setup_start(int mode) { return mode; }
static void recovery_check(void) { s_notice[0] = 0; }
static int tap(int y) {
''' + group + r'''
    return APP_REDRAW_NONE;
}
int main(void) {
    assert(SETTINGS_SYS_GROUP1_ROWS == 4);
    const int top = SETTINGS_SYS_CARD1_Y, h = SETTINGS_SYS_ROW_H;
    assert(tap(top - 1) == APP_REDRAW_NONE);
    assert(tap(top) == APP_REDRAW_PAGE && state.request_app == APP_SETUP_LANGUAGE_ONLY);
    assert(tap(top + h) == APP_REDRAW_PAGE && state.request_app == APP_SETUP_REPLAY);
    assert(s_page == SETTINGS_MAIN && !upgrade_opens);
    s_config_confirm = true;
    s_config_save_confirm = true;
    s_notice[0] = 'x';
    assert(tap(top + 2*h) == APP_REDRAW_PAGE && s_page == SETTINGS_CONFIG);
    assert(!s_config_confirm && !s_config_save_confirm && !s_notice[0] && !upgrade_opens);
    s_page = SETTINGS_MAIN;
    // 系统升级入口已去除：第 4 行打开词典设置，组外区域不再触发升级页。
    // Update entry removed: row 4 opens dictionary settings; outside the group nothing opens upgrade.
    assert(tap(top + 3*h) == APP_REDRAW_PAGE && s_page == SETTINGS_DICTIONARY && s_dict_page == 0 && !upgrade_opens);
    assert(tap(top + 3*h - 1) == APP_REDRAW_PAGE && s_page == SETTINGS_CONFIG);
    s_page = SETTINGS_MAIN;
    assert(tap(top + 4*h) == APP_REDRAW_NONE && !upgrade_opens);
    puts("PASS: System tab setup, restore, dictionary and group boundaries (no update entry)");
}
'''


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='boot-settings-') as temp:
        work = Path(temp)
        (work/'freertos').mkdir()
        (work/'esp_attr.h').write_text('#define RTC_NOINIT_ATTR\n#define IRAM_ATTR\n')
        (work/'esp_timer.h').write_text('#include <stdint.h>\nint64_t esp_timer_get_time(void);\n')
        (work/'freertos/FreeRTOS.h').write_text('typedef int portMUX_TYPE;\n#define portMUX_INITIALIZER_UNLOCKED 0\n'
                                              '#define portENTER_CRITICAL(p) ((void)(p))\n#define portEXIT_CRITICAL(p) ((void)(p))\n')
        (work/'freertos/task.h').touch()
        for name, unit in [('boot', boot_unit()), ('system', system_unit())]:
            src = work / (name + '.c')
            src.write_text(unit)
            subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g', '-fsanitize=address,undefined',
                            '-fno-omit-frame-pointer', '-I'+temp, '-I'+str(BOARD), '-I'+str(BOARD/'include'),
                            '-I'+str(ROOT/'main/ui'), str(src), '-o', str(work/name)], check=True)
            subprocess.run([str(work/name)], check=True)
