/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：按词边界与标点禁则折行，建立 PSRAM 页表并绘制章节。
 * English: Wrap at word boundaries and punctuation constraints, paginate in PSRAM and draw chapters.
 *
 * 冻结：原文由调用方持有；字体测量和绘制必须由调用方串行化。
 * Frozen: Caller owns source text and serializes all font measurement and drawing.
 */
#include "../diagnostics/reader_memory.h"
#include "../diagnostics/reader_perf.h"
#include "book_layout.h"
#include "book_hyphen_en.h"
#include "book_font_size.h"
#include "../reader_engine/re_line_edge.h"
#include "../reader_engine/re_utf8_scalar.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "ttf_font.h"
#include "reader_native_draw.h"
#include "book_excerpt.h"
#include "book_mobi_markup.h"
#include "book_source_internal.h"
#include "reader_engine/re_chapter.h"
#include "reader_engine/re_footnote.h"
#include "reader_engine/re_legacy_text.h"
#include "reader_engine/re_html.h"
#include "reader_engine/re_position_map.h"
#include "services/memory_manager.h"

#define PAGE_MAX 4096u
#define PSRAM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

static const char* s_text;
static size_t s_len;
// 仅供空章和单图静态页使用；原生页首归章节索引。/ Only for empty or single-art pages; native starts belong to the chapter index.
static size_t* s_pages;
static size_t s_empty_offset;
static size_t s_count;
static book_layout_draw_cursor_t *s_idle_draw;
static size_t s_line_source_bytes;
static EpdRect s_rect;
static int s_px;
static uint16_t s_right_slack;
static unsigned s_line_percent = 150, s_paragraph_percent = 50;
#define NATIVE_PARTS_MAX 4u
#define NATIVE_IMAGE_PROBE_MAX 16u
#define NATIVE_REMOTE_LINKS_MAX 8u
#define HYBRID_PROBE_SPINE_MAX 64u
#define HYBRID_PROBE_BYTES_MAX (512u*1024u)

typedef struct {
    uint32_t source;
    uint16_t origin,physical,legacy;
} native_remote_link_t;
static native_remote_link_t s_native_remote_links[NATIVE_REMOTE_LINKS_MAX];
static unsigned s_native_remote_count;

typedef struct {
    re_chapter_t chapter;
    re_position_map_t map;
    re_dom_window_t window;
    size_t first;
    uint16_t physical;
} native_part_t;

static native_part_t s_native[NATIVE_PARTS_MAX];
static unsigned s_native_parts;
static re_position_map_t s_slice_legacy;
typedef struct { char *bytes; uint32_t begin,end; } slice_history_view_t;
static slice_history_view_t s_history_view;
static bool s_slice_identity;
static uint16_t s_native_fragment;
static const re_doc_t *s_native_doc;
static re_chapter_view_t s_bounded_view;
static re_arena_bank_t s_replay_bank;
static bool s_replay_bank_enabled;

void book_layout_enable_replay_bank(bool enabled) {
    s_replay_bank_enabled=enabled;
    if (!enabled) re_arena_bank_release(&s_replay_bank);
}
static size_t s_bounded_page;
static bool s_bounded_compat_breaks;
// 单章和分组共用页表；查页或旧正文偏移都选中各自拥有的 DOM。
// Whole fragments and groups share the page table; page and legacy offsets select their owning DOM.
static const native_part_t *native_part(size_t at,bool by_offset) {
    unsigned n=s_native_parts;
    while (n>1) {
        const native_part_t *part=&s_native[--n];
        if (at>=(by_offset?part->map.old_start:part->first)) return part;
    }
    return &s_native[0];
}
static const re_page_t *native_page(size_t page) {
    if (s_bounded_view.page) return page==s_bounded_page?s_bounded_view.page:NULL;
    const native_part_t *part=native_part(page,false);
    return page<=UINT32_MAX?re_chapter_page(&part->chapter,(uint32_t)(page-part->first)):NULL;
}
static bool s_native_hybrid, s_native_flow_text, s_native_txt;
static uint8_t s_native_heading,s_native_heading_px;
static const char *s_native_strings;
static size_t s_native_strings_len;
static reader_native_fonts_t s_native_fonts;
static uint32_t s_native_faces[TTF_FONT_SLOTS];
typedef struct {
    const char *path;
    uint32_t node,old,end,link,legacy_at;
    int16_t legacy;
    uint16_t link_index, width, height;
} native_asset_t;
static native_asset_t *s_native_assets;
static size_t s_native_asset_count;
static book_layout_image_pixels_fn s_native_pixels;
static book_layout_image_source_dims_fn s_native_dims;
static int16_t s_legacy_art_top_gap;
static int s_tracking_px;
static unsigned s_first_line_indent_em = 2;
static int s_first_line_indent_adjust_px;
static unsigned s_reading_line;
static book_guide_t s_guide = BOOK_GUIDE_DEFAULT;
static int s_reading_line_offset;
static bool s_reading_line_follow_text;
static bool s_reading_line_monochrome;
static bool s_weak_antialias;
static bool s_images_visible = true;
static bool s_book_styles = true;
static bool s_text_ink;
// 竖排：同一套折行与禁则逻辑，只是推进方向朝下、堆叠方向朝左。
// Vertical setting: the same wrapping and kinsoku logic, with the advance running down and the
// stack running leftward.
static bool s_vertical;
static const html_slice_block_t *s_ranges;
static const html_flow_change_t *s_changes;
static size_t s_change_count;
static size_t s_range_count;
// 布局代次：重排或释放后自增，页内位图缓存靠它失效。/ Bumped on rebuild or free so page bitmap caches expire.
static uint32_t s_generation;

// 图元按页次序追加，记录内同时保存所属页和 DOM 节点；没有插图的页不占索引空间。
// Art is appended in page order; each record names its page and DOM node. Pages without art cost nothing.
#define IMAGE_PAGE_SHIFT 20u
#define IMAGE_NODE_MASK ((1u << IMAGE_PAGE_SHIFT) - 1u)
_Static_assert(PAGE_MAX <= (UINT32_MAX >> IMAGE_PAGE_SHIFT) + 1u,"packed image page index");
_Static_assert(RE_CHAPTER_PAGE_LIMIT <= PAGE_MAX && RE_DOM_NODE_LIMIT <= IMAGE_NODE_MASK + 1u,"packed native image key");
typedef struct {
    int16_t image,y,width,height;
    uint32_t page_and_node;
} layout_image_t;
_Static_assert(sizeof(layout_image_t)==12,"compact sparse image record");

static layout_image_t* s_images;
static size_t s_image_count;
static size_t s_image_capacity;

static book_layout_image_dims_fn s_dims_fn;
static void* s_dims_ctx;

// 插图可用区域。通栏开启时宽度换成整屏，竖直方向仍是正文那一条，分页数学不动。
// Region illustrations may occupy. With full bleed on, its width becomes the panel's and its
// vertical band stays the body's, leaving the pagination math alone.
static EpdRect s_image_rect;
// 通栏宽度（整屏像素）。面板常量，重排不必跟着改；0 关闭。
// Full-bleed width in panel pixels. A panel constant, so re-layouts need not update it; 0 disables.
static int s_image_bleed_width;
// 段间换行归前段；样式和图片查询借用数组，不借用会移动的候选结构。
// Separators belong to the preceding range. Borrow arrays, not the movable chapter candidate.
static const html_slice_block_t *range_at(size_t off) {
    if (!s_range_count) return NULL;
    size_t lo=0,hi=s_range_count;
    while (lo+1<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (s_ranges[mid].start<=off) lo=mid;
        else hi=mid;
    }
    return &s_ranges[lo];
}

static int range_image(const html_slice_block_t *span) {
    if (!span || !(span->end_flags&HTML_SLICE_IMAGE)) return -1;
    const size_t index=(size_t)(span-s_ranges);
    size_t lo=0,hi=s_change_count;
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (s_changes[mid].first<index) lo=mid+1;
        else hi=mid;
    }
    return lo<s_change_count && s_changes[lo].first==index?(int)s_changes[lo].art-1:-1;
}

// 借用按章节绝对字节定位的字体区间。/ Borrow face intervals addressed by absolute chapter bytes.
static const html_run_t* s_runs;
static size_t s_run_count;

typedef struct {
    book_layout_glyph_t *glyphs;
    size_t count, page;
    uint32_t generation;
    bool complete, overflow;
} glyph_map_t;
static bool s_glyph_enabled;
void book_layout_enable_selection(bool enabled) { s_glyph_enabled = enabled; }
static glyph_map_t s_glyph_maps[2];
static glyph_map_t *s_glyph_out;
static size_t s_glyph_base;
const book_layout_glyph_t *book_layout_glyphs(size_t page, size_t *count) {
    const glyph_map_t *map = &s_glyph_maps[0];
    if (count) *count = 0;
    if (!map->glyphs || !map->complete || map->overflow || map->page != page ||
        map->generation != s_generation) return NULL;
    if (count) *count = map->count;
    return map->glyphs;
}

static void record_glyph(void *context, const ttf_glyph_position_t *p) {
    (void)context;
    ttf_glyph_position_t cell = *p;
    glyph_map_t *map = s_glyph_out;
    if (!map || !map->glyphs || map->overflow) return;
    // 行尾补出的连字符没有原文字节，也不应成为可选字形。
    // The display-only hyphen has no source byte and is not selectable.
    if (cell.start >= s_line_source_bytes) return;
    if (map->count >= BOOK_LAYOUT_GLYPH_MAX || cell.end < cell.start ||
        s_glyph_base > UINT32_MAX || cell.end > UINT32_MAX - s_glyph_base ||
        cell.end - cell.start > UINT16_MAX || cell.x < 0 || cell.y < 0 ||
        cell.x > INT16_MAX || cell.y > INT16_MAX || cell.width <= 0 || cell.height <= 0 ||
        cell.width > INT16_MAX || cell.height > INT16_MAX) { map->overflow = true; return; }
    map->glyphs[map->count++] = (book_layout_glyph_t){
        .start = (uint32_t)(s_glyph_base + cell.start), .length = (uint16_t)(cell.end - cell.start),
        .x = cell.x, .y = cell.y, .width = cell.width, .height = cell.height};
}
typedef struct { int start, end; bool vertical; } reading_guide_span_t;
static void draw_reading_guide(uint8_t *fb, EpdRect area, reading_guide_span_t span) {
    int origin = span.vertical ? area.y : area.x;
    int limit = origin + (span.vertical ? area.height : area.width);
    int start = origin, end = limit;
    if (s_reading_line_follow_text) {
        if (span.start > start) start = span.start;
        if (span.end < end) end = span.end;
    }
    if (start >= end) return;
    const bool dots = s_reading_line == 2;
    const book_guide_field_t size = dots ? BOOK_GUIDE_DOT_SIZE : BOOK_GUIDE_DASH_LENGTH;
    const book_guide_field_t density = dots ? BOOK_GUIDE_DOT_DENSITY : BOOK_GUIDE_DASH_DENSITY;
    const int dash = s_reading_line == 3 ? end - start : book_guide_value(size, s_guide.level[size]);
    const int period = dash + book_guide_value(density, s_guide.level[density]);
    // 夜间反色前与正文同为纯黑，避免灰线在差分翻页中先于文字显形。
    // Match black body ink before night inversion so gray guides cannot appear ahead of text during differential turns.
    const uint8_t gray = s_reading_line_monochrome ? 0x00 : book_guide_value(BOOK_GUIDE_INK, s_guide.level[BOOK_GUIDE_INK]);
    // 裁短范围仍沿用正文原点的虚实相位。/ Clipped guides retain the body's dash phase.
    int pos = s_reading_line == 3 ? start : origin + (start - origin) / period * period;
    for (; pos < end; pos += period) {
        int first = pos < start ? start : pos;
        int last = pos + dash < end ? pos + dash : end;
        if (first >= last) continue;
        if (dots && dash > 2) {
            // 沿短轴逐行裁切圆点，端点不越过跟随范围。/ Clip each dot scanline to the text span, including partial end dots.
            static const uint8_t inset[7][6] = {
                [3] = {1,0,1}, [4] = {1,0,0,1}, [5] = {1,0,0,0,1}, [6] = {2,1,0,0,1,2}
            };
            for (int i = 0; i < dash; ++i) {
                int trim = inset[dash][i];
                int a = first > pos + trim ? first : pos + trim;
                int b = last < pos + dash - trim ? last : pos + dash - trim;
                if (b <= a) continue;
                EpdRect strip = span.vertical ? (EpdRect){area.x + i, a, 1, b - a}
                                              : (EpdRect){a, area.y + i, b - a, 1};
                epd_fill_rect(strip, gray, fb);
            }
            continue;
        }
        EpdRect segment = area;
        if (span.vertical) { segment.y = first; segment.height = last - first; }
        else { segment.x = first; segment.width = last - first; }
        epd_fill_rect(segment, gray, fb);
    }
}

void book_layout_set_runs(const html_run_t* runs, size_t count) {
    s_runs = (runs != NULL && count > 0) ? runs : NULL;
    s_run_count = s_runs != NULL ? count : 0;
}

/* ---- 正文内链 / Body links ---- */

// 内链与 run 表一样由调用方借用；绘制时把每条链接在当前页的落笔范围记下来，
// 点按只需查这张小表，不必在触摸回调里重新折行或量字。
// The link table is borrowed like the run table. Drawing records where each link landed on
// the page, so a tap only reads this small table instead of re-wrapping or measuring text in
// the touch callback.
static const html_link_t* s_links;
static size_t s_link_count;

void book_layout_set_links(const html_link_t* links, size_t count) {
    s_links = (links != NULL && count > 0) ? links : NULL;
    s_link_count = s_links != NULL ? count : 0;
}

void book_layout_adopt_page(size_t page) {
    glyph_map_t *next = &s_glyph_maps[1];
    if (next->complete && next->page == page && next->generation == s_generation) {
        glyph_map_t old = s_glyph_maps[0];
        s_glyph_maps[0] = *next;
        *next = old;
        next->complete = false;
    } else if (s_glyph_maps[0].page != page || s_glyph_maps[0].generation != s_generation)
        s_glyph_maps[0].complete = false;
}

int book_layout_link_at(size_t page, int x, int y) {
    const native_part_t *part=native_part(page,false);
    if (part->map.count || s_native_flow_text) {
        const re_page_t *paint=native_page(page);
        const re_dom_t *dom=re_page_dom(paint);
        uint32_t link=re_page_hit(paint,x-s_rect.x,y-s_rect.y);
        if (!link) return -1;
        for (size_t i=0;i<s_native_asset_count;++i)
            if (s_native_assets[i].link==link) return s_native_assets[i].link_index;
        if (!s_link_count || !s_native_strings) return -1;
        const char *href=re_dom_attr(dom,link,"href");
        if (!href) return -1;
        uint32_t offset=re_dom_source(dom,link);
        if (!s_native_flow_text) {
            uint32_t text=re_dom_next_text(dom,link);
            if (!text) return -1;
            uint32_t ancestor=re_dom_node(dom,text)->parent;
            while (ancestor && ancestor!=link) ancestor=re_dom_node(dom,ancestor)->parent;
            if (!ancestor || !re_position_to_old(s_slice_legacy.count?&s_slice_legacy:&part->map,
                re_dom_text_offset(dom,text),&offset)) return -1;
        }
        size_t lo=0,hi=s_link_count;
        while (lo<hi) {
            size_t mid=lo+(hi-lo)/2;
            if (s_links[mid].offset+s_links[mid].len<=offset) lo=mid+1;
            else hi=mid;
        }
        if (lo>=s_link_count || s_links[lo].offset>offset) return -1;
        // 混合章已逐条证明标签和落点；不同格式的 href 不能按字面比较。/ Hybrid labels and destinations are already proven; href spellings can differ.
        if (s_native_hybrid) return (int)lo;
        if (s_links[lo].href<s_native_strings_len && s_links[lo].href_len<=s_native_strings_len-s_links[lo].href &&
            strlen(href)==s_links[lo].href_len && !memcmp(href,s_native_strings+s_links[lo].href,s_links[lo].href_len)) return (int)lo;
        return -1;
    }
    return -1;
}

// 装载失败或没装载的槽一律退回系统字体：拿一张空字体去量宽会得到零。
// A slot that failed to load, or never loaded, falls back to the system face; measuring an
// empty face would return zero.
static uint8_t slot_ready_or_system(uint8_t slot) {
    if (slot != TTF_FONT_SLOT_SYSTEM && !ttf_font_slot_ready(slot)) return TTF_FONT_SLOT_SYSTEM;
    return slot;
}

// 插图容器常带全角空白、零宽字符和换行实体；它们不是可阅读的独立段落。
// Image wrappers often contain fullwidth spaces, zero-width characters and line-break entities, not readable paragraphs.
static bool image_spacing_block(const html_slice_block_t* block) {
    if (!block || (block->end_flags&HTML_SLICE_IMAGE)) return false;
    size_t end = html_span_end(block);
    for (size_t at = block->start; at < end;) {
        uint32_t cp;
        size_t n = re_utf8_read_nonzero(s_text + at, end - at, &cp);
        if (!n) return false;
        bool space = cp == ' ' || (cp >= '\t' && cp <= '\r') || cp == 0x85 || cp == 0xa0 ||
                     cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200b) || cp == 0x2028 ||
                     cp == 0x2029 || cp == 0x202f || cp == 0x205f || cp == 0x2060 ||
                     cp == 0x3000 || cp == 0xfeff;
        if (!space) return false;
        at += n;
    }
    return true;
}

static size_t visible_start(size_t off, size_t limit);

// 统一排版跳过完整空白行，保留原文与段落起点，不能吞掉软折行后的内容。
// Uniform layout skips whole blank lines while retaining source offsets and soft-wrapped content.
static size_t skip_blank_lines(size_t off) {
    while (off < s_len) {
        const html_slice_block_t *block = range_at(off);
        if (block && (block->end_flags&HTML_SLICE_IMAGE)) break;
        if (off && s_text[off - 1] != '\n' && s_text[off - 1] != '\r' &&
            (!block || off != block->start)) break;
        size_t limit = block ? html_span_end(block) : s_len;
        size_t visible = visible_start(off, limit);
        if (visible < limit && s_text[visible] != '\r' && s_text[visible] != '\n') break;
        off = visible;
        if (off < s_len && s_text[off] == '\r') ++off;
        if (off < s_len && s_text[off] == '\n') ++off;
    }
    return off;
}

static bool image_block_visible(const html_slice_block_t* block) {
    return s_images_visible && (s_book_styles || !(block->end_flags&HTML_FLOW_BACKGROUND));
}

// 保留原文字节位置；原书模式只跳过插图相邻留白，统一模式还跳过文本空行。
// Preserve source offsets; original style skips image spacers, uniform style also skips blank text lines.
static size_t skip_image_spacing(size_t off) {
    while (off < s_len) {
        size_t visible = s_book_styles ? off : skip_blank_lines(off);
        if (visible != off) { off = visible; continue; }
        if (!s_range_count) break;
        const html_slice_block_t* block = range_at(off);
        if (block->start != off) break;
        size_t end = html_span_end(block);
        if ((block->end_flags&HTML_SLICE_IMAGE)) {
            // 关闭书内样式时忽略由 CSS body background-image 注入的装饰底图。
            // Ignore decorative backdrops synthesized from CSS body background-image when book styles are off.
            if (image_block_visible(block)) break;
        } else {
            if (!image_spacing_block(block)) break;
            size_t first = (size_t)(block - s_ranges), last = first + 1;
            while (last < s_range_count && image_spacing_block(&s_ranges[last])) ++last;
            bool adjacent = (first > 0 && (s_ranges[first - 1].end_flags&HTML_SLICE_IMAGE)) ||
                            (last < s_range_count && (s_ranges[last].end_flags&HTML_SLICE_IMAGE));
            if (!adjacent) break;
            end = html_span_end(&s_ranges[last - 1]);
        }
        off = end;
        if (off < s_len && s_text[off] == '\n') ++off;
    }
    return off;
}

uint32_t book_layout_generation(void) { return s_generation; }

static __attribute__((noinline)) void allocate_glyph_maps(void) {
    for (unsigned i=0;s_glyph_enabled && i<2;++i)
        s_glyph_maps[i].glyphs=heap_caps_malloc(BOOK_LAYOUT_GLYPH_MAX*sizeof(book_layout_glyph_t),PSRAM_CAPS);
}

static __attribute__((noinline)) bool valid_layout_rect(EpdRect rect) {
    return rect.width>0 && rect.height>0 && rect.x>=0 && rect.y>=0 &&
        rect.x<=INT_MAX-rect.width && rect.y<=INT_MAX-rect.height;
}

static void book_layout_free_active(void) {
    ++s_generation;
    re_arena_reset(&s_bounded_view.storage);s_bounded_view.page=NULL;
    for (unsigned i=0;i<(s_native_parts?s_native_parts:1u);++i) {
        re_chapter_reset(&s_native[i].chapter);
        s_native[i]=(native_part_t){0};
    }
    free(s_history_view.bytes); s_history_view=(slice_history_view_t){0};
    s_native_parts=0; s_native_remote_count=0; s_slice_legacy=(re_position_map_t){0}; s_slice_identity=false;
    s_native_assets=NULL; s_native_asset_count=0; s_native_doc=NULL; s_native_hybrid=false; s_native_flow_text=false; s_native_txt=false;
    s_native_strings=NULL; s_native_strings_len=0;
    for (unsigned i = 0; i < 2; ++i) { free(s_glyph_maps[i].glyphs); s_glyph_maps[i] = (glyph_map_t){0}; }
    s_glyph_out = NULL;
    free(s_images);
    s_pages = NULL;
    s_images = NULL;
    s_image_count = s_image_capacity = 0;
    s_text = NULL;
    s_count = s_len = 0;
    s_px = 0;
    s_ranges = NULL;
    s_changes = NULL;
    s_change_count = 0;
    s_range_count = 0;
    // 内链表和 run 表一样是借用的：重排不重建它，释放权归调用方。
    // The link table is borrowed like the run table: a re-layout keeps it and the caller owns
    // its lifetime.
    s_image_rect = (EpdRect){0, 0, 0, 0};
}

void book_layout_free(void) {
    book_layout_discard_neighbor();
    book_layout_free_active();
}

void book_layout_set_spacing(unsigned line_percent, unsigned paragraph_percent) {
    s_line_percent = line_percent >= BOOK_READER_LINE_MIN && line_percent <= BOOK_READER_LINE_MAX ? line_percent : 150;
    s_paragraph_percent = paragraph_percent <= 100 ? paragraph_percent : 50;
}
void book_layout_set_typography(int tracking_px) {
    s_tracking_px = tracking_px >= -15 && tracking_px <= 15 ? tracking_px : 0;
}
void book_layout_set_first_line_indent(unsigned em) {
    s_first_line_indent_em = em <= 3 ? em : 2;
}
void book_layout_set_first_line_indent_adjust(int px) {
    s_first_line_indent_adjust_px = px >= -100 && px <= 100 ? px : 0;
}
void book_layout_set_reading_line(unsigned style) {
    s_reading_line = style <= 3 ? style : 0;
}
void book_layout_set_guide_levels(book_guide_t guide) { s_guide = book_guide_normalize(guide); }
void book_layout_set_reading_line_follow_text(bool enabled) { s_reading_line_follow_text = enabled; }
void book_layout_set_reading_line_monochrome(bool enabled) { s_reading_line_monochrome = enabled; }
void book_layout_set_reading_line_offset(int offset_px) {
    s_reading_line_offset = offset_px < -8 ? -8 : offset_px > 8 ? 8 : offset_px;
}
void book_layout_set_images_visible(bool visible) { s_images_visible = visible; }
bool book_layout_images_visible(void) { return s_images_visible; }
void book_layout_set_book_styles(bool enabled) { s_book_styles = enabled; }
bool book_layout_book_styles(void) { return s_book_styles; }
void book_layout_set_text_ink(bool enabled) { s_text_ink = enabled; }
void book_layout_set_vertical(bool vertical) { s_vertical = vertical; }
bool book_layout_vertical(void) { return s_vertical; }
void book_layout_set_image_dims(book_layout_image_dims_fn fn, void* ctx) {
    s_dims_fn = fn;
    s_dims_ctx = ctx;
}

void book_layout_set_image_bleed_width(int screen_width) {
    s_image_bleed_width = screen_width > 0 ? screen_width : 0;
}

void book_layout_set_legacy_art_top_gap(int px) {
    s_legacy_art_top_gap=(int16_t)(px>0 && px<=(int)RE_PAINT_EDGE_MAX?px:0);
}

void book_layout_set_right_slack(int px) {
    s_right_slack = (uint16_t)(px > 0 && px <= UINT16_MAX ? px : 0);
}

EpdRect book_layout_image_rect(void) {
    return s_image_rect.width > 0 ? s_image_rect : s_rect;
}

// 每次重排由正文栏推出插图区域：通栏时宽度换成整屏并贴住面板原点，其余保持原样。
// 非对称边距下不能按正文栏居中，否则整屏插图会整体偏移出界。
// Derive the illustration region from the body column on every re-layout: full bleed takes the
// panel width anchored at the panel origin, everything else stays put. Centering on the body
// column would shift a full-bleed illustration off-panel once the margins differ.
static void resolve_image_rect(void) {
    s_image_rect = s_rect;
    if (s_image_bleed_width > s_rect.width) {
        s_image_rect.x = 0;
        s_image_rect.width = s_image_bleed_width;
    }
}

// 按插图区域等比缩放、不超过区域高、不放大——与参考实现同一套规则。
// Aspect-fit to the illustration region, never taller than it, never upscaled, matching the
// reference implementations.
static void fit_art(int *width,int *height,int cw,int ch) {
    int w=*width,h=*height;
    if (w>cw) { h=(int)((int64_t)h*cw/w); w=cw; }
    if (h>ch) { w=(int)((int64_t)w*ch/h); h=ch; }
    *width=w>0?w:1; *height=h>0?h:1;
}

static bool image_display_size(int image, int* out_w, int* out_h) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!s_dims_fn) return false;
    int w = 0, h = 0;
    if (!s_dims_fn(s_dims_ctx, image, &w, &h) || w <= 0 || h <= 0) return false;
    if (s_image_rect.width<=0 || s_image_rect.height<=0) return false;
    fit_art(&w,&h,s_image_rect.width,s_image_rect.height);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return true;
}

static bool record_page_image(uint32_t key,int image,int y,int w,int h) {
    if (s_image_count == s_image_capacity) {
        size_t cap = s_image_capacity ? s_image_capacity * 2 : 16;
        if (cap > PAGE_MAX * 4) return false;
        layout_image_t* grown = heap_caps_realloc(s_images, cap * sizeof(*grown), PSRAM_CAPS);
        if (!grown) return false;
        s_images = grown;
        s_image_capacity = cap;
    }
    s_images[s_image_count++]=(layout_image_t){(int16_t)image,(int16_t)y,(int16_t)w,(int16_t)h,key};
    return true;
}

static size_t page_image_begin(size_t page) {
    size_t lo=0,hi=s_image_count;
    while (lo<hi) {
        const size_t mid=lo+(hi-lo)/2;
        if ((s_images[mid].page_and_node>>IMAGE_PAGE_SHIFT)<page) lo=mid+1;
        else hi=mid;
    }
    return lo;
}
static const layout_image_t *page_image_at(size_t page,unsigned slot) {
    if (page>=s_count || slot>=s_image_count) return NULL;
    const size_t index=page_image_begin(page)+slot;
    return index<s_image_count && (s_images[index].page_and_node>>IMAGE_PAGE_SHIFT)==page?&s_images[index]:NULL;
}

