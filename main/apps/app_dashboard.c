/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 用户修订：快刷只保留 1 位封面，转码后立即释放灰阶；切换模式或对比度清理旧格式。
 * User revision: fast Home retains only a 1-bit cover, releases gray after conversion, and drops stale formats on mode/contrast changes.
 * 用户修订：首页原比例点阵独立落卡，复用灰阶缩略图；普通/水波纹复用灰阶缓存，始终预留内存。
 * User revision: persist proportional Home monochrome separately and reuse gray thumbnail files; ordinary/water reuse gray caches with a memory reserve.
 * 中文：首页使用真实续读与完整缓存书摘；绘图不读卡。
 * English: Home uses real resume data and cached complete sentences; painting never reads media.
 * 冻结（用户2026-11-28修订）：为露出题头背景，连续阅读可独立隐藏，默认显示天数、七本紧贴递增书脊与状态；不移动头像或组件，不影响有效阅读统计。每日满30分钟达标，保留跨月摘要，不恢复旧月明细或旧目标组件。
 * Frozen (user revision 2026-11-28): allow hiding the streak to reveal header art. Default to days, seven ascending spines and status. Preserve the avatar, slots, tracking, thirty-minute goal and cross-month summary; do not restore old monthly details or goal widgets.
 * 冻结（用户2026-11-10修订）：上下等高区增加唯一的迷你书库，最多五本书采用扇页书匣；随机或最近阅读，有限帧切换后定稿，满足用户选择的扇页交互。天气仍直角铺满并直接接导航。
 * Frozen (user revision 2026-11-10): add one five-book fan-deck mini library to either equal region, with random/recent selection and finite motion followed by settling, implementing the chosen fan interaction. Weather still meets navigation edge to edge.
 * 冻结（用户2026-11-30修订）：为缩短首屏等待，真实书目先独立呈现，作者和封面随后补齐；仅迷你书库提前调度，扇页交互与其他组件保持不变。
 * Frozen (user revision 2026-11-30): for faster entry, show real deck entries before enriching authors and covers. Schedule only the mini library earlier; retain fan interactions and other widgets.
 * 用户2026-11-03修订：最近阅读移除设置图标及其点击入口，组件配置保留长按区域或设置页入口。
 * User revision 2026-11-03: remove the Reading settings icon and tap target; retain configuration through a region hold or Settings.
 * 用户修订：缓存原位换位，只用一个条目的栈空间；保留复用速度，避免启动时复制七条占用半个主任务栈。
 * User revision: reorder the cache in place with one stack entry, retaining hot reuse without copying seven entries into half the main stack at boot.
 * 用户最新修订：续读书名复用已加载系统字体，按原40px直接生成字形；不加载阅读字体或增加内建字库。
 * Latest user revision: resume titles reuse the loaded system face at the original 40px, without loading the reader face or adding built-in fonts.
 * 用户修订：首页静止时按分钟局部更新时间，不扫描图书或重画整页；保留快刷白底。
 * User revision: locally advance the idle clock by minute without scanning books or repainting the page; retain the fast white background.
 * 用户修订：界面底色与控件统一黑、白和固定灰，续读卡改白底；封面和头像保留原灰阶。
 * User revision: UI surfaces and controls use black, white and one fixed gray; resume cards are white, while covers and avatars retain their tones.
 * 用户2026-11-06修订：移除“首页”文字，打卡题头沿用左侧起点和批准的固定字号，不随系统字号缩放。
 * User revision 2026-11-06: remove the Home title; the streak keeps the left anchor and approved fixed sizes independent of system text scale.
 * 用户2026-11-10修订：最近阅读采用现代书刊排版，以错层纸页、大号进度和引文点缀白底。
 * User revision 2026-11-10: style recent reading as a modern book spread with offset pages, large progress and quotation accents on white.
 * 用户2026-12-14修订：最近阅读扩展为「书刊 / 画廊 / 叠层」三样式，仅在「首页组件」页面切换，首页画面保持纯净无额外切换按钮。
 * User revision 2026-12-14: expand recent reading to three switchable styles (Editorial / Gallery / Layered), configured exclusively in Home Components so Home stays clean.
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "app.h"
#ifdef ESP_PLATFORM
#include "../diagnostics/reader_perf.h"
#endif
#include "app_content_open.h"
#include "boot_state.h"
#include "app_registry.h"
#include "app_components_mode.h"
#include "weather_service.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif
#include "esp_timer.h"
#include "ui_weather.h"
#include "reading_journal.h"
#include "ui_reading_journal.h"
#include "ui_reading_streak.h"
#include "app_reading_journal_mode.h"
#include "book_cover.h"
#include "book_cover_jobs.h"
#include "ui_image_dither.h"
#include "book_metadata.h"
#include "book_progress.h"
#include "book_store.h"
#include "book_file_path.h"
#include "book_title.h"
#include "book_excerpt.h"
#include "ui_wallpaper.h"
#include "ui_avatar.h"
#include "ui_header_bg.h"
#include "ui_builtin_image.h"
#include "board_crashlog.h"
#include "display.h"
#include "display_refresh.h"
#include "board_sd.h"
#include "settings.h"
#include "home_components.h"
#include "home_library.h"
#include "home_library_jobs.h"
#include "ui_mini_library.h"
#include "ttf_font.h"
#include "ui_gesture.h"
#include "ui_kit.h"
#include "../ui/ui_locale.h"
#include "ui_nav.h"

typedef struct {
    char path[BOOK_STORE_PATH_MAX];
    char title[128];
    char author[128];
    uint8_t *cover;
    bool cover_fast;
    uint16_t cover_width,cover_height;
    time_t modified;
    book_progress_t progress;
    bool has_progress;
} home_book_t;

// 首页书目、封面索引与头像是普通 UI 数据，不占用片内堆的预算。
// Home book entries, cover metadata and avatar are ordinary UI data; keep them out of internal RAM.
static EXT_RAM_BSS_ATTR home_book_t s_current, s_recent[6];
typedef struct {
    char path[BOOK_STORE_PATH_MAX];
    char title[128];
    char author[128];
    off_t size;
    time_t modified;
    uint8_t *pixels;
    bool fast;
    uint16_t width,height;
} home_cover_cache_t;
static EXT_RAM_BSS_ATTR home_cover_cache_t s_cover_cache[7];
#define HOME_COVER_RESERVE (512u * 1024u)
static int s_cover_next;
#define HOME_BACKGROUND_QUIET_MS 1500
#define HOME_MINI_QUIET_MS 180
static bool s_weather_tomorrow[APP_HOME_SLOT_COUNT];
static int64_t s_background_after_ms;
static int64_t s_mini_after_ms;
static unsigned s_widget_dirty;
#define HOME_REGION_TOP 168
#define HOME_REGION_HEIGHT ((UI_NAV_TOP - HOME_REGION_TOP) / APP_HOME_SLOT_COUNT)
_Static_assert(HOME_REGION_TOP + APP_HOME_SLOT_COUNT * HOME_REGION_HEIGHT == UI_NAV_TOP, "Home regions meet navigation");
static EpdRect home_region(unsigned slot) { return (EpdRect){0,HOME_REGION_TOP+(int)slot*HOME_REGION_HEIGHT,684,HOME_REGION_HEIGHT}; }
static bool s_scan_pending;
static bool s_books_cache_valid;
static bool s_cached_sd_present;
static bool s_cached_sd_mounted;
static unsigned s_cached_store_revision;
static char s_cached_books_dir[128];
static char s_cached_last_path[BOOK_STORE_PATH_MAX];
static EpdRect s_area;
static bool s_clock_pending;
static bool s_streak_pending;
static reading_streak_view_t s_streak;
static int64_t s_clock_minute=-2;
static char s_excerpt[BOOK_EXCERPT_CAP];
static EXT_RAM_BSS_ATTR uint8_t s_avatar[60*60];
static bool s_avatar_ready,s_avatar_pending;
static char s_avatar_path[288];
static EpdRect s_pressed;
static bool s_press_pending;
static EpdRect continue_card_rect(unsigned slot) { return home_region(slot); }
static EpdRect reading_cover_rect(unsigned slot) {
    const int top=home_region(slot).y;
    const uint8_t style=app_home_reading_style();
    if(style==APP_HOME_READING_STYLE_GALLERY)return (EpdRect){36,top+28,214,296};
    if(style==APP_HOME_READING_STYLE_LAYERED)return (EpdRect){456,top+20,178,244};
    return (EpdRect){36,top+84,178,242};
}
static EpdRect continue_card_hit_rect(unsigned slot) {
    const int top=home_region(slot).y;
    if(app_home_reading_style()!=APP_HOME_READING_STYLE_EDITORIAL)return (EpdRect){24,top+20,636,428};
    return (EpdRect){24,top+72,636,364};
}
static bool continue_card_pressed(unsigned slot) { return s_press_pending && s_pressed.y == home_region(slot).y; }
static EpdRect control_feedback_area(EpdRect control) {
    unsigned slot=control.y==home_region(APP_HOME_SLOT_BOTTOM).y?APP_HOME_SLOT_BOTTOM:APP_HOME_SLOT_TOP;
    EpdRect cover=reading_cover_rect(slot);
    return (EpdRect){cover.x-4,cover.y-4,cover.width+8,cover.height+8};
}
static bool s_home_force_full_once, s_manual_refresh_pending;
static char s_pending_open_path[BOOK_STORE_PATH_MAX];
static uint32_t s_cached_progress_revision=UINT32_MAX;
static home_book_t *book_at(int index);
enum { MINI_IDLE, MINI_SELECT, MINI_CLOSE, MINI_WAIT, MINI_OPEN, MINI_SETTLE };
static unsigned s_mini_motion, s_mini_step, s_mini_from;
static int64_t s_mini_due;
static ui_mini_library_frame_t mini_frame(void) {
    home_library_view_t v=home_library_view();
    ui_mini_library_frame_t f={v.selected,256,256,false};
    if(s_mini_motion==MINI_SELECT) {f.from=s_mini_from;f.progress=s_mini_step*256/3;f.motion=true;}
    if(s_mini_motion==MINI_CLOSE) {f.spread=256-s_mini_step*128;f.motion=true;}
    if(s_mini_motion==MINI_WAIT) {f.spread=0;f.motion=true;}
    if(s_mini_motion==MINI_OPEN) {f.spread=s_mini_step*128;f.motion=true;}
    return f;
}
static void mini_cancel(void) {s_mini_motion=MINI_IDLE;s_mini_step=0;}
static void home_cover_generation_begin(void);
static bool home_book_work_running(void);

