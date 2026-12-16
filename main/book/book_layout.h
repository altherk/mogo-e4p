/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：借用章节 UTF-8 文本，生成分页并绘制正文。
 * English: Paginate borrowed chapter UTF-8 text and draw its body.
 *
 * 冻结：不释放原文、不刷新屏幕；调用方串行化字体访问，推屏期间的预绘必须在返回UI前交还。
 * Frozen: Never free source text or present the display; the caller serializes font access and hands any output-overlapped prefetch back before UI work resumes.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "epdiy.h"
#include "html_text.h"
#include "book_reading_line.h"
#include "../reader_engine/re_xpointer_wire.h"
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
/// 启用会话内储备；关闭前须释放布局。/ Enable per-session reserve; release the layout before disabling it.
void book_layout_enable_replay_bank(bool enabled);
#include "../reader_engine/re_paint.h"
#endif

struct re_doc;
/// 优先验证原书 DOM；不能采用时直接按正文流构建原生布局。/ Prefer verified authored DOM; otherwise build native layout directly from chapter flow.
bool book_layout_build_doc(const struct re_doc *doc, uint16_t fragment, const html_text_t *content, EpdRect rect, int px);
/// 优先采用可验证的混合 KF8 版面，但所有对外章号和字节仍属于 MOBI6。
/// Prefer verifiable hybrid KF8 layout while keeping all public fragment and byte coordinates in MOBI6.
bool book_layout_build_hybrid_doc(const struct re_doc *doc,const struct re_doc *alternate,uint16_t fragment,
                                  const html_text_t *content,EpdRect rect,int px);
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
/// 使用独占的绘制锁和书源借用，试排一个小型 EPUB 邻章并在临时帧预热字形，不发布正文或命中表。
/// With exclusive draw and source access, paginate one small EPUB neighbor and warm glyphs in scratch, without publishing text or hit maps.
/// scratch 为空时仅试排，保留同章预绘帧。/ A null scratch requests pagination only, preserving a same-chapter frame.
bool book_layout_warm_neighbor(const struct re_doc *doc,uint16_t fragment,bool last,EpdRect rect,int px,
                               uint8_t *scratch,bool (*cancelled)(void *),void *ctx);
/// 查询邻章缓存是否已持有匹配片段的切片候选。/ Query whether the neighbor cache holds a slice candidate for this fragment.
bool book_layout_has_neighbor_slice(const struct re_doc *doc,uint16_t fragment);
/// 查询邻章缓存是否已按当前版心和字体就绪。/ Query whether the neighbor cache is ready for the current layout rect and font.
bool book_layout_neighbor_ready(const struct re_doc *doc,uint16_t fragment,EpdRect rect,int px);
typedef struct {
    const char *src; ///< 借用自邻章 DOM，直到邻章被替换或释放 / Borrowed from neighbor DOM until discarded or adopted
    int width, height; ///< 目标排版像素尺寸 / Target layout pixel dimensions
} book_layout_neighbor_art_t;
/// 提取已就绪邻章目标页的可见插图清单，供空闲预解码使用。/ Collect visible art descriptors from the target page of a ready neighbor for idle predecode.
size_t book_layout_neighbor_page_images(const struct re_doc *doc,uint16_t fragment,bool last,
                                        book_layout_neighbor_art_t *out,size_t max_out);
/// 预绘已交还后丢弃未提交的章树。/ Drop the uncommitted tree after worker handoff.
void book_layout_discard_neighbor(void);

/// 借用已解码整章，先完成目标页再提交；失败不改活动页。/ Borrow the decoded chapter and prepare its destination before commit; failure preserves the active page.
bool book_layout_build_plain(const char *text,size_t len,EpdRect rect,int px,size_t offset,bool last,size_t *page);
/// TXT 按分段借用目录构建题头，PalmDOC 保持原纯文本路径；不修改借用正文。
/// Borrow TXT navigation for headings by segment; keep PalmDOC literal and the borrowed text unchanged.
bool book_layout_build_plain_doc(const struct re_doc *doc,size_t part,const char *text,size_t len,
                                 EpdRect rect,int px,size_t offset,bool last,size_t *page);