int book_layout_page_image_count(size_t page) {
    return page<s_count?(int)(page_image_begin(page+1)-page_image_begin(page)):0;
}

bool book_layout_page_image_at(size_t page, int i, int* image, int* y, int* width, int* height) {
    const layout_image_t *rec=page_image_at(page,(unsigned)i);
    if (!rec) return false;
    if (image) *image = rec->image;
    if (y) *y = rec->y;
    if (width) *width = rec->width;
    if (height) *height = rec->height;
    return true;
}

static const html_slice_block_t* whole_page_image_block(size_t page) {
    if (page >= s_count || !s_range_count) return NULL;
    const size_t start = book_layout_page_start_offset(page);
    const html_slice_block_t* block = range_at(start);
    if (!block || block->start != start || !(block->end_flags&HTML_SLICE_IMAGE)) return NULL;
    // 单一图指令明确表示图页，不会把下页省略的段首留白误算到图页。/ A single raster command proves a whole-art page even before trimmed leading text.
    if (s_native_flow_text) {
        if (re_page_command_count(native_page(page))==1u) return block;
        // 无尺寸的独页占位在低内存页尚未物化时，也必须交给外层整页解码。
        // An indexed size-less sentinel must reach outer full-page decoding even before materialization.
        if (s_bounded_view.page) for (size_t i=0;i<s_native_asset_count;++i)
            if (!s_native_assets[i].width && s_native_assets[i].old==block->start) return block;
    }
    // 图片流进正文之后，插图常常正好落在页首，只判断"页首是图片块"会把普通文字页也算成整页插图。
    // 整页图只覆盖这一图块及已跳过的空白；正文有墨迹则仍是混排页。
    // Once images flow into the page an inline image often sits at the top, so testing only the
    // page start also matched ordinary text pages. Require only this image plus spacers
    // skipped by layout: whole gray bitmaps need the stronger refresh.
    size_t after = html_span_end(block);
    if (after < s_len && s_text[after] == '\n') ++after;
    size_t page_end = book_layout_page_start_offset(page + 1);
    return after <= page_end && (after == page_end || skip_image_spacing(after) >= page_end) ? block : NULL;
}

int book_layout_page_image(size_t page) {
    const html_slice_block_t* block = whole_page_image_block(page);
    return block && image_block_visible(block) ? range_image(block) : -1;
}

bool book_layout_page_is_hidden_image(size_t page) {
    if (page >= s_count || !s_range_count) return false;
    size_t begin = book_layout_page_start_offset(page);
    size_t end = book_layout_page_start_offset(page + 1);
    // 导航允许被布局跳过的空白，但不跳过纯正文空页或含可见插图的页。
    // Navigation tolerates spacers skipped by layout, but never skips a text-only blank page or a visible illustration.
    if (begin >= end || skip_image_spacing(begin) < end) return false;
    const html_slice_block_t* first = range_at(begin);
    if (!first) return false;
    for (const html_slice_block_t* block = first; block < s_ranges + s_range_count && block->start < end; ++block)
        if ((block->end_flags&HTML_SLICE_IMAGE) && !image_block_visible(block)) return true;
    return false;
}

// 行高以当前字体真实 1em 字身为 100% 基准，避免 hhea 上下留白偏大的字体被行距百分比二次放大。
// Base line height on the active face's 1em body size so tall hhea padding is not compounded by line spacing.
static int line_em_for(int px) {
    int em = ttf_em_px(px);
    if (em < 1) return px > 0 ? px : 1;
    return em > px ? px : em;
}
static int line_height_for(int px) {
    return (int)((unsigned)line_em_for(px) * s_line_percent / 100);
}
static int gap_for(int height, bool heading) {
    return (int)((unsigned)height * s_paragraph_percent / (heading ? 150 : 100));
}

// 定位印刷空白后的字节；仅在统一排版时用它代替段首。/ Locate text after printed blanks; replace the paragraph start only in uniform mode.
static size_t visible_start(size_t off, size_t limit) {
    while (off < limit) {
        uint32_t cp;
        size_t n = re_utf8_read_nonzero(s_text + off, limit - off, &cp);
        if (!n) break;
        if (re_indent_blank(cp)) {
            off += n; continue;
        }
        break;
    }
    return off;
}

/* ---- 原生文本与标记投影 / Native text and markup projection ---- */
typedef struct {
    const char *bytes;
    size_t length, visible, part;
    const book_txt_t *txt;
} native_text_t;
static esp_err_t native_flow_leaves(re_dom_t *dom,uint32_t parent,const char *text,size_t off,size_t limit,bool mark) {
    // 保留确切字节；2 KiB 文本叶不会从 UTF-8 字符中间切开。/ Preserve exact bytes in 2 KiB leaves without splitting a scalar.
    while (off<limit) {
        size_t end=limit-off>RE_HTML_TEXT_CHUNK?off+RE_HTML_TEXT_CHUNK:limit;
        if (end<limit) while (((uint8_t)text[end]&0xc0u)==0x80u) --end;
        uint32_t node;
        esp_err_t err=re_dom_add_text_span(dom,parent,(uint32_t)off,end-off,&node);
        if (err==ESP_OK && mark) err=re_dom_mark_flow_text(dom,node);
        if (err!=ESP_OK) return err;
        off=end;
    }
    return ESP_OK;
}
// 只在显示层收起段尾空白和章前横线；原文仍以不可见文本叶参与所有字节定位。
// Collapse trailing blanks and chapter rules for display only. Hidden spans still own their logical bytes.
static size_t txt_trim_end(const char *s,size_t end,bool breaks) {
    while (end) {
        char c=s[end-1];
        if (c==' ' || c=='\t' || (breaks && (c=='\n' || c=='\r'))) --end;
        else if (end>=3 && (!memcmp(s+end-3,"　",3) || !memcmp(s+end-3,"\xef\xbb\xbf",3))) end-=3;
        else if (end>=2 && !memcmp(s+end-2,"\xc2\xa0",2)) end-=2;
        else break;
    }
    return end;
}
static size_t txt_rule_start(const char *s,size_t begin,size_t end) {
    size_t stop=txt_trim_end(s,end,true),at=stop;
    while (at>begin && s[at-1]=='-') --at;
    return stop-at>=6 && (at==begin || s[at-1]=='\n' || s[at-1]=='\r') ? at : end;
}
static size_t txt_line_start(const char *s,size_t at,size_t end) {
    while (at<end) {
        if (s[at]==' ' || s[at]=='\t' || s[at]=='\n' || s[at]=='\r') ++at;
        else if (end-at>=3 && (!memcmp(s+at,"　",3) || !memcmp(s+at,"\xef\xbb\xbf",3))) at+=3;
        else if (end-at>=2 && !memcmp(s+at,"\xc2\xa0",2)) at+=2;
        else break;
    }
    return at;
}
static size_t txt_line_end(const char *s,size_t at,size_t end) {
    while (at<end && s[at]!='\r' && s[at]!='\n') ++at;
    return txt_trim_end(s,at,false);
}

// 仅给已验证的目录行建标题块。普通段落仍按 2 KiB 共用叶，不按换行数分配 DOM。
// Only indexed heading lines get blocks; ordinary paragraphs share 2 KiB leaves regardless of line count.
static esp_err_t native_plain_populate(void *ctx,re_dom_t *dom) {
    const native_text_t *text=ctx;
    const char *s=text->bytes;
    const size_t limit=text->visible;
    esp_err_t err=re_dom_bind_text(dom,s,text->length);
    size_t off=0;
    const book_txt_t *txt=text->txt;
    if (txt && text->part<txt->count) {
        size_t lo=0,hi=txt->nav_count;
        while (lo<hi) {
            size_t mid=lo+(hi-lo)/2;
            if (txt->nav[mid].part<text->part) lo=mid+1;
            else hi=mid;
        }
        // 无独立目录时，只有真实章名才能作题头，不把 Part 占位当作正文首行。
        // Without a separate TOC, only real chapter names qualify, never synthetic Part labels.
        bool legacy=!txt->nav_count && strncmp(txt->entries[text->part].title,"Part ",5);
        // 密集目录不为每一行建块，退回相同的段落整理，避免极短章节耗尽页树预算。
        // Keep whitespace normalization but skip heading blocks for abnormally dense TOCs.
        const size_t max_headings=128;
        size_t row=lo;
        if (lo+max_headings<txt->nav_count && txt->nav[lo+max_headings].part==text->part) row=txt->nav_count;
        while (err==ESP_OK && (legacy || (row<txt->nav_count && txt->nav[row].part==text->part))) {
            size_t at=legacy?0:txt->nav[row].text_offset;
            legacy=false;
            ++row;
            if (at<off || at>=limit || (at && s[at-1]!='\r' && s[at-1]!='\n')) continue;
            size_t begin=txt_line_start(s,at,limit),end=txt_line_end(s,begin,limit);
            if (begin>=end || end-begin>256) continue;
            size_t rule=txt_rule_start(s,off,at);
            err=native_flow_leaves(dom,0,s,off,rule,false);
            if (err==ESP_OK) err=native_flow_leaves(dom,0,s,rule,begin,true);
            uint32_t heading;
            if (err==ESP_OK) err=re_dom_add_element(dom,0,RE_TAG_H3,NULL,0,0,(uint32_t)at,&heading);
            if (err==ESP_OK) err=native_flow_leaves(dom,heading,s,begin,end,false);
            // 只折叠相邻、去两端空白后逐字相同的题头，不按章号删去不同的文字。
            // Fold only adjacent identical headings after trimming, never different text with the same number.
            size_t next=txt_line_start(s,end,limit);
            size_t after=txt_line_end(s,next,limit);
            off=after>=next && after-next==end-begin && !memcmp(s+begin,s+next,end-begin)?after:end;
            if (err==ESP_OK) err=native_flow_leaves(dom,0,s,end,off,true);
        }
    }
    if (err==ESP_OK) err=native_flow_leaves(dom,0,s,off,limit,false);
    return err==ESP_OK?native_flow_leaves(dom,0,s,limit,text->length,true):err;
}
typedef struct { uint16_t width,height; } compat_probe_t;
#define COMPAT_PROBE_MISSING UINT16_MAX

typedef struct { const char *path; uint16_t width,height; } native_probe_t;
typedef struct {
    reader_native_fonts_t fonts;
    const html_text_t *content;
    const re_dom_t *dom;
    size_t images,missing_images,next_link,next_run;
    compat_probe_t *probes;
    int px,pitch,em,indent;
    bool invalid_image;
} flow_style_t;
static int native_asset_index(uint32_t node);
static bool bounded_image_dimensions(void *ctx,uint32_t node,const re_dom_image_t *image,uint16_t *w,uint16_t *h) {
    (void)ctx;(void)image;
    const int i=native_asset_index(node);
    if (i<0 || !s_native_assets[i].width) return false;
    *w=s_native_assets[i].width; *h=s_native_assets[i].height;
    return true;
}
typedef struct { uint32_t page_key; size_t *sentinels; } native_image_capture_t;
static esp_err_t collect_native_image(void *ctx,const re_page_t *p,const re_paint_cmd_t *c);

static bool native_flow_image_dimensions(void *ctx,uint32_t id,const re_dom_image_t *image,uint16_t *w,uint16_t *h) {
    flow_style_t *style=ctx;
    const uint32_t at=re_dom_source(style->dom,id);
    const html_slice_block_t *b=range_at(at);
    const int art=range_image(b);
    int width,height;
    // 使用与旧路径同一个本地探针及等比缩放；绘制阶段不再查询尺寸。
    // Use the same local probe and aspect fit as the old path; paint never probes dimensions.
    if (!b || b->start!=at || art<0 || (size_t)art>=style->content->image_count ||
        strcmp(image->src,style->content->images[art])) {
        style->invalid_image=true;
        return false;
    }
    compat_probe_t *probe=&style->probes[art];
    // 宽度 0 尚未探测；UINT16_MAX 是缺图，不可能与版心内的实际宽度冲突。
    // Zero is unprobed; UINT16_MAX means missing and cannot equal a width within the body.
    if (!probe->width) {
        if (image_display_size(art,&width,&height)) {
            *probe=(compat_probe_t){(uint16_t)width,(uint16_t)height};
        } else {
            probe->width=COMPAT_PROBE_MISSING;
            ++style->missing_images;
        }
    }
    if (probe->width==COMPAT_PROBE_MISSING) return false;
    *w=probe->width; *h=probe->height;
    return true;
}
static esp_err_t native_flow_image(flow_style_t *style,re_dom_t *dom,uint32_t at,int art,int trailing) {
    if (!s_native_pixels || !s_dims_fn) return ESP_ERR_NOT_SUPPORTED;
    const char *path=style->content->images[art];
    uint32_t node;
    esp_err_t err=re_dom_add_element(dom,0,RE_TAG_IMG,NULL,0,RE_NODE_PROJECTED_IMAGE,at,&node);
    if (err==ESP_OK) err=re_dom_set_attr(dom,node,"src",3,path,strlen(path));
    if (err==ESP_OK && trailing) {
        char css[36];
        const int n=snprintf(css,sizeof(css),"margin-top:%dpx",trailing);
        if (n<=0 || n>=(int)sizeof(css)) return ESP_ERR_INVALID_SIZE;
        err=re_dom_set_attr(dom,node,"style",5,css,(size_t)n);
    }
    if (err==ESP_OK) ++style->images;
    return err;
}
static esp_err_t native_flow_run_text(flow_style_t *style,re_dom_t *dom,uint32_t parent,
                                        size_t begin,size_t end) {
    while (s_book_styles && begin<end && style->next_run<s_run_count) {
        const html_run_t *r=&s_runs[style->next_run];
        const size_t after=r->offset+r->len;
        if (after<=begin) { ++style->next_run; continue; }
        if (r->offset>=end) break;
        const size_t stop=after<end?after:end;
        uint32_t node=parent;
        const uint8_t slot=slot_ready_or_system(r->slot);
        esp_err_t err=ESP_OK;
        if (slot) {
            // 合成字体名按实际槽绑定，与原书名或别名无关，不进入结构定位。
            // The synthetic family binds the actual slot, not the authored alias, and never becomes a structural locator.
            _Static_assert(TTF_FONT_SLOTS<=10,"single-digit projected slot");
            enum { family_start=sizeof("font-family:")-1u };
            char css[]="font-family:mogo-legacy-face-0";
            css[sizeof(css)-2u]=(char)('0'+slot);
            if (!style->fonts.family[slot]) style->fonts.family[slot]=re_css_family_key(css+family_start,sizeof(css)-family_start-1u);
            err=re_dom_add_element(dom,parent,RE_TAG_SPAN,NULL,0,0,(uint32_t)begin,&node);
            if (err==ESP_OK) err=re_dom_set_attr(dom,node,"style",5,css,sizeof(css)-1u);
        }
        if (err==ESP_OK) err=native_flow_leaves(dom,node,s_text,begin,stop,false);
        if (err!=ESP_OK) return err;
        begin=stop;
    }
    return native_flow_leaves(dom,parent,s_text,begin,end,false);
}
static esp_err_t native_flow_link_text(flow_style_t *style,re_dom_t *dom,uint32_t parent,
                                         size_t begin,size_t end) {
    const html_text_t *content=style->content;
    while (style->next_link<content->link_count) {
        const html_link_t *link=&content->links[style->next_link];
        const size_t after=link->offset+link->len;
        if (after<=begin) { ++style->next_link; continue; }
        if (link->offset>=end || begin==end) break;
        size_t start=link->offset>begin?link->offset:begin, stop=after<end?after:end;
        esp_err_t err=native_flow_run_text(style,dom,parent,begin,start);
        uint32_t node;
        if (err==ESP_OK) err=re_dom_add_element(dom,parent,RE_TAG_A,NULL,0,link->image_noteref?RE_NODE_NOTEREF:0,(uint32_t)start,&node);
        if (err==ESP_OK) err=re_dom_set_attr(dom,node,"href",4,content->strings+link->href,link->href_len);
        // 原书符号未必有字形；仅绘制时用等长的「注」代替 U+FFFC，不改正文与书位。
        // Original symbols may lack glyphs. Paint 注 in place of U+FFFC, preserving text and offsets.
        if (err==ESP_OK) err=link->icon_source ? re_dom_add_text(dom,node,"注",sizeof("注")-1,(uint32_t)start,NULL) :
            native_flow_run_text(style,dom,node,start,stop);
        // 旧链接只增加热区，不加原书样式的下划线；关闭书内样式时注释标记以角标显示。
        // Legacy links add hit areas without authored underlines; with book styles off, note markers render as superscripts.
        static const char ink[]="text-decoration:none";
        static const char note_sup[]="text-decoration:none;font-size:0.75em;vertical-align:super";
        const bool sup=link->icon_source || (!s_book_styles && err==ESP_OK && re_css_note_ref_link(dom,node));
        if (err==ESP_OK) err=re_dom_set_attr(dom,node,"style",5,sup?note_sup:ink,sup?sizeof(note_sup)-1u:sizeof(ink)-1u);
        if (err!=ESP_OK) return err;
        begin=stop;
        if (after<=end) ++style->next_link;
    }
    return native_flow_run_text(style,dom,parent,begin,end);
}
// 只拼回由同一题头内单次 br 拆出的两个文本区间，不跨段、图片、前置目录或多次换行。
// Rejoin only two ranges from one heading separated by br, never distinct blocks, art, front matter or multiple breaks.
static bool native_flow_heading_pair(size_t i) {
    if (i+1>=s_range_count) return false;
    const html_slice_block_t *head=&s_ranges[i],*tail=&s_ranges[i+1];
    const unsigned mask=HTML_SLICE_IMAGE|HTML_SLICE_AUX|HTML_FLOW_HEADING|HTML_FLOW_BREAK;
    return (head->end_flags&mask)==(HTML_FLOW_HEADING|HTML_FLOW_BREAK) &&
           (tail->end_flags&mask)==HTML_FLOW_HEADING && html_span_level(tail)==html_span_level(head) &&
           tail->start==html_span_end(head)+1;
}
static esp_err_t native_flow_populate(void *ctx,re_dom_t *dom) {
    flow_style_t *style=ctx;
    style->dom=dom;
    esp_err_t bound=re_dom_bind_text(dom,s_text,s_len);
    if (bound!=ESP_OK) return bound;
    // 兼容读取把题头内的 br 写成两个带原文偏移的段。只在经典横排章首还原这个边界。
    // Legacy flow splits a heading at br. Reconstruct the boundary only for a classic horizontal opener.
    bool opener=!s_vertical && s_native_heading>=RE_HEADING_EMBLEM && s_native_heading<=RE_HEADING_PLAIN;
    int trailing=0;
    size_t next=0;
    html_flow_change_t attrs={0};
    for (size_t i=0;i<s_range_count;++i) {
        if (next<s_change_count && s_changes[next].first==i) attrs=s_changes[next++];
        const html_slice_block_t *span=&s_ranges[i];
        const size_t start=span->start,end=html_span_end(span);
        if (span->end_flags&HTML_SLICE_IMAGE) {
            if (image_block_visible(span)) {
                esp_err_t err=native_flow_image(style,dom,span->start,attrs.art-1,trailing);
                if (err!=ESP_OK) return err;
                trailing=s_vertical?0:style->px/2;
            }
            // 包括隐藏插图在内，占位符与 LF 始终计入旧正文，不发字格。
            // Even hidden illustrations retain their placeholder and LF, without emitting glyphs.
            esp_err_t err=native_flow_leaves(dom,0,s_text,start,end+(end<s_len),true);
            if (err!=ESP_OK) return err;
            continue;
        }
        const bool heading=span->end_flags&HTML_FLOW_HEADING,aux=span->end_flags&HTML_SLICE_AUX;
        const unsigned level=html_span_level(span);
        const re_tag_t tag=!aux && (level || heading)?RE_TAG_H1+(level?level-1u:0):RE_TAG_P;
        const unsigned flags=RE_NODE_PROJECTED_PARAGRAPH|(aux?RE_NODE_PROJECTED_AUX:0);
        uint32_t node;
        esp_err_t err=re_dom_add_element(dom,0,tag,NULL,0,flags,(uint32_t)start,&node);
        if (err!=ESP_OK) return err;
        // 旧段前距、上一段的段后距相加；样式只来自已经校验的数值，不再次读取书源或 CSS。
        // Add the legacy leading and previous trailing gap; project verified values without rereading the source or its CSS.
        const int px=style->px+(heading?8:0);
        const int pitch=heading?line_height_for(px):style->pitch;
        const int em=heading?line_em_for(px):style->em;
        char css[142];
        int leading=trailing+(s_book_styles?em*attrs.before/100:0);
        unsigned align=s_book_styles?attrs.align:0;
        int indent=heading?0:s_book_styles?em*attrs.indent/100:style->indent;
        const int n=snprintf(css,sizeof(css),"margin:%dpx 0 0;font-size:%dpx;line-height:%dpx;white-space:pre-wrap;text-align:%s;text-indent:%dpx",
            leading,px,pitch,align==1?"center":align==2?"right":heading?"left":"justify",indent);
        if (n<=0 || n>=(int)sizeof(css)) return ESP_ERR_INVALID_SIZE;
        err=re_dom_set_attr(dom,node,"style",5,css,(size_t)n);
        // 原书可直接用全角空格缩进；统一排版才隐藏段首空白，两种模式保留相同源字节。
        // Books may indent with fullwidth spaces. Only uniform mode hides them; both modes keep the source bytes.
        size_t begin=s_book_styles||heading?start:visible_start(start,end);
        if (err==ESP_OK) err=native_flow_leaves(dom,node,s_text,start,begin,true);
        if (err==ESP_OK) err=native_flow_link_text(style,dom,node,begin,end);
        if (err==ESP_OK && end<s_len) err=native_flow_leaves(dom,node,s_text,end,end+1,true);
        if (err!=ESP_OK) return err;
        // 只拼回有唯一回链的行内图及经解析器确认的同段后文；保留两侧不可见 LF。
        // Rejoin only proven icon references and their same-paragraph tails, retaining both hidden LFs.
        while (i+1<s_range_count && style->next_link<style->content->link_count) {
            const html_link_t *link=&style->content->links[style->next_link];
            if (!link->icon_source || link->offset!=s_ranges[i+1].start) break;
            const unsigned pieces=link->inline_tail?2:1;
            if (i+pieces>=s_range_count) return ESP_ERR_INVALID_SIZE;
            for (unsigned part=0;part<pieces;++part) {
                span=&s_ranges[++i];
                if (next<s_change_count && s_changes[next].first==i) attrs=s_changes[next++];
                const size_t stop=html_span_end(span);
                err=native_flow_link_text(style,dom,node,span->start,stop);
                if (err==ESP_OK && stop<s_len) err=native_flow_leaves(dom,node,s_text,stop,stop+1,true);
                if (err!=ESP_OK) return err;
            }
        }
        if (opener && native_flow_heading_pair(i)) {
            // 原 LF 已由隐藏叶保留；br 仅负责布局，两段文字仍使用各自的偏移和链接。
            // The hidden leaf retains the LF. The br adds layout only; text keeps its offsets and links.
            uint32_t br;
            err=re_dom_add_element(dom,node,RE_TAG_BR,NULL,0,0,(uint32_t)end,&br);
            span=&s_ranges[++i];
            if (next<s_change_count && s_changes[next].first==i) attrs=s_changes[next++];
            const size_t stop=html_span_end(span);
            if (err==ESP_OK) err=native_flow_link_text(style,dom,node,span->start,stop);
            if (err==ESP_OK && stop<s_len) err=native_flow_leaves(dom,node,s_text,stop,stop+1,true);
            if (err!=ESP_OK) return err;
        }
        if (!aux) opener=false;
        trailing=(span->end_flags&HTML_FLOW_BREAK)?0:gap_for(pitch,heading)+
            (s_book_styles?em*attrs.after/100:0);
    }
    return ESP_OK;
}
static bool native_flow_no_paragraph_gap(void *ctx,uint32_t offset) {
    (void)ctx;
    const html_slice_block_t *b=range_at(offset);
    return b && (b->end_flags&HTML_FLOW_BREAK) && offset==html_span_end(b);
}
static bool native_flow_assets(const re_dom_t *dom,const flow_style_t *style,bool by_index) {
    const size_t images=style->images;
    s_native_assets=re_arena_calloc(&s_native[0].chapter.storage,images,sizeof(*s_native_assets));
    if (!s_native_assets) return false;
    for (uint32_t node=1;node<re_dom_count(dom);++node) {
        if (!(re_dom_node(dom,node)->flags&RE_NODE_PROJECTED_IMAGE)) continue;
        const uint32_t at=re_dom_source(dom,node);
        const html_slice_block_t *b=range_at(at);
        const int art=range_image(b);
        re_dom_image_t image;
        if (s_native_asset_count==images || !b || b->start!=at || art<0 ||
            (size_t)art>=style->content->image_count || !re_dom_image(dom,node,&image)) return false;
        native_asset_t *a=&s_native_assets[s_native_asset_count++];
        *a=(native_asset_t){.path=image.src,.node=node,.old=at,.end=at+3u,.legacy=art};
        if (by_index) {
            const compat_probe_t probe=style->probes[art];
            if (!probe.width) return false;
            if (probe.width!=COMPAT_PROBE_MISSING) { a->width=probe.width; a->height=probe.height; }
        }
    }
    return s_native_asset_count==images;
}
static esp_err_t record_native_page_images(void *ctx,uint32_t index,const re_page_t *page) {
    native_image_capture_t capture={index<<IMAGE_PAGE_SHIFT,ctx};
    re_paint_cursor_t cursor;
    bool done=false;
    re_paint_begin(page,&cursor);
    const esp_err_t err=re_paint_replay(&cursor,UINT32_MAX,collect_native_image,&capture,&done);
    return err==ESP_OK && !done?ESP_ERR_INVALID_STATE:err;
}

