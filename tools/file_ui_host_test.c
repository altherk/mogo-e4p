/*
 * SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：由 file_ui_host_test.py 拼接真实文件页后编译；不访问设备。
 * English: Compiled after real file-page functions by file_ui_host_test.py; no device access.
 */
static void fixture(bool home) {
    memset(s_files, 0, sizeof(s_files));
    s_page = 0; s_view = FILE_VIEW_LIST; s_scan_pending = s_sd_format_confirm = false;
    s_message[0] = s_sd_notice[0] = 0; s_pager_pressed = UI_PAGER_NONE;
    s_sd = (board_sd_info_t){.present=true, .mounted=true, .space_valid=true,
        .filesystem_bytes=32ULL*1024*1024*1024, .capacity_bytes=32ULL*1024*1024*1024,
        .free_bytes=26ULL*1024*1024*1024};
    s_counts[FILE_FOLDER_BOOKS] = 18;
    s_counts[FILE_FOLDER_FONTS] = 4;
    s_counts[FILE_FOLDER_WALLPAPERS] = 9;
    s_counts[FILE_FOLDER_COVERS] = 5;
    s_counts[FILE_FOLDER_BACKGROUNDS] = 6;
    s_counts[FILE_FOLDER_PICTURES] = 24;
    const char *books[] = {"瓦尔登湖.epub", "月亮与六便士.epub", "山茶文具店.epub", "小王子.epub",
        "城南旧事.txt", "人间草木.epub", "苏东坡传.epub", "夜航船.txt", "万物有灵且美.epub",
        "悉达多.epub", "长日将尽.epub", "草木春秋.epub"};
    s_folder = home ? -1 : FILE_FOLDER_BOOKS;
    s_count = home ? 0 : 12;
    strcpy(s_dir, home ? "/sdcard" : "/sdcard/books");
    for (int i = 0; i < s_count; ++i) {
        copy_utf8(s_files[i].name, sizeof(s_files[i].name), books[i]);
        snprintf(s_files[i].path, sizeof(s_files[i].path), "/sdcard/books/%s", s_files[i].name);
        s_files[i].is_dir = false;
        s_files[i].size = (i + 2) * 512 * 1024;
    }
}
static app_redraw_t gesture(app_ctx_t *ctx, int type, int x, int y) {
    ui_gesture_event_t e = {.type=type, .x0=x, .x=x, .y0=y, .y=y};
    return on_gesture(ctx, &e);
}
static void interaction(app_ctx_t *ctx) {
    fixture(true);
    // 主页无内嵌根目录列表与翻页器，但 6 张快捷目录卡与底部全部文件通栏严格在导航栏触控边界上方。
    // Home removes inline root rows and home paging; 6 shortcut cards + All Files banner stay above the nav bar.
    assert(file_row_index(100, 600) < 0);
    for (int i = 0; i < FILE_FOLDER_SHORTCUT_COUNT; ++i) {
        EpdRect r = home_shortcut_rect(i);
        assert(r.x >= 36 && r.x + r.width <= 648 && r.y >= 532 && r.y + r.height < home_all_files_rect().y);
    }
    EpdRect all = home_all_files_rect();
    assert(all.y + all.height < UI_NAV_TOUCH_TOP);

    if (CLOUDZAO_FIXTURE_CONFIGURED) {
        assert(home_transfer_count() == 4);
        render(ctx, ctx->fb);
        const EpdRect cloud = home_transfer_rect(3);
        const int left = cloud.x + cloud.width / 2 - CLOUDZAO_BADGE_SIZE / 2;
        const int top = cloud.y + 29 - CLOUDZAO_BADGE_SIZE / 2;
        unsigned shades = 0;
        for (int y = top; y < top + CLOUDZAO_BADGE_SIZE; ++y)
            for (int x = left; x < left + CLOUDZAO_BADGE_SIZE; ++x)
                shades |= 1u << ui_read_pixel(ctx->fb, x, y);
        assert(shades == 0xffffu);
    } else {
        assert(home_transfer_count() == 3);
        render(ctx, ctx->fb);
    }
    for (int i = 0; i < home_transfer_count(); ++i) {
        route = -1; ctx->request_app = NULL;
        EpdRect r = home_transfer_rect(i);
        const int expected = i == 3 ? 4 : i;
        gesture(ctx, UI_GESTURE_TAP, r.x + r.width / 2, r.y + 32);
        assert(route == expected && ctx->request_app == &app_transfer);
        route = -1; ctx->request_app = NULL;
        gesture(ctx, UI_GESTURE_LONG_PRESS, r.x + 20, r.y + 60);
        assert(route == -1 && s_view == FILE_VIEW_LIST);
        ui_gesture_event_t outside = {.type=UI_GESTURE_TAP, .x0=r.x+r.width-1, .y0=r.y+32, .x=r.x+r.width, .y=r.y+32};
        on_gesture(ctx, &outside); assert(route == -1 && ctx->request_app == NULL);
    }
    // 6 张快捷卡片逐一进入各自目录，在入口目录返回直接回主页；进子目录则先退回入口目录。
    // All 6 shortcut cards open their dedicated folders; Back at entry returns home directly, deeper folders step up first.
    const char *expected_roots[FILE_FOLDER_SHORTCUT_COUNT] = {
        "/sdcard/books", "/sdcard/fonts", "/sdcard/pictures/wallpapers",
        "/sdcard/pictures/covers", "/sdcard/pictures/backgrounds", "/sdcard/pictures"
    };
    for (int i = 0; i < FILE_FOLDER_SHORTCUT_COUNT; ++i) {
        fixture(true);
        EpdRect card = home_shortcut_rect(i);
        int before_scans = scans;
        assert(gesture(ctx, UI_GESTURE_TAP, card.x + card.width / 2, card.y + card.height / 2) == APP_REDRAW_PAGE);
        assert(scans == before_scans + 1 && s_folder == i && !strcmp(s_dir, expected_roots[i]));
        // 模拟进入更深一层子目录后再连续返回。/ Enter a nested subfolder, then step back twice.
        snprintf(s_dir, sizeof(s_dir), "%s/sub", expected_roots[i]);
        app_back_result_t up = files_back(ctx);
        assert(up.accepted && up.redraw == APP_REDRAW_PAGE && s_folder == i && !strcmp(s_dir, expected_roots[i]));
        int before_refresh = home_count_refreshes;
        app_back_result_t home_back = files_back(ctx);
        assert(home_back.accepted && home_back.redraw == APP_REDRAW_PAGE && s_folder == -1 && !strcmp(s_dir, "/sdcard"));
        assert(home_count_refreshes == before_refresh + 1 && !files_back(ctx).accepted);
    }
    // 底部「全部文件」通栏进入 /sdcard 根目录。/ Bottom All Files banner opens /sdcard.
    fixture(true);
    {
        int before_scans = scans;
        assert(gesture(ctx, UI_GESTURE_TAP, all.x + all.width / 2, all.y + all.height / 2) == APP_REDRAW_PAGE);
        assert(scans == before_scans + 1 && s_folder == FILE_FOLDER_ALL && !strcmp(s_dir, "/sdcard"));
        app_back_result_t home_back = files_back(ctx);
        assert(home_back.accepted && s_folder == -1);
    }

    // 留白区域与未挂载保护。/ Gap immunity and unmounted card guards.
    fixture(true);
    const int gaps[] = {203, 226, 247, 365, 375, 463, 476, 504, 527, 672, 820, 972, 1080};
    for (unsigned i = 0; i < sizeof(gaps) / sizeof(gaps[0]); ++i) {
        int before = scans; route = -1;
        gesture(ctx, UI_GESTURE_TAP, 100, gaps[i]);
        assert(scans == before && route == -1 && !formats && !remounts && s_folder == -1);
    }
    s_sd.mounted = false;
    {
        int before = scans;
        EpdRect card = home_shortcut_rect(2);
        assert(gesture(ctx, UI_GESTURE_TAP, card.x + 20, card.y + 20) == APP_REDRAW_NONE);
        assert(gesture(ctx, UI_GESTURE_TAP, all.x + 20, all.y + 20) == APP_REDRAW_NONE);
        assert(scans == before && s_folder == -1);
    }
    EpdRect storage = storage_card_rect();
    gesture(ctx, UI_GESTURE_LONG_PRESS, 100, 117); assert(!remounts);
    gesture(ctx, UI_GESTURE_TAP, storage.x, storage.y); assert(remounts == 1 && s_scan_pending);
    s_sd.needs_format = true; s_scan_pending = false;
    gesture(ctx, UI_GESTURE_TAP, 100, 190); assert(s_sd_format_confirm && !formats);
    gesture(ctx, UI_GESTURE_TAP, 100, 226); assert(!s_sd_format_confirm && !formats);
    gesture(ctx, UI_GESTURE_TAP, 647, 197); gesture(ctx, UI_GESTURE_TAP, 100, 117); assert(formats == 1);

    // 二级目录 9 行分页、长按操作、移动视图与子目录进入。/ Secondary 9-row paging, actions, move view and subfolder entry.
    fixture(false);
    for (int row = 0; row < 9; ++row) {
        EpdRect r = file_row_rect(row);
        assert(r.y == 215 + row * 86 && r.height == 86);
        assert(file_row_index(100, r.y) == row && file_row_index(100, r.y + 85) == row);
    }
    assert(file_row_index(100, 214) < 0 && file_row_index(100, 989) < 0);
    gesture(ctx, UI_GESTURE_LONG_PRESS, 100, 988);
    assert(s_view == FILE_VIEW_ACTIONS && !strcmp(s_selected.name, s_files[8].name));
    gesture(ctx, UI_GESTURE_TAP, 120, 940); assert(action_calls == 1);
    s_view = FILE_VIEW_RENAME; gesture(ctx, UI_GESTURE_TAP, 120, 940); assert(rename_calls == 1);
    s_view = FILE_VIEW_LIST; gesture(ctx, UI_GESTURE_SWIPE_L, 300, 800); assert(s_page == 1);
    gesture(ctx, UI_GESTURE_TAP, 100, 215); assert(!strcmp(s_selected.name, s_files[9].name) && opened == 1);
    // 二级目录内点击子文件夹进入下一级（不再仅限 s_folder==ALL）。/ Subfolders open from any shortcut entry.
    fixture(false); s_files[0].is_dir = true; strcpy(s_files[0].path, "/sdcard/books/科幻"); strcpy(s_files[0].name, "科幻");
    gesture(ctx, UI_GESTURE_TAP, 100, 230);
    assert(s_folder == FILE_FOLDER_BOOKS && !strcmp(s_dir, "/sdcard/books/科幻"));
    gesture(ctx, UI_GESTURE_TAP, 100, 100);
    assert(s_folder == FILE_FOLDER_BOOKS && !strcmp(s_dir, "/sdcard/books"));
    gesture(ctx, UI_GESTURE_TAP, 100, 100);
    assert(s_folder == -1 && !strcmp(s_dir, "/sdcard"));

    fixture(false); s_folder = FILE_FOLDER_ALL; s_view = FILE_VIEW_MOVE;
    for (int i = 0; i < s_count; ++i) s_files[i].is_dir = true;
    assert(visible_rows() == 7 && file_pager_pages() == 2 && file_row_index(100, 829) == 6 && file_row_index(100, 830) < 0);
    int before = scans; gesture(ctx, UI_GESTURE_TAP, 100, 829); assert(scans == before + 1 && !strcmp(s_dir, s_files[6].path));
    gesture(ctx, UI_GESTURE_TAP, 100, 900); assert(cancels == 1);
    gesture(ctx, UI_GESTURE_TAP, 500, 900); assert(moves == 1);
    fixture(true); gesture(ctx, UI_GESTURE_TAP, 100, 1160); assert(nav == 0);
    puts("PASS: home shortcut grid + All Files banner, entry/nested Back routing, 9/7-row secondary geometry, transfers, gaps, storage guards and move controls");
}
static void snapshot(app_ctx_t *ctx, const char *dir, const char *name) {
    char path[2048]; render(ctx, ctx->fb);
    snprintf(path, sizeof(path), "%s/%s.raw", dir, name); save(path, ctx->fb);
}
int main(int argc, char **argv) {
    assert(argc == 2 && ttf_font_open_builtin() == ESP_OK);
    uint8_t *fb = malloc(684 * 1216 / 2); assert(fb); app_ctx_t ctx = {.fb=fb};
    interaction(&ctx);
    for (font_percent = 100; font_percent <= 200; font_percent += 10) {
        char name[64]; fixture(true);
        snprintf(name, sizeof(name), "home-%u", font_percent); snapshot(&ctx, argv[1], name);
        fixture(false); snprintf(name, sizeof(name), "directory-%u", font_percent); snapshot(&ctx, argv[1], name);
        copy_utf8(s_files[0].name, sizeof(s_files[0].name), "瓦尔登湖：一个人在森林里生活的完整记录与四季观察.epub");
        char shortened[160]; file_list_name(shortened, &s_files[0], ui_text_effective_px(23), 492);
        if (ui_text_fixed_width_px(ui_text_effective_px(23), s_files[0].name) > 492)
            assert(strstr(shortened, "…"));
        assert(strrchr(shortened, '.') && !strcmp(strrchr(shortened, '.'), ".epub"));
        assert(ui_text_fixed_width_px(ui_text_effective_px(23), shortened) <= 492);
        snprintf(name, sizeof(name), "long-name-%u", font_percent); snapshot(&ctx, argv[1], name);
    }
    font_percent = 120; fixture(false); s_count = 0; snapshot(&ctx, argv[1], "empty-directory");
    fixture(true); s_count = 0; s_sd.mounted = false; snapshot(&ctx, argv[1], "no-card");
    s_sd.needs_format = true; snapshot(&ctx, argv[1], "needs-format");
    s_sd_format_confirm = true; snapshot(&ctx, argv[1], "format-confirm");
    strcpy(s_sd_notice, "格式化失败：ESP_ERR_NOT_FINISHED"); snapshot(&ctx, argv[1], "format-error");
    fixture(true); s_sd.space_valid = false; snapshot(&ctx, argv[1], "space-unavailable");
    fixture(true); s_folder = FILE_FOLDER_ALL; s_view = FILE_VIEW_MOVE; s_count = 3; snapshot(&ctx, argv[1], "move");
    strcpy(s_message, "移动失败：ESP_ERR_INVALID_STATE"); snapshot(&ctx, argv[1], "move-error");
    fixture(false); s_selected = s_files[0]; s_view = FILE_VIEW_ACTIONS; snapshot(&ctx, argv[1], "actions");
    s_delete_confirm = true; snapshot(&ctx, argv[1], "delete-confirm");
    free(fb);
    printf("PASS: %u text/glyph bounds checks, 100..200%% font scaling, native product drawing\n", text_checks);
    return 0;
}
