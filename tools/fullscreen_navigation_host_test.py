"""逐层返回真实阅读面板，不依赖可配置按键。/ Exercise real reader Back transitions independently of key bindings."""
from pathlib import Path
import subprocess
import tempfile
from reader_title_style_preview import enum_block, function

ROOT = Path(__file__).resolve().parents[1]
BOOK = ROOT / 'main/apps/app_book.c'
unit = '''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef struct { int target; } app_ctx_t;
typedef enum { APP_REDRAW_NONE, APP_REDRAW_AREA, APP_REDRAW_PAGE } app_redraw_t;
typedef struct {app_redraw_t redraw; bool accepted;} app_back_result_t;
'''
unit += enum_block(BOOK, 'SHELF', 'book_view_t') + enum_block(BOOK, 'READER_PANEL_NONE', 'reader_panel_t')
unit += '''
enum { CATEGORY_IDLE };
static struct {int command;} s_category_ui;
static book_view_t s_view;
static reader_panel_t s_reader_panel;
static int s_reader_slider;
static bool s_open_error[1], s_shelf_categories, s_shelf_selecting, s_clear_confirm, s_batch_confirm, s_initials_open;
static bool s_toc_jump_open,s_toc_jump_drag,s_text,s_bookmark_delete_confirm,s_bookmark_delete_error;
static bool s_bookmark_edit,s_reader_tools_toggle,s_landscape_notice_open,landscape_confirmed;
static struct {bool active;} s_dictionary_selection;
static void cancel_auto_resume(void){} static void reader_indent_hold_cancel(void){}
static void invalidate_prep(void){} static void clear_selection(void){} static void bookmark_selection_clear(void){}
static void shelf_initials_close(void){s_initials_open=false;}
static bool shelf_filter_active(void){return false;}
static void shelf_initials_clear(app_ctx_t *ctx){(void)ctx;}
static unsigned bookmark_refreshes;static bool bookmark_refreshed_titles;
typedef int reader_session_t;
static reader_session_t s_reader_session;
static void bookmark_sheet_refresh(const reader_session_t *session,bool titles){
 assert(session==&s_reader_session);++bookmark_refreshes;bookmark_refreshed_titles=titles;
}
static unsigned bg_sheet_closed;
static void ui_reader_bg_sheet_close(void){++bg_sheet_closed;}
typedef enum { UI_PRESET_MODAL_NONE, UI_PRESET_MODAL_ACTIONS, UI_PRESET_MODAL_CONFIRM_REPLACE, UI_PRESET_MODAL_CONFIRM_DELETE } ui_preset_modal_t;
static ui_preset_modal_t s_preset_modal;
static int s_preset_modal_slot = -1;
static unsigned presets_reset_calls;
static void reader_presets_reset_state(bool clear_cache){(void)clear_cache;s_preset_modal=UI_PRESET_MODAL_NONE;s_preset_modal_slot=-1;++presets_reset_calls;}
static bool book_shelf_categories_menu_is_open(bool *v){return *v;}
static void book_shelf_categories_menu_close(bool *v){*v=false;}
static void set_reader_view(book_view_t v){s_view=v;}
static void ui_nav_request(app_ctx_t *ctx,int tab){assert(ctx->target==-1);ctx->target=tab;}
static unsigned opening_cancels;
static app_redraw_t reader_open_cancel(app_ctx_t *ctx){assert(ctx->target==-1);++opening_cancels;s_view=SHELF;return APP_REDRAW_PAGE;}
static app_redraw_t dismiss_open_error(void){s_open_error[0]=false;return APP_REDRAW_PAGE;}
static app_redraw_t dictionary_dismiss(void){s_dictionary_selection.active=false;return APP_REDRAW_PAGE;}
typedef struct{bool active;}reader_sweep_t;
static reader_sweep_t s_sweep;
static bool s_sweep_confirm;
static app_redraw_t sweep_cancel_confirm(app_ctx_t *ctx){(void)ctx;s_sweep_confirm=false;return APP_REDRAW_PAGE;}
static app_redraw_t reader_landscape_notice_dismiss(app_ctx_t *ctx,bool confirm){(void)ctx;s_landscape_notice_open=false;landscape_confirmed=confirm;return APP_REDRAW_PAGE;}
static app_redraw_t shelf_back_level(app_ctx_t *ctx){(void)ctx;assert(false);return APP_REDRAW_NONE;}
typedef struct { int x,y,width,height; } EpdRect;
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216
typedef enum { BOOK_TOC_TAB_CHAPTERS = 0, BOOK_TOC_TAB_BOOKMARKS = 1, BOOK_TOC_TAB_HIGHLIGHTS = 2 } book_toc_tab_t;
static book_toc_tab_t s_toc_tab;
static EpdRect s_area;
static bool s_toc_partial_pending;
static bool s_chapter_scrubber_open,s_chapter_scrubber_dragging,s_chapter_scrubber_preview_painted,s_chapter_scrubber_feedback_pending,s_chapter_scrubber_feedback_settle;
static int64_t s_chapter_scrubber_next_preview_ms;
static app_redraw_t toc_request_partial(EpdRect area){s_area=area;s_toc_partial_pending=true;return APP_REDRAW_AREA;}
'''
unit += function('reader_bookmarks_back', BOOK.with_name('reader_bookmarks_panel.c')) + '\n'
unit += function('reader_presets_back', BOOK.with_name('reader_presets_panel.c')) + '\n'
# 与面板路由一起运行真实的选择器关闭动作。/ Exercise the real picker dismissal through the page route.
unit += 'static struct { bool picker; } s_grid;\n'
unit += function('reader_controls_grid_back', BOOK.with_name('reader_controls_settings.c')) + '\n'
unit += 'static struct { bool editing, confirm, delete_error; } s_list;\nstatic void annotation_selection_clear(void){}\nstatic void annotation_view_refresh(const void *s){(void)s;}\n'
unit += function('reader_annotations_list_back', BOOK.with_name('reader_annotations.c')) + '\n'
for name in ('reader_chapter_scrubber_reset', 'toc_unwind_local', 'toggle_reader_tools_panel', 'book_edge_back'):
    unit += function(name, BOOK) + '\n'