static bool is_book(const char *name) {
    if (!name[0] || name[0] == '.' || !strncmp(name, "._", 2)) return false;
    return book_file_path_supported(name);
}
static void copy_title(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
        while (n && ((unsigned char)src[n] & 0xc0) == 0x80) --n;
    }
    memcpy(dst, src, n);
    dst[n] = 0;
}

static void title_for(home_book_t *item) {
    if (!book_title_from_path(item->path, item->title, sizeof(item->title)))
        copy_title(item->title, sizeof(item->title), "未命名");
}

static void consider_book(const char *path, const struct stat *st) {
    if (book_file_path_is_highlight_export(path)) return;
    if (s_current.path[0] && !strcmp(path, s_current.path)) return;
    book_progress_t progress = {0};
    bool has_progress = st->st_size >= 0 && (uint64_t)st->st_size <= UINT32_MAX &&
                        book_progress_load(path, (uint32_t)st->st_size, &progress);
    for (int i=0;i<6;++i) if (!strcmp(path,s_recent[i].path)) return;
    uint64_t score = has_progress ? (UINT64_C(1) << 32) + progress.last_open_s : (uint64_t)st->st_mtime;
    int slot = -1;
    for (int i = 0; i < 6; ++i) {
        uint64_t other = s_recent[i].has_progress ?
            (UINT64_C(1) << 32) + s_recent[i].progress.last_open_s : (uint64_t)s_recent[i].modified;
        if (!s_recent[i].path[0] || score > other) { slot = i; break; }
    }
    if (slot < 0) return;
    for (int i = 5; i > slot; --i) s_recent[i] = s_recent[i - 1];
    memset(&s_recent[slot], 0, sizeof(s_recent[slot]));
    snprintf(s_recent[slot].path, sizeof(s_recent[slot].path), "%s", path);
    s_recent[slot].modified = st->st_mtime;
    s_recent[slot].has_progress = has_progress;
    if (has_progress) s_recent[slot].progress = progress;
}

static void scan_root(const char *root) {
    DIR *dir = opendir(root);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        if (!is_book(entry->d_name)) continue;
        char path[BOOK_STORE_PATH_MAX];
        if (snprintf(path, sizeof(path), "%s/%s", root, entry->d_name) >= sizeof(path)) continue;
        struct stat st;
        if (!stat(path, &st) && S_ISREG(st.st_mode)) consider_book(path, &st);
    }
    closedir(dir);
}