static bool prepare_bounded_page(uint32_t page,bool compat_breaks) {
    const re_chapter_options_t options={.metrics={.ctx=&s_native_fonts,.glyph=reader_native_glyph,.warm_bounds=reader_native_warm_bounds,
        .horizontal_ink=reader_native_horizontal_ink,
        .vertical_advance=reader_native_vertical_advance,.vertical_ink=reader_native_vertical_ink,
        .hyphen=book_hyphen_en_breaks,.image=s_native_asset_count?bounded_image_dimensions:NULL,
        .plain_no_paragraph_gap=compat_breaks?native_flow_no_paragraph_gap:NULL}};
    if (re_chapter_materialize(&s_native[0].chapter,page,&options,&s_bounded_view)!=ESP_OK) return false;
    s_bounded_page=page;
    s_bounded_compat_breaks=compat_breaks;
    return true;
}
// 投影 DOM 的文字逻辑偏移和图槽源偏移就是旧字节坐标，不保留第二份页首表。
// Projected DOM text origins and art source offsets are already legacy byte coordinates; keep no second page table.
static uint32_t native_text_page_offset(const re_chapter_t *chapter,uint32_t page,bool uniform) {
    uint32_t within;
    const uint32_t node=re_chapter_page_origin(chapter,page,&within);
    if (!node) return RE_DOM_NO_OFFSET;
    const re_dom_t *dom=re_chapter_dom(chapter);
    const uint32_t at=re_dom_text_offset(dom,node);
    const re_node_t *entry=re_dom_node(dom,node);
    if (at!=RE_DOM_NO_OFFSET) {
        // 题头的目录落点在原始行首，而非去掉缩进后的首字。/ A TOC entry points at the raw line, not its first ink.
        if (uniform && !page) return 0;
        if (uniform && !within && entry && entry->parent) return re_dom_source(dom,entry->parent);
        return at+within;
    }
    return entry && (entry->flags&RE_NODE_PROJECTED_IMAGE)?re_dom_source(dom,node):RE_DOM_NO_OFFSET;
}
// 在同一个原生索引内提交已证明的旧字节序列，不需要第二张页首表。
// Seal the verified byte sequence in the same native index, without a second page table.
static bool seal_page_byte(re_chapter_t *chapter,uint32_t page,uint32_t byte,size_t limit,uint32_t *previous) {
    if (byte>=limit || (*previous!=RE_DOM_NO_OFFSET && byte<=*previous)) return false;
    *previous=byte;
    return re_chapter_set_page_byte(chapter,page,byte);
}
static __attribute__((noinline)) void native_text_options(re_chapter_options_t *options,flow_style_t *style,
    EpdRect rect,bool compat_breaks) {
    const bool styled=style->content!=NULL;
    *options=(re_chapter_options_t){
        .style={.plain_text=!styled,.book_style=styled,.font_px=(uint16_t)style->px,.plain_line_px=(uint16_t)style->pitch,
                .body_em=s_vertical?0:style->em,.body_ascent=ttf_em_ascender_px(style->px),.margin_right=s_right_slack,
                .paragraph_indent=RE_CSS_LENGTH(style->indent,RE_CSS_PX),
                .paragraph_space=RE_CSS_LENGTH(gap_for(style->pitch,false),RE_CSS_PX),
                .force_align=!styled,.paragraph_align=RE_CSS_JUSTIFY,.antialias=style->fonts.antialias,
                .heading_theme=styled?s_native_heading:0,.heading_px=s_native_heading_px},
        .geometry={.width=(uint16_t)rect.width,.height=(uint16_t)rect.height,.english_hyphen=true,.reading_guides=true,
                   .art_width=styled?(uint16_t)s_image_rect.width:0,.art_x=styled?(int16_t)(s_image_rect.x-rect.x):0},
        .metrics={.ctx=styled?(void *)style:&style->fonts,.glyph=reader_native_glyph,.warm_bounds=reader_native_warm_bounds,
                  .horizontal_ink=reader_native_horizontal_ink,
                  .vertical_advance=reader_native_vertical_advance,
                  .image=styled?native_flow_image_dimensions:NULL,
                  .vertical_ink=reader_native_vertical_ink,
                  .hyphen=book_hyphen_en_breaks,
                  .plain_no_paragraph_gap=compat_breaks?native_flow_no_paragraph_gap:NULL},
        .vertical=s_vertical,
    };
}

static esp_err_t build_text_chapter(re_chapter_t *chapter,re_chapter_options_t *options,flow_style_t *style,
    native_text_t *source,bool allow_index) {
    // 兼容插图使用已探测的尺寸快照；绘制不重算图槽。/ Replay frozen compatibility image dimensions; never probe them during paint.
    options->index_on_pressure=allow_index;
    const bool styled=style->content!=NULL;
    const re_chapter_populate_fn populate=styled?native_flow_populate:native_plain_populate;
    void *projection=styled?(void *)style:(void *)source;
    esp_err_t err=re_chapter_build(chapter,0,options,populate,projection);
    for (unsigned attempt=0;err==ESP_ERR_NO_MEM && allow_index && attempt<2;++attempt) {
        // 先用低水位账本；新申请仍被拒才借已登记的会话储备，始终重放同一份投影。
        // Try low-water admission first; if fresh grants still fail, borrow the session's admitted reserve for the same projection.
        if (attempt && !s_replay_bank.base) break;
        style->dom=NULL; style->images=style->next_link=style->next_run=0; style->invalid_image=false;
        options->index_only=true;
        options->geometry.bounded_recovery=true;
        options->geometry.replay_bank=attempt?&s_replay_bank:NULL;
        err=re_chapter_build(chapter,0,options,populate,projection);
    }
    return err;
}

// 只在正常准入的会话中预备低水位分页储备。/ Prime the low-water paging reserve only after normal session admission.
static __attribute__((noinline)) void prime_text_bank(size_t len,size_t blocks,bool admitted) {
    if (admitted && s_replay_bank_enabled && len<=48u*1024u && blocks<=128u)
        (void)re_arena_bank_prepare(&s_replay_bank);
}

static bool build_native_text(const char *text,size_t len,EpdRect rect,int px,int pitch,bool compat_breaks,
                              const html_text_t *projected,bool allow_index) {
    const bool styled=projected!=NULL;
    if (!len || rect.width > (int)RE_PAINT_EDGE_MAX ||
        rect.height > (int)RE_PAINT_EDGE_MAX || px > BOOK_READER_PX_MAX || memchr(text, 0, len)) return false;
    native_text_t source = {.bytes=text,.length=len,.visible=len};
    ttf_draw_set_runs(NULL,0);
    s_native_fonts = (reader_native_fonts_t){.tracking=(int8_t)s_tracking_px,.stroke=(int8_t)ttf_get_stroke_adjust_fine(),
                                             .antialias=ttf_get_antialias()};
    int indent = (int)s_first_line_indent_em * ttf_text_width_px(px, "　") + s_first_line_indent_adjust_px;
    if (s_range_count && s_book_styles) {
        // 无样式变化的兼容正文也不能凭空增加缩进。/ Do not invent indentation for markup without style changes.
        indent=0;
    } else if (s_range_count) {
        int em=ttf_text_width_px(px,"一");
        em=(em>0?em:px)+s_tracking_px;
        indent=s_first_line_indent_em?(int)s_first_line_indent_em*(em>0?em:1)+s_first_line_indent_adjust_px:0;
        if (indent<0 || indent+px>(s_vertical?rect.height:rect.width)) indent=0;
    }
    compat_probe_t small_probes[NATIVE_IMAGE_PROBE_MAX]={0}, *large_probes=NULL;
    // 只为超过栈内缓存的可见插图槽分配尺寸快照；每槽四字节，分页后不保留。
    // If visible art exceeds the inline cache, use four scratch bytes per slot, freed after pagination.
    if (styled && s_images_visible && projected->image_count>NATIVE_IMAGE_PROBE_MAX) {
        large_probes=heap_caps_calloc(projected->image_count,sizeof(*large_probes),PSRAM_CAPS);
        if (!large_probes) return false;
    }
    flow_style_t style={.fonts=s_native_fonts,.content=projected,.px=px,.pitch=pitch,.em=line_em_for(px),.indent=indent,
                          .probes=large_probes?large_probes:small_probes};
    re_chapter_options_t options;
    native_text_options(&options,&style,rect,compat_breaks);
    const esp_err_t err=build_text_chapter(&s_native[0].chapter,&options,&style,&source,allow_index);
    if (err!=ESP_OK) { free(large_probes); return false; }
    size_t pages = re_chapter_page_count(&s_native[0].chapter);
    // 原正文仍由会话借用；只有每页提示可证明是同一个 UTF-8 字节流时才启用新分页。
    // The session still borrows its old text; adopt native pages only when the offsets refer to this exact UTF-8 stream.
    const re_dom_t *dom=re_chapter_dom(&s_native[0].chapter);
    const bool by_index=!re_chapter_page(&s_native[0].chapter,0);
    const bool valid=pages && !style.invalid_image && re_dom_text_bytes(dom)==len &&
        (!style.images || native_flow_assets(dom,&style,by_index));
    free(large_probes);
    if (!valid) goto legacy;
    size_t sentinels=0;
    if (style.images) {
        if (by_index) {
            options.metrics.image=bounded_image_dimensions;
            if (re_chapter_replay_index(&s_native[0].chapter,&options.metrics,record_native_page_images,&sentinels)!=ESP_OK) goto legacy;
        } else for (size_t i=0;i<pages;++i) {
            if (record_native_page_images(&sentinels,(uint32_t)i,re_chapter_page(&s_native[0].chapter,(uint32_t)i))!=ESP_OK) goto legacy;
        }
    }
    if (sentinels!=style.missing_images || s_image_count+sentinels!=style.images) goto legacy;
    uint32_t previous=RE_DOM_NO_OFFSET;
    for (uint32_t i=0;i<pages;++i)
        if (!seal_page_byte(&s_native[0].chapter,i,native_text_page_offset(&s_native[0].chapter,i,false),len,&previous)) goto legacy;
    if (styled) s_native_fonts=style.fonts;
    if (by_index && !prepare_bounded_page(0,!styled && compat_breaks)) goto legacy;
    prime_text_bank(len,s_range_count,options.index_on_pressure && !options.geometry.bounded_recovery);
    s_count=pages;
    return true;
legacy:
    free(s_images);
    s_images=NULL; s_image_count=s_image_capacity=0;
    s_native_assets=NULL; s_native_asset_count=0;
    re_chapter_reset(&s_native[0].chapter);
    return false;
}
// 两种候选共用发布步骤；调用方在持有绘制锁时补齐自己的映射和图元。
// Publish both candidate types the same way; the caller attaches its maps and art under the draw lock.
static __attribute__((noinline)) void publish_native_chapter(const re_chapter_t *chapter,const re_chapter_view_t *view,
    const reader_native_fonts_t *fonts,const char *text,size_t len,EpdRect rect,int px,size_t pages,size_t selected) {
    book_layout_free();
    s_runs=NULL; s_run_count=0; s_links=NULL; s_link_count=0;
    s_native[0].chapter=*chapter; s_native_fonts=*fonts;
    s_bounded_view=*view; s_bounded_page=selected; s_bounded_compat_breaks=false;
    s_count=pages; s_text=text; s_len=len; s_rect=rect; s_px=px;
    resolve_image_rect();
    if (pages) allocate_glyph_maps();
}

bool book_layout_build_plain(const char *text,size_t len,EpdRect rect,int px,size_t offset,bool last,size_t *page) {
    return book_layout_build_plain_doc(NULL,0,text,len,rect,px,offset,last,page);
}
bool book_layout_build_plain_doc(const re_doc_t *doc,size_t part,const char *text,size_t len,
                                 EpdRect rect,int px,size_t offset,bool last,size_t *page) {
    if ((!text && len) || len>UINT32_MAX || px<=0 || px>BOOK_READER_PX_MAX || !valid_layout_rect(rect) ||
        rect.width>(int)RE_PAINT_EDGE_MAX || rect.height>(int)RE_PAINT_EDGE_MAX) return false;
    const int previous_slot=ttf_font_selected();
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    const int pitch=line_height_for(px);
    re_chapter_t next={0};
    re_chapter_view_t view={0};
    uint32_t selected=0,pages=0;
    flow_style_t style={.fonts={.tracking=(int8_t)s_tracking_px,.stroke=(int8_t)ttf_get_stroke_adjust_fine(),
        .antialias=ttf_get_antialias()},.px=px,.pitch=pitch,.em=line_em_for(px),
        .indent=(int)s_first_line_indent_em*ttf_text_width_px(px,"　")+s_first_line_indent_adjust_px};
    if (pitch>rect.height) goto reject;
    const book_txt_t *txt=doc && doc->format==RE_DOC_TXT?doc->state:NULL;
    if (txt && (part>=txt->count || !txt->entries || (txt->nav_count && !txt->nav))) goto reject;
    const bool uniform=txt && !s_book_styles;
    size_t visible=txt?txt_trim_end(text,len,true):len;
    if (uniform && part+1<txt->count && strncmp(txt->entries[part+1].title,"Part ",5)) {
        size_t rule=txt_rule_start(text,0,visible);
        if (rule && rule<visible) visible=txt_trim_end(text,rule,true);
    }
    if (visible) {
        native_text_t source={.bytes=text,.length=len,.visible=visible,.part=part,.txt=uniform?txt:NULL};
        re_chapter_options_t options;
        native_text_options(&options,&style,rect,false);
        options.geometry.uniform_plain=uniform;
        style.fonts.txt_bounds=txt!=NULL;
        if (uniform) options.style.heading_theme=s_native_heading;
        if (build_text_chapter(&next,&options,&style,&source,true)!=ESP_OK) goto reject;
        if (re_dom_text_bytes(re_chapter_dom(&next))!=len) goto reject;
        pages=re_chapter_page_count(&next);
        uint32_t previous=RE_DOM_NO_OFFSET;
        for (uint32_t i=0;i<pages;++i) {
            const uint32_t byte=native_text_page_offset(&next,i,uniform);
            if (!seal_page_byte(&next,i,byte,len,&previous)) goto reject;
            if (last || byte<=offset) selected=i;
        }
        if (pages && !re_chapter_page(&next,0) && re_chapter_materialize(&next,selected,&options,&view)!=ESP_OK) goto reject;
        if (pages) prime_text_bank(len,0,!options.geometry.bounded_recovery);
    }
    // 原生候选完成后才释放活动页；空章仍提交旧协议的静态零号页。
    // Release the active page only after native admission; empty chapters keep the existing static page at byte zero.
    if (!pages) re_chapter_reset(&next);
    publish_native_chapter(&next,&view,&style.fonts,text,len,rect,px,pages,selected);
    s_native_txt=txt!=NULL;
    if (!pages) { s_empty_offset=0; s_pages=&s_empty_offset; s_count=1; }
    if (page) *page=selected;
    return true;
reject:
    re_arena_reset(&view.storage);
    re_chapter_reset(&next);
    ttf_font_select(previous_slot);
    return false;
}

static bool native_flow_links_valid(const html_text_t *content) {
    if (!content->link_count) return s_link_count==0;
    if (!content->links || !content->strings || s_links!=content->links || s_link_count!=content->link_count) return false;
    size_t previous=0;
    for (size_t i=0;i<content->link_count;++i) {
        const html_link_t *l=&content->links[i];
        if (!l->len || l->offset<previous || l->offset>=s_len || l->len>s_len-l->offset ||
            !l->href_len || l->href>=content->strings_len || l->href_len>content->strings_len-l->href ||
            memchr(content->strings+l->href,0,l->href_len)) return false;
        const size_t after=l->offset+l->len;
        if (((uint8_t)s_text[l->offset]&0xc0u)==0x80u || (after<s_len && ((uint8_t)s_text[after]&0xc0u)==0x80u)) return false;
        // 旧行排只给文字标签登记热区；完整图占位可以落在链接内，但不能代替标签。
        // Legacy layout only hit-tests text labels. A complete raster cell may lie in the link,
        // but it must never stand in for its label.
        const html_slice_block_t *b=range_at(l->offset);
        if (l->icon_source) {
            if (!l->image_noteref || !b || !(b->end_flags&HTML_SLICE_IMAGE) || b->start!=l->offset ||
                html_span_end(b)!=after || l->len!=3) return false;
            previous=after;
            continue;
        }
        bool has_cell=false;
        for (;b && b<s_ranges+s_range_count && b->start<after;++b) {
            const size_t end=html_span_end(b);
            if (end<=l->offset) continue;
            if ((b->end_flags&HTML_SLICE_IMAGE) && (l->image_noteref || l->offset>b->start || after<end)) return false;
            has_cell=true;
        }
        if (!has_cell) return false;
        previous=after;
    }
    return true;
}
static bool native_flow_runs_valid(const html_text_t *content) {
    if (!s_book_styles) return true;
    if (s_run_count!=content->run_count || (content->run_count && (!content->runs || s_runs!=content->runs))) return false;
    size_t next=0;
    for (size_t i=0;i<s_range_count && next<s_run_count;++i) {
        const html_slice_block_t *span=&s_ranges[i];
        const size_t end=html_span_end(span);
        if (s_runs[next].offset>=end) continue;
        if (span->end_flags&HTML_SLICE_IMAGE) return false;
        size_t pos=span->start;
        do {
            const html_run_t *r=&s_runs[next++];
            if (!r->len || r->offset!=pos || r->len>end-pos || r->slot>=TTF_FONT_SLOTS ||
                ((uint8_t)s_text[pos]&0xc0u)==0x80u) return false;
            pos+=r->len;
        } while (pos<end && next<s_run_count);
        if (pos!=end) return false;
    }
    return next==s_run_count;
}
// 原书 DOM 无法采用时，用同一份正文、稀疏样式和绝对区间直接创建原生树。
// When authored DOM is ineligible, build a native tree from the same bytes, sparse changes and absolute spans.
static bool __attribute__((cold)) build_native_flow(const html_text_t *content,EpdRect rect,int px,int pitch) {
    if (!native_flow_links_valid(content) || !native_flow_runs_valid(content)) return false;
    bool compat_breaks=false,styled=content->image_count || content->link_count ||
        (s_book_styles && content->run_count);
    size_t images=0;
    styled|=content->change_count!=0;
    for (size_t i=0;i<content->count;++i) {
        const html_slice_block_t *span=&s_ranges[i];
        if (span->end_flags&HTML_SLICE_IMAGE) {
            if (images>=content->image_count || !content->images[images] || !*content->images[images] ||
                html_span_end(span)-span->start!=3u || memcmp(content->utf8+span->start,"\xef\xbf\xbc",3)) return false;
            ++images;
        }
        if ((span->end_flags&(HTML_FLOW_HEADING|HTML_FLOW_LEVEL_MASK)) ||
            visible_start(span->start,html_span_end(span))!=span->start) styled=true;
        compat_breaks|=(span->end_flags&HTML_FLOW_BREAK)!=0;
    }
    if (images!=content->image_count ||
        (images && (s_image_rect.width>(int)RE_PAINT_EDGE_MAX || s_image_rect.x-rect.x<INT16_MIN)) ||
        !build_native_text(content->utf8,content->len,rect,px,pitch,compat_breaks,styled?content:NULL,true)) return false;
    // 合成树只用于行排和命中旧字节；不得把树路径写入用户进度、书签或划线。
    // The synthetic tree is only for line flow and legacy hit offsets; never persist its paths.
    s_native_strings=content->strings;s_native_strings_len=content->strings_len;
    s_native_flow_text=true;
    return true;
}

// 旧路径已选中的嵌字必须在 DOM 中仍使用同槽，作者候选列表不一致就保留旧页。
// Require DOM styles to preserve the loaded face of every known legacy run; fall back if family resolution differs.
static bool native_fonts_match(const html_text_t *content,const re_dom_t *dom) {
    if (!s_book_styles || !content->run_count) return true;
    if (!content->runs) return false;
    const re_css_styles_t *styles=re_chapter_styles(&s_native[0].chapter);
    for (size_t i=0;i<content->run_count;++i) {
        const html_run_t *run=&content->runs[i];
        if (!run->slot) continue;
        if (run->slot>=TTF_FONT_SLOTS || !ttf_font_slot_ready(run->slot) || !s_native_fonts.family[run->slot] ||
            run->offset>content->len || run->len>content->len-run->offset) return false;
        uint32_t begin=(uint32_t)run->offset,end=begin+(uint32_t)run->len;
        while (end>begin && (unsigned char)content->utf8[end-1]<=0x20) --end;
        if (end==begin) continue;
        uint32_t from,to;
        if (!re_position_to_dom(&s_native[0].map,begin,&from) || !re_position_to_dom(&s_native[0].map,end-1,&to)) return false;
        for (uint32_t node=re_dom_text_seek(dom,from,NULL);node && re_dom_text_offset(dom,node)<=to;node=re_dom_next_text(dom,node+1)) {
            const re_style_t *style=re_css_style(styles,node);
            if (!style) return false;
            if ((uint32_t)style->value[RE_CSS_FONT_FAMILY]==s_native_fonts.family[run->slot]) continue;
            // 旧字串可能跨过标签间的缩进；仅折叠空白可沿用父字体，不放过可见字和保留空白。
            // A legacy run can bridge markup indentation. Only collapsible whitespace may use a different face.
            int ws=style->value[RE_CSS_WHITE_SPACE];
            if (ws!=RE_CSS_WS_NORMAL && ws!=RE_CSS_WS_NOWRAP) return false;
            const char *text=re_dom_text(dom,node);
            const uint32_t len=re_dom_node(dom,node)->text_len;
            for (uint32_t j=0;j<len;++j) if (!re_legacy_ascii_space((unsigned char)text[j])) return false;
        }
    }
    return true;
}

typedef struct {
    reader_native_fonts_t fonts;
    const html_text_t *content;
    const re_doc_t *doc,*shadow;
    native_probe_t probes[NATIVE_IMAGE_PROBE_MAX],*all_probes;
    size_t probe_cap;
    unsigned next_probe;
    bool missing;
    uint16_t neighbor_fragment;
} native_markup_metrics_t;

static bool native_asset_matches(const native_markup_metrics_t *m,const char *uri,const char *alias) {
    return alias && ((!m->shadow && !strcmp(uri,alias)) ||
                     re_doc_same_asset(m->doc,m->shadow?m->shadow:m->doc,uri,alias));
}

// 同一 DOM 路径共用一次尺寸探针，整章索引重试不驱逐已知尺寸。/ Reuse one probe per DOM URI without evicting verified dimensions during index retry.
static native_probe_t *native_image_probe(native_markup_metrics_t *m,const char *path) {
    if (!m->all_probes) {
        for (unsigned i=0;i<NATIVE_IMAGE_PROBE_MAX;++i)
            if (m->probes[i].path && !strcmp(m->probes[i].path,path)) return &m->probes[i];
        return NULL;
    }
    uint32_t hash=2166136261u;
    for (const unsigned char *p=(const unsigned char *)path;*p;++p) hash=(hash^*p)*16777619u;
    size_t mask=m->probe_cap-1,i=hash&mask,first=i;
    do {
        native_probe_t *probe=&m->all_probes[i];
        if (!probe->path || !strcmp(probe->path,path)) return probe;
        i=(i+1)&mask;
    } while (i!=first);
    return NULL;
}

static bool native_image_dimensions(void *ctx,uint32_t node,const re_dom_image_t *image,uint16_t *w,uint16_t *h) {
    (void)node;
    native_markup_metrics_t *m=ctx;
    if (image->src) {
        native_probe_t *probe=native_image_probe(m,image->src);
        if (probe && probe->path) {
            *w=probe->width; *h=probe->height;
            return true;
        }
        int width=0,height=0;
        if (s_native_dims && !m->shadow) (void)s_native_dims(s_dims_ctx,image->src,&width,&height);
        else if (m->content && m->content->images) for (size_t i=0;i<m->content->image_count;++i) {
            const char *alias=m->content->images[i];
            if (!native_asset_matches(m,image->src,alias)) continue;
            if (s_native_dims) (void)s_native_dims(s_dims_ctx,alias,&width,&height);
            else if (s_dims_fn) (void)s_dims_fn(s_dims_ctx,(int)i,&width,&height);
            break;
        }
        if (width>0 && height>0 && width<=UINT16_MAX && height<=UINT16_MAX) {
            if (!probe) probe=&m->probes[m->next_probe++%NATIVE_IMAGE_PROBE_MAX];
            *probe=(native_probe_t){image->src,*w=(uint16_t)width,*h=(uint16_t)height};
            return true;
        }
    }
    m->missing=true;
    return false;
}

// 仅跳过已配对的 U+FFFC 和旧图标脚注的生成标签，不吞掉书中的同样正文。
// Skip only paired U+FFFC image cells and generated note labels, never matching authored text.
static uint32_t native_skip_image(void *ctx,uint32_t at) {
    (void)ctx;
    size_t l=0,r=s_native_asset_count;
    while (l<r) {
        size_t m=l+(r-l)/2;
        if (s_native_assets[m].old<at) l=m+1; else r=m;
    }
    return l<s_native_asset_count && s_native_assets[l].old==at?s_native_assets[l].end:at;
}
static uint32_t native_noteref_parent(const re_dom_t *dom,uint32_t id) {
    for (uint32_t p=re_dom_node(dom,id)->parent;p;p=re_dom_node(dom,p)->parent) {
        const re_node_t *n=re_dom_node(dom,p);
        if (n->tag==RE_TAG_A) return n->flags&RE_NODE_NOTEREF?p:0;
    }
    return 0;
}
static const char *native_old_href(const html_text_t *c,const html_link_t *old) {
    // 旧字符串池只有长度，不保证 href 后有 NUL。/ Legacy pool entries have a length, not a NUL terminator.
    if (!c->strings || !old->href_len || old->href>=c->strings_len || old->href_len>c->strings_len-old->href ||
        old->offset>c->len || old->len>c->len-old->offset) return NULL;
    return c->strings+old->href;
}
static bool native_old_note(const html_text_t *c,const re_dom_t *dom,uint32_t link,size_t i) {
    const html_link_t *old=&c->links[i];
    const char *href=re_dom_attr(dom,link,"href");
    const char *old_href=native_old_href(c,old);
    if (!href || !old_href || strlen(href)!=old->href_len || memcmp(href,old_href,old->href_len) ||
        old->len<3 || old->len>6) return false;
    // 旧解析器仅在图标链接没有原标签时按 href 尾号生成 [N] 或 [*]。
    // The legacy parser generated [N] or [*] from the href only when there was no authored label.
    const char *end=href+old->href_len,*digits=end,*label=c->utf8+old->offset;
    while (digits>href && digits[-1]>='0' && digits[-1]<='9') --digits;
    size_t n=(size_t)(end-digits);
    return label[0]=='[' && label[old->len-1]==']' &&
        ((n && n<=4)? old->len==n+2 && !memcmp(label+1,digits,n) : old->len==3 && label[1]=='*');
}
static bool native_pair_images(const native_markup_metrics_t *metrics,const re_dom_t *dom,size_t total) {
    const html_text_t *content=metrics->content;
    if (total) {
        s_native_assets=re_arena_calloc(&s_native[0].chapter.storage,total,sizeof(*s_native_assets));
        if (!s_native_assets) return false;
    }
    size_t block=0,ordinary=0,note=0;
    for (uint32_t id=1;id<re_dom_count(dom);++id) {
        const re_node_t *node=re_dom_node(dom,id);
        // 纯矢量和对象仍走现有路径；本适配器只接受可一一核对的普通栅格插图。
        // Vector drawings and objects retain the legacy path; accept only paired raster illustrations here.
        if (node->tag==RE_TAG_SVG || (node->tag==RE_TAG_OTHER && !strcmp(re_dom_name(dom,id),"object"))) return false;
        if (node->tag!=RE_TAG_IMG && node->tag!=RE_TAG_IMAGE) continue;
        re_dom_image_t image;
        if (s_native_asset_count==total || !re_dom_image(dom,id,&image) || !image.src || !*image.src) return false;
        native_asset_t asset={.node=id,.path=image.src,.legacy=-1,.link=native_noteref_parent(dom,id)};
        if (asset.link) {
            while (note<content->link_count && !content->links[note].image_noteref) ++note;
            if (note==content->link_count || !native_old_note(content,dom,asset.link,note)) return false;
            const html_link_t *old=&content->links[note];
            // 有原标签（包括恰好等于生成标签的原文字）时不猜测。/ Never discard authored labels, even identical spellings.
            for (uint32_t text=re_dom_next_text(dom,asset.link);text;text=re_dom_next_text(dom,text+1)) {
                uint32_t p=re_dom_node(dom,text)->parent;
                while (p && p!=asset.link) p=re_dom_node(dom,p)->parent;
                if (!p) break;
                const char *label=re_dom_text(dom,text);
                const char *end=label+re_dom_node(dom,text)->text_len;
                while (label<end && (unsigned char)*label<=' ') ++label;
                if (label<end) return false;
            }
            asset.old=(uint32_t)old->offset; asset.end=asset.old+(uint32_t)old->len; asset.link_index=(uint16_t)note++;
        } else {
            while (block<content->count && !(s_ranges[block].end_flags&HTML_SLICE_IMAGE)) ++block;
            if (ordinary>=content->image_count || block>=content->count ||
                !native_asset_matches(metrics,image.src,content->images[ordinary])) return false;
            const html_slice_block_t *b=&s_ranges[block++];
            if ((b->end_flags&HTML_SLICE_SKIP) || html_span_end(b)-b->start!=3 ||
                memcmp(content->utf8+b->start,"\xef\xbf\xbc",3)) return false;
            asset.path=content->images[ordinary];
            asset.old=b->start; asset.end=asset.old+3; asset.legacy=(int16_t)ordinary++;
        }
        if (s_native_asset_count && asset.old<s_native_assets[s_native_asset_count-1].end) return false;
        s_native_assets[s_native_asset_count++]=asset;
    }
    return s_native_asset_count==total;
}
static int asset_index(const native_asset_t *assets,size_t count,uint32_t node) {
    size_t l=0,r=count;
    while (l<r) {
        size_t m=l+(r-l)/2;
        if (assets[m].node<node) l=m+1; else r=m;
    }
    return l<count && assets[l].node==node ? (int)l : -1;
}
static int native_asset_index(uint32_t node) { return asset_index(s_native_assets,s_native_asset_count,node); }
// 过深路径仅在逻辑字节可原样重放时生效；续字节或被裁剪的提示不能当成精确定位。
// A deep path may use its original logical byte; never promote a clipped hint or UTF-8 continuation byte to an exact landing.
static bool native_logical_text(const re_dom_t *dom,const re_xpointer_t *pos,re_xp_target_t target,uint32_t *out) {
    bool hinted=pos->flags==RE_XP_HINT_ONLY && target.match==RE_XP_HINT;
    if (!hinted && target.match!=RE_XP_EXACT) return false;
    uint32_t logical=re_dom_text_offset(dom,target.node);
    if (logical==RE_DOM_NO_OFFSET || target.offset>UINT32_MAX-logical) return false;
    logical+=target.offset;
    if (hinted && logical!=pos->text_off_hint) return false;
    *out=logical;
    return true;
}
static bool restore_offset(const re_dom_t *dom,const re_xpointer_t *p,uint16_t fragment,const re_position_map_t *map,
    const native_asset_t *assets,size_t count,uint32_t *out) {
    re_xp_target_t target=re_xpointer_resolve(dom,fragment,p);
    if (p->fragment!=fragment) return false;
    if (p->flags==RE_XP_ELEMENT) {
        if (target.match!=RE_XP_EXACT) return false;
        int asset=asset_index(assets,count,target.node);
        if (asset<0) return false;
        *out=assets[asset].old;
        return true;
    }
    uint32_t logical;
    if (!native_logical_text(dom,p,target,&logical) ||
        (p->flags==RE_XP_HINT_ONLY && re_dom_is_slice(dom) && logical==re_dom_text_bytes(dom))) return false;
    if (map->count) return re_position_to_old(map,logical,out);
    *out=logical;
    return true;
}
static bool seal_mapped_page(re_chapter_t *chapter,uint32_t page,uint16_t fragment,const re_position_map_t *map,
    const native_asset_t *assets,size_t count,size_t limit,uint32_t *previous) {
    re_xpointer_t start;
    uint32_t byte;
    return re_chapter_page_start(chapter,page,&start) &&
        restore_offset(re_chapter_dom(chapter),&start,fragment,map,assets,count,&byte) &&
        seal_page_byte(chapter,page,byte,limit,previous);
}
static bool restore_landing(const re_dom_t *dom,const re_xpointer_t *pos,uint16_t fragment,
    const re_position_map_t *map,const native_asset_t *assets,size_t count,uint32_t len,uint32_t *old) {
    if (restore_offset(dom,pos,fragment,map,assets,count,old)) return *old<=len;
    if (pos->flags!=RE_XP_ELEMENT) return false;
    re_xp_target_t target=re_xpointer_resolve(dom,fragment,pos);
    if (target.match!=RE_XP_EXACT) return false;
    uint32_t text=re_dom_next_text(dom,target.node);
    return text && re_position_to_old(map,re_dom_text_offset(dom,text),old) && *old<len;
}
static esp_err_t collect_native_image(void *ctx,const re_page_t *p,const re_paint_cmd_t *c) {
    if (c->kind!=RE_PAINT_INLINE_IMG && c->kind!=RE_PAINT_BLOCK_IMG) return ESP_OK;
    const native_image_capture_t *capture=ctx;
    int asset=native_asset_index(c->node);
    if (asset>=0 && capture->sentinels && c->kind==RE_PAINT_BLOCK_IMG && !c->box.w && !c->box.h &&
        re_page_command_count(p)==1u && (re_dom_node(re_page_dom(p),c->node)->flags&RE_NODE_PROJECTED_IMAGE)) {
        ++*capture->sentinels;
        return ESP_OK;
    }
    if (asset<0 || !record_page_image(capture->page_key|c->node,s_native_assets[asset].legacy,c->box.y,c->box.w,c->box.h)) return ESP_ERR_NO_MEM;
    return ESP_OK;
}