#if defined(READER_NATIVE_TEXT_HOST)
/// 统一构建和验证一个原生切片；失败保留活动布局，成功时 out 持有局部正文。
/// Build and verify one native slice; keep the active layout on failure; out owns local text on success.
/// 只在验证时借用候选正文；链接与图片的借用持续到布局释放。old_target 为 SIZE_MAX 时使用片号或结构坐标。
/// Borrow candidate prose only for verification; links and art outlive the layout. SIZE_MAX picks by slice or structure.
/// 兼容片同时使用新旧目标时必须指定确切片号，且两个坐标须对应同一旧字节。
/// Paired targets require a fixed slice index and must identify the same legacy byte.
esp_err_t book_layout_build_slice(const struct re_doc *doc,uint16_t fragment,uint32_t slice,const re_xpointer_t *target,
    const html_text_t *shadow,size_t old_target,EpdRect rect,int px,html_text_t *out,size_t *page);
#endif
struct book_slice_history;
/// 首次提交兼容片时交付重放或书源复验凭证；失败保留原凭证与活动窗口。
/// The first compatible commit transfers a replay or revalidation receipt. Failure preserves the original receipt and window.
esp_err_t book_layout_build_slice_history(const struct re_doc *doc,uint16_t fragment,uint32_t slice,const re_xpointer_t *target,
    const html_text_t *shadow,size_t old_target,EpdRect rect,int px,html_text_t *out,size_t *page,struct book_slice_history **history);
/// 用已提交的元数据与凭证重排，仅成功后更换窗口。/ Reflow with committed metadata and receipt, replacing the window only on success.
esp_err_t book_layout_reflow_slice_history(const struct re_doc *doc,const html_text_t *shadow,size_t offset,
    EpdRect rect,int px,html_text_t *out,size_t *page,struct book_slice_history **history);
#define BOOK_LAYOUT_PROVE_FIRST (UINT32_MAX-4u)
#define BOOK_LAYOUT_PROVE_LAST (UINT32_MAX-5u)
// 固定片证明须保留成对坐标，编码不与普通片号或范围标记冲突。/ Fixed proof preserves paired coordinates without colliding with normal indices or range markers.
#define BOOK_LAYOUT_PROVE_INDEX 0x0fffffffu
#define BOOK_LAYOUT_PROVE_FIXED(index) (0xc0000000u | (uint32_t)(index))
/// 验证可重放的历史坐标和紧凑段界；仅成功时交付两个所有权。/ Verify replayable history and compact bounds; transfer both owners only on success.
esp_err_t book_layout_prove_history(const struct re_doc *doc,uint16_t fragment,html_text_t *meta,struct book_slice_history **receipt);
/// 只借用已发布切片的历史字节及摘句上下文。/ Borrow only the committed slice's historical bytes and excerpt context.
const char *book_layout_slice_history_window(const void *ctx,size_t begin,size_t end);
#endif
/// 已提交切片采用旧存档坐标；单个字节仍须验证，不从正文借用推断。
/// The committed slice uses legacy archive coordinates; verify individual bytes independently of text ownership.
bool book_layout_slice_has_legacy_coordinates(void);
/// 确认整个借用范围属于当前已提交的旧坐标片。/ Verify the complete borrow lies inside the committed legacy slice.
bool book_layout_slice_contains_legacy(uint32_t start,uint32_t end);
/// 单整章原生片与旧 UTF-8 恒等；不含影子。/ Single native slice identical to the old UTF-8, without a shadow.
bool book_layout_slice_is_identity(void);
#define BOOK_LAYOUT_IDENTITY_SLICE (UINT32_MAX-3u)