static bool recent_visit(const char *path,const book_progress_t *progress,void *ctx) {
    (void)ctx;
    struct stat st;
    if (is_book(path) && !stat(path,&st) && S_ISREG(st.st_mode) && st.st_size>=0 && (uint64_t)st.st_size==progress->file_size)
        consider_book(path,&st);
    return true;
}
static void scan_books(void) {
    char last[BOOK_STORE_PATH_MAX];
    // 不支持的恢复记录只跳过，不删除其他固件的缓存和阅读位置。
    // Ignore unsupported resume records without deleting another firmware's cache or progress.
    if (book_progress_last_path(last, sizeof(last)) && book_file_path_supported(last) &&
        !book_file_path_is_highlight_export(last)) {
        struct stat st;
        if (!stat(last, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 && (uint64_t)st.st_size <= UINT32_MAX) {
            snprintf(s_current.path, sizeof(s_current.path), "%s", last);
            s_current.has_progress = book_progress_load(last, (uint32_t)st.st_size, &s_current.progress);
            title_for(&s_current);
        }
    }
    (void)book_progress_list(recent_visit,NULL);
    board_sd_info_t sd = {0};
    board_sd_get_info(&sd);
    if (sd.mounted) {
        if (!strcmp(app_settings_books_dir(), "/sdcard/books")) scan_root("/sdcard/book");
        scan_root(app_settings_books_dir());
    }
    if (book_store_flash_ready()) scan_root("/flash/books");
    for (int i=0;i<7;++i) {
        home_book_t *b=book_at(i);
        if (!b->path[0]) continue;
        title_for(b);
        char metadata_title[128];
        if (book_metadata_cached(b->path,metadata_title,sizeof(metadata_title),b->author,sizeof(b->author))==ESP_OK && metadata_title[0])
            copy_title(b->title,sizeof(b->title),metadata_title);
    }
    home_book_t *featured = s_current.path[0] ? &s_current : &s_recent[0];
    if (book_metadata_supported(featured->path) && pico_boot_asset_allowed(featured->path)) {
        char metadata_title[256];
        if (book_metadata_read(featured->path, metadata_title, sizeof(metadata_title),
                               featured->author, sizeof(featured->author)) != ESP_OK)
            featured->author[0] = 0;
        else if (metadata_title[0]) copy_title(featured->title,sizeof(featured->title),metadata_title);
    }
}

static void refresh_progress(void) {
    for (int i = 0; i < 7; ++i) {
        home_book_t *item = book_at(i);
        struct stat st;
        if (!item->path[0] || stat(item->path, &st) || !S_ISREG(st.st_mode) ||
            st.st_size < 0 || (uint64_t)st.st_size > UINT32_MAX) continue;
        item->has_progress = book_progress_load(item->path, (uint32_t)st.st_size, &item->progress);
    }
}

static void remember_scan_state(const board_sd_info_t *sd) {
    s_books_cache_valid = true;
    s_cached_store_revision = book_store_revision();
    s_cached_sd_present = sd->present;
    s_cached_sd_mounted = sd->mounted;
    snprintf(s_cached_books_dir, sizeof(s_cached_books_dir), "%s", app_settings_books_dir());
    s_cached_last_path[0] = 0;
    (void)book_progress_last_path(s_cached_last_path, sizeof(s_cached_last_path));
}

static home_book_t *book_at(int index) { return index ? &s_recent[index - 1] : &s_current; }
static void clear_cover_cache(void) {
    for (int i = 0; i < 7; ++i) {
        free(s_cover_cache[i].pixels);
        memset(&s_cover_cache[i], 0, sizeof(s_cover_cache[i]));
    }
    s_current.cover = NULL;
    for (int i = 0; i < 6; ++i) s_recent[i].cover = NULL;
}

void app_home_cover_mode_changed(void) {
    clear_cover_cache();
    home_library_cover_mode_changed();
    s_cover_next = 0;
}
static void restore_cover_cache(void) {
    bool used[7] = {0};
    int match[7];
    for (int i = 0; i < 7; ++i) {
        home_book_t *book = book_at(i);
        struct stat st;
        book->cover = NULL;
        match[i] = -1;
        if (!book->path[0] || stat(book->path, &st) || !S_ISREG(st.st_mode)) continue;
        for (int j = 0; j < 7; ++j) {
            home_cover_cache_t *cached = &s_cover_cache[j];
            if (used[j] || !cached->pixels || strcmp(book->path, cached->path) ||
                strcmp(book->title, cached->title) || strcmp(book->author, cached->author) ||
                st.st_size != cached->size || st.st_mtime != cached->modified) continue;
            match[i] = j;
            used[j] = true;
            break;
        }
    }
    for (int j = 0; j < 7; ++j) if (!used[j]) {
        free(s_cover_cache[j].pixels);
        memset(&s_cover_cache[j], 0, sizeof(s_cover_cache[j]));
    }
    for (int i = 0; i < 7; ++i) {
        int j = match[i];
        if (j < 0) {
            for (j = i; j < 7 && s_cover_cache[j].pixels; ++j) {}
        }
        if (j < 7 && j != i) {
            home_cover_cache_t swap = s_cover_cache[i];
            s_cover_cache[i] = s_cover_cache[j];
            s_cover_cache[j] = swap;
            for (int k = i + 1; k < 7; ++k) {
                if (match[k] == i) match[k] = j;
                else if (match[k] == j) match[k] = i;
            }
        }
        book_at(i)->cover = s_cover_cache[i].pixels;
        book_at(i)->cover_fast = s_cover_cache[i].fast;
        book_at(i)->cover_width=s_cover_cache[i].width;
        book_at(i)->cover_height=s_cover_cache[i].height;
    }
}

static unsigned s_cover_generation;
static bool s_cover_waiting;
static void home_cover_generation_begin(void) {
    s_cover_generation=book_cover_jobs_begin();
    home_library_cover_generation(s_cover_generation);
}
static bool load_cover(home_book_t *item,int slot) {
    s_cover_waiting=false;
    if(!pico_boot_asset_allowed(item->path))return false;
    book_cover_job_t request={.list=true,.natural=true,.fast=app_settings_main_fast_refresh(),
        .contrast=app_settings_system_contrast(),.phase=17};
    snprintf(request.path,sizeof(request.path),"%s",item->path);
    snprintf(request.title,sizeof(request.title),"%s",item->title);
    snprintf(request.author,sizeof(request.author),"%s",item->author);
    if(!s_cover_generation)home_cover_generation_begin();
    if(!book_cover_jobs_submit(s_cover_generation,0,&request)){
        home_cover_generation_begin();
        if(!book_cover_jobs_submit(s_cover_generation,0,&request))return false;
    }
    book_cover_result_t result={0};int state=book_cover_jobs_take(s_cover_generation,0,&result);
    if(!state){s_cover_waiting=true;return false;}if(state<0)return false;
    home_cover_cache_t *cached=&s_cover_cache[slot];free(cached->pixels);
    snprintf(cached->path,sizeof(cached->path),"%s",item->path);
    snprintf(cached->title,sizeof(cached->title),"%s",item->title);
    snprintf(cached->author,sizeof(cached->author),"%s",item->author);
    cached->size=result.size;cached->modified=result.modified;cached->pixels=result.pixels;
    cached->fast=result.fast;cached->width=result.width;cached->height=result.height;
    item->cover=result.pixels;item->cover_fast=result.fast;item->cover_width=result.width;item->cover_height=result.height;
    return true;
}

static void fit(char *text,int px,int width) {
    while(*text && ui_text_fixed_width_px(px,text)>width) {
        size_t n=strlen(text)-1;while(n&&((uint8_t)text[n]&0xc0)==0x80)--n;text[n]=0;
    }
}
static void label(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t gray) {
    if (gray >= 0xf0) ui_text_fixed_vc(fb,x,y,px,text,align,true);
    else ui_text_fixed_ink_vc(fb,x,y,px,text,align,gray);
}
static void label_on(uint8_t *fb,int x,int y,int px,const char *text,enum EpdFontFlags align,uint8_t gray,uint8_t background) {
    ui_text_fixed_context_aa_vc(fb,x,y,px,text,text,align,gray,background);
}
// 三像素边线均向内加粗，保持点击及局部刷新边界。/ Three-pixel rules grow inward, preserving hit and dirty bounds.
static void home_frame(uint8_t *fb,EpdRect box,int radius) {
    for(int i=0;i<3;++i)ui_draw_round_rect(fb,ui_inset_rect(box,i),radius>i?radius-i:0,0x30);
}
static home_book_t *featured(void) {return s_current.path[0]?&s_current:&s_recent[0];}
static void draw_cover_mode(uint8_t *fb,const home_book_t *item,EpdRect bounds,bool pressed,uint8_t style) {
    EpdRect box=bounds;
    if(item->cover&&item->cover_width&&item->cover_height) {
        unsigned w=item->cover_width,h=item->cover_height;
        if((uint64_t)w*box.height>(uint64_t)h*box.width)box.height=(uint64_t)box.width*h/w;
        else box.width=(uint64_t)box.height*w/h;
        box.x=bounds.x+(bounds.width-box.width)/2;box.y=bounds.y+bounds.height-box.height;
    }
    if(style==APP_HOME_READING_STYLE_LAYERED) {
        // 白色护边切口：让书封破格叠压在下方浅灰书摘带边缘，同时保留纯白按压外缘。
        // White halo cutout so the cover overlaps the lower tinted band cleanly while preserving a white press margin.
        ui_fill_round_rect_raw(fb,ui_inset_rect(box,-6),8,UI_GRAY_WHITE);
    }
    if(item->cover&&item->cover_width&&item->cover_height) {
        unsigned w=item->cover_width,h=item->cover_height;
        if (box.width > 0 && box.height > 0) {
            if (item->cover_fast) {
                const unsigned stride = (w + 7) / 8;
                for (int y = 0; y < box.height; ++y) {
                    const uint8_t *row = item->cover + ((unsigned)y * h / box.height) * stride;
                    for (int x = 0; x < box.width; ++x) {
                        const unsigned sx = (unsigned)x * w / box.width;
                        epd_draw_pixel(box.x+x, box.y+y, row[sx/8] & (1u << (sx&7)) ? 255 : 0, fb);
                    }
                }
            } else {
                const uint8_t contrast = app_settings_system_contrast();
                const image_gray_axis_t xs = image_gray_axis(w, box.width), ys = image_gray_axis(h, box.height);
                for (int y = 0; y < box.height; ++y) {
                    const image_gray_row_t row = image_gray_row(item->cover, w, ys, y);
                    for (int x = 0; x < box.width; ++x) {
                        const uint8_t tone = ui_image_cover_tone(image_gray_sample(row, xs, x), contrast);
                        epd_draw_pixel(box.x+x, box.y+y, ui_image_dither_gray(tone, box.x+x, box.y+y), fb);
                    }
                }
            }
        }
    } else ui_fill_rect_fast(box,0xe0,fb);
    if(style==APP_HOME_READING_STYLE_GALLERY) {
        // 浅纸投影与按压外缘分离，兼顾画廊立体感与纯白外缘反馈。
        // Offset light-paper drop shadow clear of the press outline.
        ui_fill_rect_fast((EpdRect){box.x+box.width+6,box.y+8,6,box.height-2},0xd0,fb);
        ui_fill_rect_fast((EpdRect){box.x+8,box.y+box.height+6,box.width+4,6},0xd0,fb);
        if(box.width>14&&box.height>8)ui_fill_rect_fast((EpdRect){box.x+10,box.y+2,1,box.height-4},0x80,fb);
        ui_draw_round_rect(fb,box,0,UI_GRAY_BLACK);
        ui_draw_round_rect(fb,ui_inset_rect(box,1),0,0x30);
    } else if(style==APP_HOME_READING_STYLE_LAYERED) {
        ui_draw_round_rect(fb,box,0,UI_GRAY_BLACK);
        ui_draw_round_rect(fb,ui_inset_rect(box,1),0,0x30);
    } else {
        // 错层纸页与按下外缘分开，避免反馈刷新改变装饰。/ Offset pages stay clear of the press outline.
        ui_fill_rect_fast((EpdRect){box.x+box.width+6,box.y+10,2,box.height-2},UI_GRAY_BLACK,fb);
        ui_fill_rect_fast((EpdRect){box.x+8,box.y+box.height+6,box.width,2},UI_GRAY_BLACK,fb);
        home_frame(fb,box,0);
    }
    // 按下只改白色外缘，避免用 DU 移动灰阶封面后留下旧底边。
    // Change only the white margin on press so DU never moves gray cover pixels or leaves their old bottom edge.
    if(pressed) {
        EpdRect frame=ui_inset_rect(box,-3);
        ui_draw_round_rect(fb,frame,0,UI_GRAY_BLACK);
        ui_draw_round_rect(fb,ui_inset_rect(frame,1),0,UI_GRAY_BLACK);
    }
}
static void draw_cover(uint8_t *fb,const home_book_t *item,EpdRect bounds,bool pressed) {
    draw_cover_mode(fb,item,bounds,pressed,APP_HOME_READING_STYLE_EDITORIAL);
}

static void avatar_prepare_state(void) {
    const char *path=app_settings_avatar_path();
    if(pico_boot_recovery()||!path[0]){ui_avatar_request("",60);s_avatar_ready=s_avatar_pending=false;s_avatar_path[0]=0;return;}
    if(strcmp(path,s_avatar_path))s_avatar_ready=false;
    snprintf(s_avatar_path,sizeof(s_avatar_path),"%s",path);
    ui_avatar_request(path,60);
    ui_avatar_state_t state=ui_avatar_poll(path,60,s_avatar);
    s_avatar_ready=state==UI_AVATAR_READY;s_avatar_pending=state==UI_AVATAR_PENDING;
}

static int title_lines(uint8_t *fb,int top,const char *text,uint8_t background) {
    char lines[2][128]={{0}};unsigned row=0;int px=40;
    for(const uint8_t *p=(const uint8_t *)text;*p&&row<2;) {
        unsigned n=*p<128?1:*p<0xe0?2:*p<0xf0?3:4;
        size_t used=strlen(lines[row]);
        if(strnlen((const char *)p,n)<n||used+n>=sizeof(lines[row]))break;
        memcpy(lines[row]+used,p,n);lines[row][used+n]=0;
        if(ui_text_fixed_context_width_px(px,lines[row],text)>400) {
            lines[row][used]=0;if(!used)break;
            bool closing=strchr(",.!?)]}",*p)!=NULL || (n==3&&p[0]==0xe3&&p[1]==0x80&&(p[2]==0x81||p[2]==0x82||p[2]==0x89||p[2]==0x91)) ||
                (n==3&&p[0]==0xef&&p[1]==0xbc&&(p[2]==0x8c||p[2]==0x89||p[2]==0x81||p[2]==0x9f));
            if(row==0&&closing) {
                size_t last=used-1;while(last&&((uint8_t)lines[0][last]&0xc0)==0x80)--last;
                memcpy(lines[1],lines[0]+last,used-last);lines[1][used-last]=0;lines[0][last]=0;
            }
            if(++row==2) {
                while(lines[1][0]&&ui_text_fixed_context_width_px(px,lines[1],text)>360) {
                    size_t len=strlen(lines[1])-1;while(len&&(lines[1][len]&0xc0)==0x80)--len;lines[1][len]=0;
                }
                strlcat(lines[1],"…",sizeof(lines[1]));break;
            }
            continue;
        }
        p+=n;
    }
    for(unsigned i=0;i<2;++i)if(lines[i][0])ui_text_fixed_context_aa_vc(fb,248,top+126+44*i,px,lines[i],text,EPD_DRAW_ALIGN_LEFT,0,background);
    return lines[1][0]?2:1;
}
static bool reading_closing_punct(const uint8_t *p,unsigned n) {
    return strchr(",.!?)]}",*p)!=NULL ||
        (n==3&&p[0]==0xe3&&p[1]==0x80&&(p[2]==0x81||p[2]==0x82||p[2]==0x89||p[2]==0x91||p[2]==0x8b||p[2]==0x8d||p[2]==0x8f)) ||
        (n==3&&p[0]==0xef&&p[1]==0xbc&&(p[2]==0x8c||p[2]==0x89||p[2]==0x81||p[2]==0x9f||p[2]==0x9a||p[2]==0x9b));
}
static int reading_wrap_text_widths(const char *text,int px,const int *widths,unsigned max_rows,char lines[][128],bool *truncated) {
    for(unsigned i=0;i<max_rows;++i)lines[i][0]=0;
    if(truncated)*truncated=false;
    if(!text||!*text||!max_rows||!widths)return 0;
    unsigned row=0;
    for(const uint8_t *p=(const uint8_t *)text;*p&&row<max_rows;) {
        if(*p=='\r'||*p=='\n'){++p;continue;}
        unsigned n=*p<128?1:*p<0xe0?2:*p<0xf0?3:4;
        size_t used=strlen(lines[row]);
        if(strnlen((const char *)p,n)<n||used+n>=124)break;
        memcpy(lines[row]+used,p,n);lines[row][used+n]=0;
        if(ui_text_fixed_width_px(px,lines[row])>widths[row]) {
            lines[row][used]=0;
            if(!used){p+=n;continue;}
            if(row+1<max_rows&&reading_closing_punct(p,n)) {
                size_t last=used-1;while(last&&((uint8_t)lines[row][last]&0xc0)==0x80)--last;
                if(last>0) {
                    memcpy(lines[row+1],lines[row]+last,used-last);
                    lines[row+1][used-last]=0;lines[row][last]=0;
                }
            }
            if(++row==max_rows) {
                if(truncated)*truncated=true;
                int ell_w=widths[max_rows-1]-ui_text_fixed_width_px(px,"…");
                if(ell_w<24)ell_w=widths[max_rows-1];
                while(lines[max_rows-1][0]&&ui_text_fixed_width_px(px,lines[max_rows-1])>ell_w) {
                    size_t len=strlen(lines[max_rows-1])-1;
                    while(len&&((uint8_t)lines[max_rows-1][len]&0xc0)==0x80)--len;
                    lines[max_rows-1][len]=0;
                }
                strlcat(lines[max_rows-1],"…",128);
                break;
            }
            continue;
        }
        p+=n;
    }
    int count=0;
    for(unsigned i=0;i<max_rows;++i)if(lines[i][0])count=(int)i+1;
    return count;
}
static void reading_draw_solid_cta(uint8_t *fb,EpdRect cta,int px) {
    ui_fill_round_rect_raw(fb,cta,cta.height/2,UI_GRAY_BLACK);
    int cy=cta.y+cta.height/2;
    int tw=ui_text_fixed_width_px(px,"继续阅读");
    int icon_px=px-2;
    int total=tw+6+icon_px;
    int sx=cta.x+(cta.width-total)/2;
    ui_text_title_ink_vc(fb,sx,cy,px,"继续阅读",NULL,EPD_DRAW_ALIGN_LEFT,15,0);
    ui_draw_icon(fb,sx+tw+6+icon_px/2,cy,icon_px,UI_ICON_CHEVRON_RIGHT,UI_GRAY_WHITE);
}
static void render_reading_gallery(uint8_t *fb,unsigned slot) {
    // 样式二（方案 A）：封面画廊 · 左侧大封面 + 右侧纯黑极简排版与实心胶囊 + 底部大字纯黑竖线书摘
    // Style 1 (Proposal A): Cover-first gallery with large cover, crisp black typography, solid CTA and large quote.
    const int top=home_region(slot).y;
    home_book_t *b=featured();
    ui_fill_rect_fast((EpdRect){36,top,612,1},0xd0,fb);
    if(!b->path[0]) {
        ui_text_title_ink_vc(fb,342,top+230,24,"打开一本书后，会在这里继续阅读",NULL,EPD_DRAW_ALIGN_CENTER,0,15);
        return;
    }
    draw_cover_mode(fb,b,reading_cover_rect(slot),continue_card_pressed(slot),APP_HOME_READING_STYLE_GALLERY);
    const int rx=282,rw=366;
    ui_fill_round_rect_raw(fb,(EpdRect){rx,top+42,10,10},5,UI_GRAY_BLACK);
    ui_text_title_ink_vc(fb,rx+20,top+47,21,"正在阅读",NULL,EPD_DRAW_ALIGN_LEFT,0,15);

    char tlines[2][128];
    const int tw1[2]={rw,rw};
    int tpx=42;
    int trows=reading_wrap_text_widths(b->title,tpx,tw1,2,tlines,NULL);
    if(trows==2) {
        tpx=34;
        trows=reading_wrap_text_widths(b->title,tpx,tw1,2,tlines,NULL);
    }
    for(int i=0;i<trows;++i) {
        int ty=trows==1?top+106:top+90+i*38;
        ui_text_title_ink_vc(fb,rx,ty,tpx,tlines[i],b->title,EPD_DRAW_ALIGN_LEFT,0,15);
    }
    if(b->author[0]) {
        char author[128];snprintf(author,sizeof(author),"%s",b->author);fit(author,23,rw);
        ui_text_title_ink_vc(fb,rx,top+(trows==2?166:156),23,author,b->author,EPD_DRAW_ALIGN_LEFT,0,15);
    }

    unsigned pct=b->has_progress?b->progress.pct:0;if(pct>100)pct=100;
    ui_text_title_ink_vc(fb,rx,top+212,20,"阅读进度",NULL,EPD_DRAW_ALIGN_LEFT,0,15);
    char pct_s[16];snprintf(pct_s,sizeof(pct_s),"%u%%",pct);
    ui_text_title_ink_vc(fb,648,top+212,28,pct_s,NULL,EPD_DRAW_ALIGN_RIGHT,0,15);
    EpdRect track={rx,top+236,rw,8};
    ui_fill_round_rect_raw(fb,track,4,0xd0);
    if(pct) {
        int fw=(int)(rw*pct/100);
        if(fw<8)fw=8;
        ui_fill_round_rect_raw(fb,(EpdRect){track.x,track.y,fw,track.height},4,UI_GRAY_BLACK);
    }
    reading_draw_solid_cta(fb,(EpdRect){rx,top+268,rw,56},24);

    if(s_excerpt[0]) {
        char qlines[3][128];
        const int qw[3]={592,592,592};
        int qpx=34,qrows=0;
        bool trunc=false;
        qrows=reading_wrap_text_widths(s_excerpt,34,qw,2,qlines,&trunc);
        if(trunc) {
            qpx=30;
            qrows=reading_wrap_text_widths(s_excerpt,30,qw,3,qlines,&trunc);
        }
        if(trunc) {
            qpx=26;
            qrows=reading_wrap_text_widths(s_excerpt,26,qw,3,qlines,&trunc);
        }
        if(qrows>0) {
            int step=qpx+6;
            int span=(qrows-1)*step;
            int center_y=top+394;
            int start_y=center_y-span/2;
            if(start_y<top+352)start_y=top+352;
            int bar_top=start_y-qpx/2;
            int bar_h=span+qpx;
            if(bar_top<top+338)bar_top=top+338;
            if(bar_top+bar_h>top+448)bar_h=top+448-bar_top;
            ui_fill_rect_fast((EpdRect){36,bar_top,4,bar_h},UI_GRAY_BLACK,fb);
            for(int i=0;i<qrows;++i) {
                ui_text_title_ink_vc(fb,56,start_y+i*step,qpx,qlines[i],s_excerpt,EPD_DRAW_ALIGN_LEFT,0,15);
            }
        }
    }
}
static void render_reading_layered(uint8_t *fb,unsigned slot) {
    // 样式三（方案 D）：破格叠层 · 放大书名/作者/封面 + 精简下方浅灰书摘带与纯黑胶囊
    // Style 2 (Proposal D): Prominent title/author/overlapping cover with a compact tinted quote band and solid CTA.
    const int top=home_region(slot).y;
    home_book_t *b=featured();
    ui_fill_rect_fast((EpdRect){36,top,612,1},0xd0,fb);
    if(!b->path[0]) {
        ui_fill_round_rect_raw(fb,(EpdRect){36,top+96,612,320},22,0xcc);
        ui_text_title_ink_vc(fb,342,top+256,24,"打开一本书后，会在这里继续阅读",NULL,EPD_DRAW_ALIGN_CENTER,0,12);
        return;
    }

    // 先画下方精简浅灰书摘带（0xCC 实机清晰分层），再叠画右上放大版带纯白护边切口的封面 / Paint lower 0xCC band first, then larger overlapping cover.
    ui_fill_round_rect_raw(fb,(EpdRect){36,top+244,612,202},22,0xcc);

    const int lx=36,lw=402;
    ui_text_title_ink_vc(fb,lx,top+34,21,"正在阅读",NULL,EPD_DRAW_ALIGN_LEFT,0,15);
    char tlines[2][128];
    const int tw[2]={lw,lw};
    int tpx=46;
    int trows=reading_wrap_text_widths(b->title,tpx,tw,2,tlines,NULL);
    if(trows==2) {
        tpx=36;
        trows=reading_wrap_text_widths(b->title,tpx,tw,2,tlines,NULL);
    }
    for(int i=0;i<trows;++i) {
        int ty=trows==1?top+92:top+78+i*40;
        ui_text_title_ink_vc(fb,lx,ty,tpx,tlines[i],b->title,EPD_DRAW_ALIGN_LEFT,0,15);
    }
    if(b->author[0]) {
        char author[128];snprintf(author,sizeof(author),"%s",b->author);fit(author,26,lw);
        ui_text_title_ink_vc(fb,lx,top+(trows==2?158:150),26,author,b->author,EPD_DRAW_ALIGN_LEFT,0,15);
    }
    unsigned pct=b->has_progress?b->progress.pct:0;if(pct>100)pct=100;
    EpdRect track={lx,top+198,224,9};
    ui_fill_round_rect_raw(fb,track,4,0xd0);
    if(pct) {
        int fw=(int)(224*pct/100);
        if(fw<8)fw=8;
        ui_fill_round_rect_raw(fb,(EpdRect){track.x,track.y,fw,track.height},4,UI_GRAY_BLACK);
    }
    char pct_s[16];snprintf(pct_s,sizeof(pct_s),"%u%%",pct);
    ui_text_title_ink_vc(fb,274,top+202,26,pct_s,NULL,EPD_DRAW_ALIGN_LEFT,0,15);

    draw_cover_mode(fb,b,reading_cover_rect(slot),continue_card_pressed(slot),APP_HOME_READING_STYLE_LAYERED);

    if(s_excerpt[0]) {
        char qlines[3][128];
        const int qw[3]={376,564,564};
        int qpx=34,qrows=0;
        bool trunc=false;
        qrows=reading_wrap_text_widths(s_excerpt,34,qw,2,qlines,&trunc);
        if(trunc) {
            qpx=30;
            qrows=reading_wrap_text_widths(s_excerpt,30,qw,3,qlines,&trunc);
        }
        if(trunc) {
            qpx=26;
            qrows=reading_wrap_text_widths(s_excerpt,26,qw,3,qlines,&trunc);
        }
        int step=qpx+6;
        int start_y=qrows==1?top+302:qrows==2?top+282:top+266;
        for(int i=0;i<qrows;++i) {
            ui_text_title_ink_vc(fb,60,start_y+i*step,qpx,qlines[i],s_excerpt,EPD_DRAW_ALIGN_LEFT,0,12);
        }
        char meta[160];snprintf(meta,sizeof(meta),"《%s》 · %s",b->title,ui_tr("书摘"));
        fit(meta,21,396);
        ui_text_title_ink_vc(fb,60,top+410,21,meta,b->title,EPD_DRAW_ALIGN_LEFT,0,12);
    } else {
        char plines[2][128];
        const int pw[2]={376,564};
        int prows=reading_wrap_text_widths(ui_tr("翻过几页正文后，这里会留下一句书摘"),28,pw,2,plines,NULL);
        for(int i=0;i<prows;++i) {
            ui_text_title_ink_vc(fb,60,top+(prows==1?296:278+i*36),28,plines[i],NULL,EPD_DRAW_ALIGN_LEFT,0,12);
        }
        char meta[144];snprintf(meta,sizeof(meta),"《%s》",b->title);
        fit(meta,21,396);
        ui_text_title_ink_vc(fb,60,top+410,21,meta,b->title,EPD_DRAW_ALIGN_LEFT,0,12);
    }
    reading_draw_solid_cta(fb,(EpdRect){476,top+386,148,46},21);
}
static void render_reading(uint8_t *fb,unsigned slot) {
    const uint8_t style=app_home_reading_style();
    if(style==APP_HOME_READING_STYLE_GALLERY) {
        render_reading_gallery(fb,slot);
        return;
    }
    if(style==APP_HOME_READING_STYLE_LAYERED) {
        render_reading_layered(fb,slot);
        return;
    }
    const int top=home_region(slot).y;
    home_book_t *b=featured();
    label(fb,36,top+35,26,"最近阅读",EPD_DRAW_ALIGN_LEFT,0);
    ui_fill_rect_fast((EpdRect){36,top+61,86,5},UI_GRAY_BLACK,fb);
    ui_fill_rect_fast((EpdRect){122,top+64,526,2},UI_GRAY_BLACK,fb);
    for(int i=0;i<3;++i)ui_fill_rect_fast((EpdRect){608+i*12,top+22+i*4,5,24-i*4},UI_GRAY_BLACK,fb);
    if(b->path[0]) {
        draw_cover(fb,b,reading_cover_rect(slot),continue_card_pressed(slot));
        int rows=title_lines(fb,top,b->title,UI_GRAY_WHITE);
        if(b->author[0]) {
            char author[128];snprintf(author,sizeof(author),"%s",b->author);fit(author,25,400);
            label_on(fb,248,top+(rows==2?222:181),25,author,EPD_DRAW_ALIGN_LEFT,0,UI_GRAY_WHITE);
        }
        unsigned pct=b->has_progress?b->progress.pct:0;if(pct>100)pct=100;
        label_on(fb,248,top+245,20,"已读",EPD_DRAW_ALIGN_LEFT,0,UI_GRAY_WHITE);
        char value[16];snprintf(value,sizeof(value),"%u%%",pct);
        int px=64;while(px>32&&ui_text_fixed_width_px(px,value)>220)--px;
        label_on(fb,248,top+290,px,value,EPD_DRAW_ALIGN_LEFT,0,UI_GRAY_WHITE);
        EpdRect track={248,top+325,220,4};ui_fill_rect_fast(track,UI_GRAY_LIGHT,fb);
        track.width=220*pct/100;
        if(track.width)ui_fill_rect_fast(track,0,fb);
        label_on(fb,612,top+322,27,"继续阅读",EPD_DRAW_ALIGN_RIGHT,0,UI_GRAY_WHITE);
        ui_draw_icon(fb,635,top+322,25,UI_ICON_CHEVRON_RIGHT,0);
    } else label_on(fb,342,top+230,23,"打开一本书后，会在这里继续阅读",EPD_DRAW_ALIGN_CENTER,0,UI_GRAY_WHITE);
    if(s_excerpt[0]) {
        for(int i=0;i<2;++i) {
            ui_fill_rect_fast((EpdRect){36+i*14,top+352,9,14},UI_GRAY_BLACK,fb);
            ui_fill_rect_fast((EpdRect){36+i*14,top+366,4,4},UI_GRAY_BLACK,fb);
        }
        ui_fill_rect_fast((EpdRect){84,top+359,564,2},UI_GRAY_LIGHT,fb);
        char qlines[2][128];
        const int qw[2]={612,612};
        int qpx=34,qrows=0;
        bool trunc=false;
        qrows=reading_wrap_text_widths(s_excerpt,34,qw,2,qlines,&trunc);
        if(trunc) {
            qpx=30;
            qrows=reading_wrap_text_widths(s_excerpt,30,qw,2,qlines,&trunc);
        }
        if(trunc) {
            qpx=26;
            qrows=reading_wrap_text_widths(s_excerpt,26,qw,2,qlines,&trunc);
        }
        int step=qpx+6;
        for(int i=0;i<qrows;++i) {
            int qy=qrows==1?top+410:top+(qpx>=34?392:qpx>=30?394:396)+i*step;
            label_on(fb,36,qy,qpx,qlines[i],EPD_DRAW_ALIGN_LEFT,0,UI_GRAY_WHITE);
        }
    }
}
static void render_widget(uint8_t *fb,unsigned slot) {
    EpdRect region=home_region(slot);
    ui_fill_rect_fast(region,UI_GRAY_WHITE,fb);
    switch(app_home_component_at(slot)) {
    case APP_HOME_WIDGET_READING: render_reading(fb,slot);break;
    case APP_HOME_WIDGET_WEATHER: ui_weather_draw(fb,region,s_weather_tomorrow[slot],app_weather_view(),app_weather_now());break;
    case APP_HOME_WIDGET_JOURNAL: ui_reading_journal_widget(fb,region,app_reading_journal_model(),app_reading_journal_today(),(reading_stats_style_t)app_home_stats_style(),app_reading_journal_notice());break;
    case APP_HOME_WIDGET_MINI_LIBRARY: {home_library_view_t v=home_library_view();ui_mini_library_draw(fb,region,&v,mini_frame());break;}
    default: ui_draw_icon(fb,632,region.y+38,27,UI_ICON_SLIDERS_HORIZONTAL,0);break;
    }
}
static app_redraw_t redraw_widgets(app_home_widget_t widget) {
    s_widget_dirty=0;
    for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot)if(app_home_component_at(slot)==widget) {
        EpdRect region=home_region(slot);
        if(!s_widget_dirty)s_area=region;
        else s_area.height=region.y+region.height-s_area.y;
        s_widget_dirty|=1u<<slot;
    }
    // 后台书目或封面任务在途时保留脏区、暂缓推屏，待其退出后由 tick 补刷。
    // Keep the dirty slot and defer presenting while catalog or cover workers run so tick paints after they drain.
    return s_widget_dirty && !home_book_work_running() ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
static app_redraw_t mini_select(unsigned index) {
    home_library_view_t v=home_library_view();
    if(index>=v.count || index==v.selected)return APP_REDRAW_NONE;
    s_mini_from=v.selected;home_library_select(index);
    s_mini_motion=MINI_SELECT;s_mini_step=1;s_mini_due=0;
    return redraw_widgets(APP_HOME_WIDGET_MINI_LIBRARY);
}
static void mini_presented(app_ctx_t *ctx) {
    switch(s_mini_motion) {
    case MINI_SELECT: if(++s_mini_step>3)s_mini_motion=MINI_SETTLE;break;
    case MINI_CLOSE: if(++s_mini_step>2){s_mini_motion=MINI_WAIT;home_library_shuffle();}break;
    case MINI_OPEN: if(++s_mini_step>2)s_mini_motion=MINI_SETTLE;break;
    case MINI_SETTLE: mini_cancel();break;
    default: break;
    }
    s_mini_due=ctx->now_ms+40;
}
static ui_header_bg_protect_t home_header_protect(bool include_avatar, bool include_streak) {
    ui_header_bg_protect_t p = {0};
    if (include_avatar) {
        p.has_circle = true;
        p.circle_cx = 618;
        p.circle_cy = 118;
        p.circle_r = 30;
    }
    if (include_streak && app_home_streak_visible()) {
        p.rect_count = ui_reading_streak_spine_rects(&s_streak, p.rects);
    }
    return p;
}
static int home_header_bg_height(void) {
    return app_home_component_at(0) == APP_HOME_WIDGET_WEATHER ? HOME_REGION_TOP : UI_HEADER_BG_ACTIVE_HEIGHT;
}
static int home_header_bg_fade(void) {
    return app_home_component_at(0) == APP_HOME_WIDGET_WEATHER ? 64 : UI_HEADER_BG_FADE_HOME_PX;
}
static void render_root(uint8_t *fb) {
    ui_nav_status(fb);
    if(app_home_streak_visible())ui_reading_streak_draw(fb,&s_streak);
    if(s_avatar_ready)ui_wallpaper_draw_avatar(fb,s_avatar,(EpdRect){588,88,60,60},30);
    else ui_builtin_avatar_draw(fb,588,88,60);
    // 公共导航仅绘制实际底栏，组件直接铺到它的上沿。
    // Shared navigation paints only its actual footer; widgets meet its top edge.
    ui_nav_draw(fb,0);
    for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot)render_widget(fb,slot);
    if (ui_header_bg_active()) {
        ui_header_bg_protect_t protect = home_header_protect(true, true);
        int bg_h = home_header_bg_height();
        ui_header_bg_apply_fade(fb, (EpdRect){0, 0, UI_LOCK_WIDTH, bg_h}, &protect, bg_h, home_header_bg_fade());
    }
}