// 仅复用已经通过 I/O 探针的尺寸；缓存未覆盖全章时不接受带图的有界结果。
// Replay only dimensions already verified by the source probe; incomplete coverage rejects bounded illustrated output.
static bool freeze_image_dimensions(native_markup_metrics_t *m,const re_dom_t *dom) {
    for (size_t i=0;i<s_native_asset_count;++i) {
        native_asset_t *a=&s_native_assets[i];
        // 竖排图标脚注用文字标记，不探测位图尺寸。/ Vertical note icons use text markers and do not probe raster dimensions.
        if (s_vertical && a->link) continue;
        re_dom_image_t image;
        if (!re_dom_image(dom,a->node,&image)) return false;
        const native_probe_t *probe=native_image_probe(m,image.src);
        if (!probe || !probe->path) return false;
        a->width=probe->width; a->height=probe->height;
    }
    return true;
}
// 整章和切片必须从同一快照取得排版参数，避免回跳或重排时变更版心。
// Whole fragments and slices use the same typography snapshot, including after navigation and reflow.
static void native_markup_options(native_markup_metrics_t *metrics,EpdRect rect,int px,int pitch,re_chapter_options_t *options) {
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    ttf_draw_set_runs(NULL,0);
    metrics->fonts=(reader_native_fonts_t){.tracking=(int8_t)s_tracking_px,.stroke=(int8_t)ttf_get_stroke_adjust_fine(),
        .antialias=ttf_get_antialias()};
    if (s_book_styles) memcpy(metrics->fonts.family,s_native_faces,sizeof(s_native_faces));
    // 书内样式保留级联缩进（含零）和段首空格；统一排版才替换两者。
    // Preserve cascaded indents (including zero) and printed spaces unless uniform typography is requested.
    int indent=!s_book_styles && s_first_line_indent_em?(int)s_first_line_indent_em*ttf_text_width_px(px,"　")+s_first_line_indent_adjust_px:0;
    if (indent<0) indent=0;
    *options=(re_chapter_options_t){
        .style={.font_px=(uint16_t)px,.line_percent=(uint16_t)s_line_percent,.book_style=s_book_styles,.reader_margins=true,
            .vertical_indent_em=s_vertical && s_book_styles?line_em_for(px):0,
            .body_em=s_vertical?0:line_em_for(px),.body_ascent=ttf_em_ascender_px(px),.margin_right=s_right_slack,
            .paragraph_indent=RE_CSS_LENGTH(indent,RE_CSS_PX),.paragraph_space=RE_CSS_LENGTH(gap_for(pitch,false),RE_CSS_PX),
            .force_indent=!s_book_styles,.force_space=true,.antialias=metrics->fonts.antialias,
            .heading_theme=s_native_heading,.heading_px=s_native_heading_px},
        .geometry={.width=(uint16_t)rect.width,.height=(uint16_t)rect.height,.hide_images=!s_images_visible,.english_hyphen=true,.reading_guides=true,
                   .art_width=(uint16_t)s_image_bleed_width,.art_x=(int16_t)-rect.x},
        .metrics={.ctx=metrics,.glyph=reader_native_glyph,.warm_bounds=reader_native_warm_bounds,
                  .horizontal_ink=reader_native_horizontal_ink,
                  .vertical_advance=reader_native_vertical_advance,
                  .vertical_ink=reader_native_vertical_ink,
            .hyphen=book_hyphen_en_breaks,.image=native_image_dimensions},
        .vertical=s_vertical,
    };
}

/* ---- 相邻章试排 / Speculative neighbor layout ---- */

// 只缓存解析和分页结果。源流校验已完成，旧书位投影、链接和页首校验仍由前台执行。
// Cache only parsed and paginated data. The stream is verified; projection, links and page starts still require foreground proof.
static struct {
    re_chapter_t chapter;
    const re_doc_t *doc;
    uint16_t fragment;
    uint64_t font_key;
    reader_native_fonts_t fonts;
    re_css_prefs_t style;
    re_layout_geometry_t geometry;
    bool vertical;
    bool whole;
} s_neighbor;

void book_layout_discard_neighbor(void) {
    re_chapter_reset(&s_neighbor.chapter);
    s_neighbor.doc=NULL;
    s_neighbor.whole=false;
}

static bool neighbor_matches_any(const re_doc_t *doc,uint16_t fragment,const re_chapter_options_t *options,
                                 const reader_native_fonts_t *fonts) {
    if (s_neighbor.doc!=doc || s_neighbor.fragment!=fragment) return false;
    const re_css_prefs_t *a=&s_neighbor.style,*b=&options->style;
    const re_layout_geometry_t *g=&s_neighbor.geometry,*h=&options->geometry;
    return s_neighbor.font_key==ttf_font_layout_key() && s_neighbor.vertical==options->vertical &&
        g->width==h->width && g->height==h->height && g->hide_images==h->hide_images &&
        g->art_width==h->art_width && g->art_x==h->art_x &&
        a->font_px==b->font_px && a->line_percent==b->line_percent && a->book_style==b->book_style &&
        a->heading_px==b->heading_px && a->heading_theme==b->heading_theme && a->margin_right==b->margin_right &&
        a->paragraph_indent==b->paragraph_indent && a->paragraph_space==b->paragraph_space &&
        a->vertical_indent_em==b->vertical_indent_em &&
        a->body_em==b->body_em && a->body_ascent==b->body_ascent && a->antialias==b->antialias &&
        s_neighbor.fonts.tracking==fonts->tracking && s_neighbor.fonts.stroke==fonts->stroke &&
        !memcmp(s_neighbor.fonts.family,fonts->family,sizeof(fonts->family));
}

static bool neighbor_matches(const re_doc_t *doc,uint16_t fragment,const re_chapter_options_t *options,
                             const reader_native_fonts_t *fonts,bool want_whole) {
    return s_neighbor.whole==want_whole && neighbor_matches_any(doc,fragment,options,fonts);
}

bool book_layout_has_neighbor_slice(const re_doc_t *doc,uint16_t fragment) {
    return doc && s_neighbor.doc==doc && s_neighbor.fragment==fragment && !s_neighbor.whole;
}

bool book_layout_neighbor_ready(const re_doc_t *doc,uint16_t fragment,EpdRect rect,int px) {
    if (!doc || s_neighbor.doc!=doc || s_neighbor.fragment!=fragment || !valid_layout_rect(rect) ||
        px<BOOK_READER_PX_MIN || px>BOOK_READER_PX_MAX) return false;
    int previous=ttf_font_selected();
    native_markup_metrics_t metrics={.doc=doc};
    re_chapter_options_t options;
    native_markup_options(&metrics,rect,px,line_height_for(px),&options);
    ttf_font_select(previous);
    return neighbor_matches_any(doc,fragment,&options,&metrics.fonts);
}

typedef struct {
    book_layout_neighbor_art_t *out;
    size_t cap, count;
} neighbor_art_collect_t;

static esp_err_t collect_neighbor_art(void *ctx,const re_page_t *page,const re_paint_cmd_t *c) {
    neighbor_art_collect_t *a=ctx;
    if ((c->kind!=RE_PAINT_INLINE_IMG && c->kind!=RE_PAINT_BLOCK_IMG) || a->count>=a->cap ||
        c->box.w<=0 || c->box.h<=0) return ESP_OK;
    re_dom_image_t image;
    if (re_dom_image(re_page_dom(page),c->node,&image) && image.src && *image.src) {
        a->out[a->count++]=(book_layout_neighbor_art_t){image.src,c->box.w,c->box.h};
    }
    return ESP_OK;
}

size_t book_layout_neighbor_page_images(const re_doc_t *doc,uint16_t fragment,bool last,
                                        book_layout_neighbor_art_t *out,size_t max_out) {
    if (!doc || !out || !max_out || s_neighbor.doc!=doc || s_neighbor.fragment!=fragment) return 0;
    const uint32_t pages=re_chapter_page_count(&s_neighbor.chapter);
    if (!pages) return 0;
    const re_page_t *page=re_chapter_page(&s_neighbor.chapter,last?pages-1u:0u);
    if (!page) return 0;
    neighbor_art_collect_t collect={out,max_out,0};
    re_paint_cursor_t cursor;
    bool done=false;
    re_paint_begin(page,&cursor);
    (void)re_paint_replay(&cursor,UINT32_MAX,collect_neighbor_art,&collect,&done);
    return collect.count;
}

#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
static bool neighbor_image_dimensions(void *ctx,uint32_t node,const re_dom_image_t *image,uint16_t *w,uint16_t *h) {
    (void)node;
    native_markup_metrics_t *m=ctx;
    if (image->src) {
        native_probe_t *probe=native_image_probe(m,image->src);
        if (probe && probe->path) {
            *w=probe->width; *h=probe->height;
            return true;
        }
        unsigned width=0,height=0;
        if (book_chapter_image_dimensions(m->neighbor_fragment,image->src,&width,&height)==ESP_OK &&
            width>0 && height>0 && width<=UINT16_MAX && height<=UINT16_MAX) {
            if (!probe) probe=&m->probes[m->next_probe++%NATIVE_IMAGE_PROBE_MAX];
            *probe=(native_probe_t){image->src,*w=(uint16_t)width,*h=(uint16_t)height};
            return true;
        }
    }
    m->missing=true;
    return false;
}
#endif

bool book_layout_warm_neighbor(const re_doc_t *doc,uint16_t fragment,bool last,EpdRect rect,int px,
                               uint8_t *scratch,bool (*cancelled)(void *),void *ctx) {
    if (!doc || doc->format!=RE_DOC_EPUB || !cancelled || cancelled(ctx) || !valid_layout_rect(rect) ||
        rect.width>(int)RE_PAINT_EDGE_MAX || rect.height>(int)RE_PAINT_EDGE_MAX ||
        px<BOOK_READER_PX_MIN || px>BOOK_READER_PX_MAX || fragment>=re_doc_count(doc)) return false;
    const uint32_t start=re_doc_offset(doc,fragment);
    const uint32_t end=fragment+1u<re_doc_count(doc)?re_doc_offset(doc,fragment+1u):re_doc_total(doc);
    if (end<=start || end-start>64u*1024u) return false;
    int previous=ttf_font_selected();
    native_markup_metrics_t metrics={.doc=doc,.neighbor_fragment=fragment};
    re_chapter_options_t options;
    native_markup_options(&metrics,rect,px,line_height_for(px),&options);
    ttf_font_select(previous);
    if (!neighbor_matches_any(doc,fragment,&options,&metrics.fonts)) {
        book_layout_discard_neighbor();
        bool whole=false;
#if defined(ESP_PLATFORM) || defined(READER_NATIVE_TEXT_HOST)
        // 先用轻量语法探测区分切片恒等章与普通原生章，并借用无副作用的邻章图尺寸探针。
        // Classify slice-identity vs whole-native chapters up front and probe neighbor art without touching current-chapter state.
        size_t probe_len=0;
        esp_err_t prose=book_chapter_prose_landing(fragment,NULL,SIZE_MAX,&probe_len);
        if (cancelled(ctx)) goto reject;
        whole=(prose==ESP_ERR_NOT_SUPPORTED);
        options.metrics.image=neighbor_image_dimensions;
#else
        options.metrics.image=NULL;
#endif
        options.arena_budget=1024u*1024u;
        options.cancelled=cancelled;
        options.cancel_ctx=ctx;
        re_chapter_t *next=&s_neighbor.chapter;
        esp_err_t err=re_chapter_load(next,doc,fragment,whole?RE_CHAPTER_WHOLE:RE_CHAPTER_FIRST,&options);
        ttf_font_select(previous);
        if (err!=ESP_OK || (!whole && re_chapter_slice_count(next)!=1) || !re_chapter_page(next,0) || metrics.missing)
            goto reject;
#if !defined(ESP_PLATFORM) && !defined(READER_NATIVE_TEXT_HOST)
        const re_dom_t *dom=re_chapter_dom(next);
        for (uint32_t i=1;i<re_dom_count(dom);++i) {
            const re_node_t *node=re_dom_node(dom,i);
            if (node->tag==RE_TAG_IMG || node->tag==RE_TAG_IMAGE) goto reject;
        }
#endif
        s_neighbor.doc=doc;
        s_neighbor.fragment=fragment;
        s_neighbor.font_key=ttf_font_layout_key();
        s_neighbor.style=options.style;
        s_neighbor.geometry=options.geometry;
        s_neighbor.vertical=options.vertical;
        s_neighbor.whole=whole;
        s_neighbor.fonts=metrics.fonts;
    }
    if (!scratch) return true;
    // 临时帧不作命中帧交接；即使提前交还，已完成的章树和字形仍可复用。
    // Never hand off scratch as a ready frame. Completed pagination and glyphs survive an early return.
    const uint32_t index=last?re_chapter_page_count(&s_neighbor.chapter)-1u:0;
    re_paint_cursor_t cursor;
    re_paint_begin(re_chapter_page(&s_neighbor.chapter,index),&cursor);
    reader_native_draw_t draw={.fb=scratch,.x=rect.x,.y=rect.y,.fonts=&metrics.fonts,.night_ink=s_reading_line_monochrome};
    bool done=false;
    const bool weak=ttf_swap_weak_antialias(s_weak_antialias);
    while (!done && !cancelled(ctx)) {
        if (re_paint_replay(&cursor,1,reader_native_emit,&draw,&done)!=ESP_OK) break;
    }
    ttf_swap_weak_antialias(weak);
    return true;
reject:
    book_layout_discard_neighbor();
    return false;
}

// 比对链接实际覆盖的首尾字节；不把同名、不同落点的链接视作同一条。
// Verify the link's first and last covered bytes, not merely a matching href.
static bool hybrid_visible(const re_dom_t *dom,const re_css_styles_t *styles,uint32_t node) {
    for (uint32_t i=node;i;i=re_dom_node(dom,i)->parent) {
        const re_style_t *style=re_css_style(styles,i);
        if ((re_dom_node(dom,i)->flags&RE_NODE_HIDDEN) || (style && style->value[RE_CSS_DISPLAY]==RE_CSS_NONE)) return false;
    }
    return true;
}
static bool mapped_link_label(const re_dom_t *dom,const re_css_styles_t *styles,uint32_t node,
                              const re_position_map_t *map,const char *text,size_t a,size_t b) {
    uint32_t first=UINT32_MAX,last=0;
    for (uint32_t i=re_dom_node(dom,node)->first_child;i;) {
        const re_node_t *n=re_dom_node(dom,i);
        if (n->tag==RE_TAG_A) return false;
        if (n->tag==RE_TAG_TEXT && !(n->flags&RE_NODE_HIDDEN)) {
            const char *label=re_dom_text(dom,i);
            uint32_t base=re_dom_text_offset(dom,i),a=0,b=n->text_len;
            while (a<b && (unsigned char)label[a]<=' ') ++a;
            while (b>a && (unsigned char)label[b-1]<=' ') --b;
            if (a<b) {
                if (base==RE_DOM_NO_OFFSET || !hybrid_visible(dom,styles,i) ||
                    (first!=UINT32_MAX && base+a<=last)) return false;
                if (first==UINT32_MAX) first=base+a;
                last=base+b-1;
            }
        }
        if (n->first_child) { i=n->first_child; continue; }
        while (i!=node && !re_dom_node(dom,i)->next_sibling) i=re_dom_node(dom,i)->parent;
        i=i==node?0:re_dom_node(dom,i)->next_sibling;
    }
    while (a<b && (unsigned char)text[a]<=' ') ++a;
    while (b>a && (unsigned char)text[b-1]<=' ') --b;
    uint32_t x,y,check;
    return first!=UINT32_MAX && a<b && re_position_to_old(map,first,&x) && x==a &&
        re_position_to_old(map,last,&y) && y==b-1 &&
        re_position_to_dom(map,x,&check) && check==first &&
        re_position_to_dom(map,y,&check) && check==last;
}
static bool hybrid_link_label(const re_dom_t *dom,const re_css_styles_t *styles,uint32_t node,
                              const re_position_map_t *map,const html_text_t *c,const html_link_t *old) {
    return mapped_link_label(dom,styles,node,map,c->utf8,old->offset,old->offset+old->len);
}
static bool hybrid_literal_id(const char *href,char id[RE_NOTE_ID_BYTES]) {
    return href && *href=='#' && re_footnote_anchor(href,id) && !strcmp(href+1,id);
}
// 只解析组内已经原样保留的物理树；#id 必须留在同片，容器偏移可以跨片但不能跨旧章。
// Resolve only trees retained by this verified legacy chapter. #id is local; container offsets may cross pieces, never legacy chapters.
static uint32_t hybrid_target(const re_doc_t *doc,const native_part_t *origin,unsigned parts,const char *href,
                              const native_part_t **target) {
    char id[RE_NOTE_ID_BYTES];
    if (hybrid_literal_id(href,id)) {
        *target=origin;
        return re_dom_find_id(re_chapter_dom(&origin->chapter),id,strlen(id));
    }
    size_t physical;
    uint32_t offset;
    if (!re_doc_link_target(doc,href,&physical,&offset)) return 0;
    for (unsigned i=0;i<parts;++i) if (s_native[i].physical==physical) {
        *target=&s_native[i];
        return re_dom_find_source_element(re_chapter_dom(&s_native[i].chapter),offset);
    }
    return 0;
}
static bool hybrid_group_plain(const re_dom_t *dom,const re_css_styles_t *styles);

// 验证目标旧章的正文和真实目标；不递归验证其链接，进入目标时由正常章事务再核对。
// Prove the destination's complete legacy text and exact landing without recursively following its links.
static bool hybrid_remote_link(const re_doc_t *doc,const native_part_t *origin,uint16_t legacy,
    const char *href,const char *old_href,size_t old_len) {
    size_t old_chapter,physical,seen=0;
    uint32_t old_source,source;
    const size_t n=re_doc_count(doc);
    char uri[RE_NOTE_ID_BYTES];
    if (!doc->shadow || s_native_remote_count==NATIVE_REMOTE_LINKS_MAX || n>HYBRID_PROBE_SPINE_MAX ||
        re_doc_total(doc)>HYBRID_PROBE_BYTES_MAX || re_doc_total(doc->shadow)>HYBRID_PROBE_BYTES_MAX ||
        old_len<=9 || old_len>=sizeof(uri) || memcmp(old_href,"mobi-pos:",9) || memchr(old_href,0,old_len)) return false;
    memcpy(uri,old_href,old_len); uri[old_len]=0;
    if (!re_doc_link_target(doc->shadow,uri,&old_chapter,&old_source) || old_chapter==legacy || old_chapter>UINT16_MAX ||
        !re_doc_link_target(doc,href,&physical,&source) || physical>=n) return false;
    book_hybrid_probe_t target={0};
    bool ok=false;
    if (book_hybrid_probe(doc->shadow,old_chapter,old_source,&target)!=ESP_OK || !target.utf8 ||
        target.len>HYBRID_PROBE_BYTES_MAX) goto done;
    for (size_t k=0;k<n;++k) {
        re_arena_t scratch;
        re_dom_t *dom=NULL;
        re_arena_init(&scratch,RE_ARENA_BLOCK_SMALL,RE_ARENA_CHAPTER_BUDGET,RE_ARENA_READER_RESERVE);
        const esp_err_t loaded=re_html_load(&scratch,doc,k,&dom);
        const bool equivalent=loaded==ESP_OK && re_position_equivalent(dom,target.utf8,(uint32_t)target.len,NULL,NULL);
        if (equivalent) ++seen;
        if (k==physical && equivalent) {
            re_position_map_t map={0};
            re_arena_t rules;
            re_arena_init(&rules,RE_ARENA_BLOCK_SMALL,RE_CHAPTER_RULE_BUDGET,RE_ARENA_READER_RESERVE);
            const re_css_prefs_t *prefs=re_css_prefs(re_chapter_styles(&origin->chapter));
            re_css_t *css=prefs->book_style?re_css_create(&rules):NULL;
            re_css_styles_t *styles=NULL;
            const uint32_t node=re_dom_find_source_element(dom,source);
            const uint32_t text=node?re_dom_next_text(dom,node):0;
            re_xpointer_t xp;
            uint32_t projected;
            ok=node && text && (!prefs->book_style || (css && re_css_add_dom(css,doc,k,dom)==ESP_OK)) &&
                re_css_compute(&scratch,css,dom,prefs,&styles)==ESP_OK && hybrid_group_plain(dom,styles) &&
                hybrid_visible(dom,styles,node) && hybrid_visible(dom,styles,text) &&
                re_position_map_build_equivalent(&map,&scratch,dom,target.utf8,(uint32_t)target.len,NULL,NULL)==ESP_OK &&
                re_xpointer_make(dom,(uint16_t)k,node,0,&xp) && xp.flags==RE_XP_ELEMENT &&
                restore_landing(dom,&xp,(uint16_t)k,&map,NULL,0,(uint32_t)target.len,&projected) &&
                projected==target.landing && re_xpointer_pack_hybrid(&xp,(uint16_t)old_chapter);
            re_arena_reset(&rules);
        }
        re_arena_reset(&scratch);
        if (loaded!=ESP_OK || seen>1 || (k==physical && !ok)) { ok=false; break; }
    }
    if (ok) s_native_remote_links[s_native_remote_count++]=(native_remote_link_t){.source=source,.origin=origin->physical,
        .physical=(uint16_t)physical,.legacy=(uint16_t)old_chapter};
done:
    free(target.utf8);
    return ok;
}

static bool hybrid_link_positions(const re_doc_t *doc,unsigned parts,uint16_t legacy,const html_text_t *c) {
    s_native_remote_count=0;
    // 每条内链必须分别通过旧版标签/目的地和新版标签/目的地的字节验证。
    // Prove every link's source label and destination bytes independently in both representations.
    if (c->link_count>256u || (c->link_count && (c->anchor_count>4096u || s_native_asset_count))) return false;
    size_t next=0,raw=0;
    for (unsigned part=0;part<parts;++part) {
        const native_part_t *origin=&s_native[part];
        const re_dom_t *dom=re_chapter_dom(&origin->chapter);
        const re_css_styles_t *styles=re_chapter_styles(&origin->chapter);
        for (uint32_t i=1;i<re_dom_count(dom);++i) {
            if (re_dom_node(dom,i)->tag!=RE_TAG_A) continue;
            const char *href=re_dom_attr(dom,i,"href");
            if (re_dom_attr(dom,i,"filepos")) return false;
            if (!href) continue;
            if (next==c->link_count || !hybrid_visible(dom,styles,i) || (*href!='#' && ++raw>32)) return false;
            const html_link_t *old=&c->links[next++];
            size_t dest;
            const char *old_href=native_old_href(c,old);
            if (old->image_noteref || !old_href || old->href_len<=1 || old->href_len>RE_NOTE_ID_BYTES ||
                !hybrid_link_label(dom,styles,i,&origin->map,c,old)) return false;
            if (*old_href!='#') {
                if (!hybrid_remote_link(doc,origin,legacy,href,old_href,old->href_len)) return false;
                continue;
            }
            // 不比较未解码与已解码地址；有歧义时保持原路径。/ Do not conflate encoded and literal destinations.
            for (size_t j=1;j<old->href_len;++j)
                if ((unsigned char)old_href[j]<32u || old_href[j]==127 || old_href[j]=='%' || old_href[j]=='&') return false;
            if (!html_text_find_anchor(c,old_href+1,old->href_len-1,&dest)) return false;
            const native_part_t *target=NULL;
            uint32_t node=hybrid_target(doc,origin,parts,href,&target),at;
            if (!node || !target) return false;
            const re_dom_t *target_dom=re_chapter_dom(&target->chapter);
            const re_css_styles_t *target_styles=re_chapter_styles(&target->chapter);
            uint32_t landing=re_dom_next_text(target_dom,node);
            re_xpointer_t position;
            if (!landing || !hybrid_visible(target_dom,target_styles,node) || !hybrid_visible(target_dom,target_styles,landing) ||
                !re_xpointer_make(target_dom,target->physical,node,0,&position) || position.flags!=RE_XP_ELEMENT ||
                !restore_landing(target_dom,&position,target->physical,&target->map,s_native_assets,s_native_asset_count,
                    target->map.old_end,&at) || at!=dest || !re_xpointer_pack_hybrid(&position,legacy)) return false;
        }
    }
    return next==c->link_count;
}