bool book_layout_slice_legacy_offset(uint32_t local,uint32_t *old);
bool book_layout_slice_local_offset(uint32_t old,uint32_t *local);
/// 区间转换失败不写端点；绘制时可只截取本片的交集。/ Range conversion leaves failed outputs alone; paint can clip to the active slice.
bool book_layout_slice_legacy_range(uint32_t *start,uint32_t *end);
bool book_layout_slice_local_range(uint32_t *start,uint32_t *end,bool clip);
/// 将切片局部选择字节映射到规范章文本（不是旧存档字节）。/ Translate local slice bytes to normalized chapter bytes, never legacy archive bytes.
bool book_layout_slice_text_offset(uint32_t local,uint32_t *logical);
/// 派生局部页表的切片信息；普通和兼容章节返回 false。/ Query slice metadata for a local page table; false for whole/legacy layouts.
bool book_layout_slice_info(uint32_t *index,uint32_t *count,uint32_t *text_base);
/// 读取切片在原章文件中的范围，不是文本游标。/ Fetch the slice range in the source fragment, not a text cursor.
bool book_layout_slice_bytes(uint32_t *begin,uint32_t *end);
/// 0 跟随书内样式；1–5 选择装饰题头。/ Zero follows the book; 1–5 choose a decorated heading.
void book_layout_set_native_heading(uint8_t theme,uint8_t px);
/// 分页前写入实际书内槽的 CSS 字体族键；0 清除。/ Bind the loaded face's CSS family key before pagination; zero clears it.
void book_layout_set_native_face(unsigned slot,uint32_t key);
/// 当前页已准备的 4bpp 位图；低半字节为左像素，绘制中只借用。/ Borrow prepared 4bpp page pixels, low nibble at left; no I/O during paint.
typedef const uint8_t *(*book_layout_image_pixels_fn)(size_t page,unsigned slot,uint16_t *width,uint16_t *height);
void book_layout_set_native_image_pixels(book_layout_image_pixels_fn fn);
/// 探测当前候选章的图片路径，使用已设置的章节回调上下文。/ Probe candidate chapter paths with the installed layout context.
typedef bool (*book_layout_image_source_dims_fn)(void *ctx,const char *path,int *width,int *height);
void book_layout_set_native_image_source_dims(book_layout_image_source_dims_fn fn);
/// 路径借用至本次布局失效；给准备阶段使用。/ Borrow the source path until the layout expires; use during preparation.
const char *book_layout_native_image_path(size_t page,unsigned slot);
/// 当前页是否由已封存的 DOM 指令绘制。/ Whether the active page is painted from sealed DOM commands.
bool book_layout_uses_native(size_t page);
/// 指令流负责普通插图；漫画仍由独立灰阶图层绘制。/ The paint stream owns inline art; comics stay in the separate grayscale layer.
bool book_layout_native_images(size_t page);
/// 读取已封存指令的实际插图位置（含页首上移），不改布局。/ Read painted artwork bounds including leading bleed without relayout.
bool book_layout_native_image_bounds(size_t page,unsigned slot,EpdRect *bounds);
/// 借用同章绝对字节区间至布局释放；传 NULL 恢复单字体，未装载槽自动退回系统字体。
/// Borrow absolute chapter face intervals until layout release. NULL restores one face; unloaded slots use the system face.
void book_layout_set_runs(const html_run_t* runs, size_t count);
/// 借用同次解析按正文偏移排序、不重叠的内链表，绘制当前页时记下每条链接的可点矩形；NULL 清除。
/// Borrow sorted, non-overlapping links from the same parse; drawing a page records one clickable rectangle
/// per link, and NULL clears it. It must outlive the layout like the ranges and face intervals.
void book_layout_set_links(const html_link_t* links, size_t count);
/// 预绘页直接上屏时接管它的命中表，避免下一次预绘把它清掉。
/// Take over the prefetched page's hit table when that page goes straight to the screen, so
/// the next prefetch cannot clear it.
void book_layout_adopt_page(size_t page);
/// 返回上次绘制的该页上被点中的内链下标；页、布局代次或位置不匹配时返回 -1。
/// Return the link index hit on that page as last drawn, or -1 when the page, layout
/// generation or position does not match.
int book_layout_link_at(size_t page, int x, int y);
/// 设置行高百分比与段后距离百分比，重排时生效。/ Set line height and paragraph gap percentages for the next layout.
void book_layout_set_spacing(unsigned line_percent, unsigned paragraph_percent);
/// 正文额外字间距为 -15..+15 像素。/ Extra body tracking is -15..+15 pixels.
void book_layout_set_typography(int tracking_px);
/// 普通正文首行缩进 0..3 字；不改变标题及居中、右对齐块。/ Indent ordinary body paragraphs by 0..3 em; keep headings and aligned blocks unchanged.
void book_layout_set_first_line_indent(unsigned em);
/// 正文首行按像素微调-100..100，0为默认，不改变标题/对齐块或无缩进。/ Fine-tune body indent by -100..100px; default 0, leaving headings/aligned/no-indent blocks intact.
void book_layout_set_first_line_indent_adjust(int px);
/// 正文阅读线：0 无，1 虚线，2 点线，3 实线。/ Reading guides: none, dashed, dotted or solid.
void book_layout_set_reading_line(unsigned style);
/// 开启后只覆盖每行/列的文字范围；默认铺满正文区域。/ Limit guides to text spans; default is the full body span.
void book_layout_set_reading_line_follow_text(bool enabled);
/// 仅影响绘制；先使预绘失效。/ Paint only; invalidate prefetch first.
void book_layout_set_guide_levels(book_guide_t guide);
/// 反色前让阅读线与正文同为纯黑；切换前调用方须使预绘失效。/ Match black text before inversion; caller must invalidate prefetch before changing.
void book_layout_set_reading_line_monochrome(bool enabled);
/// 阅读线相对默认位置上下移动 -8..+8 像素；负值上移。/ Move guide -8..+8 px; negative is up.
void book_layout_set_reading_line_offset(int offset_px);
/// 关闭插图时，排版跳过图片块，不为其保留页或正文空位。/ When false, omit image blocks without reserving pages or body space.
void book_layout_set_images_visible(bool visible);
/// 查询当前插图显隐状态。/ Report whether illustrations are currently visible.
bool book_layout_images_visible(void);
/// 默认保留书内样式（同时允许用户行距、段距与首行缩进覆盖普通段落）；关闭时忽略字体段、对齐、段边距、CSS 背景图并跳过空白行；保留标题、插图、链接与源偏移。重排前调用。
/// Keep book styles by default (while allowing user line/paragraph spacing and body first-line indent overrides); off ignores font runs, alignment, block margins, CSS backdrops and blank lines, retaining headings, images, links and source offsets. Call before rebuilding.
void book_layout_set_book_styles(bool enabled);
/// 查询当前是否保留书内样式。/ Report whether in-book styles are currently enabled.
bool book_layout_book_styles(void);
/// 仅重绘时加深书内文字；调用方先取消旧预绘。/ Darken authored text at paint time only; caller cancels stale prepaint first.
void book_layout_set_text_ink(bool enabled);
/// 竖排：正文自上而下成列、列序自右向左，标点按竖排禁则处理，拉丁与括号转 90°，插图独占一页。
/// 关闭时是原来的横排，排版与绘制一字未变；重排前调用。
/// Vertical setting: body runs down in columns ordered right to left, punctuation follows the
/// vertical kinsoku rules, Latin and brackets turn 90°, and an illustration takes a page of its
/// own. Off is the original horizontal setting, unchanged; call it before a re-layout.
void book_layout_set_vertical(bool vertical);
bool book_layout_vertical(void);
/// 返回该页的 EPUB 图片序号；文字页为 -1。/ Return an EPUB image index for this page, or -1 for text.
/// 查询插图原始像素尺寸；返回 false 表示取不到，排版会退回整页显示。
/// / Query an image's pixel dimensions; false means unavailable and layout falls back to a
/// whole-page image.
typedef bool (*book_layout_image_dims_fn)(void* ctx, int image, int* width, int* height);
/// 注册尺寸回调；传 NULL 取消。排版不持有它，调用方负责生命周期。
/// / Register the dimensions callback; NULL clears it. Layout borrows it, the caller owns it.
void book_layout_set_image_dims(book_layout_image_dims_fn fn, void* ctx);