static void render(app_ctx_t *ctx,uint8_t *fb) {
    (void)ctx;ui_clear_page(fb);ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,UI_LOCK_HEIGHT},0xff,fb);
    render_root(fb);
}

static bool present(app_ctx_t *ctx,app_redraw_t redraw) {
    if(redraw==APP_REDRAW_NONE)return true;
    int64_t minute=ui_nav_clock_minute();
    if(redraw==APP_REDRAW_AREA&&s_clock_pending) {
        s_clock_pending=false;
        EpdRect clock_area = {24,18,156,44};
        ui_fill_rect_fast(clock_area,0xff,ctx->fb);ui_nav_clock_draw(ctx->fb);
        if (ui_header_bg_active())
            ui_header_bg_apply_fade(ctx->fb, clock_area, NULL, home_header_bg_height(), home_header_bg_fade());
        enum EpdDrawError result=display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, clock_area, DISPLAY_REFRESH_DEFAULT);
        guard_draw_result(ctx->hl,result);if(result==EPD_DRAW_SUCCESS)s_clock_minute=minute;return true;
    }
    s_clock_pending=false;
    if(redraw==APP_REDRAW_AREA&&s_streak_pending&&app_home_streak_visible()&&s_area.y==ui_reading_streak_area().y) {
        s_streak_pending=false;
        EpdRect area=ui_reading_streak_area();ui_fill_rect_fast(area,UI_GRAY_WHITE,ctx->fb);
        ui_reading_streak_draw(ctx->fb,&s_streak);
        if (ui_header_bg_active()) {
            ui_header_bg_protect_t protect = home_header_protect(false, true);
            ui_header_bg_apply_fade(ctx->fb, area, &protect, home_header_bg_height(), home_header_bg_fade());
        }
        enum EpdDrawError result=display_refresh_area(ctx->hl,DISPLAY_REFRESH_DETAIL,area,DISPLAY_REFRESH_DEFAULT);
        guard_draw_result(ctx->hl,result);s_streak_pending=result!=EPD_DRAW_SUCCESS;return true;
    }
    bool mini_painted=false;
    if(redraw==APP_REDRAW_AREA&&s_widget_dirty) {
        for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot)
            if((s_widget_dirty&(1u<<slot))&&app_home_component_at(slot)==APP_HOME_WIDGET_MINI_LIBRARY)mini_painted=true;
        for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot)if(s_widget_dirty&(1u<<slot))render_widget(ctx->fb,slot);
        if ((s_widget_dirty & 1u) && ui_header_bg_active() &&
            app_home_component_at(0) != APP_HOME_WIDGET_WEATHER &&
            UI_HEADER_BG_ACTIVE_HEIGHT > HOME_REGION_TOP) {
            ui_header_bg_apply_fade(ctx->fb,
                                    (EpdRect){0, HOME_REGION_TOP, UI_LOCK_WIDTH, UI_HEADER_BG_ACTIVE_HEIGHT - HOME_REGION_TOP},
                                    NULL, UI_HEADER_BG_ACTIVE_HEIGHT, UI_HEADER_BG_FADE_HOME_PX);
        }
    }
    else render(ctx,ctx->fb);
    s_widget_dirty=0;