static bool hybrid_image_positions(const re_dom_t *dom) {
    // 不只比较插图次序：图前后的正文在两套表示中也必须相同。/ Image order alone is insufficient: images must separate the same text on both sides.
    const re_css_styles_t *styles=re_chapter_styles(&s_native[0].chapter);
    for (size_t i=0;i<s_native_asset_count;++i) {
        const native_asset_t *asset=&s_native_assets[i];
        uint32_t next=re_dom_next_text(dom,asset->node+1u),old_next,expected;
        uint32_t logical=next?re_dom_text_offset(dom,next):re_dom_text_bytes(dom);
        if (!hybrid_visible(dom,styles,asset->node) ||
            !re_position_to_old(&s_native[0].map,logical,&old_next) ||
            !re_position_to_dom(&s_native[0].map,asset->end,&expected) ||
            !re_position_to_old(&s_native[0].map,expected,&expected) || old_next!=expected) return false;
    }
    return true;
}

static bool build_native_markup(const re_doc_t *doc,uint16_t fragment,uint16_t physical,const html_text_t *content,
                                EpdRect rect,int px,int pitch,const re_doc_t *shadow) {
    const re_fragment_kind_t kind=re_doc_fragment_kind(doc);
    // 容器的 BOM 探测和 Windows-1252 均由 DOM 解码，是否采用原生页仍取决于旧坐标验证。
    // The DOM decodes BOM-detected markup and Windows-1252; adopt native pages only after legacy offset verification.
    if ((kind!=RE_FRAGMENT_HTML_DETECT && kind!=RE_FRAGMENT_HTML_UTF8 && kind!=RE_FRAGMENT_HTML_CP1252) || !content->len ||
        content->len>UINT32_MAX || (content->image_count && !s_native_pixels) ||
        (shadow && content->link_count && content->image_count) ||
        rect.width>(int)RE_PAINT_EDGE_MAX || rect.height>(int)RE_PAINT_EDGE_MAX || px>BOOK_READER_PX_MAX) return false;
    if ((content->image_count && !content->images) || (content->link_count && !content->links) ||
        content->image_count>INT16_MAX || content->link_count>INT16_MAX) return false;
    size_t total=content->image_count;
    for (size_t i=0;i<content->link_count;++i) {
        if (content->links[i].icon_source) return false;
        total+=content->links[i].image_noteref;
    }
    native_markup_metrics_t metrics={.content=content,.doc=doc,.shadow=shadow};
    re_chapter_options_t options;
    native_markup_options(&metrics,rect,px,pitch,&options);
    s_native_fonts=metrics.fonts;
    if (s_images_visible && total>NATIVE_IMAGE_PROBE_MAX) {
        // 表不超过半满，旧图文记录必须逐个配对。/ Keep the table at most half full for the expected one-to-one asset pairs.
        size_t cap=NATIVE_IMAGE_PROBE_MAX*2u;
        while (cap<total*2u) cap*=2u;
        const size_t bytes=cap*sizeof(*metrics.all_probes);
        metrics.all_probes=mm_alloc(MM_OWNER_READER,MM_POOL_PSRAM,bytes,0,RE_ARENA_READER_RESERVE);
        if (metrics.all_probes) memset(metrics.all_probes,0,bytes);
        metrics.probe_cap=cap;
    }
    // 混合章与原书页共用尺寸快照；仍在采用前逐图核对旧记录和旧文字节。
    // Hybrid and authored pages share frozen dimensions; still verify each legacy art record and text byte before adopting a hybrid.
    options.index_on_pressure=!s_images_visible || total<=NATIVE_IMAGE_PROBE_MAX || metrics.all_probes;
    esp_err_t loaded;
    if (!shadow && neighbor_matches(doc,physical,&options,&metrics.fonts,true)) {
        s_native[0].chapter=s_neighbor.chapter;
        s_neighbor.chapter=(re_chapter_t){0};
        s_neighbor.doc=NULL;
        s_neighbor.whole=false;
        s_native[0].chapter.storage.budget=RE_ARENA_CHAPTER_BUDGET;
        loaded=ESP_OK;
    } else {
        book_layout_discard_neighbor();
        loaded=re_chapter_load(&s_native[0].chapter,doc,physical,RE_CHAPTER_WHOLE,&options);
    }
    // 无图整章可从原始流重建同一作者树，保留 CSS，不先降格到平铺投影。
    // A text-only whole chapter may rebuild the authored DOM and CSS instead of immediately degrading to projected text.
    for (unsigned attempt=0;loaded==ESP_ERR_NO_MEM && !total && content->len<=48u*1024u &&
        content->count<=128u && attempt<2;++attempt) {
        if (attempt && !s_replay_bank.base) break;
        // 先前候选树已销毁，尺寸探针中可能引用其中的路径。/ Failed DOMs are gone; dimension probes may have borrowed their paths.
        memset(metrics.probes,0,sizeof(metrics.probes)); metrics.missing=false;
        options.index_only=true;
        options.geometry.bounded_recovery=true;
        options.geometry.replay_bank=attempt?&s_replay_bank:NULL;
        loaded=re_chapter_load(&s_native[0].chapter,doc,physical,RE_CHAPTER_WHOLE,&options);
    }
    if (loaded!=ESP_OK) {
        (void)mm_free(metrics.all_probes);
        return false;
    }
    const bool by_index=!re_chapter_page(&s_native[0].chapter,0);
    s_native[0].physical=physical;
    const re_dom_t *dom=re_chapter_dom(&s_native[0].chapter);
    size_t pages=re_chapter_page_count(&s_native[0].chapter);
    if (metrics.missing || !pages || !native_pair_images(&metrics,dom,total) ||
        (s_images_visible && s_native_asset_count && !s_native_pixels)) goto fallback;
    if (by_index && s_images_visible && !freeze_image_dimensions(&metrics,dom)) goto fallback;
    (void)mm_free(metrics.all_probes); metrics.all_probes=NULL;
    re_position_skip_fn skip=s_native_asset_count?native_skip_image:NULL;
    esp_err_t mapping=shadow?re_position_map_build_equivalent(&s_native[0].map,&s_native[0].chapter.storage,dom,content->utf8,
                                                             (uint32_t)content->len,skip,NULL):
        re_position_map_build(&s_native[0].map,&s_native[0].chapter.storage,dom,content->utf8,(uint32_t)content->len,skip,NULL);
    if (mapping!=ESP_OK || !s_native[0].map.count ||
        (shadow && (!hybrid_image_positions(dom) || !hybrid_link_positions(doc,1,fragment,content))) ||
        !native_fonts_match(content,dom)) goto fallback;
    uint32_t previous=RE_DOM_NO_OFFSET;
    const bool capture=s_native_asset_count && s_images_visible;
    for (uint32_t i=0;i<pages;++i) {
        if (!seal_mapped_page(&s_native[0].chapter,i,physical,&s_native[0].map,s_native_assets,s_native_asset_count,content->len,&previous)) goto fallback;
        if (capture && !by_index && record_native_page_images(NULL,i,re_chapter_page(&s_native[0].chapter,i))!=ESP_OK) goto fallback;
    }
    if (capture && by_index) {
        options.metrics.image=bounded_image_dimensions;
        if (re_chapter_replay_index(&s_native[0].chapter,&options.metrics,record_native_page_images,NULL)!=ESP_OK) goto fallback;
    }
    if (by_index && !prepare_bounded_page(0,false)) goto fallback;
    s_native_fragment=fragment; s_native[0].physical=physical; s_native_doc=doc; s_native_hybrid=shadow!=NULL;
    s_native_strings=content->strings; s_native_strings_len=content->strings_len;
    s_count=pages;
    return true;
fallback:
    (void)mm_free(metrics.all_probes); free(s_images);
    s_images=NULL; s_image_count=s_image_capacity=0;
    re_chapter_reset(&s_native[0].chapter);
    s_native[0].map=(re_position_map_t){0}; s_native_assets=NULL; s_native_asset_count=0; s_native_remote_count=0;
    return false;
}

// 预筛只略过旧解析器标识的图片占位。真正排版再次验证图记录、图位置和链接。
// The prefilter skips only known legacy image cells. Layout must still prove record identity, image placement and links.
static uint32_t hybrid_screen_image(void *ctx,uint32_t at) {
    const html_text_t *c=ctx;
    const html_slice_block_t *span=range_at(at);
    return span && span->start==at && (span->end_flags&HTML_SLICE_IMAGE) && html_span_end(span)==at+3u &&
        !memcmp(c->utf8+at,"\xef\xbf\xbc",3)?at+3u:at;
}
typedef struct {
    uint32_t offset[NATIVE_PARTS_MAX+1];
    re_dom_window_t window;
    uint16_t first;
    uint8_t count;
} hybrid_group_t;

static bool hybrid_group_plain(const re_dom_t *dom,const re_css_styles_t *styles) {
    for (uint32_t i=1;i<re_dom_count(dom);++i) {
        const re_node_t *node=re_dom_node(dom,i);
        switch (node->tag) {
            case RE_TAG_IMG: case RE_TAG_IMAGE: case RE_TAG_SVG: return false;
            case RE_TAG_OTHER:
                if (!strcmp(re_dom_name(dom,i),"object")) return false;
                break;
            case RE_TAG_TEXT:
                if (styles && !(node->flags&RE_NODE_HIDDEN) && !hybrid_visible(dom,styles,i)) return false;
                break;
            default: break;
        }
    }
    return true;
}

static bool build_hybrid_group(const re_doc_t *doc,uint16_t legacy,const re_doc_t *shadow,const hybrid_group_t *group,
    const html_text_t *content,EpdRect rect,int px,int pitch) {
    if (rect.width>(int)RE_PAINT_EDGE_MAX || rect.height>(int)RE_PAINT_EDGE_MAX || px>BOOK_READER_PX_MAX) return false;
    native_markup_metrics_t metrics={.content=content,.doc=doc,.shadow=shadow};
    re_chapter_options_t options;
    native_markup_options(&metrics,rect,px,pitch,&options);
    options.geometry.hide_images=true;
    options.geometry.window=group->window;
    options.arena_budget=RE_ARENA_CHAPTER_BUDGET;
    size_t total=0;
    for (unsigned i=0;i<group->count;++i) {
        if (options.arena_budget<RE_ARENA_BLOCK_SMALL) goto fallback;
        native_part_t *part=&s_native[i];
        part->first=total;
        part->physical=(uint16_t)(group->first+i);
        if (re_chapter_load(&part->chapter,doc,part->physical,RE_CHAPTER_WHOLE,&options)!=ESP_OK) goto fallback;
        uint32_t end;
        const re_dom_t *dom=re_chapter_dom(&part->chapter);
        const uint32_t pages=re_chapter_page_count(&part->chapter);
        if (!pages || pages>RE_CHAPTER_PAGE_LIMIT-total || !hybrid_group_plain(dom,re_chapter_styles(&part->chapter))) goto fallback;
        if (group->window.first) {
            if (re_position_map_match_window(&part->map,&part->chapter.storage,dom,content->utf8,(uint32_t)content->len,
                    group->window.first,&part->window)!=ESP_OK || part->window.next!=group->window.next) goto fallback;
        } else if (re_position_map_match_part(&part->map,&part->chapter.storage,dom,content->utf8,(uint32_t)content->len,
                       group->offset[i],&end)!=ESP_OK || end!=group->offset[i+1]) goto fallback;
        options.arena_budget-=part->chapter.storage.committed;
        total+=pages;
    }
    if (!hybrid_link_positions(doc,group->count,legacy,content)) goto fallback;
    uint32_t previous=RE_DOM_NO_OFFSET;
    for (unsigned i=0;i<group->count;++i) {
        native_part_t *part=&s_native[i];
        const uint32_t pages=re_chapter_page_count(&part->chapter);
        for (uint32_t j=0;j<pages;++j)
            if (!seal_mapped_page(&part->chapter,j,part->physical,&part->map,NULL,0,part->map.old_end,&previous)) goto fallback;
    }
    s_count=total;
    s_native_fonts=metrics.fonts;
    s_native_parts=group->count;
    s_native_fragment=legacy; s_native_doc=doc; s_native_hybrid=true;
    s_native_strings=content->strings; s_native_strings_len=content->strings_len;
    return true;
fallback:
    s_native_remote_count=0;
    for (unsigned i=0;i<group->count;++i) {
        re_chapter_reset(&s_native[i].chapter);
        s_native[i]=(native_part_t){0};
    }
    return false;
}

// 整个 KF8 片段必须由连续旧章覆盖；不尝试从正文中任选一个匹配子串。
// A complete KF8 fragment must be covered by consecutive old chapters; never choose an arbitrary matching substring.
static bool hybrid_merge_probe(const re_dom_t *dom,const book_hybrid_probe_t *old,size_t count,size_t current,
                               uint16_t physical,hybrid_group_t *match) {
    for (size_t start=0;start<=current;++start) {
        re_dom_window_t window={0},selected={0};
        for (size_t i=start;i<count && i-start<NATIVE_PARTS_MAX;++i) {
            if (!old[i].utf8 || re_position_map_match_window(NULL,NULL,dom,old[i].utf8,(uint32_t)old[i].len,
                    window.next,&window)!=ESP_OK) break;
            if (i==current) selected=window;
            if (window.next) continue;
            if (selected.first && i>start) {
                if (match->count) return false;
                *match=(hybrid_group_t){.first=physical,.count=1,.window=selected};
            }
            break;
        }
    }
    return true;
}

static bool hybrid_merge_eligible(const html_text_t *old) {
    return old->len && old->len<=512u*1024u && !old->image_count && !old->link_count &&
        (!s_book_styles || !old->run_count);
}

static bool build_hybrid_merge(const re_doc_t *doc,const re_doc_t *legacy,uint16_t fragment,const html_text_t *content,
                               EpdRect rect,int px,int pitch) {
    const size_t count=re_doc_count(legacy);
    if (count<2 || fragment>=count || re_doc_total(legacy)>512u*1024u || !hybrid_merge_eligible(content)) return false;
    const size_t before=fragment<NATIVE_PARTS_MAX-1?fragment:NATIVE_PARTS_MAX-1;
    const size_t start=fragment-before,limit=count-start<2u*NATIVE_PARTS_MAX-1?count-start:2u*NATIVE_PARTS_MAX-1;
    book_hybrid_probe_t old[2u*NATIVE_PARTS_MAX-1]={0};
    hybrid_group_t match={0};
    size_t bytes=content->len;
    bool ok=false;
    for (size_t i=0;i<limit;++i) {
        if (i==before) { old[i].utf8=content->utf8; old[i].len=content->len; continue; }
        if (book_hybrid_probe(legacy,start+i,SIZE_MAX,&old[i])!=ESP_OK || old[i].len>512u*1024u-bytes) goto done;
        bytes+=old[i].len;
    }
    for (size_t i=0,n=re_doc_count(doc);i<n;++i) {
        re_arena_t scratch;
        re_dom_t *dom=NULL;
        re_arena_init(&scratch,RE_ARENA_BLOCK_SMALL,RE_ARENA_CHAPTER_BUDGET,RE_ARENA_READER_RESERVE);
        const bool valid=re_html_load(&scratch,doc,i,&dom)==ESP_OK &&
            (!hybrid_group_plain(dom,NULL) || hybrid_merge_probe(dom,old,limit,before,(uint16_t)i,&match));
        re_arena_reset(&scratch);
        if (!valid) goto done;
    }
    ok=match.count!=0;
done:
    for (size_t i=0;i<limit;++i) if (i!=before) free(old[i].utf8);
    return ok && build_hybrid_group(doc,fragment,legacy,&match,content,rect,px,pitch);
}

static bool build_hybrid_markup(const re_doc_t *alternate,const re_doc_t *legacy,uint16_t fragment,
                                const html_text_t *content,EpdRect rect,int px,int pitch) {
    const size_t n=re_doc_count(alternate);
    if (!n || alternate->shadow!=legacy) return false;
    bool ordinal=n==re_doc_count(legacy);
    if (ordinal && build_native_markup(alternate,fragment,fragment,content,rect,px,pitch,legacy)) return true;
    // 章序不同时，只借用有界扫描找到的唯一对应；未成组的前缀不能独自发布。
    // Require a unique match in a bounded scan when spines differ. Never publish a partial group.
    if (n>HYBRID_PROBE_SPINE_MAX || re_doc_total(alternate)>HYBRID_PROBE_BYTES_MAX || content->len>UINT32_MAX ||
        (content->link_count && content->image_count)) return false;
    const bool groups=!content->image_count && (!s_book_styles || !content->run_count);
    hybrid_group_t pending[NATIVE_PARTS_MAX]={0},match={0};
    unsigned pending_count=0;
    bool overlong=false;
    for (size_t i=0;i<n;++i) {
        re_arena_t scratch;
        re_dom_t *dom=NULL;
        re_arena_init(&scratch,RE_ARENA_BLOCK_SMALL,RE_ARENA_CHAPTER_BUDGET,RE_ARENA_READER_RESERVE);
        const esp_err_t err=re_html_load(&scratch,alternate,i,&dom);
        if (err!=ESP_OK) { re_arena_reset(&scratch); return false; }
        unsigned kept=0;
        bool ambiguous=false;
        if (groups && hybrid_group_plain(dom,NULL)) {
            for (unsigned j=0;j<pending_count;++j) {
                hybrid_group_t cand=pending[j];
                uint32_t end;
                if (re_position_map_match_part(NULL,NULL,dom,content->utf8,(uint32_t)content->len,
                        cand.offset[cand.count],&end)!=ESP_OK) continue;
                cand.offset[++cand.count]=end;
                if (end==content->len) { ambiguous |= match.count!=0; match=cand; }
                else if (cand.count<NATIVE_PARTS_MAX) pending[kept++]=cand;
                else overlong=true;
            }
            uint32_t end;
            if (re_position_map_match_part(NULL,NULL,dom,content->utf8,(uint32_t)content->len,0,&end)==ESP_OK &&
                end<content->len) pending[kept++]=(hybrid_group_t){.first=(uint16_t)i,.count=1,.offset={0,end}};
        }
        pending_count=kept;
        bool equal=re_position_equivalent(dom,content->utf8,(uint32_t)content->len,
            content->image_count?hybrid_screen_image:NULL,(void *)content);
        re_arena_reset(&scratch);
        if (ambiguous || (equal && match.count)) return false;
        if (equal) match=(hybrid_group_t){.first=(uint16_t)i,.count=1};
    }
    if (overlong) return false;
    if (match.count>1) return build_hybrid_group(alternate,fragment,legacy,&match,content,rect,px,pitch);
    if (match.count) return !(ordinal && match.first==fragment) &&
        build_native_markup(alternate,fragment,match.first,content,rect,px,pitch,legacy);
    return groups && build_hybrid_merge(alternate,legacy,fragment,content,rect,px,pitch);
}

typedef struct {
    const re_dom_t *dom;
    native_asset_t *assets;
    size_t count,cap;
    layout_image_t *images;
    size_t used;
    uint32_t page_key;
} slice_projection_t;
static void project_slice_asset(void *ctx,uint32_t node,uint32_t local) {
    slice_projection_t *p=ctx;
    re_dom_image_t image;
    if (p->count<p->cap && re_dom_image(p->dom,node,&image))
        p->assets[p->count++]=(native_asset_t){.path=image.src,.node=node,.old=local,.end=local+3,.legacy=-1};
}
static uint32_t skip_slice_asset(void *ctx,uint32_t old) {
    const slice_projection_t *p=ctx;
    size_t low=0,high=p->count;
    while (low<high) {
        size_t mid=low+(high-low)/2;
        if (p->assets[mid].old<old) low=mid+1; else high=mid;
    }
    return low<p->count && p->assets[low].old==old?p->assets[low].end:old;
}
static esp_err_t project_slice_command(void *ctx,const re_page_t *page,const re_paint_cmd_t *c) {
    (void)page;
    slice_projection_t *p=ctx;
    if (c->kind!=RE_PAINT_INLINE_IMG && c->kind!=RE_PAINT_BLOCK_IMG) return ESP_OK;
    if (p->used>=p->cap || asset_index(p->assets,p->count,c->node)<0) return ESP_ERR_INVALID_SIZE;
    p->images[p->used++]=(layout_image_t){.image=-1,.y=c->box.y,.width=c->box.w,.height=c->box.h,.page_and_node=p->page_key|c->node};
    return ESP_OK;
}

// 只记录原生投影不能重建的空白，不复制正文。/ Keep only whitespace the native projection cannot recreate, never body text.
#define HISTORY_EDGE 8u
#define HISTORY_SLICES 128u
#define HISTORY_BODY (96u * 1024u)
#define HISTORY_PATCHES (16u * 1024u)
#define HISTORY_CONTEXT (BOOK_EXCERPT_SCAN_BYTES + BOOK_EXCERPT_LOOKBEHIND)
typedef struct {
    uint64_t fingerprint;
    uint32_t end;
    uint16_t patch_end,grow;
} slice_receipt_t;
typedef struct {
    uint32_t at;
    uint16_t drop,add;
} slice_space_patch_t;
struct book_slice_history {
    size_t used;
    uint64_t body_fingerprint; // 无切片记录时复验临时书源投影。/ Revalidate transient source projections when no slice records fit.
    uint16_t patch_size,capacity;
    uint8_t tail;
    char trailing[HISTORY_EDGE];
    slice_receipt_t slices[HISTORY_SLICES];
    char patches[];
};

typedef struct {
    const struct book_slice_history *receipt;
    struct book_slice_history *capture;
    char *scratch,*prior;
    size_t capacity,prior_size;
    bool peek;
    slice_space_patch_t last;
    uint16_t space_offset;
    slice_history_view_t view;
} slice_history_work_t;

// 摘要只检测重放漂移；书源完整性仍由受验证的原始流负责。/ Detect replay drift; validated raw streams still own document integrity.
static uint64_t history_fingerprint(const char *bytes,size_t size) {
    uint64_t h=UINT64_C(14695981039346656037);
    for (size_t i=0;i<size;++i) h=(h^(uint8_t)bytes[i])*UINT64_C(1099511628211);
    return h;
}
static bool history_scratch(slice_history_work_t *w,size_t needed) {
    if (needed>w->capacity) {
        char *grown=heap_caps_realloc(w->scratch,needed,PSRAM_CAPS);
        if (!grown) return false;
        w->scratch=grown; w->capacity=needed;
    }
    return true;
}
static esp_err_t history_projection(slice_history_work_t *w,const re_dom_t *dom,size_t *size) {
    esp_err_t err=re_position_slice_project(dom,true,true,NULL,0,size,NULL,NULL);
    if (err!=ESP_OK || *size>HISTORY_BODY) return err==ESP_OK?ESP_ERR_NOT_SUPPORTED:err;
    if (!history_scratch(w,*size+1)) return ESP_ERR_NO_MEM;
    return re_position_slice_project(dom,true,true,w->scratch,w->capacity,size,NULL,NULL);
}
static size_t history_space_end(const char *bytes,size_t at,size_t len) {
    size_t width;
    while ((width=re_position_space_bytes(bytes+at,len-at))) at+=width;
    return at;
}
static bool history_patch(slice_history_work_t *w,size_t at,size_t drop,const char *bytes,size_t add) {
    struct book_slice_history *h=w->capture;
    // 非零间距复用本片上一次空白替换，零引出新记录。/ A nonzero stride repeats this slice's last edit; zero introduces a new one.
    const size_t stride=at-w->last.at;
    const bool repeat=w->space_offset && stride && stride<=UINT8_MAX && w->last.drop==drop && w->last.add==add &&
        !memcmp(h->patches+w->space_offset,bytes,add);
    const size_t need=h->patch_size+1+(repeat?0:sizeof(slice_space_patch_t)+add);
    if (need>HISTORY_PATCHES || drop>UINT16_MAX) return false;
    if (need>h->capacity) {
        size_t capacity=h->capacity?h->capacity*2u:128u;
        while (capacity<need) capacity*=2u;
        h=heap_caps_realloc(h,sizeof(*h)+capacity,PSRAM_CAPS);
        if (!h) return false;
        w->capture=h;
        h->capacity=(uint16_t)capacity;
    }
    h->patches[h->patch_size++]=repeat?(char)stride:0;
    if (!repeat) {
        w->last=(slice_space_patch_t){(uint32_t)at,(uint16_t)drop,(uint16_t)add};
        w->space_offset=(uint16_t)(h->patch_size+sizeof(w->last));
        memcpy(h->patches+h->patch_size,&w->last,sizeof(w->last));
        memcpy(h->patches+w->space_offset,bytes,add);
    } else w->last.at=(uint32_t)at;
    h->patch_size=(uint16_t)need;
    return true;
}
static bool history_capture(slice_history_work_t *w,const re_html_slice_t *slice,const char *old,uint32_t start,uint32_t end) {
    size_t size,grow=0;
    const size_t len=end-start;
    if (slice->index>=HISTORY_SLICES || w->capture->used!=slice->index || len>HISTORY_BODY ||
        history_projection(w,slice->dom,&size)!=ESP_OK) return false;
    if (size!=len || memcmp(w->scratch,old,len)) {
        w->space_offset=0;
        size_t a=0,b=0;
        for (;;) {
            const size_t next=history_space_end(w->scratch,a,size),last=history_space_end(old,b,len);
            const size_t drop=next-a,add=last-b;
            if (drop!=add || (add && memcmp(w->scratch+a,old+b,add))) {
                if (!history_patch(w,a,drop,old+b,add)) return false;
                if (add>drop) grow+=add-drop;
                if (grow>HISTORY_PATCHES) return false;
            }
            a=next; b=last;
            if (a==size || b==len) {
                if (a!=size || b!=len) return false;
                break;
            }
            if (w->scratch[a++]!=old[b++]) return false;
        }
    }
    struct book_slice_history *h=w->capture;
    h->slices[h->used++]=(slice_receipt_t){.end=end,.patch_end=h->patch_size,.grow=(uint16_t)grow,
        .fingerprint=history_fingerprint(w->scratch,size)};
    return true;
}
static esp_err_t history_replay(slice_history_work_t *w,const re_html_slice_t *slice,uint32_t start,uint32_t *end) {
    const size_t index=slice->index;
    if (index>=w->receipt->used) return ESP_ERR_INVALID_STATE;
    const slice_receipt_t *r=&w->receipt->slices[index];
    size_t size;
    esp_err_t err=history_projection(w,slice->dom,&size);
    if (err!=ESP_OK) return err;
    const size_t len=r->end-start;
    size_t patch=index?w->receipt->slices[index-1].patch_end:0;
    if (r->fingerprint!=history_fingerprint(w->scratch,size) || r->end<start || len>HISTORY_BODY ||
        patch>r->patch_end || r->patch_end>w->receipt->patch_size || r->patch_end>HISTORY_PATCHES || r->grow>HISTORY_PATCHES)
        return ESP_ERR_INVALID_STATE;
    if (patch!=r->patch_end) {
        // 向右预留最大膨胀空间，再正向复制；无需第二份切片。/ Reserve expansion at the front, then replay forward without a second slice.
        if (!history_scratch(w,size+r->grow+1)) return ESP_ERR_NO_MEM;
        char *const input=w->scratch+r->grow;
        if (r->grow) memmove(input,w->scratch,size);
        size_t src=0,dst=0;
        slice_space_patch_t p={0};
        const char *space=NULL;
        do {
            const uint8_t stride=(uint8_t)w->receipt->patches[patch++];
            if (stride) {
                if (!space) return ESP_ERR_INVALID_STATE;
                p.at+=stride;
            } else {
                if (r->patch_end-patch<sizeof(p)) return ESP_ERR_INVALID_STATE;
                memcpy(&p,w->receipt->patches+patch,sizeof(p)); patch+=sizeof(p);
                if (p.add>r->patch_end-patch) return ESP_ERR_INVALID_STATE;
                space=w->receipt->patches+patch; patch+=p.add;
            }
            if (p.at<src || p.at>size || p.drop>size-p.at ||
                p.at-src>len-dst || p.add>len-dst-(p.at-src) ||
                dst+(p.at-src)+p.add>r->grow+p.at+p.drop) return ESP_ERR_INVALID_STATE;
            memmove(w->scratch+dst,input+src,p.at-src); dst+=p.at-src;
            memcpy(w->scratch+dst,space,p.add); dst+=p.add;
            src=p.at+p.drop;
        } while (patch!=r->patch_end);
        if (size-src!=len-dst) return ESP_ERR_INVALID_STATE;
        memmove(w->scratch+dst,input+src,size-src);
    } else if (size!=len) return ESP_ERR_INVALID_STATE;
    *end=r->end;
    return ESP_OK;
}
static esp_err_t history_choose(slice_history_work_t *w,uint32_t start,uint32_t end) {
    const size_t n=end-start;
    free(w->view.bytes);
    w->view=(slice_history_view_t){heap_caps_malloc(w->prior_size+n+HISTORY_EDGE,PSRAM_CAPS),
        start-(uint32_t)w->prior_size,end};
    if (!w->view.bytes) return ESP_ERR_NO_MEM;
    if (w->prior_size) memcpy(w->view.bytes,w->prior,w->prior_size);
    memcpy(w->view.bytes+w->prior_size,w->scratch,n);
    w->peek=false;
    return ESP_OK;
}
static esp_err_t history_remember(slice_history_work_t *w,size_t n) {
    if (!n) return ESP_OK;
    if (!w->prior && !(w->prior=heap_caps_malloc(HISTORY_CONTEXT,PSRAM_CAPS))) return ESP_ERR_NO_MEM;
    if (n>HISTORY_CONTEXT) { memcpy(w->prior,w->scratch+n-HISTORY_CONTEXT,HISTORY_CONTEXT); w->prior_size=HISTORY_CONTEXT; }
    else {
        size_t keep=w->prior_size;
        if (keep>HISTORY_CONTEXT-n) keep=HISTORY_CONTEXT-n;
        memmove(w->prior,w->prior+w->prior_size-keep,keep);
        memcpy(w->prior+keep,w->scratch,n);
        w->prior_size=keep+n;
    }
    return ESP_OK;
}
static __attribute__((noinline)) bool history_tail(struct book_slice_history *h,size_t slices,const char *tail,size_t bytes) {
    if (h->used!=slices || bytes>HISTORY_EDGE) return false;
    h->tail=(uint8_t)bytes;
    if (bytes) memcpy(h->trailing,tail,bytes);
    return true;
}
static void history_reset(slice_history_work_t *w) {
    free(w->scratch); free(w->prior); free(w->view.bytes); free(w->capture);
    *w=(slice_history_work_t){0};
}