/// 插图通栏宽度（整屏像素宽）。设成屏宽后插图按整屏等比缩放、不再受正文边距约束；
/// 0 关闭，退回正文栏宽。它是面板常量，改边距或字号后的重排不必重新调用。
/// Full-bleed width for illustrations in panel pixels. Set to the panel width, illustrations
/// scale to the whole screen instead of the body margins; 0 disables it and they fall back to
/// the body column. It is a panel constant, so re-layouts after margin or size changes need no
/// update.
void book_layout_set_image_bleed_width(int screen_width);
/// 无背景的旧页首图略去正文固定上留白，但保留用户边距。/ Background-free projected opener art skips the fixed text gap, not the user's margin.
void book_layout_set_legacy_art_top_gap(int px);
/// 正文右缘之外可悬挂的宽度（像素）：两端对齐时标点最多越出正文右缘这么多。
/// Right-side hanging allowance in pixels: how far justified punctuation may cross the body's
/// right edge. Publish the actual right margin before every build.
void book_layout_set_right_slack(int px);
/// 插图可用区域：通栏开启时整屏宽、与正文同带；未开启或未排版时等于正文栏。
/// Region illustrations may occupy: panel-wide and as tall as the body when full bleed is on;
/// the body column itself when it is off or before the first layout.
EpdRect book_layout_image_rect(void);