#if CONFIG_READER_PERF
    const bool closing = redraw != APP_REDRAW_AREA && reader_perf_home_close_active();
    reader_perf_scope_t display_scope;
    if (closing) display_scope = reader_perf_scope_begin(READER_PERF_DISPLAY);
#endif
    enum EpdDrawError result;
    if(redraw==APP_REDRAW_AREA)result=display_refresh_area(ctx->hl, mini_painted&&s_mini_motion==MINI_SETTLE ? DISPLAY_REFRESH_CLEANUP : mini_painted&&mini_frame().motion ? DISPLAY_REFRESH_MOTION : s_press_pending ? DISPLAY_REFRESH_FEEDBACK : DISPLAY_REFRESH_DETAIL, s_area, DISPLAY_REFRESH_DEFAULT);
    else if(redraw==APP_REDRAW_FULL||s_home_force_full_once) {s_home_force_full_once=false;result=update_display_full(ctx->hl);}
    else result=update_display_fast_page(ctx->hl);
#if CONFIG_READER_PERF
    if (closing) reader_perf_scope_end(&display_scope);
#endif
    guard_draw_result(ctx->hl,result);
#if CONFIG_READER_PERF
    if (closing) {
        reader_perf_commit("close_home");
        reader_perf_finish(result == EPD_DRAW_SUCCESS);
    }