typedef struct {
    const html_text_t *old;
    const re_position_source_t *source;
    const re_xpointer_t *target;
    const re_doc_t *doc;
    slice_projection_t *projection;
    size_t image_next,image_block,selected_image,selected_block;
    bool observe_links,selected_links;
    size_t old_target,link_next,selected_link;
    uint32_t request,selected,best,link_node,link_end,selected_size;
    re_position_slice_proof_t proof,selected_start;
    esp_err_t result;
    slice_history_work_t *history;
} legacy_slice_choice_t;

static bool finish_slice_link(legacy_slice_choice_t *c) {
    if (!c->link_node) return true;
    const html_link_t *old=&c->old->links[c->link_next];
    if (c->link_end!=old->offset+old->len) return false;
    ++c->link_next;
    c->link_node=0;
    return true;
}

// 只用已逐字节核对的范围判定链接归属；文字相同但移动链接边界仍必须拒绝。
// Link ownership uses byte-proven ranges only. Identical text with shifted link boundaries must still fail.
static bool observe_slice_link(legacy_slice_choice_t *c,const re_dom_t *dom,uint32_t node,uint32_t begin,uint32_t end) {
    uint32_t link=re_dom_node(dom,node)->parent;
    while (link && re_dom_node(dom,link)->tag!=RE_TAG_A) link=re_dom_node(dom,link)->parent;
    const char *href=link?re_dom_attr(dom,link,"href"):NULL;
    if (!href || !*href) link=0;
    if (link && (re_dom_node(dom,link)->flags&(RE_NODE_CONTINUED|RE_NODE_TAIL_OPEN))) return false;
    if (link==c->link_node && link) { c->link_end=end; return true; }
    if (!finish_slice_link(c)) return false;
    if (!link) return c->link_next==c->old->link_count || end<=c->old->links[c->link_next].offset;
    if (c->link_next==c->old->link_count) return false;
    const html_link_t *old=&c->old->links[c->link_next];
    const char *raw=native_old_href(c->old,old);
    // 旧折叠器可能计入一个待写空格，或在链接以图开始时强制补一个块间 LF；两者都没有热区。
    // Legacy folding may include one pending space, or an inserted block LF before a leading raster.
    // Neither belongs to the DOM hit area.
    bool separator=false;
    if (raw && old->offset<c->old->len && old->offset+1==begin) {
        const char *gap;
        size_t available;
        if (c->source->window(c->source->context,(uint32_t)old->offset,1,&gap,&available)!=ESP_OK) return false;
        separator=gap[0]==' ' || (gap[0]=='\n' && re_dom_node(dom,node)->tag!=RE_TAG_TEXT);
    }
    if (!raw || old->image_noteref || old->palm_position!=!!(re_dom_node(dom,link)->flags&RE_NODE_PALM_POSITION) ||
        strlen(href)!=old->href_len || memcmp(raw,href,old->href_len) ||
        (old->offset!=begin && !separator) ||
        end>old->offset+old->len) return false;
    c->link_node=link;
    c->link_end=end;
    return true;
}

static bool observe_slice_event(void *ctx,const re_dom_t *dom,uint32_t node,uint32_t begin,uint32_t end) {
    legacy_slice_choice_t *c=ctx;
    const re_node_t *n=re_dom_node(dom,node);
    // 图片和文字一样必须核对祖先链接、href 与原字节边界；这是原书 DOM，不补造热区。
    // Validate a raster's anchor, href and legacy byte boundaries just like text, using the authored DOM.
    if (c->observe_links && !observe_slice_link(c,dom,node,begin,end)) return false;
    if (n->tag==RE_TAG_TEXT) return true;
    if (c->image_next>=c->old->image_count) return false;
    for (;c->image_block<c->old->count;++c->image_block) {
        const html_slice_block_t *span=&c->old->slice_blocks[c->image_block];
        if (!(span->end_flags&HTML_SLICE_IMAGE)) continue;
        if (span->start!=begin || html_span_end(span)!=end || (span->end_flags&HTML_SLICE_SKIP)) return false;
        break;
    }
    re_dom_image_t picture;
    if (c->image_block==c->old->count || !re_dom_image(dom,node,&picture) || !picture.src || !*picture.src) return false;
    const char *path=c->old->images[c->image_next];
    // 同流候选不得再次读源；只有已结束的重放可解析资源别名。/ A co-streaming candidate cannot reenter its source; only later replay can resolve asset aliases.
    if (!path || (strcmp(path,picture.src) && (!c->doc || !re_doc_same_asset(c->doc,c->doc,picture.src,path)))) return false;
    if (c->projection) {
        int at=asset_index(c->projection->assets,c->projection->count,node);
        if (at<0) return false;
        native_asset_t *asset=&c->projection->assets[at];
        asset->legacy_at=begin;
        asset->legacy=(int16_t)c->image_next;
        if (c->link_node) {
            if (c->link_next>UINT16_MAX) return false;
            asset->link=c->link_node;
            asset->link_index=(uint16_t)c->link_next;
        }
    }
    ++c->image_next;
    ++c->image_block;
    return true;
}

static esp_err_t match_slice_events(legacy_slice_choice_t *c,uint32_t index,const re_dom_t *dom,
    const re_position_source_t *source,bool images,re_position_map_t *map,re_arena_t *arena) {
    c->source=source;
    const esp_err_t err=re_position_slice_match_source(&c->proof,index,dom,source,map,arena,images,
        c->observe_links||images?observe_slice_event:NULL,c);
    c->source=NULL;
    if (err==ESP_OK && (!finish_slice_link(c) || (c->link_next<c->old->link_count &&
        c->old->links[c->link_next].offset<c->proof.old_at))) return ESP_ERR_NOT_SUPPORTED;
    return err;
}

// 匹配器只借用候选或重放窗口中的绝对字节区间。/ The matcher borrows absolute ranges from a candidate or replay window.
typedef struct { const char *bytes; uint32_t begin,end,base; } legacy_slice_input_t;
static esp_err_t legacy_slice_input(void *ctx,uint32_t at,size_t needed,const char **bytes,size_t *available) {
    const legacy_slice_input_t *input=ctx;
    if (at<input->begin || at>input->end || needed>input->end-at) return ESP_ERR_INVALID_ARG;
    *bytes=input->bytes+(at-input->base);
    *available=input->end-at;
    if (*available>1024u) *available=1024u;
    return ESP_OK;
}

typedef struct {
    char *bytes;
    size_t used,capacity,blocks_capacity;
    html_text_t meta;
    html_link_sink_t links;
    legacy_slice_choice_t match;
    slice_history_work_t work;
    bool rejected;
} history_stream_t;

static bool streamed_text(void *ctx,const char *bytes,size_t len) {
    history_stream_t *s=ctx;
    const size_t limit=HISTORY_BODY+8192u;
    if (s->rejected) return false;
    const size_t need=s->used+len;
    if (need>s->capacity) {
        size_t cap=s->capacity?s->capacity*2u:4096u;
        if (cap>limit) cap=limit;
        if (need>cap) return false;
        char *grown=heap_caps_realloc(s->bytes,cap,PSRAM_CAPS);
        if (!grown) return false;
        s->bytes=grown; s->capacity=cap;
    }
    memcpy(s->bytes+s->used,bytes,len); s->used=need;
    return true;
}
static bool streamed_block(void *ctx,uint32_t begin,uint32_t end_flags) {
    history_stream_t *s=ctx;
    if (s->meta.count==s->blocks_capacity) {
        size_t cap=s->blocks_capacity?s->blocks_capacity*2u:128u;
        html_slice_block_t *grown=heap_caps_realloc(s->meta.slice_blocks,cap*sizeof(*grown),PSRAM_CAPS);
        if (!grown) return false;
        s->meta.slice_blocks=grown; s->blocks_capacity=cap;
    }
    s->meta.slice_blocks[s->meta.count++]=(html_slice_block_t){begin,end_flags};
    return true;
}
static bool streamed_site(void *ctx,book_epub_site_kind_t kind,size_t raw,const char *href,size_t n,size_t start,size_t end) {
    (void)raw;
    history_stream_t *s=ctx;
    if (kind==BOOK_EPUB_SITE_IMAGE) return html_text_append_image(&s->meta,href,n)==ESP_OK;
    if (kind!=BOOK_EPUB_SITE_LINK && kind!=BOOK_EPUB_SITE_FILEPOS) return true;
    const size_t before=s->meta.link_count;
    if (html_text_append_link(&s->links,start,end,href,n,false)!=ESP_OK || s->meta.link_count==before) return false;
    s->meta.links[before].palm_position=kind==BOOK_EPUB_SITE_FILEPOS;
    return true;
}

static esp_err_t streamed_slice(void *ctx,const re_html_slice_t *slice) {
    history_stream_t *s=ctx;
    if (s->rejected) return ESP_OK;
    const uint32_t start=s->match.proof.old_at;
    legacy_slice_input_t input={.bytes=s->bytes,.begin=start,.end=start+(uint32_t)s->used,.base=start};
    const re_position_source_t source={legacy_slice_input,&input,input.end};
    s->meta.len=input.end;
    // 并行核对原 href 和旧字节范围，防止相同文字移到别的链接下。/ Check original href and byte range together; matching text cannot stand in for link ownership.
    if (match_slice_events(&s->match,slice->index,slice->dom,&source,s->meta.image_count!=0,NULL,NULL)!=ESP_OK ||
        !history_capture(&s->work,slice,s->bytes?s->bytes:"",start,s->match.proof.old_at)) {
        s->rejected=true;
        return ESP_OK;
    }
    const size_t taken=s->match.proof.old_at-start;
    s->used-=taken;
    if (s->used && taken) memmove(s->bytes,s->bytes+taken,s->used);
    return ESP_OK;
}

// 首次构造凭证，不在日常翻页或绘制热路径上。/ First-time receipt construction, outside steady-state turns and paint.
esp_err_t __attribute__((cold)) book_layout_prove_history(const re_doc_t *doc,uint16_t fragment,html_text_t *meta,struct book_slice_history **receipt) {
    history_stream_t s={.links.text=&s.meta,.match={.old=&s.meta,.observe_links=true}};
    if (doc->hybrid) return ESP_ERR_NOT_SUPPORTED;
    book_prose_headings_t headings={0};
    if (doc->format!=RE_DOC_EPUB && !book_source_prose_headings(fragment,&headings)) return ESP_ERR_NOT_SUPPORTED;
    s.work.capture=heap_caps_calloc(1,sizeof(*s.work.capture),PSRAM_CAPS);
    if (!s.work.capture) return ESP_ERR_NO_MEM;
    const book_prose_windows_t windows={streamed_text,streamed_block,streamed_slice,streamed_site,&headings,&s};
    esp_err_t err=book_walk_prose(doc,fragment,&windows);
    if (err==ESP_OK && s.rejected) err=ESP_ERR_NOT_SUPPORTED;
    if (err==ESP_OK) {
        const uint32_t start=s.match.proof.old_at,end=start+(uint32_t)s.used;
        legacy_slice_input_t input={.bytes=s.bytes,.begin=start,.end=end,.base=start};
        const re_position_source_t source={legacy_slice_input,&input,end};
        if (!s.work.capture->used || s.match.link_next!=s.meta.link_count ||
            s.match.image_next!=s.meta.image_count || !history_tail(s.work.capture,s.match.proof.index,s.bytes,s.used) ||
            re_position_slice_end(&s.match.proof,&source)!=ESP_OK)
            err=ESP_ERR_NOT_SUPPORTED;
        else {
            s.meta.len=end;
            *meta=s.meta; s.meta=(html_text_t){0};
            *receipt=s.work.capture; s.work.capture=NULL;
        }
    }
    free(s.bytes); html_text_free(&s.meta); history_reset(&s.work);
    return err;
}

static unsigned rank_legacy_slice(void *context,const re_html_slice_t *slice) {
    legacy_slice_choice_t *c=context;
    if (c->result!=ESP_OK) return 0;
    bool links=false,images=false;
    for (uint32_t id=1;id<re_dom_count(slice->dom);++id) {
        const re_node_t *n=re_dom_node(slice->dom,id);
        if (n->flags&RE_NODE_HIDDEN) continue;
        const char *href=n->tag==RE_TAG_A?re_dom_attr(slice->dom,id,"href"):NULL;
        if (n->tag==RE_TAG_SVG ||
            (n->tag==RE_TAG_OTHER && !strcmp(re_dom_name(slice->dom,id),"object")) ||
            (n->tag==RE_TAG_A && (re_dom_attr(slice->dom,id,"filepos") ||
                (href && *href && (n->flags&(RE_NODE_CONTINUED|RE_NODE_TAIL_OPEN)))))) {
            c->result=ESP_ERR_NOT_SUPPORTED;
            return 0;
        }
        links|=href && *href;
        images|=n->tag==RE_TAG_IMG || n->tag==RE_TAG_IMAGE;
    }
    re_position_slice_proof_t start=c->proof;
    const size_t first_image=c->image_next,first_block=c->image_block,first_link=c->link_next;
    c->observe_links=links;
    legacy_slice_input_t input={.bytes=c->old->utf8,.begin=start.old_at,.end=(uint32_t)c->old->len};
    slice_history_work_t *w=c->history;
    if (w && w->receipt) {
        c->result=history_replay(w,slice,start.old_at,&input.end);
        if (c->result!=ESP_OK) return 0;
        input.bytes=w->scratch; input.base=start.old_at;
        if (w->view.bytes && !w->peek && w->view.end==start.old_at && input.end>start.old_at) {
            w->view.bytes[w->view.end-w->view.begin]=w->scratch[0];
            ++w->view.end; w->peek=true;
        }
    }
    const re_position_source_t source={legacy_slice_input,&input,input.end};
    c->result=match_slice_events(c,slice->index,slice->dom,&source,images,NULL,NULL);
    if (c->result!=ESP_OK) return 0;
    if (w && w->capture && !history_capture(w,slice,c->old->utf8+start.old_at,start.old_at,c->proof.old_at)) history_reset(w);
    if (w && w->receipt && c->proof.old_at!=input.end) { c->result=ESP_ERR_INVALID_STATE; return 0; }
    if (start.old_at==c->proof.old_at) return 0;
    uint32_t score=0;
    if (c->target && c->old_target!=SIZE_MAX) score=slice->index==c->request?1:0;
    else if (c->target) {
        re_xp_target_t hit=re_xpointer_resolve(slice->dom,c->target->fragment,c->target);
        const re_node_t *node=re_dom_node(slice->dom,hit.node);
        if (hit.match==RE_XP_EXACT) score=node && !(node->flags&RE_NODE_CONTINUED)?4:3;
        else if (hit.match==RE_XP_NEARBY) score=2;
        else if (hit.match==RE_XP_HINT) score=c->target->text_off_hint<c->proof.logical?2:1;
    } else if (c->old_target!=SIZE_MAX) {
        if (c->old_target<c->proof.old_at && c->old_target>=start.old_at) score=2;
        else if (c->old_target>=c->proof.old_at) score=1+slice->index;
        // 向后寻找第一个包含旧目标字符的片，只有旧尾部空白才落到最后一片。
        // Choose the containing slice; only trailing legacy whitespace can select the last preceding slice.
        score=c->old_target<c->proof.old_at ? (score?UINT32_MAX:0) : score;
    } else if (c->request==RE_CHAPTER_FIRST) score=1;
    else if (c->request==RE_CHAPTER_LAST) score=slice->index+1;
    else if ((c->request&~RE_CHAPTER_RANGE_INDEX)==RE_CHAPTER_FROM(0)) score=slice->index>=(c->request&RE_CHAPTER_RANGE_INDEX)?1:0;
    else if ((c->request&~RE_CHAPTER_RANGE_INDEX)==RE_CHAPTER_THROUGH(0)) score=slice->index<=(c->request&RE_CHAPTER_RANGE_INDEX)?slice->index+1:0;
    else score=slice->index==c->request?1:0;
    if (score>c->best) {
        if (w && w->receipt && (c->result=history_choose(w,start.old_at,c->proof.old_at))!=ESP_OK) return 0;
        c->best=score; c->selected=slice->index;
        c->selected_start=start; c->selected_size=c->proof.old_at-start.old_at; c->selected_image=first_image; c->selected_block=first_block;
        c->selected_link=first_link; c->selected_links=links;
    }
    if (w && w->receipt && (c->result=history_remember(w,input.end-start.old_at))!=ESP_OK) return 0;
    return score;
}
static __attribute__((cold)) esp_err_t legacy_slice_complete(void *context,const re_html_slice_t *selected) {
    const legacy_slice_choice_t *c=context;
    if (c->result!=ESP_OK) return c->result==ESP_ERR_NOT_FOUND?ESP_ERR_NOT_SUPPORTED:c->result;
    legacy_slice_input_t input={.bytes=c->old->utf8,.begin=c->proof.old_at,.end=(uint32_t)c->old->len};
    slice_history_work_t *w=c->history;
    // 单片仅接受由原始流生成的凭证，不改变旧整章候选的准入。/ Accept a single slice only with a streamed receipt, not a flat candidate.
    if (c->image_next!=c->old->image_count || c->link_next!=c->old->link_count ||
        c->selected!=selected->index || (selected->count<=1 && !(w && w->receipt))) return ESP_ERR_NOT_SUPPORTED;
    uint32_t remaining=input.end-input.begin;
    if (w && w->receipt) {
        if (w->receipt->used!=selected->count || w->receipt->tail!=remaining) return ESP_ERR_INVALID_STATE;
        input.bytes=w->receipt->trailing; input.base=input.begin;
        if (w->view.bytes && !w->peek && remaining && w->view.end==input.begin) {
            memcpy(w->view.bytes+w->view.end-w->view.begin,input.bytes,remaining);
            w->view.end+=remaining;
        }
    }
    const re_position_source_t source={legacy_slice_input,&input,input.end};
    const esp_err_t tail=re_position_slice_end(&c->proof,&source);
    if (tail!=ESP_OK) return tail==ESP_ERR_NOT_FOUND?ESP_ERR_NOT_SUPPORTED:tail;
    if (w && w->capture && !history_tail(w->capture,selected->count,c->old->utf8+input.begin,remaining)) history_reset(w);
    if (w) {
        free(w->scratch); w->scratch=NULL; w->capacity=0;
        free(w->prior); w->prior=NULL; w->prior_size=0;
    }
    return ESP_OK;
}

static esp_err_t history_capture_view(slice_history_work_t *w,const legacy_slice_choice_t *c,bool record) {
    const uint32_t at=c->selected_start.old_at;
    const uint32_t begin=at>HISTORY_CONTEXT?at-HISTORY_CONTEXT:0;
    uint32_t end=at+c->selected_size;
    end=end==c->proof.old_at?(uint32_t)c->old->len:end+1;
    if (end-at>HISTORY_BODY+HISTORY_EDGE) return ESP_ERR_NOT_SUPPORTED;
    if (record && !w->capture) {
        // 差异超限或录制内存不足：只保留摘要，下次从书源复验，不持有整章正文。
        // If edits or capture memory exceed the budget, seal a fresh source read instead of retaining prose.
        w->capture=heap_caps_calloc(1,sizeof(*w->capture),PSRAM_CAPS);
        if (!w->capture) return ESP_ERR_NO_MEM;
        w->capture->body_fingerprint=history_fingerprint(c->old->utf8,c->old->len);
    }
    w->view.bytes=heap_caps_malloc(end-begin,PSRAM_CAPS);
    if (!w->view.bytes) return ESP_ERR_NO_MEM;
    memcpy(w->view.bytes,c->old->utf8+begin,end-begin);
    w->view.begin=begin; w->view.end=end;
    return ESP_OK;
}
static __attribute__((noinline)) bool convert_slice_offset(const re_position_map_t *src,const re_position_map_t *dst,uint32_t in,uint32_t *out) {
    uint32_t logical;
    return re_position_to_dom(src,in,&logical) && re_position_to_old(dst,logical,out);
}
static bool convert_slice_range(const re_position_map_t *src,const re_position_map_t *dst,uint32_t *start,uint32_t *end) {
    uint32_t a,b,logical,low,tail;
    if (!start || !end || *start>=*end || !convert_slice_offset(src,dst,*start,&a)) return false;
    // 半开区间优先贴着最后一个已验证字符结束；不要把下一词前的空白归入划线。
    // End on the last verified character when possible; never add the whitespace before the next word to a mark.
    const bool exact=re_position_to_dom(src,*end-1,&logical) && logical<UINT32_MAX &&
        re_position_old_span(src,logical,logical+1,&low,&tail) && tail==*end &&
        re_position_old_span(dst,logical,logical+1,&low,&b);
    if ((!exact && !convert_slice_offset(src,dst,*end,&b)) || a>=b) return false;
    *start=a; *end=b;
    return true;
}
// U+FFFC 单元没有规范文本坐标，必须走经验证的另一个半开区间，不借下一字的位置。
// U+FFFC cells have no normalized text coordinate; use the separately verified span, not the next glyph.
static const native_asset_t *slice_asset_offset(const native_asset_t *assets,size_t count,uint32_t at,bool legacy) {
    for (size_t i=0;i<count;++i) if (!legacy || assets[i].legacy>=0) {
        const uint32_t begin=legacy?assets[i].legacy_at:assets[i].old;
        if (at>=begin && at-begin<3u) return &assets[i];
    }
    return NULL;
}
typedef struct {
    const re_dom_t *dom;
    const re_doc_t *doc;
    const re_css_styles_t *styles;
    const re_position_map_t *map;
    const char *text;
    const slice_projection_t *projection;
    uint32_t last_link;
    size_t remaining,image_next;
    uint16_t fragment;
} identity_link_proof_t;

// 旧版空命名锚点只在同一段内借后继文字，不跨段猜测落点。
// Empty named anchors borrow following text within their paragraph only, never across a block boundary.
static uint32_t identity_target_scope(const re_dom_t *dom,uint32_t node) {
    const re_node_t *n=re_dom_node(dom,node);
    if (!n) return 0;
    if (n->tag==RE_TAG_P) return node;
    return n->tag==RE_TAG_A && n->parent && re_dom_node(dom,n->parent)->tag==RE_TAG_P &&
        !n->first_child && !re_dom_attr(dom,node,"href")?n->parent:0;
}

static bool identity_visible_text(const identity_link_proof_t *p,uint32_t node,uint32_t scope) {
    const uint32_t text=re_dom_next_text(p->dom,node);
    uint32_t ancestor=text;
    while (ancestor && ancestor!=scope) ancestor=re_dom_node(p->dom,ancestor)->parent;
    return ancestor && hybrid_visible(p->dom,p->styles,text);
}

