/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 页面共用的排版常量与绘制原语。每个 demo 页只依赖这一层，不互相引用。
 *
 * Shared layout constants and drawing primitives. Each demo page depends
 * only on this layer and does not include another page.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "epdiy.h"
#include "fallback.h"
#include "../assets/ui_icons.h"

#ifdef __cplusplus
extern "C" {
#endif

// 屏幕逻辑尺寸（竖屏）。布局常量都从这两个数推，换屏只要改这里。
// Logical screen size (portrait). Layout constants derive from these two; change them for a new panel.
#define UI_LOCK_WIDTH 684
#define UI_LOCK_HEIGHT 1216

// 页内手势及局部定稿阈值，真机调优时同步 INTERACTION.md。
// Page gesture and region-settling thresholds; update INTERACTION.md when tuning on hardware.
#define UI_LONG_PRESS_MS 500
#define UI_SWIPE_MIN_PX 120
#define UI_TOUCH_SLOP_PX 24
#define UI_SETTLE_IDLE_MS 2000
#define UI_SETTLE_DU_MAX 6

// 字号是字形的像素高。这块屏像素密度接近手机，正文低于 36px 在正常观看距离就看
// 不清了，所以正文取 40px；一行只放一组标签和数值，40px 也铺得开 604 的内容宽度。
// 字段特别多的地方用 _SM 那一档走双列紧凑行，靠对齐和分隔线保证可读，而不是缩字号。
// Font sizes are glyph pixel heights. This panel is phone-dense; body text below
// 36px is hard to read at a normal viewing distance, so body is 40px. One
// label/value pair also fits the 604px content width at 40px. Dense pages use
// the _SM pair in two columns and stay readable via alignment and rules, not a
// smaller size.
#define UI_PX_TITLE 60
#define UI_PX_SUB 30
#define UI_PX_SECTION 30
#define UI_PX_LABEL 40
#define UI_PX_VALUE 40
#define UI_PX_LABEL_SM 28
#define UI_PX_VALUE_SM 34
#define UI_PX_BODY 38
#define UI_PX_CAPTION 28
// 底栏三格时每格只有 157px，按钮字号压到 34 才放得下「复位触摸」这种四字标签。
// A 3-cell bar is 157px per cell; 34px is what fits a four-character label such as 「复位触摸」.
#define UI_PX_BTN 34
#define UI_PX_HERO 92

// 全页共用的排版：边距、间距、按钮、键值行。/ Shared page metrics: margins, gaps, buttons, key-value rows.
#define UI_MARGIN 40
#define UI_GAP 12
#define UI_PAD 16
#define UI_BTN_RADIUS 14
#define UI_CHIP_RADIUS 8
#define UI_BTN_H 84
#define UI_ROW_H 68
#define UI_ROW_H_SM 58
#define UI_SECTION_GAP 28

// ui_draw_section() 占掉的高度：标题字号 + 到分隔线的 8 + 线到首行的 10。
// Height taken by ui_draw_section(): title size + 8 to the rule + 10 to the first row.
#define UI_SEC_HEAD (UI_PX_SECTION + 18)

// 固定页眉带：所有页的标题、副标题、分隔线都在同一组 y 上，翻页时标题不跳。
// Fixed header band: title, subtitle and rule share the same y so they do not jump on page change.
#define UI_HEADER_TITLE_Y 32
#define UI_HEADER_SUB_Y 104
#define UI_HEADER_RULE_Y 152
#define UI_CONTENT_TOP 176

// 底栏贴屏幕下沿，右端固定留给菜单按钮，两者同高同基线。
// Bottom bar sits on the lower edge; the right cell is reserved for the menu button. Same height and baseline.
#define UI_BAR_H 96
#define UI_BAR_MARGIN 24
#define UI_BAR_TOP (UI_LOCK_HEIGHT - UI_BAR_MARGIN - UI_BAR_H)
#define UI_CONTENT_BOTTOM (UI_BAR_TOP - 20)

// 菜单按钮是底栏最右一格，箭头向上表示能打开全屏一级菜单。
// The menu button is the rightmost bar cell; an up arrow means the root menu can open.
#define UI_MENU_BTN_SIZE UI_BAR_H

// epdiy 图形接口取 8 位灰度（仅高 4 位有效），字体属性取 4 位灰度，两者不可混用。
// epdiy graphics uses 8-bit gray (high nibble only); font attrs use 4-bit gray. Do not mix them.
#define UI_GRAY_WHITE 0xFF
#define UI_GRAY_LIGHT 0x90
#define UI_GRAY_BLACK 0x00
#define UI_INK_WHITE 15
#define UI_INK_BLACK 0

/// 控件目标仅用黑、固定灰和白；图片、亚克力与抗锯齿不作最终量化。
/// Controls target black, one fixed gray and white; never quantize final artwork, acrylic or antialiasing.
static inline uint8_t ui_control_gray(uint8_t gray) {
    return gray < 0x80 ? UI_GRAY_BLACK : gray >= 0xF0 ? UI_GRAY_WHITE : UI_GRAY_LIGHT;
}

/// 在现有画面上绘制半透明、轻度模糊的灰阶挡板。/ Draw a translucent, softly blurred grayscale guard over the existing image.
void ui_draw_acrylic_guard(uint8_t *framebuffer, EpdRect rect);
void ui_draw_frosted_pocket(uint8_t *framebuffer, EpdRect rect);

/// 文字按「行的上沿」定位，基线由字号推出，调用处不用再算 ascender。
/// Text is placed by the top of the line; the baseline comes from the size so callers skip the ascender.
/// 系统页面字号放大 1.2 倍；阅读正文保持原字号。/ Enlarge system text by 1.2x while preserving reader text size.
void ui_text_set_system_scale(bool enabled);
/// 按给定对齐及反色绘制引导文案；自选字库不完整时回退。/ Fit setup copy with alignment and contrast, falling back for missing glyphs.
void ui_setup_text_box(uint8_t *fb, EpdRect box, int px, const char *text, enum EpdFontFlags align, bool inverted);
void ui_text_set_system_font(bool enabled);
/// 阅读设置使用临时选中的系统字库测量和绘制，离开面板绘制时关闭。/ Use the selected panel face for metrics and paint only during a reader UI pass.
void ui_text_set_reader_panel_font(bool enabled);
int ui_text_effective_px(int px);
/// 已缩放字号的墨迹纵向区间 [top,end)，相对 ui_text 的行顶或 ui_text_fixed_vc 的中心。
/// Vertical ink bounds [top,end) at an already-scaled size relative to ui_text's line top or ui_text_fixed_vc's center.
void ui_text_ink_y_px(int px, const char *text, bool centered, int *top, int *end);
/// 按当前语言和字面收紧已缩放的字号；等价控件可依次取共同字号。
/// Fit an already-scaled size using the localized face metrics; fold over peers for a shared size.
int ui_text_fit_px(int px, int width_limit, int height_limit, const char *text);
/// 按系统字号绘制单行文字，按字形真实边界适配控件；不打开第二份字体。
/// Scale one line to the UI preference, fitting native glyphs within a control without loading another face.
void ui_text_box(uint8_t *fb, EpdRect box, int px, const char *text,
                 enum EpdFontFlags align, bool inverted);
/// 同 ui_text_box 的字号、对齐和字库选择，仅绘制黑白像素。/ Match ui_text_box sizing, alignment and face selection, using binary pixels.
void ui_text_box_bw(uint8_t *fb, EpdRect box, int px, const char *text,
                    enum EpdFontFlags align, bool inverted);
/// 过长的文件名等数值按完整 UTF-8 字符加省略号，保留可读字号。
/// Ellipsize long filenames and other values at UTF-8 boundaries to retain a readable size.
void ui_text_value_box(uint8_t *fb, EpdRect box, int px, const char *text,
                       enum EpdFontFlags align, bool inverted);
/// 灰阶图片在绘制时增强明暗差，原始缓存保持不变。/ Increase image contrast at draw time without altering cached pixels.
uint8_t ui_contrast_gray(uint8_t gray);
/// 按逻辑旋转坐标读取当前帧，返回0..15灰阶；调用方保证坐标有效。/ Read the rotated frame at valid logical coordinates, returning gray level 0..15.
uint8_t ui_read_pixel(const uint8_t *framebuffer,int x,int y);
/// 将已画图片区域转为稳定黑白点阵，仅由本地主页面测试调用。/ Convert a painted image region to stable black/white dots; used only by the local main-page trial.
void ui_image_bw_rect(uint8_t* fb, EpdRect rect);
/// 亚克力最终合成区转换为稳定的一像素细点阵，裁剪到屏幕；调用者限定快刷书架。/ Convert the final acrylic composition to stable one-pixel dots, clipped to the screen; callers restrict this to fast shelves.
void ui_acrylic_bw_rect(uint8_t* fb, EpdRect rect);
void ui_text(
    uint8_t* framebuffer, int x, int y_top, int px, const char* text,
    enum EpdFontFlags align, bool inverted
);
/// Draw UI metadata at the exact requested size, independent of the global UI-size preference.
/// 按指定像素字号绘制系统信息，不受全局系统字号设置影响。
void ui_text_fixed(
    uint8_t* framebuffer, int x, int y_top, int px, const char* text,
    enum EpdFontFlags align, bool inverted
);
int ui_text_fixed_width_px(int px, const char* text);
/// 按完整输入内容确定字体；子串的测量与绘制不因缺字滚出视口而切换字体。
/// Resolve the face from complete input text, keeping substring metrics/painting stable as missing glyphs scroll away.
int ui_text_fixed_context_width_px(int px, const char* text, const char* font_sample);
void ui_text_fixed_context_vc(
    uint8_t* framebuffer, int x, int center_y, int px, const char* text,
    const char* font_sample, enum EpdFontFlags align, bool inverted
);
/// 按固定字号和实际字形范围居中，不受系统字号缩放影响。
/// Center fixed-size text by its ink extents, independently of system scaling.
void ui_text_fixed_vc(
    uint8_t* framebuffer, int x, int center_y, int px, const char* text,
    enum EpdFontFlags align, bool inverted
);
/// 固定字号界面文字使用黑色或显式反白，复用活动字体。/ Fixed-size UI text uses black or explicit white ink in the active face.
void ui_text_fixed_ink_vc(uint8_t *fb, int x, int center_y, int px, const char *text,
                          enum EpdFontFlags align, uint8_t gray);
/// 原字号灰阶抗锯齿，边缘混合到实际底色；暂时启用后恢复正文开关，不加载另一份字体。
/// Native-size gray antialiasing against the actual background; restore the body switch afterward and never load another face.
void ui_text_fixed_context_aa_vc(uint8_t *fb,int x,int center_y,int px,const char *text,
                               const char *font_sample,enum EpdFontFlags align,uint8_t gray,uint8_t background);
/// 标题复用当前活动字体并按固定字号截短：首页系统字体、阅读页阅读字体；不加载第二份字体。
/// Fit titles in the active face at a fixed size: Home's system face or the reader face, without loading a second font.
int ui_text_title_fit(char *text, int preferred_px, int width, const char *font_sample);
/// 当前页字体按目标字号直接绘制灰阶抗锯齿标题，视觉中心对齐，不受系统字号缩放影响。
/// Rasterize the active face directly with gray antialiasing at the target size, visually centered and independent of UI scaling.
void ui_text_title_vc(uint8_t *fb, int x, int center_y, int px, const char *text,
                      const char *font_sample, enum EpdFontFlags align);
/// 与标题共用字体及抗锯齿规则，边缘混合至卡片实际底色。/ Share title font/AA rules while blending edges into the card's actual background.
void ui_text_title_background_vc(uint8_t *fb, int x, int center_y, int px, const char *text,
                                 const char *font_sample, enum EpdFontFlags align, uint8_t background);
/// 合成加粗：TTF 在字形覆盖率图上做各向膨胀再一次性光栅化（单次抗锯齿，无多遍描边的灰边），
/// 内建位图字面则向右、向下各多描一遍；不换字重、不重载字库，字宽不变。
/// Synthetic bold: TTF dilates the glyph coverage map and rasterizes once (a single antialiased
/// pass, no gray fringe from repeated strikes), while the builtin bitmap face is painted one pixel
/// right and down. No other face or font reload, and advances are unchanged.
void ui_text_title_bold_vc(uint8_t *fb, int x, int center_y, int px, const char *text,
                           const char *font_sample, enum EpdFontFlags align);
/// 与 ui_text_title_fit 同一规则，补充位图字面的基准字号由调用方给出（0 = 内建 24）。
/// The rule of ui_text_title_fit with the bitmap supplement's base size supplied by the caller
/// (zero keeps the builtin 24).
int ui_text_title_fit_sized(char *text, int preferred_px, int width, const char *font_sample,
                            int supplement_px);
/// 与 ui_text_title_measure 同一规则，补充位图字面的基准字号由调用方给出（0 = 内建 24）。
/// The rule of ui_text_title_measure with the bitmap supplement's base size supplied by the caller
/// (zero keeps the builtin 24).
int ui_text_title_measure_sized(int preferred_px, const char *text, const char *font_sample,
                                int supplement_px, int *out_px);
/// 标题字体测宽：与 ui_text_title_vc 同一字体，输出实际字号，供胶囊底、外框按字宽定位。
/// Measure in the face ui_text_title_vc draws with, reporting the size actually used, so a pill
/// or a box can wrap the text.
int ui_text_title_measure(int preferred_px, const char *text, const char *font_sample, int *out_px);
/// 按已确定的实际字号测宽，不再做内建位图换算；折行时逐字量宽用。
/// Measure at an already-resolved pixel size without another builtin-bitmap conversion; used when
/// wrapping a title character by character.
int ui_text_title_width_px(int px, const char *text, const char *font_sample);
/// 按已确定的实际字号量行高（上沿 + 下沿），折行的行距用。
/// Line height (above + below) at an already-resolved pixel size, for a wrapped title's leading.
int ui_text_title_line_height_px(int px, const char *text, const char *font_sample);
/// 标题字体按指定墨色与底色绘制（反白编号），字号规则与 ui_text_title_vc 一致。
/// Draw in the title face with an explicit ink and paper color for an inverted label, keeping the
/// same size rule as ui_text_title_vc.
void ui_text_title_ink_vc(uint8_t *fb, int x, int center_y, int px, const char *text,
                          const char *font_sample, enum EpdFontFlags align,
                          uint8_t ink, uint8_t paper);
void ui_text_bw(
    uint8_t* framebuffer, int x, int y_top, int px, const char* text,
    enum EpdFontFlags align, bool inverted
);
/// 让文字以 center_y 为视觉中心，用字形的基线上下延伸量推算基线。
/// Center text on center_y using the glyph's above/below extents to find the baseline.
void ui_text_vc(
    uint8_t* framebuffer, int x, int center_y, int px, const char* text,
    enum EpdFontFlags align, bool inverted
);
void ui_blit_bmp(
    uint8_t* framebuffer, int x, int y, const ui_fallback_bmp_t* bmp
);

/// 把 Lucide 图标掩模按 alpha 混进画面，中心落在 (cx, cy)，边长 size 像素。
/// 透明处保留原像素，所以同一个图标能落在任意底色上，包括电池内部那种深浅两段的底。
/// gray 是实心部分的灰度；图标来自 ui_icons.h，样式与出处见 THIRD_PARTY_NOTICES.md。
/// Blend a Lucide icon mask into the frame, centered on (cx, cy) with the given
/// pixel size. Transparent pixels keep their current value, so one icon works on
/// any background, including the two-tone fill inside the battery. gray is the ink
/// level of the solid part; icons come from ui_icons.h.
void ui_draw_icon(
    uint8_t* framebuffer, int cx, int cy, int size, ui_icon_t icon, uint8_t gray
);

/// 书架与文件目录共用四向分页栏；矩形止于导航触摸区之上，无圆圈或反馈底框。
/// Shared shelf/file pager, ending above the navigation touch strip, without circles or backing boxes.
enum { UI_PAGER_NONE=-1, UI_PAGER_FIRST, UI_PAGER_PREVIOUS, UI_PAGER_NEXT, UI_PAGER_LAST };
EpdRect ui_pager_area(void);
EpdRect ui_pager_rect(int action);
int ui_pager_hit(int x,int y);
int ui_pager_target(int action,int page,int pages);
void ui_pager_draw(uint8_t *fb,const char *label,int page,int pages,bool key_mode,int pressed);

/// 圆角矩形描边，目标颜色归入控件调色板。/ Rounded-rect outlines target the control palette.
void ui_draw_round_rect(
    uint8_t* framebuffer, EpdRect rect, int radius, uint8_t color
);
/// 原始灰阶直写，供图片与需要保留灰阶的绘制使用。/ Paint raw gray for artwork and drawing that must retain its tones.
void ui_draw_round_rect_raw(
    uint8_t* framebuffer, EpdRect rect, int radius, uint8_t color
);
/// 控件外框用双像素线及固定调色板，保持原边界。/ Two-pixel control frames use the fixed palette within the original bounds.
void ui_draw_control_frame(uint8_t* framebuffer, EpdRect rect, int radius, uint8_t color);
/// 双像素结构分隔线使用控件调色板。/ Two-pixel structural separators use the control palette.
void ui_draw_separator(uint8_t* framebuffer, int y, int x, int width, uint8_t color);
/// 选中：外框保留，内缩一圈加粗，不整块填黑，减轻残影。
/// Selected: keep the outer frame and thicken an inset ring; do not fill solid black, which ghosts.
void ui_draw_selected_round_rect(uint8_t* framebuffer, EpdRect rect, int radius);
/// 先画按压灰底及内缩粗边，再由调用方画正常黑字；勿覆盖已绘制文字。
/// Paint pressed gray fill and inset thick border before the caller draws normal black text; never overlay existing text.
void ui_draw_pressed_round_rect(uint8_t* framebuffer, EpdRect rect, int radius);
void ui_draw_choice_round_rect(
    uint8_t* framebuffer, EpdRect rect, int radius, bool on
);
/// 圆角矩形填充使用控件调色板，由矩形与半圆帽组成。
/// Fill rounded rectangles with the control palette, using a body and semicircular caps.
void ui_fill_round_rect(
    uint8_t* framebuffer, EpdRect rect, int radius, uint8_t color
);
/// 原始灰阶填充，不经过控件调色板。/ Fill raw gray without the control palette.
void ui_fill_round_rect_raw(
    uint8_t* framebuffer, EpdRect rect, int radius, uint8_t color
);
EpdRect ui_inset_rect(EpdRect r, int d);
/// 合并刷新区域；空矩形视为无区域，结果裁到逻辑屏幕内。
/// Union refresh regions; empty rectangles contribute nothing, and the result is clipped to the logical screen.
EpdRect ui_rect_union(EpdRect a, EpdRect b);

bool ui_rect_hit(EpdRect rect, uint16_t x, uint16_t y);
/// 等分网格：cols 列、从 y0 起按行高 h + UI_GAP 向下排。绘制和命中共用。
/// Equal-width grid: cols columns from y0, row height h + UI_GAP. Shared by draw and hit-test.
EpdRect ui_grid_rect(int col, int cols, int row, int y0, int h);
EpdRect ui_row_rect(int col, int cols, int y0, int h);
int ui_grid_hit(
    uint16_t x, uint16_t y, int cols, int rows, int y0, int h, const int* ids
);
/// 底栏按钮：右端固定留给菜单按钮，剩下的宽度按 cols 等分。绘制和命中共用。
/// Bar buttons: right cell reserved for the menu button; the rest splits into cols. Shared by draw and hit-test.
EpdRect ui_bar_rect(int col, int cols);
int ui_bar_hit(uint16_t x, uint16_t y, int cols);

int ui_content_right(void);
int ui_content_width(void);
/// 页眉分隔线到底栏之间的整块内容区，局部 DU 刷新用。
/// Content band from the header rule to the bar, for a local DU.
EpdRect ui_content_refresh_area(void);

/// 细分隔线。整行 1px 用 epd_fill_rect 画，比 epd_draw_line 少一层逐点判断。
/// Hairline. A 1px row via epd_fill_rect, skipping epd_draw_line's per-pixel test.
void ui_hairline(uint8_t* framebuffer, int y, int x, int w, uint8_t color);
/// 页眉骨架：左栏标题/副标题，右栏可选方标（Data Matrix 等）。
/// mark_side 是方标边长（含静区）；0 表示没有右栏。
/// 方标按标题墨迹顶到副标题墨迹底垂直居中，右边对齐内容右缘。
/// Header skeleton: title/subtitle on the left, optional mark (Data Matrix, …) on the right.
/// mark_side is the mark side including quiet zone; 0 means no right column.
/// The mark is vertically centered from title ink-top to subtitle ink-bottom and right-aligned to the content edge.
typedef struct {
    EpdRect text;
    EpdRect accessory;
} ui_header_skel_t;

ui_header_skel_t ui_header_skel(
    const char* title, const char* subtitle, int mark_side
);
/// 右栏按宽高留位，不必是方标。字号条这类扁控件用这个。
/// Right column reserved by width and height; need not be square. Use this for a flat control such as a size bar.
ui_header_skel_t ui_header_skel_box(
    const char* title, const char* subtitle, int acc_w, int acc_h
);
/// 只画文字和通栏横线，右栏留白。方标由调用方画进 accessory。
/// Draws text and the full-width rule only; the right column stays blank. The caller paints the mark into accessory.
int ui_draw_header_skel(
    uint8_t* framebuffer, const ui_header_skel_t* skel,
    const char* title, const char* subtitle
);
/// 通栏页眉，等价于没有右栏的骨架。返回值恒为 UI_CONTENT_TOP。
/// Full-width header, same as a skeleton with no right column. Always returns UI_CONTENT_TOP.
int ui_draw_header(
    uint8_t* framebuffer, const char* title, const char* subtitle
);
/// 分组标题：小字标题 + 一条通栏细线。返回组内第一行的 y。
/// Section title: small title plus a full-width hairline. Returns the y of the first row in the group.
int ui_draw_section(uint8_t* framebuffer, int y, const char* title);
/// 键值行：标签左、数值右，行底一条浅色细线。返回下一行的 y。
/// Key-value row: label left, value right, light hairline at the bottom. Returns the next row y.
int ui_draw_row(
    uint8_t* framebuffer, int y, const char* label, const char* value
);
/// 紧凑双列键值行：字段特别多的页用，一行放两组。返回下一行的 y。
/// Compact two-column key-value row for dense pages. Returns the next row y.
int ui_draw_row2(
    uint8_t* framebuffer, int y, const char* l1, const char* v1,
    const char* l2, const char* v2
);
/// 主角数值：标签小字压在上面，数值用大字，用于要一眼看清的量。
/// Hero value: small label above a large number, for a quantity that should read at a glance.
int ui_draw_hero(
    uint8_t* framebuffer, int y, const char* label, const char* value
);
void ui_draw_button(
    uint8_t* framebuffer, EpdRect rect, const char* label, bool on
);
/// 状态位小方块：置位内圈加粗，未置位只留浅边。
/// Status chip: inset ring when set, light outline when clear.
void ui_draw_chip(
    uint8_t* framebuffer, EpdRect rect, const char* label, bool on
);
void ui_draw_barcode(uint8_t* framebuffer, EpdRect rect, const char* text);
int ui_barcode_rows(const char* text, int width);
void ui_draw_code128(uint8_t* framebuffer, EpdRect rect, const char* text);
int ui_code128_rows(const char* text, int width);
EpdRect ui_datamatrix_rect(EpdRect rect, const char* text);
int ui_datamatrix_side(const char* text);
void ui_draw_datamatrix(uint8_t* framebuffer, EpdRect rect, const char* text);

void ui_clear_page(uint8_t* framebuffer);
/// 按逻辑坐标抖动 8 位灰度图并裁剪写入旋转后的帧缓冲。/ Dither a gray8 bitmap at logical coordinates and clip it into the rotated framebuffer.
void ui_blit_gray_bitmap(uint8_t *fb, EpdRect rect, const uint8_t *gray);

/// Exact logical fill using contiguous packed rows; preserves boundary nibbles.
void ui_fill_rect_fast(EpdRect rect, uint8_t gray, uint8_t *framebuffer);
/// 直接写入已裁剪的一位位图，源数据按行、低位在先；不缩放、不申请内存。/ Blit a clipped row-major, least-bit-first mono bitmap directly, without rescaling or allocation.
void ui_blit_mono_bitmap(uint8_t *framebuffer, EpdRect rect, const uint8_t *bits, size_t stride);
/// 把逻辑矩形换算成 framebuffer 里的物理矩形。
/// Map a logical rect to the physical rect in the framebuffer.
EpdRect ui_rotate_rect_to_fb(EpdRect rect);
/// 把一个逻辑矩形刷白，逐物理行连续 memset，比 epd_fill_rect 快得多。
/// Wipe a logical rect white with per-physical-row memset, much faster than epd_fill_rect.
void ui_clear_rect_fast(uint8_t* framebuffer, EpdRect rect);

/// 没有可用字体时的纯位图页面：插卡提示 + 重新读取 / 格式化两张位图卡片。
/// 启动路径和存储卡页共用，命中测试见 ui_no_font_hit_test()。
/// Bitmap-only page when no font is available: insert-card hint plus remount / format cards.
/// Shared by boot and the SD page; hit-test is ui_no_font_hit_test().
#define UI_NO_FONT_HIT_NONE (-1)
#define UI_NO_FONT_HIT_REMOUNT 0
#define UI_NO_FONT_HIT_FORMAT 1
/// 排版样本文案只在 ui_kit.c 里定义一处。字体页按剩余高度尽量多画。
/// Sample layout copy is defined once in ui_kit.c. The font page draws as many lines as height allows.
typedef struct {
    int px;
    const char* text;
} ui_sample_line_t;

extern const ui_sample_line_t ui_sample_lines[];
int ui_sample_line_count(void);

/// 开机图 / 锁屏图：整屏 4bpp 位图，尺寸必须和 framebuffer 一致。
/// Boot / lock image: full-screen 4bpp bitmap; size must match the framebuffer.
void ui_draw_full_image(uint8_t* framebuffer, const uint8_t* image);

void ui_draw_no_font_page(
    uint8_t* framebuffer, bool card_present, bool format_confirm
);
int ui_no_font_hit_test(uint16_t x, uint16_t y);

#ifdef __cplusplus
}
#endif