/// 本页插图张数；越界返回 0。
/// / Number of images placed on this page; 0 when out of range.
int book_layout_page_image_count(size_t page);
/// 取本页第 i 张图：序号、页内 y、显示宽高。越界返回 false。
/// / Image i of this page: index, y within the page, and display width/height.
bool book_layout_page_image_at(size_t page, int i, int* image, int* y, int* width, int* height);

/// 可见的整页图序号；无图或已隐藏时返回 -1。/ Visible whole-page image index, or -1 if absent or hidden.
int book_layout_page_image(size_t page);
/// 页内只有被隐藏的图和可忽略空白，翻页时可跳过。/ A page containing only hidden images and ignored spacers can be skipped on turns.
bool book_layout_page_is_hidden_image(size_t page);
/// 布局代次，重排或释放后改变，用于使页内位图缓存失效。/ Layout generation changes after rebuild/free, invalidating page bitmap caches.
uint32_t book_layout_generation(void);
/// 释放页表，不释放原文。/ Free layout storage, never the borrowed text.
void book_layout_free(void);
/// 返回页数；未建立布局时为零。/ Return page count, zero without a layout.
size_t book_layout_page_count(void);
/// 使用建立布局时的宽高与字号绘图；不匹配或越界时不绘制。/ Draw with the built dimensions and size; mismatches or invalid pages do nothing.
void book_layout_draw_page(uint8_t* fb, size_t page, EpdRect rect, int px);
/// 仅改变正文边缘；调用方串行设置并作废预绘，不必重排。/ Changes body edges only; serialize with drawing and invalidate prefetch without reflowing.
void book_layout_set_weak_antialias(bool weak);
/// 查找字节偏移所属页，越界偏移夹到末页。/ Find page containing a byte offset; excessive offsets clamp to the last page.
size_t book_layout_page_for_offset(size_t off);
/// 查询已可绘制的页；不分配、不重排。/ Is the page ready to draw? No allocation or layout.
bool book_layout_page_ready(size_t page);
/// 能否在不替换已提交页的前提下预绘。/ Whether prefetch can proceed without replacing the committed page.
bool book_layout_can_prefetch_page(size_t page);
/// 每步最多准备一行、一个图元或跳过一个空白区域；不能驱逐当前页或改变章布局代次。
/// Prepare at most one row, image or blank run without evicting the visible page or changing generation.
/// 1 已可绘制，0 尚需继续，-1 失败。/ Returns 1 when drawable, 0 to continue, or -1 on failure.
int book_layout_prefetch_step(size_t page);
/// 在绘制锁下交还预绘后准备页；失败不释放原页。/ Prepare under the draw lock after returning prefetch borrows; keep the old page on failure.
bool book_layout_prepare_page(size_t page);
/// 返回页首续读锚点；越界页返回文本长度。/ Return the source resume anchor for the page; invalid pages return text length.
size_t book_layout_page_start_offset(size_t page);
/// 可用时按已验证的旧字节映射建立结构坐标。/ Use the verified legacy byte map to create a structured coordinate when available.
bool book_layout_native_position(size_t offset, uint16_t fragment, re_xpointer_t *out);
/// 恢复确切结构位置；不能确认时保留读出的旧坐标。/ Resolve the exact structural coordinate; leave the legacy position alone on ambiguity.
bool book_layout_native_resolve(const re_xpointer_t *position, uint16_t fragment, size_t *offset);
/// 内链可落在非图元素的首个后代文字或紧邻文字；不用于迁移旧数据。/ Internal links may land on first descendant or nearby following text; not a migration rule.
bool book_layout_native_landing(const re_xpointer_t *position,uint16_t fragment,size_t *offset);
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
/// 布局代次内借用链接和书源；非 DOM 画面或未命中返回零。/ Borrow link and book source within the layout generation; zero on misses and non-DOM pages.
uint32_t book_layout_native_hit(size_t page,int x,int y,const re_dom_t **dom,const struct re_doc **doc,uint16_t *physical);
/// 只解析已验证的同一旧章分组内链；返回的 DOM 随版面代次有效。/ Borrow a verified split-chapter link target within the current layout generation.
/// 返回本布局代已验证的跨旧章目标；不加载正文或借用目标树。
/// Return only a remote target verified for the current layout; do not load or borrow the destination tree.
bool book_layout_hybrid_remote_target(const struct re_doc *doc,uint16_t origin,const char *href,
    uint16_t *physical,uint16_t *legacy,uint32_t *source);