static bool identity_prose_site(void *ctx,book_epub_site_kind_t kind,size_t raw,const char *value,size_t len,
    size_t start,size_t end) {
    identity_link_proof_t *p=ctx;
    if (kind==BOOK_EPUB_SITE_IMAGE) {
        if (p->image_next==p->projection->count) return false;
        const native_asset_t *asset=&p->projection->assets[p->image_next++];
        return asset->old==start && asset->end==end && re_dom_source(p->dom,asset->node)==raw &&
            strlen(asset->path)==len && !memcmp(asset->path,value,len) && hybrid_visible(p->dom,p->styles,asset->node);
    }
    if (kind==BOOK_EPUB_SITE_ID) {
        const uint32_t node=re_dom_find_id(p->dom,value,len);
        if (!node || re_dom_source(p->dom,node)!=raw) return false;
        const uint32_t scope=identity_target_scope(p->dom,node);
        if (!scope) return true;
        uint32_t old;
        re_xpointer_t xp;
        return identity_visible_text(p,node,scope) && re_xpointer_make(p->dom,p->fragment,node,0,&xp) &&
            xp.flags==RE_XP_ELEMENT && restore_landing(p->dom,&xp,p->fragment,p->map,NULL,0,p->map->old_end,&old) && old==start;
    }
    // XML 禁止链接嵌套；与 DOM 中下一个链接按同一顺序核对，避免逐条扫描正文。
    // The XML grammar forbids nested links. Compare to the next DOM link instead of rescanning the body per link.
    if (!p->remaining) return false;
    uint32_t node=p->last_link;
    const char *href=NULL;
    while (++node<re_dom_count(p->dom))
        if (re_dom_node(p->dom,node)->tag==RE_TAG_A && (href=re_dom_attr(p->dom,node,"href"))) break;
    if (!href || re_dom_source(p->dom,node)!=raw || strlen(href)!=len || memcmp(href,value,len) ||
        !hybrid_visible(p->dom,p->styles,node)) return false;
    p->last_link=node;
    // 同页目标立即核对；跨文件已证明是原样的包内路径，按点击时的原生目标读流验证。
    // Check local anchors now. Exact package-relative targets are validated by the native destination stream on demand.
    if (*href=='#') {
        char anchor[HTML_ANCHOR_ID_MAX];
        if (!re_legacy_fragment_id(href+1,anchor,sizeof(anchor),true) || !identity_target_scope(p->dom,re_dom_find_id(p->dom,anchor,strlen(anchor)))) return false;
    } else if (p->doc->format==RE_DOC_KF8) {
        // 只承认未改写的本章段首；段中、空段、跨章或无效的记录位置仍不做同一性声明。
        // Prove only an exact local paragraph start; reject interior, empty, remote or invalid record positions.
        const uint32_t target=re_footnote_local_native(p->doc,p->dom,p->fragment,href);
        const re_node_t *block=re_dom_node(p->dom,target);
        if (!block || block->tag!=RE_TAG_P || !identity_visible_text(p,target,target)) return false;
    }
    if (!mapped_link_label(p->dom,p->styles,node,p->map,p->text,start,end)) return false;
    --p->remaining;
    return true;
}

static esp_err_t build_slice_candidate(const re_doc_t *doc,uint16_t fragment,uint32_t slice,const re_xpointer_t *target,
    const html_text_t *shadow,size_t old_target,size_t local_target,EpdRect rect,int px,html_text_t *out,size_t *page,
    struct book_slice_history **history) {
    const bool backward=slice==RE_CHAPTER_LAST || (slice&~RE_CHAPTER_RANGE_INDEX)==RE_CHAPTER_THROUGH(0);
    const bool identity=slice==BOOK_LAYOUT_IDENTITY_SLICE;
    if (identity) slice=RE_CHAPTER_FIRST;
    const size_t shadow_len=shadow?shadow->len:0;
    const struct book_slice_history *receipt=history?*history:NULL;
    // 历史坐标长度不等于驻留分配；只有真的借用平坦旧正文才能从预算扣整章。/ A receipt's coordinate length is not resident memory; charge a whole body only when actually borrowing one.
    const size_t flat_bytes=receipt?0:shadow_len;
    if ((receipt && (!shadow || shadow->utf8)) || !out || out->utf8 || !page || !doc || rect.width<=0 || rect.height<=0 ||
        rect.width>(int)RE_PAINT_EDGE_MAX || rect.height>(int)RE_PAINT_EDGE_MAX ||
        px<BOOK_READER_PX_MIN || px>BOOK_READER_PX_MAX || (target && target->fragment!=fragment) ||
        (shadow && ((!shadow->utf8 && !receipt) || !shadow_len || (shadow->image_count && (!shadow->images || !shadow->slice_blocks ||
                    shadow->image_count>INT16_MAX)) || (shadow->link_count && !shadow->links) ||
                    (old_target!=SIZE_MAX && old_target>shadow_len)))) return ESP_ERR_INVALID_ARG;
    if (flat_bytes>RE_ARENA_CHAPTER_BUDGET-2u*RE_ARENA_BLOCK_SMALL) return ESP_ERR_NO_MEM;
    int previous_slot=ttf_font_selected();
    native_markup_metrics_t metrics={.doc=doc,.content=shadow};
    re_chapter_options_t options;
    native_markup_options(&metrics,rect,px,line_height_for(px),&options);
    // 无图切片可重放原生页；含图候选仍须从实际绘制指令验证资源和范围。
    // Text-only slices can replay native pages; art candidates still prove resources and bounds from retained commands.
    options.index_on_pressure=true;
    // 独立漫画图由整页图层绘制，排版不按竖排文字的规则移动图槽。
    // The full-page art layer paints standalone comics; do not shift the slot as vertical text art.
    const bool comic=identity && book_is_epub_comic();
    if (comic) options.vertical=false;
    if (flat_bytes) options.arena_budget=RE_ARENA_CHAPTER_BUDGET-flat_bytes;
    re_chapter_t next={0};
    re_chapter_view_t view={0};
    uint32_t target_page=0;
    legacy_slice_choice_t legacy;
    bool capture_history=history && !receipt;
    slice_history_work_t work={0};
    esp_err_t err;
    if (identity && !target && !comic && neighbor_matches(doc,fragment,&options,&metrics.fonts,false)) {
        next=s_neighbor.chapter;
        s_neighbor.chapter=(re_chapter_t){0};
        s_neighbor.doc=NULL;
        s_neighbor.whole=false;
        // 后续映射使用正式章预算，不让试排上限改变准入。/ Restore the normal map budget after speculative admission.
        next.storage.budget=RE_ARENA_CHAPTER_BUDGET;
        err=ESP_OK;
    } else if (!shadow) {
        book_layout_discard_neighbor();
        err=target?re_chapter_load_position(&next,doc,target,&options,&target_page):
            re_chapter_load(&next,doc,fragment,slice,&options);
    } else for (;;) {
        memset(metrics.probes,0,sizeof(metrics.probes)); metrics.next_probe=0; metrics.missing=false;
        history_reset(&work);
        work.receipt=receipt;
        if (capture_history) work.capture=heap_caps_malloc(sizeof(*work.capture),PSRAM_CAPS);
        if (work.capture) work.capture->used=work.capture->capacity=work.capture->patch_size=0;
        legacy=(legacy_slice_choice_t){.doc=doc,.old=shadow,.target=target,.old_target=old_target,.request=slice,.history=&work};
        const re_chapter_slice_choice_t picker={rank_legacy_slice,legacy_slice_complete,&legacy};
        err=re_chapter_load_chosen(&next,doc,fragment,&options,&picker);
        if (err==ESP_ERR_NOT_FOUND && legacy.result!=ESP_OK)
            err=legacy.result==ESP_ERR_NOT_FOUND?ESP_ERR_NOT_SUPPORTED:legacy.result;
        // 录制空白差异失败可改用书源复验，不能跳过候选校验。/ Retry without deltas, never without verification.
        if (err==ESP_ERR_NO_MEM && work.capture) { capture_history=false; continue; }
        if (err!=ESP_OK || re_chapter_page_count(&next) || target || old_target!=SIZE_MAX) break;
        // 作者 CSS 可能隐藏整个原始分片。范围查询继续，精确落点不得偷换到另一片。
        // Author CSS may hide an entire raw slice. Continue range searches, never substitute another exact landing.
        bool forward=slice==RE_CHAPTER_FIRST || (slice&~RE_CHAPTER_RANGE_INDEX)==RE_CHAPTER_FROM(0);
        uint32_t index=re_chapter_slice(&next),count=re_chapter_slice_count(&next);
        if (!forward && !backward) break;
        re_chapter_reset(&next);
        if ((forward && index+1==count) || (backward && !index)) { err=ESP_ERR_NOT_FOUND; break; }
        slice=forward?RE_CHAPTER_FROM(index+1):RE_CHAPTER_THROUGH(index-1);
    }
    ttf_font_select(previous_slot);
    if (err!=ESP_OK) { history_reset(&work); return err; }
    slice_projection_t projected={.dom=re_chapter_dom(&next)};
    re_position_map_t map={0},legacy_map={0};
    size_t text_size=0;
    const uint32_t pages=re_chapter_page_count(&next);
    char *text=NULL;
    err=ESP_ERR_INVALID_STATE;
    if (!pages || !re_dom_is_slice(projected.dom) || ((shadow || identity) && metrics.missing)) goto discard;
    if (identity && re_chapter_slice_count(&next)!=1u) { err=ESP_ERR_NOT_SUPPORTED; goto discard; }
    for (uint32_t id=1;id<re_dom_count(projected.dom);++id) {
        const re_node_t *node=re_dom_node(projected.dom,id);
        re_dom_image_t src;
        if (!(node->flags&RE_NODE_HIDDEN) && re_dom_image(projected.dom,id,&src) && src.src && *src.src) ++projected.cap;
    }
    const bool by_index=!re_chapter_page(&next,0);
    if (by_index && projected.cap) { err=ESP_ERR_NOT_SUPPORTED; goto discard; }
    if (projected.cap && !(projected.assets=re_arena_calloc(&next.storage,projected.cap,sizeof(*projected.assets)))) goto oom;
    err=re_position_slice_project(projected.dom,true,identity,NULL,0,&text_size,NULL,NULL);
    if (err!=ESP_OK) goto discard;
    text=heap_caps_malloc(text_size+1,PSRAM_CAPS);
    if (!text) goto oom;
    err=re_position_slice_project(projected.dom,true,identity,text,text_size+1,&text_size,project_slice_asset,&projected);
    if (err!=ESP_OK) goto discard;
    err=re_position_map_build_slice(&map,&next.storage,projected.dom,text,(uint32_t)text_size,
        projected.cap?skip_slice_asset:NULL,&projected);
    if (err!=ESP_OK) goto discard;
    if (identity) {
        identity_link_proof_t proof={.dom=projected.dom,.doc=doc,.styles=re_chapter_styles(&next),.map=&map,.text=text,
            .projection=&projected,.fragment=fragment};
        for (uint32_t i=1;i<re_dom_count(projected.dom);++i)
            if (re_dom_node(projected.dom,i)->tag==RE_TAG_A && re_dom_attr(projected.dom,i,"href")) ++proof.remaining;
        err=book_source_verify_projection(doc,fragment,text,text_size,
            proof.remaining || projected.count?identity_prose_site:NULL,&proof);
        if (err==ESP_OK && (proof.remaining || proof.image_next!=projected.count)) err=ESP_ERR_NOT_SUPPORTED;
        if (err!=ESP_OK) goto discard;
    }
    if (identity) legacy_map=map;
    // 片内坐标只用于原切片的重排：候选必须逐字节证明同一投影，不能把它再解释成导航偏移。
    // A local offset is for same-slice reflow only: prove the complete projected bytes before using it, never interpret it as a navigation offset.
    if (local_target!=SIZE_MAX && (local_target>text_size || text_size!=s_len || memcmp(text,s_text,text_size))) {
        err=ESP_ERR_INVALID_STATE; goto discard;
    }
    if (projected.cap && s_images_visible) {
        projected.images=heap_caps_calloc(projected.cap,sizeof(*projected.images),PSRAM_CAPS);
        if (!projected.images) goto oom;
    }
    uint32_t previous=RE_DOM_NO_OFFSET;
    for (uint32_t i=0;i<pages;++i) {
        const re_page_t *paint=re_chapter_page(&next,i);
        err=ESP_ERR_INVALID_STATE;
        if ((!by_index && !paint) || !seal_mapped_page(&next,i,fragment,&map,projected.assets,projected.count,text_size,&previous)) goto discard;
        if (projected.images) {
            projected.page_key=(uint32_t)i<<IMAGE_PAGE_SHIFT;
            re_paint_cursor_t cursor;
            bool done=false;
            re_paint_begin(paint,&cursor);
            err=re_paint_replay(&cursor,UINT32_MAX,project_slice_command,&projected,&done);
            if (err!=ESP_OK) goto discard;
        }
    }
    if (comic) {
        err=ESP_ERR_NOT_SUPPORTED;
        if (pages!=1 || projected.used!=1) goto discard;
        const native_probe_t *probe=native_image_probe(&metrics,projected.assets[0].path);
        if (!probe) goto discard;
        int w=probe->width,h=probe->height;
        fit_art(&w,&h,rect.width>s_image_bleed_width?rect.width:s_image_bleed_width,rect.height);
        projected.images[0].width=w; projected.images[0].height=h; projected.images[0].y=0;
    }
    if (shadow) {
        legacy_slice_choice_t replay={.doc=doc,.old=shadow,.projection=&projected,.image_next=legacy.selected_image,
            .image_block=legacy.selected_block,.link_next=legacy.selected_link,.observe_links=legacy.selected_links,.proof=legacy.selected_start};
        legacy_slice_input_t input={.bytes=shadow->utf8,.begin=legacy.selected_start.old_at,
            .end=legacy.selected_start.old_at+legacy.selected_size};
        if (work.view.bytes) { input.bytes=work.view.bytes; input.base=work.view.begin; }
        const re_position_source_t source={legacy_slice_input,&input,input.end};
        err=match_slice_events(&replay,re_chapter_slice(&next),projected.dom,&source,projected.count!=0,&legacy_map,&next.storage);
        if (err!=ESP_OK) goto discard;
        if ((!legacy_map.count && !projected.count) || legacy_map.old_end-legacy_map.old_start!=legacy.selected_size ||
            replay.image_next-legacy.selected_image!=projected.count) {
            err=ESP_ERR_NOT_SUPPORTED; goto discard;
        }
        if (legacy_map.old_end==legacy.proof.old_at) legacy_map.old_end=shadow_len;
    }
    if (target || old_target!=SIZE_MAX || local_target!=SIZE_MAX) {
        uint32_t old;
        err=ESP_ERR_NOT_FOUND;
        if (local_target!=SIZE_MAX) old=(uint32_t)local_target;
        else if (target) {
            if (!restore_landing(projected.dom,target,fragment,&map,projected.assets,projected.count,(uint32_t)text_size,&old)) goto discard;
            if (shadow || identity) {
                // 恢复原切片时，两种坐标必须落到同一旧字节；不接受靠近但不同的落点。
                // A rollback into the original slice requires both coordinates to identify the same legacy byte.
                if (shadow && old_target!=SIZE_MAX) {
                    const native_asset_t *asset=slice_asset_offset(projected.assets,projected.count,old,false);
                    uint32_t legacy_byte;
                    if (asset ? (asset->old!=old || asset->legacy_at!=old_target) :
                        (!convert_slice_offset(&map,&legacy_map,old,&legacy_byte) || legacy_byte!=old_target)) goto discard;
                }
                re_xp_target_t hit=re_xpointer_resolve(projected.dom,fragment,target);
                const re_css_styles_t *styles=re_chapter_styles(&next);
                if (!hit.node || !hybrid_visible(projected.dom,styles,hit.node) ||
                    (target->flags==RE_XP_ELEMENT && (hit.match!=RE_XP_EXACT ||
                        (asset_index(projected.assets,projected.count,hit.node)>=0?!s_images_visible:
                         !hybrid_visible(projected.dom,styles,re_dom_next_text(projected.dom,hit.node)))))) goto discard;
            }
        } else if (identity) {
            old=(uint32_t)(old_target>text_size?text_size:old_target);
            while (old && old<text_size && ((uint8_t)text[old]&0xc0u)==0x80u) --old;
        }
        else {
            // 凭证读取只知道绝对偏移；用已复验窗口归整到历史 UTF-8 字符起点。
            // The receipt only knew the absolute byte. Align it using the validated historical UTF-8 window.
            if (receipt && old_target>=work.view.begin && old_target<work.view.end) {
                while (old_target>work.view.begin && ((uint8_t)work.view.bytes[old_target-work.view.begin]&0xc0u)==0x80u)
                    --old_target;
            }
            const native_asset_t *asset=slice_asset_offset(projected.assets,projected.count,(uint32_t)old_target,true);
            if (asset) {
                if (old_target!=asset->legacy_at || !s_images_visible ||
                    !hybrid_visible(projected.dom,re_chapter_styles(&next),asset->node)) goto discard;
                old=asset->old;
            } else if (old_target==shadow_len) old=(uint32_t)text_size;
            else {
                uint32_t logical;
                if (!re_position_to_dom(&legacy_map,(uint32_t)old_target,&logical) || !re_position_to_old(&map,logical,&old)) goto discard;
                uint32_t node=re_dom_text_seek(projected.dom,logical,NULL);
                if (!node || !hybrid_visible(projected.dom,re_chapter_styles(&next),node)) goto discard;
            }
        }
        size_t lo=0,hi=pages;
        while (lo+1<hi) {
            size_t mid=lo+(hi-lo)/2;
            if (re_chapter_page_byte(&next,(uint32_t)mid)<=old) lo=mid; else hi=mid;
        }
        target_page=(uint32_t)lo;
    } else if (backward) {
        // 倒翻时先物化实际落点，再替换已显示的页。/ Materialize the final page before replacing the visible page on a backward turn.
        target_page=pages-1;
    }
    if (by_index) {
        err=re_chapter_materialize(&next,target_page,&options,&view);
        if (err!=ESP_OK) goto discard;
    }
    // 任何旧坐标片都必须先备好窗口；不能用整章正文掩盖分配失败。/ Every compatible slice needs its window before commit, even under pressure.
    if (shadow && !receipt) {
        err=history_capture_view(&work,&legacy,history!=NULL);
        if (err!=ESP_OK) goto discard;
    }
    publish_native_chapter(&next,&view,&metrics.fonts,text,text_size,rect,px,pages,target_page);
    if (shadow && shadow->link_count) {
        s_links=shadow->links; s_link_count=shadow->link_count;
        s_native_strings=shadow->strings; s_native_strings_len=shadow->strings_len;
    }
    s_native[0].map=map;
    s_slice_legacy=legacy_map; s_slice_identity=identity;
    s_history_view=work.view; work.view=(slice_history_view_t){0};
    if (history && work.capture) { *history=work.capture; work.capture=NULL; }
    history_reset(&work);
    s_native_doc=doc; s_native_fragment=s_native[0].physical=fragment; s_native_assets=projected.assets; s_native_asset_count=projected.count;
    s_images=projected.images; s_image_count=projected.used; s_image_capacity=projected.cap;
    *out=(html_text_t){.utf8=text,.len=text_size};
    *page=target_page;
    return ESP_OK;
oom:
    err=ESP_ERR_NO_MEM;
discard:
    history_reset(&work); free(projected.images); free(text); re_chapter_reset(&next);
    return err;
}

typedef struct { size_t index; const re_page_t *page; const re_position_map_t *map; } native_draw_context_t;
static bool lookup_native_image(void *ctx,const re_page_t *p,const re_paint_cmd_t *c,re_img_view_t *view) {
    (void)p;
    const native_draw_context_t *draw=ctx;
    if (!s_native_pixels) return false;
    const size_t a=page_image_begin(draw->index);
    const uint32_t key=((uint32_t)draw->index<<IMAGE_PAGE_SHIFT)|c->node;
    for (size_t at=a;at<s_image_count && (s_images[at].page_and_node>>IMAGE_PAGE_SHIFT)==draw->index;++at) if (s_images[at].page_and_node==key) {
        uint16_t width=0,height=0;
        const uint8_t *pixels=s_native_pixels(draw->index,(unsigned)(at-a),&width,&height);
        if (!pixels || !width || !height) return false;
        *view=(re_img_view_t){pixels,width,height,(uint16_t)((width+1u)/2u)};
        return true;
    }
    return false;
}

static void record_native_glyph(void *ctx,uint32_t node,const ttf_glyph_position_t *p) {
    const native_draw_context_t *draw=ctx;
    const re_page_t *page=draw->page;
    const re_position_map_t *map=draw->map;
    uint32_t offset=re_dom_text_offset(re_page_dom(page),node);
    if (offset==RE_DOM_NO_OFFSET || p->width<=0 || p->height<=0) return;
    const re_node_t *n=re_dom_node(re_page_dom(page),node);
    if (p->start>=n->text_len || (map->count && p->end>n->text_len)) return;
    ttf_glyph_position_t cell=*p;
    if (map->count) {
        uint32_t start,end;
        if (!re_position_old_span(map,offset+(uint32_t)p->start,offset+(uint32_t)p->end,&start,&end)) return;
        cell.start=start; cell.end=end;
        s_glyph_base=0; s_line_source_bytes=s_len;
    } else {
        s_glyph_base=offset; s_line_source_bytes=n->text_len;
    }
    record_glyph(NULL,&cell);
}
static bool native_leading_art(const re_paint_cmd_t *c) {
    return s_native_flow_text && c->kind==RE_PAINT_BLOCK_IMG && !c->box.y && s_image_bleed_width && s_legacy_art_top_gap;
}

// 仅大图查询回放指令，不给每个稀疏图槽常驻新增横坐标。/ Replay only for large art rather than enlarging every sparse slot for x.
typedef struct { uint32_t node; EpdRect bounds; } native_art_query_t;
static esp_err_t native_art_bounds(void *ctx,const re_page_t *page,const re_paint_cmd_t *c) {
    (void)page;
    native_art_query_t *q=ctx;
    if (c->node==q->node && (c->kind==RE_PAINT_BLOCK_IMG || c->kind==RE_PAINT_INLINE_IMG)) {
        q->bounds=(EpdRect){s_rect.x+c->box.x, s_rect.y+(native_leading_art(c)?-s_legacy_art_top_gap:c->box.y),
                            c->box.w,c->box.h};
    }
    return ESP_OK;
}

bool book_layout_native_image_bounds(size_t page,unsigned slot,EpdRect *bounds) {
    const layout_image_t *rec=page_image_at(page,slot);
    if (!rec || !bounds || !book_layout_native_images(page)) return false;
    native_art_query_t query={.node=rec->page_and_node & IMAGE_NODE_MASK};
    re_paint_cursor_t cursor;
    re_paint_begin(native_page(page),&cursor);
    bool done=false;
    if (re_paint_replay(&cursor,UINT32_MAX,native_art_bounds,&query,&done)!=ESP_OK || !done ||
        query.bounds.width<=0 || query.bounds.height<=0) return false;
    *bounds=query.bounds;
    return true;
}

static esp_err_t draw_native_instruction(void *ctx,const re_page_t *page,const re_paint_cmd_t *c) {
    if (c->kind!=RE_PAINT_READING_GUIDE) {
        if (native_leading_art(c)) {
            // 只移墨迹，不改变插图槽和题头坐标；整页、分片同走此回放。
            // Shift ink only, leaving slots and the heading intact; both draw paths replay this.
            re_paint_cmd_t moved=*c;
            moved.box.y=(int16_t)-s_legacy_art_top_gap;
            return reader_native_emit(ctx,page,&moved);
        }
        return reader_native_emit(ctx,page,c);
    }
    if (!s_reading_line) return ESP_OK;
    const reader_native_draw_t *d=ctx;
    const bool vertical=(c->flags&RE_PAINT_VERTICAL)!=0;
    EpdRect r={d->x+c->box.x,d->y+c->box.y,c->box.w,c->box.h};
    // 导读线在对应文字之前绘制，偏移或底部裁切不会抹掉文字。
    // Paint the guide before its text so offsets and clamps cannot erase glyphs.
    const int thickness = s_reading_line == 2 ? book_guide_value(BOOK_GUIDE_DOT_SIZE, s_guide.level[BOOK_GUIDE_DOT_SIZE]) : 2;
    if (vertical) {
        // 先限制原有的两像素锚点，再扩展圆点；窄列靠右时不可整列消失。
        // Clamp the original two-pixel anchor before expanding dots so narrow rightmost columns keep their guide.
        if (s_rect.width < thickness) return ESP_OK;
        r.x += s_reading_line_offset;
        if (r.x < d->x + c->baseline) r.x = d->x + c->baseline;
        if (r.x > d->x + s_rect.width - 2) r.x = d->x + s_rect.width - 2;
        if (r.x < d->x + c->baseline) return ESP_OK;
        r.x -= (thickness - 2) / 2;
        if (r.x < d->x) r.x = d->x;
        if (r.x > d->x + s_rect.width - thickness) r.x = d->x + s_rect.width - thickness;
    } else {
        if (s_rect.height < thickness) return ESP_OK;
        // 增大圆点时从原线顶边向下扩展，避免挤入字底。/ Grow from the original top edge away from descenders.
        r.y += s_reading_line_offset;
        if (r.y < d->y) r.y = d->y;
        if (r.y > d->y + s_rect.height - thickness) r.y = d->y + s_rect.height - thickness;
    }
    const int origin=vertical?d->y:d->x;
    draw_reading_guide(d->fb,r,(reading_guide_span_t){origin+(int)c->offset,origin+(int)c->length,vertical});
    return ESP_OK;
}
static bool draw_native_text(uint8_t *fb,size_t index,EpdRect rect,book_layout_draw_cursor_t *idle) {
    const re_page_t *p=native_page(index);
    if (!p) return false;
    reader_native_fonts_t fonts=s_native_fonts;
    // 抗锯齿和笔画可只重绘；读取当前字库参数，不额外重排。
    // Antialiasing and stroke can repaint without layout; use the current face settings.
    fonts.antialias=ttf_get_antialias();fonts.stroke=(int8_t)ttf_get_stroke_adjust_fine();
    native_draw_context_t context={index,p,&native_part(index,false)->map};
    reader_native_draw_t d={.fb=fb,.x=rect.x,.y=rect.y,.night_ink=s_reading_line_monochrome,.fonts=&fonts,.ctx=&context,
                             .text_ink=s_book_styles && s_text_ink, .image=lookup_native_image,
                             .glyph=s_glyph_out&&s_glyph_out->glyphs?record_native_glyph:NULL};
    re_paint_cursor_t once;
    re_paint_cursor_t *cursor=idle?&idle->native:&once;
    if (!idle||!idle->started) re_paint_begin(p,cursor);
    bool done=false;
    do {
        esp_err_t err=re_paint_replay(cursor,idle?8:128,draw_native_instruction,&d,&done);
        if (err!=ESP_OK) { if(idle)idle->failed=true;return true; }
    } while(!done&&!idle);
    if (idle) { idle->started=true;idle->complete=done; }
    return true;
}