unit += '''
static app_redraw_t expect_back(app_ctx_t *ctx, bool accepted) {
    app_back_result_t back = book_edge_back(ctx); assert(back.accepted == accepted); return back.redraw;
}
int main(void) {
    app_ctx_t ctx={.target=-1}; s_view=READING; s_reader_panel=READER_PANEL_KEY_PICKER;
    reader_panel_t chain[]={READER_PANEL_KEY_SETTINGS,READER_PANEL_REFRESH_SETTINGS,READER_PANEL_TOOLS,READER_PANEL_NONE};
    for(unsigned i=0;i<sizeof(chain)/sizeof(*chain);++i){
        assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_reader_panel==chain[i] && ctx.target==-1);
    }
    assert(s_reader_tools_toggle && expect_back(&ctx,true)==APP_REDRAW_NONE && ctx.target==0);
    // 展开的章内进度条边缘返回先折回跳章栏，再次返回才收起工具栏。
    // Edge Back collapses the expanded chapter scrubber first, then closes the toolbar on the next Back.
    ctx.target=-1;s_reader_panel=READER_PANEL_TOOLS;s_chapter_scrubber_open=true;s_reader_tools_toggle=false;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && !s_chapter_scrubber_open && s_reader_panel==READER_PANEL_TOOLS && s_reader_tools_toggle);
    s_reader_tools_toggle=false;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_NONE && s_reader_tools_toggle);
    ctx.target=-1;s_landscape_notice_open=true;landscape_confirmed=true;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && !s_landscape_notice_open && !landscape_confirmed && ctx.target==-1);
    s_reader_panel=READER_PANEL_RULE_SETTINGS;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_FONT_SETTINGS);
    s_reader_panel=READER_PANEL_BOOK_DISPLAY;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_FONT_SETTINGS);
    ctx.target=-1;s_reader_panel=READER_PANEL_TAP_GRID;s_grid.picker=true;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && !s_grid.picker && s_reader_panel==READER_PANEL_TAP_GRID);
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_TURN_SETTINGS);
    s_reader_panel=READER_PANEL_BACKGROUND;bg_sheet_closed=0;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_MORE && bg_sheet_closed==1);
    s_reader_panel=READER_PANEL_TYPOGRAPHY_PRESETS;s_preset_modal=UI_PRESET_MODAL_CONFIRM_DELETE;s_preset_modal_slot=2;presets_reset_calls=0;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_preset_modal==UI_PRESET_MODAL_ACTIONS && s_reader_panel==READER_PANEL_TYPOGRAPHY_PRESETS);
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_preset_modal==UI_PRESET_MODAL_NONE && s_preset_modal_slot==-1 && s_reader_panel==READER_PANEL_TYPOGRAPHY_PRESETS);
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_reader_panel==READER_PANEL_FONT_SETTINGS && presets_reset_calls==1);
    s_view=TOC;s_toc_tab=BOOK_TOC_TAB_CHAPTERS;s_toc_jump_open=s_toc_jump_drag=s_text=true;
    assert(expect_back(&ctx,true)==APP_REDRAW_AREA && !s_toc_jump_open && !s_toc_jump_drag && s_view==TOC);
    s_toc_tab=BOOK_TOC_TAB_BOOKMARKS;s_bookmark_edit=s_bookmark_delete_confirm=true;
    assert(expect_back(&ctx,true)==APP_REDRAW_AREA && !s_bookmark_delete_confirm && s_bookmark_edit && s_view==TOC);
    assert(bookmark_refreshes==1 && !bookmark_refreshed_titles);
    assert(expect_back(&ctx,true)==APP_REDRAW_AREA && !s_bookmark_edit && s_view==TOC);
    assert(bookmark_refreshes==2 && bookmark_refreshed_titles);
    s_toc_tab=BOOK_TOC_TAB_HIGHLIGHTS;s_list.editing=s_list.confirm=true;
    assert(expect_back(&ctx,true)==APP_REDRAW_AREA && !s_list.confirm && s_list.editing && s_view==TOC);
    assert(expect_back(&ctx,true)==APP_REDRAW_AREA && !s_list.editing && s_view==TOC);
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_view==READING && s_reader_panel==READER_PANEL_TOOLS);
    s_view=SHELF;s_shelf_categories=s_shelf_selecting=true;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && !s_shelf_categories && s_shelf_selecting);
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && !s_shelf_selecting);
    assert(expect_back(&ctx,false)==APP_REDRAW_NONE && ctx.target==-1);
    s_view=OPENING;
    assert(expect_back(&ctx,true)==APP_REDRAW_PAGE && s_view==SHELF && opening_cancels==1 && ctx.target==-1);
    s_view=CATEGORIES; s_category_ui.command=1;
    assert(expect_back(&ctx,false)==APP_REDRAW_NONE && ctx.target==-1);
    puts("PASS: one-layer reader back, nested pickers, bookmark origin, TOC, shelf root and body-to-home");
}
'''
with tempfile.TemporaryDirectory(dir=ROOT/'build') as tmp:
    src = Path(tmp)/'reader.c'; exe = Path(tmp)/'reader'; src.write_text(unit)
    subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(src),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