bool book_layout_hybrid_link_target(const struct re_doc *doc,uint16_t origin,const char *href,
    const re_dom_t **dom,uint16_t *physical,uint32_t *node);
/// 借用计算字体族键，不暴露槽所有权。/ Read computed font family binding without exposing slot ownership.
uint32_t book_layout_native_family(unsigned slot);
#endif
/// 从有限窗口准确定位完整引文；重复同距或不匹配保持输出不变。/ Anchor a complete quote in a bounded window, leaving outputs intact on ties or misses.
bool book_layout_native_quote(uint16_t fragment,uint32_t hint,const char *quote,size_t length,re_xpointer_t *start,re_xpointer_t *end);
/// 解析已验证的半开结构区间，返回当前页表使用的旧正文区间。/ Project a verified half-open structural range to the text used by the current page table.
/// 从实际选中字格建立半开结构区间，不扫描相同引文。/ Anchor the actual selected cells without searching for matching quotes.
bool book_layout_native_anchor_range(uint16_t fragment,uint32_t from,uint32_t to,re_xpointer_t *start,re_xpointer_t *end);
bool book_layout_native_range(uint16_t fragment,const re_xpointer_t *start,const re_xpointer_t *end,uint32_t *from,uint32_t *to);
/// 空闲预绘游标；新引擎只借用已封页，布局代次变化立即失效。
/// Idle drawing cursor: native draws borrow only a sealed page and expire on layout generation changes.
typedef struct {
    uint32_t generation;
    size_t page;
    size_t line; ///< 旧页已封行列的游标 / Cursor within sealed compatibility lines
    bool started, complete, failed;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
    re_paint_cursor_t native; ///< 仅在 generation 吻合时访问 / Access only while generation matches
#endif
} book_layout_draw_cursor_t;
/// 每次只画一行或一列，不推屏；返回-1失败、0待续、1完成。只在UI空闲线程调用。
/// Draw at most one row/column without presenting; -1 failed,0 pending,1 complete. UI idle thread only.
int book_layout_draw_slice(uint8_t *fb,size_t page,EpdRect rect,int px,book_layout_draw_cursor_t *cursor);

#define BOOK_LAYOUT_GLYPH_MAX 2048u
/// 原文区间和实际字格；仅完整显示页有效。/ Source span and pen cell, valid only for a complete displayed page.
typedef struct {
    uint32_t start; ///< 章节 UTF-8 偏移 / Chapter UTF-8 offset
    uint16_t length; ///< 字节数 / Byte length
    int16_t x, y, width, height; ///< 实际字格 / Actual pen cell
} book_layout_glyph_t;
/// 借用当前显示页记录，重绘/重排前消费，不访问预绘中的候选。
/// Borrow displayed-page positions until redraw/reflow; incomplete prefetch is never exposed.
const book_layout_glyph_t *book_layout_glyphs(size_t page, size_t *count);

/// 在事件/生命周期中启用几何采集，分配随下一次布局进行。/ Enable capture in an event/lifecycle; allocation occurs at the next layout build.
void book_layout_enable_selection(bool enabled);

/// 调用方持有阅读绘制锁；访问布局未记账的堆分配，回调不得修改、分配或阻塞。
/// Caller holds the reader draw lock; visit untracked layout allocations without mutation, allocation or blocking in the callback.
void book_layout_visit_allocations(void (*visit)(void *context, const void *allocation), void *context);