#endif
    if(mini_painted&&result==EPD_DRAW_SUCCESS)mini_presented(ctx);
    if(redraw!=APP_REDRAW_AREA&&result==EPD_DRAW_SUCCESS)s_clock_minute=minute;
    if(redraw!=APP_REDRAW_AREA) {
        s_streak_pending=app_home_streak_visible()&&result!=EPD_DRAW_SUCCESS;
        const int64_t now=esp_timer_get_time()/1000;
        s_background_after_ms=now+HOME_BACKGROUND_QUIET_MS;
        s_mini_after_ms=now+(result==EPD_DRAW_SUCCESS?HOME_MINI_QUIET_MS:HOME_BACKGROUND_QUIET_MS);
    }
    return true;
}
static void refresh_excerpt(void) {book_excerpt_load(featured()->path,s_excerpt);}
static void on_enter(app_ctx_t *ctx) {
    s_mini_after_ms=INT64_MAX;
    s_manual_refresh_pending = false;
    s_pending_open_path[0] = 0;
    app_weather_init();app_home_components_init(app_weather_view()->enabled);
    (void)app_reading_journal_poll();
    s_streak_pending=false;
    if(app_home_streak_visible())s_streak=reading_journal_streak_view(app_reading_journal_model(),app_reading_journal_today());
    memset(s_weather_tomorrow,0,sizeof(s_weather_tomorrow));s_widget_dirty=0;
    if(app_home_has_widget(APP_HOME_WIDGET_WEATHER)){(void)ui_weather_prepare();ui_weather_sync(app_weather_view(),app_weather_now());}
    else ui_weather_release_backgrounds();
    mini_cancel();
    if(app_home_has_widget(APP_HOME_WIDGET_MINI_LIBRARY))home_library_enter();
    home_cover_generation_begin();
    (void)ctx;s_clock_pending=false;s_press_pending=false;
    s_home_force_full_once=app_settings_home_full_refresh();avatar_prepare_state();
    ui_header_bg_sync();
    s_cover_next=0;s_cover_waiting=false;
    // 续读组件未启用时，不让它的书源和书摘读取挡住首页首帧。
    // An unused resume widget must not block the first Home frame on sources or excerpts.
    if(!app_home_has_widget(APP_HOME_WIDGET_READING)) {
        s_scan_pending=false;
        rp_boot_mark("scan");rp_boot_mark("excerpt");
        return;
    }
    const uint32_t progress_revision=book_progress_revision();
    board_sd_info_t sd={0};esp_err_t error=board_sd_get_info(&sd);
    bool same=s_books_cache_valid&&error!=ESP_ERR_NOT_FINISHED&&s_cached_store_revision==book_store_revision()&&
        s_cached_sd_present==sd.present&&s_cached_sd_mounted==sd.mounted&&!strcmp(s_cached_books_dir,app_settings_books_dir());
    char last[BOOK_STORE_PATH_MAX]={0};book_progress_last_path(last,sizeof(last));
    bool changed=strcmp(last,s_cached_last_path);
    if(same&&!changed){if(s_cached_progress_revision!=progress_revision)refresh_progress();s_scan_pending=false;}
    else {
        memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));s_scan_pending=!same;
        if(s_scan_pending) board_sd_start_probe();
        scan_books();
        if(same||error!=ESP_ERR_NOT_FINISHED)remember_scan_state(&sd);
    }
    if(!same||changed)restore_cover_cache();
    rp_boot_mark("scan");
    s_cached_progress_revision=progress_revision;
    refresh_excerpt();
    rp_boot_mark("excerpt");
}
static void on_media_lost(app_ctx_t *ctx) {
    s_pending_open_path[0] = 0;
    (void)ctx;clear_cover_cache();memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));
    mini_cancel();home_library_media_lost();
    s_books_cache_valid=false;s_excerpt[0]=0;s_avatar_ready=s_avatar_pending=false;
}
static void on_media_ready(app_ctx_t *ctx) {(void)ctx;s_pending_open_path[0]=0;s_books_cache_valid=false;s_scan_pending=app_home_has_widget(APP_HOME_WIDGET_READING);avatar_prepare_state();ui_header_bg_sync();if(app_home_has_widget(APP_HOME_WIDGET_WEATHER))ui_weather_sync(app_weather_view(),app_weather_now());home_library_invalidate();}
static bool home_book_work_running(void) {
    return home_library_scan_running() || book_cover_jobs_running();
}
static bool home_book_work_busy(void) {
    return app_home_has_widget(APP_HOME_WIDGET_MINI_LIBRARY) && home_book_work_running();
}
static bool open_home_book(app_ctx_t *ctx, const char *path) {
    if (!app_book_request_open_from_home(path)) return false;
    s_manual_refresh_pending = false;
    mini_cancel();
    ui_nav_request(ctx, 1);
    return true;
}
static bool request_home_book(app_ctx_t *ctx, const char *path) {
    if (s_pending_open_path[0]) return true;
    if (!path[0]) return false;
    if (!home_book_work_busy()) return open_home_book(ctx, path);
    const size_t length = strlen(path);
    if (length >= sizeof(s_pending_open_path)) return false;
    // 保存点中的书，不借用书匣；取消协作任务后由 tick 等它们归还，手势回调不等待。
    // Own the tapped path; request cooperative cancellation and let the tick drain workers without blocking input.
    memcpy(s_pending_open_path, path, length + 1);
    s_manual_refresh_pending = false;
    mini_cancel();
    home_library_pause();
    if (s_cover_generation) book_cover_jobs_cancel(s_cover_generation);
    s_cover_generation = 0;
    s_cover_next = 0;
    return true;
}
static app_redraw_t on_manual_refresh(app_ctx_t *ctx) {
    (void)ctx;
    // 目录与共用封面队列只由 UI 投递；在途任务归还后即可安全推屏，不必等整批封面。
    // Only the UI queues scans and shared cover work; refresh once in-flight work drains, not after the whole deck loads.
    if (s_pending_open_path[0]) return APP_REDRAW_NONE;
    s_manual_refresh_pending = home_book_work_busy();
    return s_manual_refresh_pending ? APP_REDRAW_NONE : APP_REDRAW_FULL;
}
static app_redraw_t on_tick(app_ctx_t *ctx) {
    if(ctx->consumed||(ctx->touch&&ctx->touch->touched))return APP_REDRAW_NONE;
    if (s_pending_open_path[0]) {
        if (home_book_work_running()) return APP_REDRAW_NONE;
        const bool opening = open_home_book(ctx, s_pending_open_path);
        s_pending_open_path[0] = 0;
        return opening ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
    }
    // 挂起的全刷优先于本轮的后台投递；等待期间主循环仍处理输入与导航。
    // Drain before submitting more work; the app loop keeps handling input and navigation while waiting.
    if (s_manual_refresh_pending) return on_manual_refresh(ctx);
    // 后台书目扫描或封面任务可能读取内部 Flash（NVS / /flash），运行期间暂缓首页异步推屏与新投递，避免关缓存打断 EPD 扫描。
    // Background catalog scans and cover workers may read internal flash (NVS / /flash); defer async redraws and new jobs until they exit so cache-off reads never collide with EPD scans.
    if (home_book_work_running()) return APP_REDRAW_NONE;
    const bool background_ready=ctx->now_ms>=s_background_after_ms &&
        ctx->now_ms-ctx->last_input_ms>=HOME_BACKGROUND_QUIET_MS;
    if(app_home_has_widget(APP_HOME_WIDGET_MINI_LIBRARY)&&s_mini_motion&&ctx->now_ms>=s_mini_due) {
        if(s_mini_motion!=MINI_WAIT)return redraw_widgets(APP_HOME_WIDGET_MINI_LIBRARY);
        if(home_library_poll()) {s_mini_motion=MINI_OPEN;s_mini_step=1;return redraw_widgets(APP_HOME_WIDGET_MINI_LIBRARY);}
        if(ctx->request_app || home_book_work_running())return APP_REDRAW_NONE;
    }
    bool journal_changed=app_reading_journal_poll();
    if(app_home_streak_visible()) {
        reading_streak_view_t streak=reading_journal_streak_view(app_reading_journal_model(),app_reading_journal_today());
        if(s_streak.valid!=streak.valid||s_streak.days!=streak.days||
           memcmp(s_streak.dates,streak.dates,sizeof(streak.dates))||
           memcmp(s_streak.milliseconds,streak.milliseconds,sizeof(streak.milliseconds))) {s_streak=streak;s_streak_pending=true;}
    } else s_streak_pending=false;
    if(journal_changed)(void)redraw_widgets(APP_HOME_WIDGET_JOURNAL);
    if(s_streak_pending){s_clock_pending=false;s_area=ui_reading_streak_area();return APP_REDRAW_AREA;}
    if(s_widget_dirty) {
        for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot)if(s_widget_dirty&(1u<<slot))s_area=home_region(slot);
        return APP_REDRAW_AREA;
    }
    if(background_ready&&app_home_has_widget(APP_HOME_WIDGET_WEATHER)&&app_weather_poll(true)) {
        ui_weather_sync(app_weather_view(),app_weather_now());
        app_redraw_t weather=redraw_widgets(APP_HOME_WIDGET_WEATHER);
        if(weather!=APP_REDRAW_NONE)return weather;
    }
    if(app_home_has_widget(APP_HOME_WIDGET_WEATHER)&&ui_weather_poll(app_weather_view(),app_weather_now())) {
        app_redraw_t weather=redraw_widgets(APP_HOME_WIDGET_WEATHER);
        if(weather!=APP_REDRAW_NONE)return weather;
    }
    if(background_ready&&app_home_has_widget(APP_HOME_WIDGET_WEATHER))
        ui_weather_prefetch(app_weather_view(),app_weather_now());
    if(s_scan_pending) {
        board_sd_info_t info={0};if(board_sd_get_info(&info)==ESP_ERR_NOT_FINISHED)return APP_REDRAW_NONE;
        s_scan_pending=false;
        if(info.mounted) {
            home_cover_generation_begin();
            memset(&s_current,0,sizeof(s_current));memset(s_recent,0,sizeof(s_recent));s_cover_next=0;
            scan_books();restore_cover_cache();remember_scan_state(&info);refresh_excerpt();avatar_prepare_state();
            return APP_REDRAW_PAGE;
        }remember_scan_state(&info);
    }
    if(s_avatar_pending) {
        ui_avatar_state_t state=ui_avatar_poll(s_avatar_path,60,s_avatar);
        s_avatar_pending=state==UI_AVATAR_PENDING;
        s_avatar_ready=state==UI_AVATAR_READY;
        if(s_avatar_ready){s_area=(EpdRect){588,88,60,60};return APP_REDRAW_AREA;}
    }
    if(s_cover_next==0&&app_home_has_widget(APP_HOME_WIDGET_READING)){
        s_cover_next=1;home_book_t *b=featured();
        if(b->path[0]&&!b->cover){
            int slot=b==&s_current?0:(int)(b-s_recent)+1;
            if(load_cover(b,slot))return redraw_widgets(APP_HOME_WIDGET_READING);
            // 续读封面在途时同轮不再启动迷你书库扫描或触发其他异步推屏。
            // While the resume cover job is in flight, do not launch mini-library scans or other async redraws in the same tick.
            if(s_cover_waiting){s_cover_next=0;return APP_REDRAW_NONE;}
        }
    }
    const bool mini_ready=ctx->now_ms>=s_mini_after_ms && ctx->now_ms-ctx->last_input_ms>=HOME_MINI_QUIET_MS;
    if(mini_ready&&app_home_has_widget(APP_HOME_WIDGET_MINI_LIBRARY)&&s_mini_motion==MINI_IDLE) {
        if(!s_cover_generation||home_library_needs_generation())home_cover_generation_begin();
        if(home_library_poll())return redraw_widgets(APP_HOME_WIDGET_MINI_LIBRARY);
        if(ctx->request_app || home_book_work_running())return APP_REDRAW_NONE;
    }
    if(ui_header_bg_poll()) return APP_REDRAW_PAGE;
    if(ui_nav_clock_minute()!=s_clock_minute) {
        s_clock_pending=true;s_area=(EpdRect){24,18,156,44};return APP_REDRAW_AREA;
    }
    return APP_REDRAW_NONE;
}
static bool hit(EpdRect r,int x,int y) {return x>=r.x&&x<r.x+r.width&&y>=r.y&&y<r.y+r.height;}
static EpdRect control(int x,int y) {
    for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot)
        if(app_home_component_at(slot)==APP_HOME_WIDGET_READING&&featured()->path[0]&&hit(continue_card_hit_rect(slot),x,y))return continue_card_rect(slot);
    return(EpdRect){0};
}
static app_redraw_t on_gesture(app_ctx_t *ctx,const ui_gesture_event_t *ev) {
    if (ev->type == UI_GESTURE_PRESS) {
        s_pressed = control(ev->x0, ev->y0);
        // 只略过屏幕反馈，松手仍按相同热区开书。
        // Skip only the display feedback; tapping the same target still opens the book on release.
        s_press_pending = s_pressed.width > 0 && !s_pending_open_path[0] && !home_book_work_running();
        if (!s_press_pending) return APP_REDRAW_NONE;
        s_area = control_feedback_area(s_pressed);
        return APP_REDRAW_AREA;
    }
    bool restore=s_press_pending;
    if(ev->type==UI_GESTURE_MOVE) {
        unsigned slot=s_pressed.y==home_region(APP_HOME_SLOT_BOTTOM).y?APP_HOME_SLOT_BOTTOM:APP_HOME_SLOT_TOP;
        if(s_press_pending&&!hit(continue_card_hit_rect(slot),ev->x,ev->y)){s_press_pending=false;s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}
        return APP_REDRAW_NONE;
    }
    s_press_pending=false;
    if(ev->type==UI_GESTURE_LONG_PRESS&&
       hit((EpdRect){0,HOME_REGION_TOP,684,UI_NAV_TOP-HOME_REGION_TOP},ev->x0,ev->y0)) {
        app_components_open(ctx,false);return APP_REDRAW_NONE;
    }
    if(ev->type==UI_GESTURE_SWIPE_L||ev->type==UI_GESTURE_SWIPE_R) {
        for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot)
            if(app_home_component_at(slot)==APP_HOME_WIDGET_MINI_LIBRARY&&hit(home_region(slot),ev->x0,ev->y0)) {
                home_library_view_t v=home_library_view();
                if(v.count>1 && s_mini_motion!=MINI_CLOSE && s_mini_motion!=MINI_WAIT)
                    return mini_select((v.selected+v.count+(ev->type==UI_GESTURE_SWIPE_L?1:-1))%v.count);
                return APP_REDRAW_NONE;
            }
    }
    if(ev->type!=UI_GESTURE_TAP) {if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}return APP_REDRAW_NONE;}
    int x=ev->x0,y=ev->y0;
    int tab=y>=UI_NAV_TOP?ui_nav_hit(x,y):-1;if(tab>=0){ui_nav_request(ctx,tab);return APP_REDRAW_NONE;}
    if(control(x,y).width) {
        home_book_t *b=featured();
        if(request_home_book(ctx,b->path))return APP_REDRAW_NONE;
        if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}
        return APP_REDRAW_NONE;
    }
    if(hit((EpdRect){588,88,60,60},x,y)){ui_nav_request(ctx,3);return APP_REDRAW_NONE;}
    for(unsigned slot=0;slot<APP_HOME_SLOT_COUNT;++slot) {
        EpdRect region=home_region(slot);
        if(!hit(region,x,y))continue;
        if(app_home_component_at(slot)==APP_HOME_WIDGET_MINI_LIBRARY) {
            home_library_view_t v=home_library_view();
            ui_mini_hit_t action=ui_mini_library_hit(region,&v,x,y);
            if(action.action==UI_MINI_RANDOM||action.action==UI_MINI_RECENT) {
                bool recent=action.action==UI_MINI_RECENT;
                if(recent==v.recent)return APP_REDRAW_NONE;
                mini_cancel();
                if(home_library_recent(recent)){s_mini_motion=MINI_OPEN;s_mini_step=1;}
                return redraw_widgets(APP_HOME_WIDGET_MINI_LIBRARY);
            }
            if(s_mini_motion==MINI_CLOSE||s_mini_motion==MINI_WAIT)return APP_REDRAW_NONE;
            if(action.action==UI_MINI_SELECT)return mini_select(action.index);
            if(action.action==UI_MINI_SHUFFLE) {s_mini_motion=MINI_CLOSE;s_mini_step=1;return redraw_widgets(APP_HOME_WIDGET_MINI_LIBRARY);}
            if(action.action==UI_MINI_OPEN && v.count) (void)request_home_book(ctx,v.books[v.selected].path);
            return APP_REDRAW_NONE;
        }
        if(app_home_component_at(slot)==APP_HOME_WIDGET_JOURNAL) {
            int picked_style=ui_reading_journal_widget_style_hit(region,x,y);
            if(picked_style>=0) {
                (void)app_home_set_stats_style((uint8_t)picked_style);
                return redraw_widgets(APP_HOME_WIDGET_JOURNAL);
            }
            app_reading_journal_open(ctx);return APP_REDRAW_NONE;
        }
        if(app_home_component_at(slot)!=APP_HOME_WIDGET_WEATHER) {
            if(app_home_component_at(slot)==APP_HOME_WIDGET_EMPTY&&hit((EpdRect){608,region.y+14,52,48},x,y)){app_components_open(ctx,false);return APP_REDRAW_NONE;}
            continue;
        }
        ui_weather_action_t action=ui_weather_hit(region,x,y);
        if(action==UI_WEATHER_SETTINGS){app_components_open(ctx,false);return APP_REDRAW_NONE;}
        if(action==UI_WEATHER_CITY){app_components_open(ctx,true);return APP_REDRAW_NONE;}
        if(action==UI_WEATHER_TODAY||action==UI_WEATHER_TOMORROW) {
            s_weather_tomorrow[slot]=action==UI_WEATHER_TOMORROW;
            ui_weather_ensure_day(app_weather_view(),app_weather_now(),s_weather_tomorrow[slot]);
            s_area=region;s_widget_dirty=1u<<slot;
            return home_book_work_running() ? APP_REDRAW_NONE : APP_REDRAW_AREA;
        }
        if(action==UI_WEATHER_REFRESH) {
            (void)app_weather_request(APP_WEATHER_FETCH,NULL);
            return redraw_widgets(APP_HOME_WIDGET_WEATHER);
        }
    }
    if(restore){s_area=control_feedback_area(s_pressed);return APP_REDRAW_AREA;}return APP_REDRAW_NONE;
}