static bool __attribute__((cold)) build_flow(const html_text_t *content,EpdRect rect,int px,
                         const struct re_doc *doc,const struct re_doc *alternate,uint16_t fragment) {
    const char *utf8=content->utf8;
    const size_t len=content->len,count=content->count;
    const html_slice_block_t *ranges=content->slice_blocks;
#if CONFIG_READER_PERF
    READER_PERF_SCOPE(READER_PERF_LAYOUT);
#endif
    const bool keep_neighbor=doc && count && !alternate && s_neighbor.doc==doc && s_neighbor.fragment==fragment && s_neighbor.whole;
    if (keep_neighbor) book_layout_free_active();
    else book_layout_free();
    if ((!utf8 && len) || len == SIZE_MAX ||
        px <= 0 || px > INT_MAX / 3 ||
        !valid_layout_rect(rect)) { book_layout_discard_neighbor(); return false; }
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    int line_height = line_height_for(px);
    if (line_height > rect.height) { book_layout_discard_neighbor(); return false; }
    for (size_t off = 0; off < len;) {
        size_t n = re_utf8_read_nonzero(utf8 + off, len - off, NULL);
        if (!n) { book_layout_discard_neighbor(); return false; }
        off += n;
    }
    if ((count && !ranges) || count>HTML_TEXT_MAX_BLOCKS || content->change_count>count ||
        (content->change_count && !content->changes)) { book_layout_discard_neighbor(); return false; }
    size_t expected=0,next=0,art=0;
    html_flow_change_t attrs={0};
    for (size_t i=0;i<count;++i) {
        const html_slice_block_t *span=&ranges[i];
        const size_t end=html_span_end(span);
        if (span->start!=expected || expected>=end || end>len || ((uint8_t)utf8[expected]&0xc0)==0x80 ||
            (i+1<count?(end==len || utf8[end]!='\n'):end!=len) || html_span_level(span)>6) { book_layout_discard_neighbor(); return false; }
        if (next<content->change_count && content->changes[next].first==i) attrs=content->changes[next++];
        if (attrs.align>2) { book_layout_discard_neighbor(); return false; }
        if (span->end_flags&HTML_SLICE_IMAGE) {
            if (attrs.art!=++art) { book_layout_discard_neighbor(); return false; }
        } else if (attrs.art) { book_layout_discard_neighbor(); return false; }
        expected=end+1;
    }
    if (next!=content->change_count || art!=content->image_count || art>INT16_MAX || (art && !content->images)) { book_layout_discard_neighbor(); return false; }
    s_ranges=ranges;
    s_range_count=count;
    s_changes=content->changes;
    s_change_count=content->change_count;
    s_text = utf8;
    s_len = len;
    s_px = px;
    s_rect = rect;
    resolve_image_rect();
    if (doc && count &&
        ((alternate && build_hybrid_markup(alternate,doc,fragment,content,rect,px,line_height)) ||
         build_native_markup(doc,fragment,fragment,content,rect,px,line_height,NULL) ||
         build_native_flow(content,rect,px,line_height))) {
        // 成功采用原书 DOM 同样预留受压重排空间，不必先开一章平铺正文。
        // Admit recovery reserve after authored DOM success too; no need to open projected markup first.
        if (s_native_doc) prime_text_bank(len,count,!s_bounded_view.page);
        allocate_glyph_maps();
        return true;
    }
    const size_t first=skip_image_spacing(0);
    // 空白和全隐藏章没有待排文字；保留历史页首和隐藏图跳章语义，不申请页表或度量缓冲。
    // No ink remains in a blank or fully hidden chapter. Keep its old anchor and hidden-art navigation without allocating a layout table.
    if (first==len) {
        s_empty_offset=0;
        if (!s_images_visible) for (size_t i=0;i<count;++i) {
            if (ranges[i].end_flags&HTML_SLICE_IMAGE) { s_empty_offset=ranges[i].start; break; }
        }
        goto single_page;
    }
    // 纯单图（包括漫画）复用静态页首，只为可探测的图元分配。/ A sole image, including comics, only allocates a record if measured.
    if (count==1 && art) {
        int width, height;
        if (image_block_visible(ranges) && image_display_size(0, &width, &height) &&
            !record_page_image(0, 0, 0, width, height)) goto fail;
        s_empty_offset=0;
        goto single_page;
    }
    // 混排漫画仍需分页；不进作者布局时使用相同的原生投影和索引。
    // Multi-item comics still need pages; use the same native projection and index if authored layout is bypassed.
    if (!doc && count && build_native_flow(content,rect,px,line_height)) {
        allocate_glyph_maps();
        return true;
    }
    goto fail;
single_page:
    s_pages=&s_empty_offset;
    s_count=1;
    return true;
fail:
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    book_layout_free();
    return false;
}

static esp_err_t build_slice(const re_doc_t *doc,uint16_t fragment,uint32_t slice,const re_xpointer_t *target,
    const html_text_t *meta,size_t old_target,size_t local_target,EpdRect rect,int px,html_text_t *out,size_t *page,
    struct book_slice_history **history) {
    if (!history || !*history || (*history)->used)
        return build_slice_candidate(doc,fragment,slice,target,meta,old_target,local_target,rect,px,out,page,history);
    // 先关闭书源读取，再让原生排版复验所有事件。只借临时正文，链接和图片始终来自已提交的元数据。
    // Finish the read before native event verification. Only prose is temporary; borrow links and images from committed metadata.
    if (!meta || meta->utf8 || doc!=book_active_doc()) return ESP_ERR_INVALID_STATE;
    html_text_t fresh={0};
    esp_err_t err=book_chapter_load_slice_proof(fragment,&fresh);
    if (err==ESP_OK && (!fresh.utf8 || fresh.len!=meta->len || fresh.count!=meta->count ||
        (fresh.count && (!fresh.slice_blocks || !meta->slice_blocks ||
            memcmp(fresh.slice_blocks,meta->slice_blocks,fresh.count*sizeof(*meta->slice_blocks)))) ||
        history_fingerprint(fresh.utf8,fresh.len)!=(*history)->body_fingerprint ||
        (s_history_view.bytes && (s_history_view.end>fresh.len || memcmp(fresh.utf8+s_history_view.begin,
            s_history_view.bytes,s_history_view.end-s_history_view.begin))))) err=ESP_ERR_INVALID_CRC;
    if (err==ESP_OK) {
        html_text_t proof=*meta;
        proof.utf8=fresh.utf8; fresh.utf8=NULL;
        html_text_free(&fresh);
        if (!target && old_target<proof.len)
            while (old_target && ((uint8_t)proof.utf8[old_target]&0xc0u)==0x80u) --old_target;
        err=build_slice_candidate(doc,fragment,slice,target,&proof,old_target,local_target,rect,px,out,page,NULL);
        free(proof.utf8);
    } else html_text_free(&fresh);
    return err;
}

esp_err_t book_layout_build_slice_history(const re_doc_t *doc,uint16_t fragment,uint32_t slice,const re_xpointer_t *target,
    const html_text_t *shadow,size_t old_target,EpdRect rect,int px,html_text_t *out,size_t *page,
    struct book_slice_history **history) {
    if (slice==BOOK_LAYOUT_IDENTITY_SLICE ? shadow!=NULL : !shadow && old_target!=SIZE_MAX)
        return ESP_ERR_NOT_SUPPORTED;
    if (shadow && target && old_target!=SIZE_MAX && slice>RE_CHAPTER_RANGE_INDEX) return ESP_ERR_INVALID_ARG;
    return build_slice(doc,fragment,slice,target,shadow,old_target,SIZE_MAX,rect,px,out,page,history);
}
#if defined(READER_NATIVE_TEXT_HOST)
esp_err_t book_layout_build_slice(const re_doc_t *doc,uint16_t fragment,uint32_t slice,const re_xpointer_t *target,
    const html_text_t *shadow,size_t old_target,EpdRect rect,int px,html_text_t *out,size_t *page) {
    return book_layout_build_slice_history(doc,fragment,slice,target,shadow,old_target,rect,px,out,page,NULL);
}
#endif
esp_err_t book_layout_reflow_slice_history(const re_doc_t *doc,const html_text_t *shadow,size_t offset,
    EpdRect rect,int px,html_text_t *out,size_t *page,struct book_slice_history **history) {
    uint32_t slice;
    if (doc!=s_native_doc || offset>s_len || !book_layout_slice_info(&slice,NULL,NULL)) return ESP_ERR_INVALID_STATE;
    if (book_layout_slice_is_identity()) slice=BOOK_LAYOUT_IDENTITY_SLICE;
    return build_slice(doc,s_native_fragment,slice,NULL,shadow,SIZE_MAX,offset,rect,px,out,page,history);
}
const char *book_layout_slice_history_window(const void *ctx,size_t begin,size_t end) {
    (void)ctx;
    return s_history_view.bytes && begin>=s_history_view.begin && begin<end && end<=s_history_view.end?
        s_history_view.bytes+(begin-s_history_view.begin):NULL;
}
bool book_layout_slice_is_identity(void) {
    return s_slice_identity;
}
bool book_layout_slice_has_legacy_coordinates(void) {
    return s_slice_legacy.old_end!=0;
}
bool book_layout_slice_contains_legacy(uint32_t start,uint32_t end) {
    return start<end && start>=s_slice_legacy.old_start && end<=s_slice_legacy.old_end;
}
static __attribute__((noinline)) bool identity_boundary(uint32_t at) {
    return at==s_len || (at<s_len && ((uint8_t)s_text[at]&0xc0u)!=0x80u);
}
static __attribute__((noinline)) bool slice_coordinate(uint32_t at,uint32_t *out,bool from_old) {
    if (!out) return false;
    if (s_slice_identity) {
        if (!identity_boundary(at)) return false;
        *out=at;
        return true;
    }
    const uint32_t old_end=s_slice_legacy.old_end;
    if (!old_end) return false;
    if (at==(from_old?old_end:s_len)) {
        // 双端共享的字节属于后继片；仅尾片接受本章结束坐标。/ A shared endpoint belongs to the next slice, except at chapter EOF.
        if (from_old && re_chapter_slice(&s_native[0].chapter)+1<re_chapter_slice_count(&s_native[0].chapter)) return false;
        *out=from_old?(uint32_t)s_len:old_end;
        return true;
    }
    const native_asset_t *asset=slice_asset_offset(s_native_assets,s_native_asset_count,at,from_old);
    if (asset) {
        if (at!=(from_old?asset->legacy_at:asset->old)) return false;
        *out=from_old?asset->old:asset->legacy_at;
        return true;
    }
    const re_position_map_t *local=&s_native[0].map;
    return from_old?convert_slice_offset(&s_slice_legacy,local,at,out):convert_slice_offset(local,&s_slice_legacy,at,out);
}
bool book_layout_slice_legacy_offset(uint32_t local,uint32_t *old) {
    return slice_coordinate(local,old,false);
}
bool book_layout_slice_local_offset(uint32_t old,uint32_t *local) {
    return slice_coordinate(old,local,true);
}
static bool identity_range(const uint32_t *start,const uint32_t *end) {
    return start && end && *start<*end && identity_boundary(*start) && identity_boundary(*end);
}
bool book_layout_slice_legacy_range(uint32_t *start,uint32_t *end) {
    if (book_layout_slice_is_identity()) return identity_range(start,end);
    return convert_slice_range(&s_native[0].map,&s_slice_legacy,start,end);
}
bool book_layout_slice_local_range(uint32_t *start,uint32_t *end,bool clip) {
    if (!start || !end || !s_slice_legacy.count) return false;
    uint32_t a=*start,b=*end;
    if (clip) {
        if (a<s_slice_legacy.old_start) a=s_slice_legacy.old_start;
        if (b>s_slice_legacy.old_end) b=s_slice_legacy.old_end;
    }
    if (!(book_layout_slice_is_identity()?identity_range(&a,&b):convert_slice_range(&s_slice_legacy,&s_native[0].map,&a,&b))) return false;
    *start=a; *end=b;
    return true;
}
bool book_layout_slice_text_offset(uint32_t local,uint32_t *logical) {
    return re_dom_is_slice(re_chapter_dom(&s_native[0].chapter)) && re_position_to_dom(&s_native[0].map,local,logical);
}

bool book_layout_slice_info(uint32_t *index,uint32_t *count,uint32_t *text_base) {
    const re_dom_t *dom=re_chapter_dom(&s_native[0].chapter);
    if (!s_native_doc || !re_dom_is_slice(dom)) return false;
    if (index) *index=re_chapter_slice(&s_native[0].chapter);
    if (count) *count=re_chapter_slice_count(&s_native[0].chapter);
    if (text_base) *text_base=re_dom_text_start(dom);
    return true;
}

bool book_layout_slice_bytes(uint32_t *begin,uint32_t *end) {
    return s_native_doc && re_chapter_slice_bytes(&s_native[0].chapter,begin,end);
}

void book_layout_set_native_heading(uint8_t theme,uint8_t px) {
    s_native_heading=theme<=RE_HEADING_DIAMOND?theme:0;
    s_native_heading_px=px;
}

void book_layout_set_native_face(unsigned slot,uint32_t key) {
    if (slot && slot<TTF_FONT_SLOTS) s_native_faces[slot]=key;
}

bool book_layout_build_hybrid_doc(const struct re_doc *doc,const struct re_doc *alternate,uint16_t fragment,
                                  const html_text_t *content,EpdRect rect,int px) {
    return content && build_flow(content,rect,px,doc,alternate,fragment);
}
bool book_layout_build_doc(const struct re_doc *doc,uint16_t fragment,const html_text_t *content,EpdRect rect,int px) {
    return book_layout_build_hybrid_doc(doc,NULL,fragment,content,rect,px);
}

size_t book_layout_page_count(void) { return s_count; }

size_t book_layout_page_start_offset(size_t page) {
    if (page>=s_count) return s_len;
    if (!s_pages) {
        const native_part_t *part=native_part(page,false);
        return re_chapter_page_byte(&part->chapter,(uint32_t)(page-part->first));
    }
    return s_pages[page];
}

void book_layout_set_native_image_pixels(book_layout_image_pixels_fn fn) {
    s_native_pixels=fn;
}

void book_layout_set_native_image_source_dims(book_layout_image_source_dims_fn fn) {
    s_native_dims=fn;
}

const char *book_layout_native_image_path(size_t page,unsigned slot) {
    const layout_image_t *image=page_image_at(page,slot);
    if (!image || !native_page(page)) return NULL;
    int index=native_asset_index(image->page_and_node&IMAGE_NODE_MASK);
    return index>=0?s_native_assets[index].path:NULL;
}

bool book_layout_page_ready(size_t page) {
    if (page>=s_count) return false;
    return !s_bounded_view.page || page==s_bounded_page;
}

bool book_layout_can_prefetch_page(size_t page) {
    return book_layout_page_ready(page);
}

int book_layout_prefetch_step(size_t page) {
    if (book_layout_page_ready(page)) return 1;
    return -1;
}

bool book_layout_prepare_page(size_t page) {
    if (page>=s_count) return false;
    if (s_bounded_view.page && page!=s_bounded_page) {
        if (!prepare_bounded_page((uint32_t)page,s_bounded_compat_breaks)) return false;
        ++s_generation;
    }
    return true;
}

bool book_layout_uses_native(size_t page) {
    return s_bounded_view.page?page<s_count:native_page(page)!=NULL;
}

bool book_layout_native_images(size_t page) {
    return native_page(page) && book_layout_page_image_count(page)>0 && !book_is_epub_comic();
}

static uint16_t native_source_fragment(const native_part_t *part,uint16_t fragment) {
    return s_native_doc?part->physical:fragment;
}
static const native_part_t *bind_position(re_xpointer_t *p,const re_xpointer_t *saved,uint16_t fragment) {
    if (s_native_flow_text || !saved || saved->fragment!=fragment || (s_native_doc && fragment!=s_native_fragment)) return NULL;
    if (s_native_hybrid) {
        unsigned count=s_native_parts?s_native_parts:1u;
        for (unsigned i=0;i<count;++i) {
            const native_part_t *part=&s_native[i];
            if (!re_xpointer_unpack_hybrid(saved,fragment,part->physical,p)) continue;
            if (part->window.first) {
                const re_xp_target_t target=re_xpointer_resolve(re_chapter_dom(&part->chapter),part->physical,p);
                if (!target.node || !re_dom_window_contains(part->window,target.node)) return NULL;
            }
            return part;
        }
        return NULL;
    }
    if (saved->flags&RE_XP_HYBRID_KF8) return NULL;
    *p=*saved;
    // TXT 原文恒等；统一排版的题头会改变叶路径，优先用同段原 UTF-8 字节重绑。
    // TXT bytes are invariant. Heading nodes can change paths, so rebind within the same fragment by UTF-8 byte.
    if (s_native_txt && !saved->flags && saved->text_off_hint!=RE_XP_NO_HINT) {
        if (!re_xpointer_valid(saved) || saved->text_off_hint>s_len ||
            !re_xpointer_from_text(re_chapter_dom(&s_native[0].chapter),fragment,saved->text_off_hint,p) ||
            p->text_off_hint!=saved->text_off_hint) return NULL;
    }
    return &s_native[0];
}
static bool identify_position(re_xpointer_t *p) {
    return !s_native_hybrid || re_xpointer_pack_hybrid(p,s_native_fragment);
}

bool book_layout_native_position(size_t offset, uint16_t fragment, re_xpointer_t *out) {
    const native_part_t *part=native_part(offset,true);
    const re_dom_t *dom=re_chapter_dom(&part->chapter);
    if (s_native_flow_text || offset>s_len || offset>UINT32_MAX || !out || !dom) return false;
    if (s_native_doc && fragment!=s_native_fragment) return false;
    const uint16_t physical=native_source_fragment(part,fragment);
    size_t l=0,r=s_native_asset_count;
    while (l<r) {
        size_t m=l+(r-l)/2;
        if (s_native_assets[m].old<offset) l=m+1; else r=m;
    }
    if (l<s_native_asset_count && s_native_assets[l].old==offset) {
        if (!re_xpointer_make(dom,physical,s_native_assets[l].node,0,out) || out->flags!=RE_XP_ELEMENT) return false;
        return identify_position(out);
    }
    uint32_t logical=(uint32_t)offset;
    if (part->map.count && !re_position_to_dom(&part->map,logical,&logical)) return false;
    if (part->window.first && offset==part->map.old_end) {
        uint32_t inner=0;
        uint32_t node=re_dom_text_seek(dom,logical-1,&inner);
        if (!re_dom_window_contains(part->window,node) || !re_xpointer_make(dom,physical,node,inner+1,out)) return false;
    } else if (!re_xpointer_from_text(dom,physical,logical,out) || out->text_off_hint!=logical) return false;
    return identify_position(out);
}

bool book_layout_native_resolve(const re_xpointer_t *position,uint16_t fragment,size_t *offset) {
    uint32_t old;
    re_xpointer_t bound;
    const native_part_t *part=bind_position(&bound,position,fragment);
    if (!offset || !part || !restore_offset(re_chapter_dom(&part->chapter),&bound,native_source_fragment(part,fragment),
        &part->map,s_native_assets,s_native_asset_count,&old) || old>s_len) return false;
    *offset=old;
    return true;
}

bool book_layout_native_landing(const re_xpointer_t *position,uint16_t fragment,size_t *offset) {
    uint32_t old;
    re_xpointer_t bound;
    const native_part_t *part=bind_position(&bound,position,fragment);
    if (!offset || !part || !restore_landing(re_chapter_dom(&part->chapter),&bound,native_source_fragment(part,fragment),
        &part->map,s_native_assets,s_native_asset_count,(uint32_t)s_len,&old) ||
        (s_native_parts>1 && native_part(old,true)!=part)) return false;
    if (s_slice_legacy.old_end && bound.flags==RE_XP_ELEMENT) {
        const re_dom_t *dom=re_chapter_dom(&part->chapter);
        const native_asset_t *asset=slice_asset_offset(s_native_assets,s_native_asset_count,old,false);
        if (asset && (!s_images_visible || !hybrid_visible(dom,re_chapter_styles(&part->chapter),asset->node))) return false;
    }
    *offset=old;
    return true;
}
uint32_t book_layout_native_hit(size_t page,int x,int y,const re_dom_t **dom,const re_doc_t **doc,uint16_t *physical) {
    if (!s_native_doc || page>=s_count) return 0;
    const re_page_t *paint=native_page(page);
    uint32_t hit=re_page_hit(paint,x-s_rect.x,y-s_rect.y);
    if (hit) {
        if (dom) *dom=re_page_dom(paint);
        if (doc) *doc=s_native_doc;
        if (physical) *physical=native_part(page,false)->physical;
    }
    return hit;
}
bool book_layout_hybrid_remote_target(const re_doc_t *doc,uint16_t origin,const char *href,
    uint16_t *physical,uint16_t *legacy,uint32_t *source) {
    if (!doc || doc!=s_native_doc || !s_native_hybrid || !href || !physical || !legacy || !source || !s_native_remote_count)
        return false;
    size_t fragment;
    uint32_t offset;
    if (!re_doc_link_target(doc,href,&fragment,&offset)) return false;
    for (unsigned i=0;i<s_native_remote_count;++i) {
        const native_remote_link_t *link=&s_native_remote_links[i];
        if (link->origin==origin && link->physical==fragment && link->source==offset) {
            *physical=link->physical; *legacy=link->legacy; *source=link->source;
            return true;
        }
    }
    return false;
}
bool book_layout_hybrid_link_target(const re_doc_t *doc,uint16_t origin,const char *href,
    const re_dom_t **dom,uint16_t *physical,uint32_t *node) {
    if (!doc || doc!=s_native_doc || !s_native_hybrid || s_native_parts<2 || !href || !dom || !physical || !node) return false;
    for (unsigned i=0;i<s_native_parts;++i) if (s_native[i].physical==origin) {
        const native_part_t *part=NULL;
        uint32_t found=hybrid_target(doc,&s_native[i],s_native_parts,href,&part);
        if (!found || !part) return false;
        *dom=re_chapter_dom(&part->chapter); *physical=part->physical; *node=found;
        return true;
    }
    return false;
}
uint32_t book_layout_native_family(unsigned slot) {
    return slot<TTF_FONT_SLOTS?s_native_fonts.family[slot]:0;
}

bool book_layout_native_quote(uint16_t fragment,uint32_t hint,const char *quote,size_t length,re_xpointer_t *start,re_xpointer_t *end) {
    const native_part_t *part=native_part(hint,true);
    const re_dom_t *dom=re_chapter_dom(&part->chapter);
    if (s_native_flow_text || !dom || !quote || !length || !start || !end || start==end || hint>s_len) return false;
    uint32_t logical=hint;
    if (part->map.count && (fragment!=s_native_fragment || !re_position_to_dom(&part->map,hint,&logical))) return false;
    re_arena_t scratch;
    re_arena_init(&scratch,RE_ARENA_BLOCK_SMALL,96u*1024u,RE_ARENA_READER_RESERVE);
    re_xpointer_t a,b;
    bool found=re_position_find_quote(&scratch,dom,native_source_fragment(part,fragment),logical,16u*1024u,
        part->window.first?&part->map:NULL,quote,length,&a,&b)==ESP_OK &&
        a.text_off_hint<b.text_off_hint && b.text_off_hint!=RE_XP_NO_HINT;
    re_arena_reset(&scratch);
    found=found && identify_position(&a) && identify_position(&b);
    if (found) { *start=a; *end=b; }
    return found;
}

bool book_layout_native_anchor_range(uint16_t fragment,uint32_t from,uint32_t to,re_xpointer_t *start,re_xpointer_t *end) {
    const native_part_t *part=native_part(from,true);
    const re_dom_t *dom=re_chapter_dom(&part->chapter);
    if (s_native_flow_text || !dom || !start || !end || start==end || from>=to || to>s_len ||
        (s_native_doc && fragment!=s_native_fragment)) return false;
    if (native_part(to-1,true)!=part) return false;
    uint32_t a=from,b=to-1;
    if (part->map.count) {
        uint32_t first,last,tail;
        if (!re_position_to_dom(&part->map,from,&a) || !re_position_to_dom(&part->map,to-1,&b) ||
            !re_position_old_span(&part->map,a,a+1,&first,&tail) || first!=from ||
            !re_position_old_span(&part->map,b,b+1,&last,&tail) || tail!=to) return false;
    }
    uint32_t inner=0,node=re_dom_text_seek(dom,b,&inner);
    re_xpointer_t left,right;
    const uint16_t physical=native_source_fragment(part,fragment);
    if (!node || !re_xpointer_from_text(dom,physical,a,&left) || left.text_off_hint!=a ||
        !re_xpointer_make(dom,physical,node,inner+1,&right) || right.text_off_hint!=b+1 ||
        (left.flags && left.flags!=RE_XP_HINT_ONLY) || (right.flags && right.flags!=RE_XP_HINT_ONLY)) return false;
    if (!identify_position(&left) || !identify_position(&right)) return false;
    *start=left; *end=right;
    return true;
}

bool book_layout_native_range(uint16_t fragment,const re_xpointer_t *start,const re_xpointer_t *end,uint32_t *from,uint32_t *to) {
    if (!from || !to || from==to || !start || !end || start->fragment!=fragment || end->fragment!=fragment) return false;
    size_t old_begin;
    if (!book_layout_native_resolve(start,fragment,&old_begin) || old_begin>UINT32_MAX) return false;
    re_xpointer_t bound;
    const native_part_t *part=bind_position(&bound,end,fragment);
    if (!part || !re_xpointer_same_origin(start,end)) return false;
    const re_dom_t *dom=re_chapter_dom(&part->chapter);
    re_xp_target_t tail=re_xpointer_resolve(dom,native_source_fragment(part,fragment),&bound);
    uint32_t logical,old_end;
    if (!native_logical_text(dom,&bound,tail,&logical)) return false;
    if (part->map.count) {
        uint32_t last;
        if (!logical || !re_position_old_span(&part->map,logical-1,logical,&last,&old_end)) return false;
    } else old_end=logical;
    if (old_begin>=old_end || old_end>s_len) return false;
    *from=(uint32_t)old_begin; *to=old_end;
    return true;
}

size_t book_layout_page_for_offset(size_t off) {
    size_t lo = 0, hi = s_count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (book_layout_page_start_offset(mid) <= off) lo = mid;
        else hi = mid;
    }
    return lo;
}

void book_layout_set_weak_antialias(bool weak) { s_weak_antialias = weak; }

void book_layout_draw_page(uint8_t *fb, size_t page, EpdRect rect, int px) {
    if (!fb || !book_layout_page_ready(page) || px != s_px || rect.width != s_rect.width ||
        rect.height != s_rect.height || rect.x < 0 || rect.y < 0 ||
        rect.x > INT_MAX - rect.width || rect.y > INT_MAX - rect.height) return;
    glyph_map_t *map = &s_glyph_maps[s_idle_draw ? 1 : 0];
    if (!s_idle_draw || !s_idle_draw->started) {
        map->count = 0; map->page = page; map->generation = s_generation; map->overflow = false;
    }
    map->complete = false;
    s_glyph_out = map;
    const uint32_t failures_before = ttf_font_draw_failures();
    const bool prior_weak = ttf_swap_weak_antialias(s_weak_antialias);
    (void)draw_native_text(fb,page,rect,s_idle_draw);
    ttf_swap_weak_antialias(prior_weak);
    // 预绘片段若发生缺字，标记游标失败并由调用方作废整帧，避免把残缺预绘直接翻上屏。
    // Mark a prefetch slice failed if any glyph failed to draw so callers discard the incomplete frame.
    if (s_idle_draw && ttf_font_draw_failures() != failures_before) s_idle_draw->failed = true;
    s_glyph_out = NULL;
    map->complete = !s_idle_draw || (s_idle_draw->complete && !s_idle_draw->failed);
}

int book_layout_draw_slice(uint8_t *fb,size_t page,EpdRect rect,int px,book_layout_draw_cursor_t *cursor) {
    if(!cursor||!fb||s_idle_draw||!book_layout_page_ready(page)||px!=s_px||rect.width!=s_rect.width||rect.height!=s_rect.height)return -1;
    if(!cursor->generation){cursor->generation=s_generation;cursor->page=page;}
    if(cursor->generation!=s_generation||cursor->page!=page||cursor->failed)return -1;
    if(cursor->complete)return 1;
    cursor->complete=true;
    s_idle_draw=cursor;
    book_layout_draw_page(fb,page,rect,px);
    s_idle_draw=NULL;
    ttf_draw_set_runs(NULL,0);ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    return cursor->failed?-1:cursor->complete?1:0;
}

void book_layout_visit_allocations(void (*visit)(void *context, const void *allocation), void *context) {
    if (!visit) return;
    // 阅读 Arena 和储备已登记在账本；这里只枚举未登记的直接堆分配。
    // Arena blocks and the replay bank are already in the ledger; visit only untracked heap allocations.
    visit(context, s_images);
    visit(context, s_glyph_maps[0].glyphs);
    visit(context, s_glyph_maps[1].glyphs);
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
void book_layout_memory_stats(reader_memory_stats_t *stats) {
    stats->layout=reader_memory_owned(s_images) +
        reader_memory_owned(s_glyph_maps[0].glyphs) + reader_memory_owned(s_glyph_maps[1].glyphs);
    for (unsigned i=0;i<(s_native_parts?s_native_parts:1u);++i)
        stats->layout += s_native[i].chapter.storage.committed;
    stats->layout += s_bounded_view.storage.committed+s_neighbor.chapter.storage.committed;
}
#endif