static bool no_menu_handle(app_ctx_t *ctx) {(void)ctx;return false;}
static app_horizontal_zone_t horizontal_zone(app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    for (unsigned slot = 0; slot < APP_HOME_SLOT_COUNT; ++slot) {
        app_home_widget_t widget = app_home_component_at(slot);
        if (widget == APP_HOME_WIDGET_READING && featured()->path[0] && hit(reading_cover_rect(slot), x, y))
            return APP_HORIZONTAL_LOCAL;
        if (widget != APP_HOME_WIDGET_MINI_LIBRARY) continue;
        home_library_view_t view = home_library_view();
        ui_mini_action_t hit = ui_mini_library_hit(home_region(slot), &view, x, y).action;
        if (hit == UI_MINI_SELECT || hit == UI_MINI_OPEN) return APP_HORIZONTAL_LOCAL;
    }
    return APP_HORIZONTAL_DEFAULT;
}
static bool main_page_visible(app_ctx_t *ctx) {(void)ctx;return true;}
static display_rect_t area_hint(app_ctx_t *ctx) {(void)ctx;return display_rect_from_epd(s_area);}
static void home_before_lock(app_ctx_t *ctx) {
    (void)ctx;
    s_manual_refresh_pending = false;
    s_pending_open_path[0] = 0;
    mini_cancel();
    home_library_pause();
    app_weather_cancel();
    (void)app_reading_journal_flush();
}
static void home_exit(app_ctx_t *ctx){
    home_before_lock(ctx);
    home_library_leave();
    // 离页前限时等待已取消的后台任务退出当前 Flash/NVS 读取，避免撞上切页扫描。
    // Briefly drain cancelled background workers before exit so residual flash/NVS reads never collide with the transition scan.
    (void)home_library_quiesce(250);
    ui_weather_release();
    book_cover_jobs_cancel(s_cover_generation);
    (void)book_cover_jobs_quiesce(250);
    s_cover_generation=0;
    s_cover_waiting=false;
}
const app_desc_t app_dashboard={
    .title="首页 Home",.detail="继续阅读",.enter_full=false,.owns_keys=true,.menu_handle_enabled=no_menu_handle,
    .horizontal_zone=horizontal_zone,.main_page_visible=main_page_visible,.on_enter=on_enter,.on_exit=home_exit,.on_before_lock=home_before_lock,.on_media_lost=on_media_lost,.on_media_ready=on_media_ready,
    .render=render,.present=present,.on_manual_refresh=on_manual_refresh,.on_tick=on_tick,.on_gesture=on_gesture,.area_hint=area_hint,
};
