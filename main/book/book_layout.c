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
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "ttf_font.h"

#define PAGE_MAX 4096u
#define PSRAM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

static const char* s_text;
static size_t s_len;
static size_t* s_pages;
static size_t s_count;
static size_t s_capacity;
static book_layout_draw_cursor_t *s_idle_draw;
static char* s_line;
static size_t s_line_capacity, s_line_source_bytes;
static EpdRect s_rect;
static int s_px;
static unsigned s_line_percent = 150, s_paragraph_percent = 50;
static int s_tracking_px;
static unsigned s_first_line_indent_em = 2;
static int s_first_line_indent_adjust_px;
static unsigned s_reading_line;
static int s_reading_line_offset;
static bool s_reading_line_follow_text;
static bool s_reading_line_monochrome;
static bool s_weak_antialias;
static bool s_images_visible = true;
static bool s_book_styles = true;
// 竖排：同一套折行与禁则逻辑，只是推进方向朝下、堆叠方向朝左。
// Vertical setting: the same wrapping and kinsoku logic, with the advance running down and the
// stack running leftward.
static bool s_vertical;
// 竖排题头页从右起预留的列宽，调用方按同一宽度绘制题头。
// Columns reserved from the right of the vertical heading page for a vertical chapter heading; the
// caller draws the heading into the same width.
static unsigned s_chapter_lead_width;
static size_t s_lead_start, s_lead_skip;
static size_t s_lead_page = SIZE_MAX;
static int s_lead_y;
static unsigned s_lead_height;

static const blk_t* s_blocks;
static size_t s_block_count;
// 布局代次：重排或释放后自增，页内位图缓存靠它失效。/ Bumped on rebuild or free so page bitmap caches expire.
static uint32_t s_generation;

// 页内插图：图片序号、页内 y、显示宽高。平坦池按页顺序存放，每页用起点表切片，
// 这样大多数没有插图的页只花两个下标。
// Images placed on a page: index, y within the page, and display width/height. The pool is flat
// and ordered by page, sliced by a per-page start table, so a page without images costs two
// indices and nothing else.
typedef struct {
    int16_t image;
    int16_t y;
    int16_t width;
    int16_t height;
} layout_image_t;

static layout_image_t* s_images;
static size_t s_image_count;
static size_t s_image_capacity;
static uint32_t* s_page_img_start;

static book_layout_image_dims_fn s_dims_fn;
static void* s_dims_ctx;

// 插图可用区域。通栏开启时宽度换成整屏，竖直方向仍是正文那一条，分页数学不动。
// Region illustrations may occupy. With full bleed on, its width becomes the panel's and its
// vertical band stays the body's, leaving the pagination math alone.
static EpdRect s_image_rect;
// 通栏宽度（整屏像素）。面板常量，重排不必跟着改；0 关闭。
// Full-bleed width in panel pixels. A panel constant, so re-layouts need not update it; 0 disables.
static int s_image_bleed_width;
// 正文右缘之外的实际留白：悬挂标点只能越出这么多，不能拿左边距代替。
// -1 表示调用方尚未发布右留白，沿用旧行为（以正文左边距为准），仅供未设置该值的宿主测试。
// Actual slack beyond the body's right edge: hanging marks may cross only this far, never the
// left inset standing in for it. -1 means the caller has not published it yet; the legacy
// left-inset behavior applies, which only host tests that never set it still rely on.
static int s_right_slack = -1;
static int right_slack(void) { return s_right_slack >= 0 ? s_right_slack : s_rect.x; }

// 块表是有序字节区间，二分查找当前行样式。/ Blocks are ordered byte ranges; binary-search the line style.
static const blk_t* block_at(size_t off) {
    if (!s_block_count) return NULL;
    size_t lo = 0, hi = s_block_count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s_blocks[mid].offset <= off) lo = mid;
        else hi = mid;
    }
    return &s_blocks[lo];
}

// 字体 run 表由调用方借用（和块表同一份 html_text），绘制时按段换字体。
// The run table is borrowed from the caller's html_text, next to the block table, so drawing
// can switch faces span by span.
static const html_run_t* s_runs;
static size_t s_run_count;

// 一行最多切几段字体。屏上一行十几个字，段数只由内联标签决定。
// How many face spans one line may carry: a line holds a dozen glyphs and spans only come
// from inline tags.
#define LINE_RUN_MAX 64u
static ttf_run_t s_line_runs[LINE_RUN_MAX];
static size_t s_line_run_count;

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
// 横排记录的字形垂直区间对齐到 1em 字身框，避免 hhea 留白让相邻行选区重叠或顶行落成负坐标。
// Horizontal glyph recording uses the 1em line box so tall hhea padding cannot overlap adjacent rows or go negative.
static int s_glyph_line_y, s_glyph_line_h;

const book_layout_glyph_t *book_layout_glyphs(size_t page, size_t *count) {
    const glyph_map_t *map = &s_glyph_maps[0];
    if (count) *count = 0;
    if (!map->glyphs || !map->complete || map->overflow || map->page != page ||
        map->generation != s_generation) return NULL;
    if (count) *count = map->count;
    return map->glyphs;
}

static void record_link_glyph(const ttf_glyph_position_t *p);

static void record_glyph(void *context, const ttf_glyph_position_t *p) {
    (void)context;
    ttf_glyph_position_t cell = *p;
    if (s_glyph_line_h > 0) {
        cell.y = s_glyph_line_y;
        cell.height = s_glyph_line_h;
    }
    record_link_glyph(&cell);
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
static const ttf_glyph_observer_t s_glyph_observer = {record_glyph, NULL};

typedef struct { int start, end; bool vertical; } reading_guide_span_t;
static void record_reading_guide_glyph(void *context, const ttf_glyph_position_t *p) {
    record_glyph(NULL, p);
    if (p->codepoint <= 0x20 || p->codepoint == 0xa0 || p->codepoint == 0x3000) return;
    reading_guide_span_t *span = context;
    int start = span->vertical ? p->y : p->x;
    int length = span->vertical ? p->height : p->width;
    if (length <= 0 || start > INT_MAX - length) return;
    if (start < span->start) span->start = start;
    if (start + length > span->end) span->end = start + length;
}

static void draw_reading_guide(uint8_t *fb, EpdRect area, reading_guide_span_t span) {
    int origin = span.vertical ? area.y : area.x;
    int limit = origin + (span.vertical ? area.height : area.width);
    int start = origin, end = limit;
    if (s_reading_line_follow_text) {
        if (span.start > start) start = span.start;
        if (span.end < end) end = span.end;
    }
    if (start >= end) return;
    int dash = s_reading_line == 1 ? 15 : s_reading_line == 2 ? 2 : end - start;
    int period = s_reading_line == 1 ? 24 : s_reading_line == 2 ? 13 : end - start;
    // 夜间反色前与正文同为纯黑，避免灰线在差分翻页中先于文字显形。
    // Match black body ink before night inversion so gray guides cannot appear ahead of text during differential turns.
    const uint8_t gray = s_reading_line_monochrome ? 0x00 : 0x30;
    // 裁短范围仍沿用正文原点的虚实相位。/ Clipped guides retain the body's dash phase.
    int pos = s_reading_line == 3 ? start : origin + (start - origin) / period * period;
    for (; pos < end; pos += period) {
        int first = pos < start ? start : pos;
        int last = pos + dash < end ? pos + dash : end;
        if (first >= last) continue;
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
#define LINK_HIT_MAX 64u
typedef struct {
    int16_t link;
    int16_t x, y, width, height;
} link_hit_t;
static const html_link_t* s_links;
static size_t s_link_count;
// 两张表：一张给屏上这一页，一张给预绘的下一页。翻页常常直接用预绘缓冲，
// 那张页没有经过同步绘制，命中表必须在那次预绘里就记好。
// Two tables: one for the page on screen and one for the prefetched page. A turn often
// presents the prefetch buffer without a synchronous draw, so that page's hits must already
// have been recorded during the prefetch.
static link_hit_t s_link_hits[LINK_HIT_MAX], s_link_hits_next[LINK_HIT_MAX];
static size_t s_link_hit_count, s_link_hit_count_next;
static size_t s_link_hit_page, s_link_hit_page_next;
static uint32_t s_link_hit_generation, s_link_hit_generation_next;
// 当前绘制写入哪张表；同步绘制写本页，预绘写下一页。
// Which table the current draw fills: the screen page for a synchronous draw, the next page
// for a prefetch.
static link_hit_t* s_link_hits_out = s_link_hits;
static size_t* s_link_hits_out_count = &s_link_hit_count;

void book_layout_set_links(const html_link_t* links, size_t count) {
    s_links = (links != NULL && count > 0) ? links : NULL;
    s_link_count = s_links != NULL ? count : 0;
    s_link_hit_count = s_link_hit_count_next = 0;
    s_link_hit_generation = s_link_hit_generation_next = 0;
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
    // 预绘页直接上屏时把它那张命中表接管过来，下一次预绘才能安全清空另一张。
    // When a prefetched page goes straight to the screen, take over its hit table so the next
    // prefetch can clear the other one safely.
    if (page != s_link_hit_page_next || s_link_hit_generation_next != s_generation) return;
    memcpy(s_link_hits, s_link_hits_next, s_link_hit_count_next * sizeof(link_hit_t));
    s_link_hit_count = s_link_hit_count_next;
    s_link_hit_page = page;
    s_link_hit_generation = s_generation;
}

int book_layout_link_at(size_t page, int x, int y) {
    // 两张表都可能属于这一页（预绘续画后屏幕页没有同步重绘），先查屏上那张再查预绘那张。
    // Both tables can belong to this page after a prefetch resume, so try the screen table and
    // then the prefetch table.
    for (int pass = 0; pass < 2; ++pass) {
        const link_hit_t* table = pass ? s_link_hits_next : s_link_hits;
        size_t count = pass ? s_link_hit_count_next : s_link_hit_count;
        size_t hit_page = pass ? s_link_hit_page_next : s_link_hit_page;
        uint32_t generation = pass ? s_link_hit_generation_next : s_link_hit_generation;
        if (page != hit_page || generation != s_generation) continue;
        for (size_t i = 0; i < count; ++i) {
            const link_hit_t* hit = &table[i];
            if (x < hit->x || x >= hit->x + hit->width ||
                y < hit->y || y >= hit->y + hit->height)
                continue;
            return hit->link;
        }
    }
    return -1;
}

// 该字节属于哪个字体槽。没有 run 表就一律系统字体，排版与从前完全一致。
// Which face owns this byte. Without a run table everything is the system face and the
// layout behaves exactly as before.
static uint8_t slot_at(size_t off) {
    if (!s_book_styles || s_runs == NULL) return TTF_FONT_SLOT_SYSTEM;
    const blk_t* block = block_at(off);
    if (block == NULL || block->run_count == 0 || off < block->offset) return TTF_FONT_SLOT_SYSTEM;
    size_t rel = off - block->offset;
    size_t last = block->run_first + block->run_count;
    if (last > s_run_count) last = s_run_count;
    uint8_t slot = TTF_FONT_SLOT_SYSTEM;
    for (size_t i = block->run_first; i < last; ++i) {
        if (s_runs[i].offset > rel) break;
        slot = s_runs[i].slot;
    }
    return slot;
}

// 装载失败或没装载的槽一律退回系统字体：拿一张空字体去量宽会得到零。
// A slot that failed to load, or never loaded, falls back to the system face; measuring an
// empty face would return zero.
static uint8_t slot_ready_or_system(uint8_t slot) {
    if (slot != TTF_FONT_SLOT_SYSTEM && !ttf_font_slot_ready(slot)) return TTF_FONT_SLOT_SYSTEM;
    return slot;
}

static void slot_select_for(size_t off) {
    uint8_t slot = slot_ready_or_system(slot_at(off));
    if (slot != (uint8_t)ttf_font_selected()) ttf_font_select(slot);
}

static void line_run_push(size_t offset, uint8_t slot) {
    if (offset > UINT32_MAX) return;
    if (s_line_run_count) {
        ttf_run_t* prev = &s_line_runs[s_line_run_count - 1];
        if (prev->slot == slot) return;
        if (prev->offset == (uint32_t)offset) {
            prev->slot = slot;
            return;
        }
    }
    if (s_line_run_count >= LINE_RUN_MAX) return;
    s_line_runs[s_line_run_count].offset = (uint32_t)offset;
    s_line_runs[s_line_run_count].slot = slot;
    ++s_line_run_count;
}

// 把块内 run 平移到 s_line 的坐标系：s_line 从 visible_off 起，只覆盖这一行。
// Shift the block's runs into s_line coordinates; s_line starts at visible_off and covers
// this line only.
static void line_runs_build(const blk_t* block, size_t visible_off, size_t line_end) {
    s_line_run_count = 0;
    if (!s_book_styles || s_runs == NULL || block == NULL || block->run_count == 0) return;
    size_t block_end = block->offset + block->len;
    if (visible_off < block->offset || line_end > block_end || line_end <= visible_off) return;
    size_t base = visible_off - block->offset, stop = line_end - block->offset;
    size_t last = block->run_first + block->run_count;
    if (last > s_run_count) last = s_run_count;
    for (size_t i = block->run_first; i < last; ++i) {
        size_t from = s_runs[i].offset, to = from + s_runs[i].len;
        if (to <= base) continue;
        if (from >= stop) break;
        line_run_push(from > base ? from - base : 0, slot_ready_or_system(s_runs[i].slot));
    }
}

// 拒绝截断、过长编码、代理项和嵌入零字节。/ Reject truncation, overlong encodings, surrogates and embedded NUL.
static size_t codepoint_size(const char* text, size_t remaining) {    if (!remaining) return 0;
    const unsigned char* p = (const unsigned char*)text;
    if (p[0] > 0 && p[0] < 0x80) return 1;
    size_t n = p[0] >= 0xc2 && p[0] <= 0xdf ? 2 :
               p[0] >= 0xe0 && p[0] <= 0xef ? 3 :
               p[0] >= 0xf0 && p[0] <= 0xf4 ? 4 : 0;
    if (!n || n > remaining) return 0;
    for (size_t i = 1; i < n; i++) if ((p[i] & 0xc0) != 0x80) return 0;
    if ((p[0] == 0xe0 && p[1] < 0xa0) || (p[0] == 0xed && p[1] >= 0xa0) ||
        (p[0] == 0xf0 && p[1] < 0x90) || (p[0] == 0xf4 && p[1] >= 0x90)) return 0;
    return n;
}

static uint32_t codepoint_value(const char* text, size_t n) {
    const unsigned char* p = (const unsigned char*)text;
    if (n == 1) return p[0];
    uint32_t cp = p[0] & (0x7f >> n);
    for (size_t i = 1; i < n; ++i) cp = (cp << 6) | (p[i] & 63);
    return cp;
}

// 每行/列只定位一次首个相交链接；按实际落笔合并同一标记的字格，不占用整列或相邻正文。
// Find the first intersecting link once per line/column, then merge its actual glyph cells, not surrounding prose.
static size_t s_glyph_link, s_line_hit_first;
static void begin_glyph_line(size_t start, size_t end) {
    s_glyph_base = start;
    s_line_hit_first = *s_link_hits_out_count;
    size_t lo = 0, hi = s_link_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s_links[mid].offset + s_links[mid].len <= start) lo = mid + 1;
        else hi = mid;
    }
    s_glyph_link = lo < s_link_count && s_links[lo].offset < end ? lo : s_link_count;
}

static void record_link_glyph(const ttf_glyph_position_t *p) {
    if (s_glyph_link >= s_link_count || p->start >= s_line_source_bytes) return;
    size_t at = s_glyph_base + p->start;
    while (at >= s_links[s_glyph_link].offset + s_links[s_glyph_link].len)
        if (++s_glyph_link == s_link_count) return;
    if (at < s_links[s_glyph_link].offset || p->width <= 0 || p->height <= 0 ||
        p->x < 0 || p->y < 0 || p->x > INT16_MAX - p->width || p->y > INT16_MAX - p->height) return;
    size_t n = *s_link_hits_out_count;
    if (n > s_line_hit_first && s_link_hits_out[n - 1].link == (int)s_glyph_link) {
        link_hit_t *hit = &s_link_hits_out[n - 1];
        int right = hit->x + hit->width, bottom = hit->y + hit->height;
        if (p->x < hit->x) hit->x = (int16_t)p->x;
        if (p->y < hit->y) hit->y = (int16_t)p->y;
        if (right < p->x + p->width) right = p->x + p->width;
        if (bottom < p->y + p->height) bottom = p->y + p->height;
        hit->width = (int16_t)(right - hit->x); hit->height = (int16_t)(bottom - hit->y);
    } else if (n < LINK_HIT_MAX) {
        s_link_hits_out[(*s_link_hits_out_count)++] = (link_hit_t){(int16_t)s_glyph_link,
            (int16_t)p->x, (int16_t)p->y, (int16_t)p->width, (int16_t)p->height};
    }
}

// 插图容器常带全角空白、零宽字符和换行实体；它们不是可阅读的独立段落。
// Image wrappers often contain fullwidth spaces, zero-width characters and line-break entities, not readable paragraphs.
static bool image_spacing_block(const blk_t* block) {
    if (!block || block->image >= 0) return false;
    size_t end = block->offset + block->len;
    for (size_t at = block->offset; at < end;) {
        size_t n = codepoint_size(s_text + at, end - at);
        if (!n) return false;
        uint32_t cp = codepoint_value(s_text + at, n);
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
        const blk_t *block = block_at(off);
        if (block && block->image >= 0) break;
        if (off && s_text[off - 1] != '\n' && s_text[off - 1] != '\r' &&
            (!block || off != block->offset)) break;
        size_t limit = block ? block->offset + block->len : s_len;
        size_t visible = visible_start(off, limit);
        if (visible < limit && s_text[visible] != '\r' && s_text[visible] != '\n') break;
        off = visible;
        if (off < s_len && s_text[off] == '\r') ++off;
        if (off < s_len && s_text[off] == '\n') ++off;
    }
    return off;
}

static bool image_block_visible(const blk_t* block) {
    return s_images_visible && (s_book_styles || !block->css_background);
}

// 保留原文字节位置；原书模式只跳过插图相邻留白，统一模式还跳过文本空行。
// Preserve source offsets; original style skips image spacers, uniform style also skips blank text lines.
static size_t skip_image_spacing(size_t off) {
    while (off < s_len) {
        size_t visible = s_book_styles ? off : skip_blank_lines(off);
        if (visible != off) { off = visible; continue; }
        if (!s_block_count) break;
        const blk_t* block = block_at(off);
        if (block->offset != off) break;
        size_t end = block->offset + block->len;
        if (block->image >= 0) {
            // 关闭书内样式时忽略由 CSS body background-image 注入的装饰底图。
            // Ignore decorative backdrops synthesized from CSS body background-image when book styles are off.
            if (image_block_visible(block)) break;
        } else {
            if (!image_spacing_block(block)) break;
            size_t first = (size_t)(block - s_blocks), last = first + 1;
            while (last < s_block_count && image_spacing_block(&s_blocks[last])) ++last;
            bool adjacent = (first > 0 && s_blocks[first - 1].image >= 0) ||
                            (last < s_block_count && s_blocks[last].image >= 0);
            if (!adjacent) break;
            end = s_blocks[last - 1].offset + s_blocks[last - 1].len;
        }
        off = end;
        if (off < s_len && s_text[off] == '\n') ++off;
    }
    return off;
}

// 中文排版禁则：右标点不得出现在行首，左标点不得停在行尾。
// CJK kinsoku: closing punctuation may not start a line; opening punctuation may not end one.
static bool prohibited_line_start(uint32_t cp) {
    switch (cp) {
        case 0x0021: case 0x0025: case 0x0029: case 0x002c: case 0x002e: case 0x003a:
        case 0x003b: case 0x003f: case 0x005d: case 0x007d:
        case 0x2019: case 0x201d: case 0x2026: case 0x3001: case 0x3002: case 0x3009:
        case 0x300b: case 0x300d: case 0x300f: case 0x3011: case 0x3015: case 0x3017:
        case 0x3019: case 0x301b: case 0xff01: case 0xff05: case 0xff09: case 0xff0c:
        case 0xff0e: case 0xff1a: case 0xff1b: case 0xff1f: case 0xff3d: case 0xff5d:
            return true;
        default: return false;
    }
}

static bool prohibited_line_end(uint32_t cp) {
    switch (cp) {
        case 0x0028: case 0x005b: case 0x007b: case 0x2018: case 0x201c: case 0x3008:
        case 0x300a: case 0x300c: case 0x300e: case 0x3010: case 0x3014: case 0x3016:
        case 0x3018: case 0x301a: case 0xff08: case 0xff3b: case 0xff5b:
            return true;
        default: return false;
    }
}

static bool wrap_space(uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200a && cp != 0x2007) ||
           cp == 0x205f || cp == 0x3000;
}

static uint32_t peek_codepoint(size_t off, size_t limit) {
    if (off >= limit) return 0;
    size_t n = codepoint_size(s_text + off, limit - off);
    return n ? codepoint_value(s_text + off, n) : 0;
}

static bool latin_word_char(uint32_t cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9') ||
           (cp >= 0xc0 && cp <= 0x24f && cp != 0xd7 && cp != 0xf7) ||
           (cp >= 0x300 && cp <= 0x36f) || (cp >= 0x1e00 && cp <= 0x1eff);
}

typedef enum { WRAP_FREE, WRAP_WORD, WRAP_OPEN, WRAP_CLOSE, WRAP_GLUE } wrap_class_t;

static wrap_class_t wrap_class(uint32_t cp, wrap_class_t previous, size_t after, size_t limit) {
    if (latin_word_char(cp)) return WRAP_WORD;
    if (cp == 0xa0 || cp == 0x2007 || cp == 0x2011 || cp == 0x202f || cp == 0x2060 || cp == 0xfeff)
        return WRAP_GLUE;
    if (cp == '\'' || cp == '"' || cp == 0x2019 || cp == '-' || cp == 0x2010) {
        uint32_t next = peek_codepoint(after, limit);
        // 词内撇号与连字符不成断点；直引号仅在有开引号上下文时当作左标点。
        // Keep internal apostrophes and hyphens; treat straight quotes as openers only in opening context.
        if (cp != '"' && previous == WRAP_WORD && latin_word_char(next)) return WRAP_WORD;
        if (cp == '\'' || cp == '"') {
            bool followed_by_text = next && next != '\r' && next != '\n' &&
                                    !wrap_space(next) && !prohibited_line_start(next);
            return (previous == WRAP_FREE || previous == WRAP_OPEN) && followed_by_text
                ? WRAP_OPEN : WRAP_CLOSE;
        }
    }
    if (prohibited_line_start(cp)) return WRAP_CLOSE;
    if (prohibited_line_end(cp)) return WRAP_OPEN;
    return WRAP_FREE;
}

uint32_t book_layout_generation(void) { return s_generation; }

void book_layout_free(void) {
    ++s_generation;
    for (unsigned i = 0; i < 2; ++i) { free(s_glyph_maps[i].glyphs); s_glyph_maps[i] = (glyph_map_t){0}; }
    s_glyph_out = NULL;
    free(s_pages);
    free(s_line);
    free(s_images);
    free(s_page_img_start);
    s_pages = NULL;
    s_line = NULL; s_line_capacity = 0;
    s_images = NULL;
    s_page_img_start = NULL;
    s_image_count = s_image_capacity = 0;
    s_text = NULL;
    s_count = s_capacity = s_len = 0;
    s_lead_page = SIZE_MAX;
    s_lead_y = 0;
    s_px = 0;
    s_blocks = NULL;
    s_block_count = 0;
    // 内链表和 run 表一样是借用的：重排不重建它，释放权归调用方。
    // The link table is borrowed like the run table: a re-layout keeps it and the caller owns
    // its lifetime.
    s_link_hit_count = s_link_hit_count_next = 0;
    s_link_hit_generation = s_link_hit_generation_next = 0;
    s_image_rect = (EpdRect){0, 0, 0, 0};
}

void book_layout_set_spacing(unsigned line_percent, unsigned paragraph_percent) {
    s_line_percent = line_percent >= 110 && line_percent <= 200 ? line_percent : 150;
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
void book_layout_set_reading_line_follow_text(bool enabled) { s_reading_line_follow_text = enabled; }
void book_layout_set_reading_line_monochrome(bool enabled) { s_reading_line_monochrome = enabled; }
void book_layout_set_reading_line_offset(int offset_px) {
    s_reading_line_offset = offset_px < -8 ? -8 : offset_px > 8 ? 8 : offset_px;
}
void book_layout_set_images_visible(bool visible) { s_images_visible = visible; }
bool book_layout_images_visible(void) { return s_images_visible; }
void book_layout_set_book_styles(bool enabled) { s_book_styles = enabled; }
bool book_layout_book_styles(void) { return s_book_styles; }
void book_layout_set_vertical(bool vertical) { s_vertical = vertical; }
bool book_layout_vertical(void) { return s_vertical; }
void book_layout_set_chapter_lead_width(unsigned width_px) { s_chapter_lead_width = width_px; }
void book_layout_set_chapter_lead_after(size_t start, size_t end, unsigned height_px) {
    s_lead_start = start;
    s_lead_skip = end;
    s_lead_height = height_px;
}
void book_layout_set_chapter_lead(size_t skip_bytes, unsigned height_px) {
    book_layout_set_chapter_lead_after(0, skip_bytes, height_px);
}

void book_layout_set_image_dims(book_layout_image_dims_fn fn, void* ctx) {
    s_dims_fn = fn;
    s_dims_ctx = ctx;
}

void book_layout_set_image_bleed_width(int screen_width) {
    s_image_bleed_width = screen_width > 0 ? screen_width : 0;
}

void book_layout_set_right_slack(int px) {
    s_right_slack = px >= 0 ? px : 0;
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
static bool image_display_size(int image, int* out_w, int* out_h) {
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!s_dims_fn) return false;
    int w = 0, h = 0;
    if (!s_dims_fn(s_dims_ctx, image, &w, &h) || w <= 0 || h <= 0) return false;
    int64_t cw = s_image_rect.width, ch = s_image_rect.height;
    if (cw <= 0 || ch <= 0) return false;
    if (w > cw) { h = (int)((int64_t)h * cw / w); w = (int)cw; }
    if (h > ch) { w = (int)((int64_t)w * ch / h); h = (int)ch; }
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return true;
}

static bool record_page_image(int image, int y, int w, int h) {
    if (s_image_count == s_image_capacity) {
        size_t cap = s_image_capacity ? s_image_capacity * 2 : 16;
        if (cap > PAGE_MAX * 4) return false;
        layout_image_t* grown = heap_caps_realloc(s_images, cap * sizeof(*grown), PSRAM_CAPS);
        if (!grown) return false;
        s_images = grown;
        s_image_capacity = cap;
    }
    layout_image_t* rec = &s_images[s_image_count++];
    rec->image = (int16_t)image;
    rec->y = (int16_t)y;
    rec->width = (int16_t)w;
    rec->height = (int16_t)h;
    if (s_page_img_start && s_count) s_page_img_start[s_count] = (uint32_t)s_image_count;
    return true;
}

int book_layout_page_image_count(size_t page) {
    if (page >= s_count || !s_page_img_start) return 0;
    return (int)(s_page_img_start[page + 1] - s_page_img_start[page]);
}

bool book_layout_page_image_at(size_t page, int i, int* image, int* y, int* width, int* height) {
    if (page >= s_count || !s_page_img_start || i < 0) return false;
    uint32_t a = s_page_img_start[page];
    if ((uint32_t)i >= s_page_img_start[page + 1] - a) return false;
    const layout_image_t* rec = &s_images[a + (uint32_t)i];
    if (image) *image = rec->image;
    if (y) *y = rec->y;
    if (width) *width = rec->width;
    if (height) *height = rec->height;
    return true;
}

static const blk_t* whole_page_image_block(size_t page) {
    if (page >= s_count || !s_block_count) return NULL;
    const blk_t* block = block_at(s_pages[page]);
    if (!block || block->offset != s_pages[page] || block->image < 0 ||
        book_layout_page_has_chapter_lead(page)) return NULL;
    // 图片流进正文之后，插图常常正好落在页首，只判断"页首是图片块"会把普通文字页也算成整页插图。
    // 这里要求这一页的范围【只覆盖这一个图片块】，才是真正需要强刷的整页灰阶图。
    // Once images flow into the page an inline image often sits at the top, so testing only the
    // page start also matched ordinary text pages. Require the page to span exactly this image
    // block: that is a whole-page gray bitmap, the case the forced refresh exists for.
    size_t after = block->offset + block->len;
    if (after < s_len && s_text[after] == '\n') ++after;
    size_t page_end = page + 1 < s_count ? s_pages[page + 1] : s_len;
    if (after == page_end) return block;
    // 延后题头前的独立首图可带模板空白；其他页面保留既有整页图判定。
    // The opener before a deferred title may include template spacers; keep other pages unchanged.
    return page + 1 == s_lead_page && after < page_end && skip_image_spacing(after) >= page_end
        ? block : NULL;
}

int book_layout_page_image(size_t page) {
    const blk_t* block = whole_page_image_block(page);
    return block && image_block_visible(block) ? block->image : -1;
}

bool book_layout_page_is_hidden_image(size_t page) {
    if (page >= s_count || !s_block_count) return false;
    if (book_layout_page_has_chapter_lead(page)) return false;
    size_t begin = book_layout_page_text_start_offset(page);
    size_t end = book_layout_page_start_offset(page + 1);
    // 导航允许被布局跳过的空白，但不跳过纯正文空页、有题头的页或含可见插图的页。
    // Navigation tolerates spacers skipped by layout, but never skips a text-only blank page, a title page or a visible illustration.
    if (begin >= end || skip_image_spacing(begin) < end) return false;
    const blk_t* first = block_at(begin);
    if (!first) return false;
    for (const blk_t* block = first; block < s_blocks + s_block_count && block->offset < end; ++block)
        if (block->image >= 0 && !image_block_visible(block)) return true;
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

static bool append_page(size_t off) {
    if (s_count == PAGE_MAX) return false;
    if (s_count == s_capacity) {
        size_t cap = s_capacity ? s_capacity * 2 : 16;
        size_t* pages = heap_caps_realloc(s_pages, cap * sizeof(*pages), PSRAM_CAPS);
        if (!pages) return false;
        s_pages = pages;
        // 起点表要多一项：第 page 页的插图区间是 [start[page], start[page+1])。
        // The start table needs one extra slot: page `page` owns [start[page], start[page+1]).
        uint32_t* starts = heap_caps_realloc(s_page_img_start, (cap + 1) * sizeof(*starts), PSRAM_CAPS);
        if (!starts) return false;
        s_page_img_start = starts;
        s_capacity = cap;
    }
    // 仅题头的首页用其原文前缀作锚点；插图或正文续页保留自己的真实字节起点。
    // Anchor a title-only opener in its folded source prefix, not at the next image or body page.
    if (s_count && s_lead_page == s_count - 1 && s_pages[s_lead_page] == off &&
        off > s_lead_start && s_page_img_start[s_lead_page] == s_image_count)
        s_pages[s_lead_page] = s_lead_start;
    s_pages[s_count] = off;
    s_page_img_start[s_count] = (uint32_t)s_image_count;
    ++s_count;
    s_page_img_start[s_count] = (uint32_t)s_image_count;
    return true;
}

static bool has_chapter_lead(void) {
    return s_lead_height || (s_vertical && s_chapter_lead_width);
}

// 先保留前置内容的页序与偏移，再为题头开启一页；竖排可能已在图后建好空页。
// Preserve preceding pages and offsets, then start the heading; vertical flow may already have opened an empty page.
static bool begin_deferred_lead(int64_t used) {
    if (!used && s_page_img_start[s_count - 1] == s_image_count) s_pages[s_count - 1] = s_lead_start;
    else if (!append_page(s_lead_start)) return false;
    s_lead_page = s_count - 1;
    return true;
}

// 段首的全角/半角空白不参与排版，缩进由阅读设置决定；返回第一个可见字节。
// Leading blanks of a paragraph take no part in typesetting -- the reader setting owns the
// indent -- so return the first visible byte.
static size_t visible_start(size_t off, size_t limit) {
    while (off < limit) {
        size_t n = codepoint_size(s_text + off, limit - off);
        if (!n) break;
        uint32_t cp = codepoint_value(s_text + off, n);
        if (cp == ' ' || cp == '\t' || cp == 0xa0 || cp == 0x1680 ||
            (cp >= 0x2000 && cp <= 0x200b) || cp == 0x202f || cp == 0x205f ||
            cp == 0x2060 || cp == 0x3000 || cp == 0xfeff) {
            off += n; continue;
        }
        break;
    }
    return off;
}

// 折行时保留原文字节位置；CRLF 算一个段落边界。advance_limit 是行宽（竖排是列高），
// hang_margin 是正文右缘之外允许标点悬挂的宽度（竖排为 0，列底没有可悬挂的空白）。
// Preserve source offsets while wrapping; CRLF is one paragraph boundary. advance_limit is the
// line width (the column height vertically) and hang_margin is the slack beyond the body's right
// edge that a hanging mark may use (0 vertically: a column has no bottom margin to hang into).
// 行缓冲按实际UTF-8长度增长，包含零宽字符的长行仍可安全扩容；失败保留原指针。
// Grow by actual UTF-8 line bytes, including long zero-width runs; failed growth keeps the old allocation.
static bool line_append(size_t at, const char *text, size_t bytes) {
    if (at > s_len || bytes > s_len - at) return false;
    size_t need = at + bytes + 1;
    if (need > s_line_capacity) {
        size_t capacity = s_line_capacity ? s_line_capacity : 256;
        while (capacity < need) {
            if (capacity > (s_len + 1) / 2) { capacity = s_len + 1; break; }
            capacity *= 2;
        }
        if (capacity > s_len + 1) capacity = s_len + 1;
        char *next = heap_caps_realloc(s_line, capacity, PSRAM_CAPS);
        if (!next) return false;
        s_line = next; s_line_capacity = capacity;
    }
    if (bytes) memcpy(s_line + at, text, bytes);
    s_line[at + bytes] = 0;
    return true;
}
static bool english_letter(unsigned char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}

// 仅处理简单英文字词。跨行的词用原词匹配规则，不把上次的折行当成词首。
// Match plain English words only, using the original word even on a continuation line.
static bool english_hyphen_at(size_t from, size_t line_start, size_t fitted_end, size_t limit,
                              int px, int available, int64_t width, size_t* split, int64_t* split_width) {
    if (fitted_end - from < 2 || !english_letter((unsigned char)s_text[from])) return false;
    size_t start = from;
    if (start == line_start) {
        while (start && english_letter((unsigned char)s_text[start - 1])) {
            if (from - start >= BOOK_HYPHEN_EN_MAX) return false;
            --start;
        }
    }
    if (start) {
        size_t prev = start - 1;
        while (prev && ((unsigned char)s_text[prev] & 0xc0) == 0x80) --prev;
        uint32_t cp = peek_codepoint(prev, start);
        if (latin_word_char(cp) || cp == '-' || cp == '@' || cp == '/' || cp == '.' ||
            (cp >= 0x80 && !wrap_space(cp) && !prohibited_line_start(cp) && !prohibited_line_end(cp)))
            return false;
    }
    size_t stop = start;
    while (stop < limit && english_letter((unsigned char)s_text[stop])) {
        if (stop - start >= BOOK_HYPHEN_EN_MAX) return false;
        ++stop;
    }
    if (stop < fitted_end) return false;
    uint32_t after = peek_codepoint(stop, limit);
    size_t after_size = codepoint_size(s_text + stop, limit - stop);
    wrap_class_t next = wrap_class(after, WRAP_WORD, stop + after_size, limit);
    if (next == WRAP_WORD || next == WRAP_GLUE || after == '@' || after == '/' ||
        (after == '.' && latin_word_char(peek_codepoint(stop + after_size, limit)))) return false;
    uint64_t breaks = book_hyphen_en_breaks(s_text + start, stop - start);
    if (!breaks) return false;
    *split = from;
    for (size_t at = from; at < fitted_end; ++at) {
        char letter[2] = {s_text[at], 0};
        slot_select_for(at);
        width += ttf_text_width_px(px, letter) + (at > line_start ? s_tracking_px : 0);
        size_t before = at + 1;
        if (before - from < 2 || !(breaks & (UINT64_C(1) << (before - start)))) continue;
        int hyphen = ttf_text_width_px(px, "-");
        int64_t candidate = width + s_tracking_px + hyphen;
        if (hyphen > 0 && candidate >= 0 && candidate <= available) {
            *split = before;
            *split_width = candidate;
        }
    }
    return *split > from;
}

static bool take_line(size_t off, int advance_limit, int hang_margin, size_t* next,
                      bool* paragraph_end, int* px, bool* heading,
                      int* line_width, int* indent, uint8_t* align,
                      int* margin_before, int* margin_after,
                      size_t* line_start, size_t* line_end) {
    const blk_t* block = block_at(off);
    *heading = block && block->heading;
    *px = s_px + (*heading ? 8 : 0);
    bool first_line = block ? off == block->offset :
        off == 0 || s_text[off - 1] == '\n' || s_text[off - 1] == '\r';
    *align = s_book_styles && block ? block->align : 0;
    // 首行缩进由阅读设置控制；标题不缩进，仅在保留书内样式时沿用段落对齐。
    // The reader setting owns indent; headings stay unindented and block alignment applies only with book styles.
    *indent = 0;
    if (first_line && !*heading && !*align) {
        // 缩进按当前字体真实全角字宽和字间距计算，不把行高当字宽。
        // Indent by actual full-width advances plus tracking, not by the font's line height.
        slot_select_for(off);
        // 全角空格在部分字体中不是一个汉字宽，使用正文汉字的实际推进量。
        // Some faces have a narrow ideographic space; use an actual CJK advance instead.
        int advance = ttf_text_width_px(*px, "一");
        if (advance <= 0) advance = *px;
        advance += s_tracking_px;
        if (advance < 1) advance = 1;
        *indent = advance * (int)s_first_line_indent_em;
        if (s_first_line_indent_em) *indent += s_first_line_indent_adjust_px;
        if (*indent < 0) *indent = 0;
    }
    if (*indent >= advance_limit) *indent = advance_limit > 1 ? advance_limit - 1 : 0;
    if (*indent + *px > advance_limit) *indent = 0;
    int margin_base = *px;
    if (s_book_styles && block &&
        ((first_line && block->margin_before_percent) || block->margin_after_percent)) {
        slot_select_for(off);
        margin_base = line_em_for(*px);
    }
    *margin_before = s_book_styles && first_line && block ? (int)((unsigned)margin_base * block->margin_before_percent / 100) : 0;
    *margin_after = s_book_styles && block ? (int)((unsigned)margin_base * block->margin_after_percent / 100) : 0;
    size_t limit = block ? block->offset + block->len : s_len;
    // 纸书常把全角空格写进段首；统一由阅读设置决定缩进，原文偏移仍保留。
    // Printed-book source often contains leading spaces; the reader setting owns the visual indent.
    size_t visible_off = off;
    if (first_line && !*heading && !*align) visible_off = visible_start(off, limit);
    if (first_line && !*heading && !*align) {
        if (visible_off < limit && *indent > 0) {
            size_t n = codepoint_size(s_text + visible_off, limit - visible_off);
            if (!n) return false;
            uint32_t cp = codepoint_value(s_text + visible_off, n);
            if (prohibited_line_end(cp)) {
                // 段首开标点自身常有半字留白，向缩进区悬挂，保持可见左边缘对齐。
                // Hang an opener's own leading whitespace into the indent, keeping its ink edge aligned.
                char glyph[5]; memcpy(glyph, s_text + visible_off, n); glyph[n] = 0;
                slot_select_for(visible_off);
                int bearing = ttf_text_left_bearing_px(*px, glyph);
                if (bearing > *indent) bearing = *indent;
                if (bearing > 0) *indent -= bearing;
            }
        }
    }
    int available = advance_limit - *indent;
    size_t end = visible_off;
    int64_t width = 0;
    int glyph_count = 0;
    wrap_class_t previous = WRAP_FREE;
    bool in_space = false, emergency_tail = false;
    size_t word_fragment = visible_off;
    int64_t word_prefix_width = 0;
    // 只记最近的合法断点。尾随标点串全部放得下才提交，否则退回正文前的断点。
    // Keep the latest legal break. A closing run must fit in full, or we rewind before its anchor.
    size_t wrap_end = visible_off, wrap_next = visible_off, hyphen_end = visible_off;
    int64_t wrap_width = 0, hyphen_width = 0;
    int hang = !*heading && !*align && hang_margin > 4 ? *px / 3 : 0;
    if (hang > hang_margin - 4) hang = hang_margin > 4 ? hang_margin - 4 : 0;
    s_line[0] = 0;
    *paragraph_end = false;
    while (end < limit && s_text[end] != '\r' && s_text[end] != '\n') {
        size_t n = codepoint_size(s_text + end, limit - end);
        if (!n) return false;
        uint32_t cp = codepoint_value(s_text + end, n);
        bool space = wrap_space(cp);
        wrap_class_t current = wrap_class(cp, in_space ? WRAP_FREE : previous, end + n, limit);
        if (current == WRAP_WORD && previous != WRAP_WORD) {
            word_fragment = end;
            word_prefix_width = width;
        }
        if (end > visible_off && !in_space && previous != WRAP_OPEN && previous != WRAP_GLUE) {
            if (space) {
                // 软折行省略分隔空白，显示终点和下行原文偏移分别记录。
                // Omit separators at a soft wrap; track the visible end and next source offset separately.
                size_t after = end + n;
                uint32_t following = peek_codepoint(after, limit);
                while (wrap_space(following)) {
                    after += codepoint_size(s_text + after, limit - after);
                    following = peek_codepoint(after, limit);
                }
                wrap_class_t following_class = wrap_class(following, WRAP_FREE,
                    after + codepoint_size(s_text + after, limit - after), limit);
                if (following_class != WRAP_CLOSE && following_class != WRAP_GLUE) {
                    wrap_end = end;
                    wrap_next = after;
                    wrap_width = width;
                }
            } else if (!space && current != WRAP_CLOSE && current != WRAP_GLUE &&
                       !(previous == WRAP_WORD && current == WRAP_WORD)) {
                wrap_end = wrap_next = end;
                wrap_width = width;
            }
        }
        // 每字按自己的字体 run 测宽，不因回退重复测量整行前缀。
        // Measure each glyph in its own font run without remeasuring whole prefixes on rewind.
        char glyph[5];
        memcpy(glyph, s_text + end, n);
        glyph[n] = 0;
        slot_select_for(end);
        int64_t candidate = width + ttf_text_width_px(*px, glyph) +
                            (end > visible_off && !*heading ? s_tracking_px : 0);
        if (candidate < 0) return false;
        if (candidate > available || width > available) {
            if (end == visible_off) return false;
            // 只在可实际压缩的横排正文使用字距预算。竖排与题头不能依靠它。
            // Only fitted horizontal body lines have a compression budget, not columns or headings.
            int64_t squeeze = !s_vertical && !*heading && !*align && glyph_count >= 2
                ? (int64_t)(glyph_count - 1) * 3 : 0;
            if (current != WRAP_CLOSE || candidate > (int64_t)available + hang + squeeze) {
                size_t split;
                int64_t split_width = 0;
                if (!s_vertical && !*heading && !*align && word_fragment >= wrap_end &&
                    previous == WRAP_WORD && (current == WRAP_WORD || current == WRAP_CLOSE) &&
                    english_hyphen_at(word_fragment, visible_off, end, limit, *px, available,
                                      word_prefix_width, &split, &split_width)) {
                    end = split;
                    width = split_width;
                    if (!line_append(end - visible_off, "-", 1)) return false;
                    break;
                }
                if (wrap_end > visible_off || hyphen_end > visible_off) {
                    // 整词移不走时，优先在已有连字符后断开，不在词内任意截断。
                    // When a word cannot move intact, prefer its existing hyphen to an arbitrary glyph break.
                    bool legal_break = wrap_end > visible_off;
                    end = legal_break ? wrap_end : hyphen_end;
                    width = legal_break ? wrap_width : hyphen_width;
                    s_line[end - visible_off] = 0;
                    *next = legal_break ? wrap_next : end;
                    goto line_ready;
                }
                // 超长词按字兜底；极窄行最多额外容纳少量相连标点，确保可以前进。
                // Fall back to glyph breaks for overlong words; very narrow lines may carry a small punctuation tail.
                if (!(current == WRAP_CLOSE && (glyph_count == 1 || emergency_tail)) &&
                    !(previous == WRAP_OPEN && glyph_count == 1 && !space)) break;
                if (candidate > (int64_t)available + (int64_t)*px * 2) break;
                emergency_tail = true;
            }
        }
        width = candidate;
        ++glyph_count;
        previous = current;
        in_space = space;
        if (!line_append(end - visible_off, glyph, n)) return false;
        end += n;
        if (current == WRAP_WORD && (cp == '-' || cp == 0x2010)) {
            hyphen_end = end;
            hyphen_width = width;
        }
    }
    *next = end;
line_ready:
    s_line_source_bytes = end - visible_off;
    line_runs_build(block, visible_off, end);
    *line_width = (int)width;
    if (line_start) *line_start = visible_off;
    if (line_end) *line_end = end;
    if (*next < s_len && (s_text[*next] == '\r' || s_text[*next] == '\n')) {
        size_t newline = (*next)++;
        if (s_text[newline] == '\r' && *next < s_len && s_text[*next] == '\n') (*next)++;
        *paragraph_end = !block || !block->line_break_after;
    }
    return *next > off;
}

/* ---- 竖排 / Vertical setting ---- */

// 大于字身的旋转墨迹需自带列间留白；分页、直绘和预绘共用这一列距。
// Oversize rotated ink needs inter-column clearance; pagination, direct draws and prefetch share this pitch.
static int vertical_column_pitch(size_t off, int px) {
    slot_select_for(off);
    int pitch = line_height_for(px);
    ttf_draw_set_runs(s_line_run_count ? s_line_runs : NULL, s_line_run_count);
    int ink = ttf_vertical_rotated_ink_width_px(px, s_line);
    ttf_draw_set_runs(NULL, 0);
    slot_select_for(off);
    return ink && ink + 2 > pitch ? ink + 2 : pitch;
}

// 竖排分页：整页自右向左铺列，列内自上而下；插图独占一页，前后各断一次。
// 每字是正立、抬到字格右上角还是转 90°，由字体引擎的竖排绘制统一决定。
// Vertical pagination: columns fill the page right to left and each column runs down; an
// illustration takes a page of its own, breaking both before and after it. Whether a glyph stands
// upright, lifts into the cell's corner or turns 90° is the font engine's vertical drawing rule.
static bool build_vertical(size_t len) {
    size_t off = s_lead_start ? 0 : s_lead_skip;
    size_t visible = skip_image_spacing(off);
    if (visible < len) off = visible;
    else if (!s_images_visible) {
        for (size_t i = 0; i < s_block_count; ++i)
            if (s_blocks[i].image >= 0 && s_blocks[i].offset >= off) { off = s_blocks[i].offset; break; }
    }
    if (!append_page(off)) return false;
    if (!s_lead_start && has_chapter_lead()) s_lead_page = 0;
    const int lead_width = s_chapter_lead_width < (unsigned)s_rect.width ? (int)s_chapter_lead_width : 0;
    int64_t used = s_lead_page == 0 ? lead_width : 0;
    while (off < len) {
        if (s_lead_start && s_lead_page == SIZE_MAX && off >= s_lead_start) {
            if (!begin_deferred_lead(used)) return false;
            used = lead_width;
            off = s_lead_skip;
            continue;
        }
        size_t visible_off = skip_image_spacing(off);
        if (visible_off != off) { off = visible_off; continue; }
        const blk_t* block = block_at(off);
        if (block && block->image >= 0 && off == block->offset) {
            int img_w = 0, img_h = 0;
            // 题头页的预留带不能与一张独占页的图重叠。
            // A full-page illustration cannot share the heading reservation.
            bool heading_band = s_lead_page == s_count - 1;
            if (image_display_size(block->image, &img_w, &img_h)) {
                if ((used || heading_band) && !append_page(off)) return false;
                if (!record_page_image(block->image, 0, img_w, img_h)) return false;
                off = block->offset + block->len;
                if (off < len && s_text[off] == '\n') ++off;
                // 图后另起一页给正文，图页自己只剩这一张图。
                // Start a fresh page for the text so the image page holds nothing else.
                if (off < len && !append_page(off)) return false;
                used = 0;
            } else {
                if ((used || heading_band) && !append_page(off)) return false;
                used = s_rect.width;
                off = block->offset + block->len;
                if (off < len && s_text[off] == '\n') ++off;
            }
            continue;
        }
        int lead = s_lead_page == s_count - 1 ? (int)s_lead_height : 0;
        size_t next;
        bool paragraph_end, heading;
        int px, run_height, indent, margin_before, margin_after;
        uint8_t align;
        if (!take_line(off, s_rect.height - lead, 0, &next, &paragraph_end, &px, &heading,
                       &run_height, &indent, &align, &margin_before, &margin_after,
                       NULL, NULL)) return false;
        int pitch = vertical_column_pitch(off, px);
        if (pitch > s_rect.width) return false;
        int leading = used ? margin_before : 0;
        if (used + leading + pitch > s_rect.width) {
            if (!append_page(off)) return false;
            used = 0;
            leading = 0;
        }
        used += leading + pitch;
        if (paragraph_end) used += gap_for(pitch, heading) + margin_after;
        off = next;
    }
    return true;
}

bool book_layout_build(const char* utf8, size_t len, EpdRect rect, int px) {
    return book_layout_build_blocks(utf8, len, NULL, 0, rect, px);
}
bool book_layout_build_blocks(const char* utf8, size_t len, const blk_t* blocks, size_t count, EpdRect rect, int px) {
#if CONFIG_READER_PERF
    READER_PERF_SCOPE(READER_PERF_LAYOUT);
#endif
    book_layout_free();
    if ((!utf8 && len) || len == SIZE_MAX || s_lead_skip > len || s_lead_height >= (unsigned)rect.height ||
        px <= 0 || px > INT_MAX / 3 ||
        rect.width <= 0 || rect.height <= 0 || rect.x < 0 || rect.y < 0 ||
        rect.x > INT_MAX - rect.width || rect.y > INT_MAX - rect.height) return false;
    if (s_lead_start && (s_lead_start >= s_lead_skip || !has_chapter_lead())) return false;
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    int line_height = line_height_for(px);
    if (line_height > rect.height) return false;
    for (size_t off = 0; off < len;) {
        size_t n = codepoint_size(utf8 + off, len - off);
        if (!n) return false;
        off += n;
    }
    if (count) {
        if (!blocks || count > HTML_TEXT_MAX_BLOCKS) return false;
        size_t expected = 0;
        for (size_t i = 0; i < count; ++i) {
            const blk_t* b = &blocks[i];
            if (b->offset != expected || b->offset >= len || !b->len || b->len > len - b->offset ||
                ((unsigned char)utf8[b->offset] & 0xc0) == 0x80) return false;
            size_t end = b->offset + b->len;
            if (i + 1 < count) {
                if (end >= len || utf8[end] != '\n') return false;
                expected = end + 1;
            } else if (end != len) return false;
        }
    }
    s_blocks = blocks;
    s_block_count = count;
    s_text = utf8;
    s_len = len;
    s_px = px;
    s_rect = rect;
    resolve_image_rect();
    s_line_capacity = len + 1 < 256 ? len + 1 : 256;
    s_line = heap_caps_malloc(s_line_capacity, PSRAM_CAPS);
    for (unsigned i = 0; s_glyph_enabled && i < 2; ++i)
        s_glyph_maps[i].glyphs = heap_caps_malloc(BOOK_LAYOUT_GLYPH_MAX * sizeof(book_layout_glyph_t), PSRAM_CAPS);
    size_t off = s_lead_start ? 0 : s_lead_skip;
    if (!s_line) goto fail;
    if (s_vertical) {
        if (!build_vertical(len)) goto fail;
        ttf_font_select(TTF_FONT_SLOT_SYSTEM);
        return true;
    }
    size_t visible_off = skip_image_spacing(off);
    if (visible_off < len) off = visible_off;
    else if (!s_images_visible) {
        // 纯插图章节仍保留可检测的插图页，让跨章跳过逻辑继续前进。
        // Image-only chapters keep a detectable image page for the chapter-skip path.
        for (size_t i = 0; i < count; ++i)
            if (blocks[i].image >= 0 && blocks[i].offset >= off) { off = blocks[i].offset; break; }
    }
    if (!append_page(off)) goto fail;
    if (!s_lead_start && has_chapter_lead()) s_lead_page = 0;
    int64_t used = s_lead_page == 0 ? s_lead_height : 0;
    // 上一段留下的段距，还没决定是否落在本页：页底放不下时压缩到剩余空间。
    // Gap from the previous paragraph, not yet committed: at the page bottom it shrinks to the
    // space that is left instead of pushing the next line over.
    int64_t pending_gap = 0;
    while (off < len) {
        if (s_lead_start && s_lead_page == SIZE_MAX && off >= s_lead_start) {
            // 小幅首图下放得下题头就同页排；未知尺寸或满页图片后另起题头页。
            // Keep the band below short opener art on the same page; start a new page after full or unknown art.
            if (s_page_img_start[s_count - 1] < s_image_count && used + s_lead_height <= rect.height) {
                s_lead_page = s_count - 1;
                s_lead_y = (int)used;
            } else {
                if (!begin_deferred_lead(used)) goto fail;
                used = 0;
            }
            used += s_lead_height;
            pending_gap = 0;
            off = s_lead_skip;
            continue;
        }
        size_t visible = skip_image_spacing(off);
        if (visible != off) { off = visible; continue; }
        const blk_t* block = block_at(off);
        if (block && block->image >= 0 && off == block->offset) {
            used += pending_gap;
            pending_gap = 0;
            int img_w = 0, img_h = 0;
            if (image_display_size(block->image, &img_w, &img_h)) {
                // 图是页面流里的一个块：放得下就留在本页，文字接着图下面排；放不下才翻页。
                // An image is one block in the page flow: keep it on this page when it fits and
                // let the text continue below it; only start a new page when it does not fit.
                if (used && used + img_h > s_image_rect.height) {
                    if (!append_page(off)) goto fail;
                    used = 0;
                }
                if (!record_page_image(block->image, (int)used, img_w, img_h)) goto fail;
                used += img_h + px / 2;  // 图下留半个行高 / half a line under the image
            } else {
                // 取不到尺寸时退回整页显示，保证纯插图章节仍可被跨章跳过逻辑识别。
                // Without dimensions, fall back to a whole-page image so an image-only chapter
                // stays detectable by the chapter-skip path.
                if (used && !append_page(off)) goto fail;
                used = rect.height;
            }
            off = block->offset + block->len;
            if (off < len && utf8[off] == '\n') ++off;
            continue;
        }
        size_t next;
        bool paragraph_end, heading;
        int line_px, line_width, indent, margin_before, margin_after;
        uint8_t align;
        if (!take_line(off, s_rect.width, right_slack(), &next, &paragraph_end, &line_px, &heading,
                       &line_width, &indent, &align, &margin_before, &margin_after,
                       NULL, NULL)) goto fail;
        (void)line_width; (void)indent; (void)align;
        slot_select_for(off);
        int line_em = line_em_for(line_px);
        line_height = line_height_for(line_px);
        if (line_height > rect.height) goto fail;
        // 页底按字身高度判定，不按整行盒：行盒尾部那段行距是不可见留白，属于页脚侧边距，
        // 不该把这一行挤到下一页。行盒底允许悬出正文底，墨迹仍在版心内。
        // Page-bottom fit uses the glyph body height, not the whole line box: the box's trailing
        // leading is invisible margin on the footer side and must not push this line over. The
        // box bottom may hang below the body while the ink stays inside.
        int leading = used ? margin_before : 0;
        if (used + leading + line_em > rect.height) {
            if (!append_page(off)) goto fail;
            used = 0;
            leading = 0;
            pending_gap = 0;
        }
        int64_t gap = pending_gap;
        int64_t room = (int64_t)rect.height - used - leading - line_em;
        // 段距落在页底时压缩到剩余空间，不把下一段首行推到下一页。
        // A paragraph gap that lands at the page bottom shrinks to the space left instead of
        // pushing the next paragraph's first line over.
        if (gap > room) gap = room;
        used += gap + leading;
        pending_gap = 0;
        used += line_height;
        if (paragraph_end) pending_gap = gap_for(line_height, heading) + margin_after;
        off = next;
    }
    // 测量会按 run 移动游标；还回去，后面的界面与状态栏仍从系统字体起。
    // Measuring moves the cursor across spans; hand it back so the UI and status bar still
    // start from the system face.
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    return true;
fail:
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    book_layout_free();
    return false;
}

size_t book_layout_page_count(void) { return s_count; }

size_t book_layout_page_start_offset(size_t page) {
    return page < s_count ? s_pages[page] : s_len;
}

bool book_layout_page_has_chapter_lead(size_t page) {
    return page < s_count && page == s_lead_page;
}

int book_layout_chapter_lead_y(size_t page) {
    return book_layout_page_has_chapter_lead(page) ? s_lead_y : 0;
}

size_t book_layout_page_text_start_offset(size_t page) {
    size_t off = book_layout_page_start_offset(page);
    return book_layout_page_has_chapter_lead(page) && off < s_lead_skip ? s_lead_skip : off;
}

size_t book_layout_page_for_offset(size_t off) {
    size_t lo = 0, hi = s_count;
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s_pages[mid] <= off) lo = mid;
        else hi = mid;
    }
    return lo;
}

// 画一列：字格居中于列宽，列内自上而下逐字；转 90° 的字走旋转绘制，右上角标点抬高半格。
// 完整列把余量摊到字间，和横排的两端对齐同一套规则。
// Draw one column: em boxes are centered across the column pitch and glyphs run downward.
// Rotated glyphs use the rotated draw and corner marks lift half a cell. A complete column
// spreads its slack between glyphs, mirroring horizontal justification.
static void draw_vertical_column(uint8_t* fb, EpdRect rect, int left, int pitch, int lead,
                                 int px, int indent, uint8_t align, int run_height,
                                 bool justify) {
    const int cell_px = line_em_for(px);
    const int cell = left + (pitch - cell_px) / 2;
    const int available = rect.height - lead;
    const size_t line_len = strlen(s_line);
    int y = rect.y + lead + indent;
    // 竖排里的居中与右对齐是列内的纵向对齐，和横排的行内对齐一一对应。
    // Centering and end alignment in vertical setting line the column up vertically, mirroring
    // their horizontal meaning inside a line.
    if (align == 1) y += (available - indent - run_height) / 2;
    else if (align == 2) y += available - indent - run_height;
    int extra = 0;
    if (justify) {
        int glyphs = 0;
        for (size_t at = 0; at < line_len;) {
            size_t n = codepoint_size(s_line + at, line_len - at);
            if (!n) break;
            ++glyphs;
            at += n;
        }
        int slack = available - indent - run_height;
        if (glyphs > 1 && slack > 0) extra = slack / (glyphs - 1);
    }
    reading_guide_span_t guide = {.start = INT_MAX, .end = INT_MIN, .vertical = true};
    ttf_glyph_observer_t guide_observer = {record_reading_guide_glyph, &guide};
    // 直接观察实际落笔，避免字体引擎放弃两端对齐后仍画出目标宽度。
    // Observe actual pens, including cases where the font engine declines justification.
    const ttf_glyph_observer_t *observer = s_reading_line && s_reading_line_follow_text
        ? &guide_observer : &s_glyph_observer;
    EpdRect guide_area = {0, rect.y, 2, rect.height};
    if (s_reading_line) {
        // 阅读线跟着列走，位置在列的右侧：把整页逆时针转 90° 来读这一列，横排的「字下」正落在这里。
        // 原先画在列中线上（cell + px/2），等于穿字而过，看上去就是错乱。
        // 上下位置滑杆在竖排里横着移动这条线；再往里就压字了，所以夹在字格右边。
        // The guide follows the column and runs down its right side: turn the page 90° counter-clockwise
        // to read the column as a horizontal line and the horizontal "under the glyphs" lands here. It
        // used to sit on the column's centre line, straight through the glyphs. The offset slider moves
        // it sideways; it is clamped to the right of the glyph cell so it can never bite into the text.
        const int cell_left = left + (pitch - cell_px) / 2;
        int guide_x = left + pitch - 2 + s_reading_line_offset;
        if (guide_x < cell_left + cell_px + 1) guide_x = cell_left + cell_px + 1;
        guide_area.x = guide_x;
        if (!s_reading_line_follow_text) draw_reading_guide(fb, guide_area, guide);
    }
    ttf_draw_set_runs(s_line_run_count ? s_line_runs : NULL, s_line_run_count);
    (void)ttf_draw_text_px_vertical_observed(fb, cell, y, px, s_line, s_tracking_px + extra, 0, 15, observer);
    if (s_reading_line && s_reading_line_follow_text) draw_reading_guide(fb, guide_area, guide);
    // 画完把游标还回去：页面其它文字、界面和状态栏都按系统字体走。
    // Hand the cursor back: every other page, the UI and the status bar use the system face.
    ttf_draw_set_runs(NULL, 0);
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
}

// 竖排绘制：与 build_vertical 走同样的折列与页界，只是这里落笔。
// Vertical drawing: the same column walk and page boundaries as build_vertical, inking as it goes.
static void draw_vertical_page(uint8_t* fb, size_t page, EpdRect rect) {
    size_t off = book_layout_page_text_start_offset(page);
    size_t end = page + 1 < s_count ? s_pages[page + 1] : s_len;
    int64_t used = page == s_lead_page && s_chapter_lead_width < (unsigned)rect.width
        ? (int64_t)s_chapter_lead_width : 0;
    uint32_t img_at = s_page_img_start ? s_page_img_start[page] : 0;
    const uint32_t img_end = s_page_img_start ? s_page_img_start[page + 1] : 0;
    if (s_idle_draw && s_idle_draw->started) {
        off=s_idle_draw->offset;used=s_idle_draw->used;img_at=s_idle_draw->image_at;
    }
    while (off < end) {
        size_t visible = skip_image_spacing(off);
        if (visible != off) { off = visible; continue; }
        const blk_t* image_block = block_at(off);
        if (image_block && image_block->image >= 0 && off == image_block->offset) {
            // 插图独占一页，位置由调用方按整页图绘制；记录只用于识别这一页。
            // The illustration owns its page and the caller draws it whole; the record only marks
            // the page.
            while (img_at < img_end && s_images[img_at].image != image_block->image) ++img_at;
            if (img_at < img_end) ++img_at;
            off = image_block->offset + image_block->len;
            if (off < end && s_text[off] == '\n') ++off;
            continue;
        }
        int lead = page == s_lead_page ? (int)s_lead_height : 0;
        size_t next;
        size_t line_start = off, line_end = off;
        bool paragraph_end, heading;
        int px, run_height, indent, margin_before, margin_after;
        uint8_t align;
        if (!take_line(off, rect.height - lead, 0, &next, &paragraph_end, &px, &heading,
                       &run_height, &indent, &align, &margin_before, &margin_after,
                       &line_start, &line_end)) {
            if (s_idle_draw) s_idle_draw->failed = true;
            if (s_glyph_out) s_glyph_out->overflow = true;
            return;
        }
        int pitch = vertical_column_pitch(off, px);
        int leading = used ? margin_before : 0;
        if (used + leading + pitch > rect.width) { ttf_font_select(TTF_FONT_SLOT_SYSTEM); return; }
        used += leading;
        if (s_line[0]) {
            const blk_t* block = block_at(off);
            bool final_column = paragraph_end || next >= s_len ||
                (block && next >= block->offset + block->len);
            int left = rect.x + rect.width - (int)used - pitch;
            s_glyph_line_h = 0;
            begin_glyph_line(line_start, line_end);
            draw_vertical_column(fb, rect, left, pitch, lead,
                                 px, indent, align, run_height,
                                 !heading && !align &&
                                 (!final_column || run_height > rect.height - lead - indent));
        } else {
            ttf_font_select(TTF_FONT_SLOT_SYSTEM);
        }
        used += pitch;
        if (paragraph_end) used += gap_for(pitch, heading) + margin_after;
        off = next;
        if (s_idle_draw && off < end) {
            s_idle_draw->offset=off;s_idle_draw->used=used;s_idle_draw->image_at=img_at;
            s_idle_draw->started=true;s_idle_draw->complete=false;
            return;
        }
    }
}

static void draw_page_impl(uint8_t* fb, size_t page, EpdRect rect, int px) {
    if (!fb || page >= s_count || px != s_px || rect.width != s_rect.width ||
        rect.height != s_rect.height || rect.x < 0 || rect.y < 0 ||
        rect.x > INT_MAX - rect.width || rect.y > INT_MAX - rect.height) return;
    // 预绘的是下一页，不能覆盖当前页的点击表；两页各记一张。
    // Prefetch draws the next page, so it must not overwrite the current page's hit table;
    // each page gets its own.
    if (s_idle_draw == NULL) {
        s_link_hit_count = 0;
        s_link_hit_page = page;
        s_link_hit_generation = s_generation;
        s_link_hits_out = s_link_hits;
        s_link_hits_out_count = &s_link_hit_count;
    } else {
        // 预绘从游标续画：只有第一片才清表，后续片继续往里追加。
        // A prefetch resumes from its cursor: only the first slice clears the table and later
        // slices keep appending.
        if (!s_idle_draw->started) {
            s_link_hit_count_next = 0;
            s_link_hit_page_next = page;
            s_link_hit_generation_next = s_generation;
        }
        s_link_hits_out = s_link_hits_next;
        s_link_hits_out_count = &s_link_hit_count_next;
    }
    // 走回退路径的"整页插图"没有图片记录：这里没有文字可画，那张图由调用方绘制，直接返回。
    // 有记录时说明图片已经流进正文，文字和图一起排。
    // A whole-page image from the fallback path has no record: there is no text to draw here and
    // the caller draws that image, so return. With records the image flowed into the page and the
    // text lays out alongside it.
    if (book_layout_page_image(page) >= 0 && book_layout_page_image_count(page) == 0) return;
    if (s_vertical) { draw_vertical_page(fb, page, rect); return; }
    const int lead_y = book_layout_chapter_lead_y(page);
    size_t off = lead_y ? s_pages[page] : book_layout_page_text_start_offset(page);
    size_t end = page + 1 < s_count ? s_pages[page + 1] : s_len;
    int64_t used = page == s_lead_page && !lead_y ? s_lead_height : 0;
    int64_t pending_gap = 0;
    // 本页插图按出现顺序排在池里，游标走到哪个块就用哪条记录，不必再查表。
    // This page's images sit in the pool in encounter order, so the walk just consumes them in
    // turn instead of looking each one up.
    uint32_t img_at = s_page_img_start ? s_page_img_start[page] : 0;
    const uint32_t img_end = s_page_img_start ? s_page_img_start[page + 1] : 0;
    if (s_idle_draw && s_idle_draw->started) {
        off=s_idle_draw->offset;used=s_idle_draw->used;img_at=s_idle_draw->image_at;
        pending_gap=s_idle_draw->gap;
    }
    while (off < end) {
        if (lead_y && off >= s_lead_start && off < s_lead_skip) {
            used = lead_y + s_lead_height;
            pending_gap = 0;
            off = s_lead_skip;
            continue;
        }
        size_t visible = skip_image_spacing(off);
        if (visible != off) { off = visible; continue; }
        const blk_t* image_block = block_at(off);
        if (image_block && image_block->image >= 0 && off == image_block->offset) {
            while (img_at < img_end && s_images[img_at].image != image_block->image) ++img_at;
            if (img_at < img_end) {
                const layout_image_t* rec = &s_images[img_at++];
                used = (int64_t)rec->y + rec->height + s_px / 2;
            }
            pending_gap = 0;
            off = image_block->offset + image_block->len;
            if (off < end && s_text[off] == '\n') ++off;
            continue;
        }
        size_t next;
        size_t line_start = off, line_end = off;
        bool paragraph_end, heading;
        int line_px, line_width, indent, margin_before, margin_after;
        uint8_t align;
        if (!take_line(off, s_rect.width, right_slack(), &next, &paragraph_end, &line_px, &heading,
                       &line_width, &indent, &align, &margin_before, &margin_after,
                       &line_start, &line_end)) {
            if (s_idle_draw) s_idle_draw->failed = true;
            if (s_glyph_out) s_glyph_out->overflow = true;
            return;
        }
        slot_select_for(off);
        int line_em = line_em_for(line_px);
        int line_height = line_height_for(line_px);
        // 与分页同一判定：页底只要求字身高度放得下，行盒尾随行距可以悬出正文底。
        // Same test as pagination: only the glyph body height must fit at the page bottom; the line
        // box's trailing leading may hang below the body.
        int leading = used ? margin_before : 0;
        if (used + leading + line_em > rect.height) { ttf_font_select(TTF_FONT_SLOT_SYSTEM); return; }
        int64_t gap = pending_gap;
        int64_t room = (int64_t)rect.height - used - leading - line_em;
        // 段距落在页底时压缩到剩余空间，不把下一段首行推到下一页。
        // A paragraph gap that lands at the page bottom shrinks to the space left instead of
        // pushing the next paragraph's first line over.
        if (gap > room) gap = room;
        used += gap + leading;
        pending_gap = 0;
        if (s_line[0]) {
            reading_guide_span_t guide = {.start = INT_MAX, .end = INT_MIN};
            ttf_glyph_observer_t guide_observer = {record_reading_guide_glyph, &guide};
            const ttf_glyph_observer_t *observer = s_reading_line && s_reading_line_follow_text
                ? &guide_observer : &s_glyph_observer;
            int guide_y = rect.y + (int)used + line_em + (line_height - line_em) / 2 +
                          s_reading_line_offset;
            if (guide_y > rect.y + rect.height - 2) guide_y = rect.y + rect.height - 2;
            EpdRect guide_area = {rect.x, guide_y, rect.width, 2};
            if (s_reading_line && !s_reading_line_follow_text) draw_reading_guide(fb, guide_area, guide);
            int x = rect.x + indent;
            int available = rect.width - indent;
            if (align == 1) x += (available - line_width) / 2;
            else if (align == 2) x += available - line_width;
            // 行基线整行共用，取行首那一段的字体，免得同一行上下浮动。
            // The baseline is shared by the whole line, so take it from the span the line
            // starts in and keep the line from floating.
            int baseline = rect.y + (int)used + ttf_em_ascender_px(line_px);
            int hhea_desc = line_px - ttf_ascender_px(line_px);
            int ink_bottom = baseline + (hhea_desc > 0 ? hhea_desc : 0);
            if (ink_bottom < rect.y + (int)used + line_em) ink_bottom = rect.y + (int)used + line_em;
            const blk_t *line_block = block_at(off);
            bool final_line = paragraph_end || next >= s_len ||
                (line_block && next >= line_block->offset + line_block->len);
            // 绘制按 run 换字体：行宽、字距、两端对齐的算法一个字没动，只有取字形的槽跟着走。
            // Drawing follows the runs: width, tracking and justification math are untouched,
            // only the slot each glyph comes from changes.
            ttf_draw_set_runs(s_line_run_count ? s_line_runs : NULL, s_line_run_count);
            s_glyph_line_y = rect.y + (int)used;
            s_glyph_line_h = line_em;
            begin_glyph_line(line_start, line_end);
            int justify_target = 0;
            if (!heading && !align && (!final_line || line_width > available)) {
                // 完整正文行对齐到统一右边界；悬挂标点最多使用少量右侧留白。
                // Justify complete body lines; a hanging closer may use a small part of the right margin.
                int slack = right_slack();
                int hang = slack > 4 ? line_px / 3 : 0;
                if (hang > slack - 4) hang = slack > 4 ? slack - 4 : 0;
                justify_target = line_width > available ? available + hang : available;
            }
            // 位置上移或页底裁剪可能落进字格，画线后补回这一行，避免盖浅原有笔画；不重复记字形。
            // An offset or bottom clamp may enter glyph cells; repaint that row over the guide without recording it twice.
            bool follow = s_reading_line && s_reading_line_follow_text;
            unsigned passes = follow && guide_y < ink_bottom ? 2 : 1;
            for (unsigned pass = 0; pass < passes; ++pass) {
                if (justify_target)
                    ttf_draw_text_px_fitted_observed(fb, x, baseline, line_px, s_line, s_tracking_px,
                                                   justify_target, 0, 15, observer);
                else if (s_tracking_px && !heading)
                    ttf_draw_text_px_spaced_observed(fb, x, baseline, line_px, s_line, s_tracking_px, 0, 15, observer);
                else
                    ttf_draw_text_px_observed(fb, x, baseline, line_px, s_line, EPD_DRAW_ALIGN_LEFT, 0, 15, observer);
                if (follow && !pass) draw_reading_guide(fb, guide_area, guide);
                observer = NULL;
            }
            // 画完把游标还回去：页面其它文字、界面和状态栏都按系统字体走。
            // Hand the cursor back: every other page, the UI and the status bar use the system
            // face.
            ttf_draw_set_runs(NULL, 0);
            ttf_font_select(TTF_FONT_SLOT_SYSTEM);
        } else {
            ttf_font_select(TTF_FONT_SLOT_SYSTEM);
        }
        used += line_height;
        if (paragraph_end) pending_gap = gap_for(line_height, heading) + margin_after;
        off = next;
        if (s_idle_draw && off < end) {
            s_idle_draw->offset=off;s_idle_draw->used=used;s_idle_draw->image_at=img_at;
            s_idle_draw->gap=pending_gap;
            s_idle_draw->started=true;s_idle_draw->complete=false;
            return;
        }
    }
}

void book_layout_set_weak_antialias(bool weak) { s_weak_antialias = weak; }

void book_layout_draw_page(uint8_t *fb, size_t page, EpdRect rect, int px) {
    if (!fb || page >= s_count || px != s_px || rect.width != s_rect.width ||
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
    draw_page_impl(fb, page, rect, px);
    ttf_swap_weak_antialias(prior_weak);
    // 预绘片段若发生缺字，标记游标失败并由调用方作废整帧，避免把残缺预绘直接翻上屏。
    // Mark a prefetch slice failed if any glyph failed to draw so callers discard the incomplete frame.
    if (s_idle_draw && ttf_font_draw_failures() != failures_before) s_idle_draw->failed = true;
    s_glyph_out = NULL;
    map->complete = !s_idle_draw || (s_idle_draw->complete && !s_idle_draw->failed);
}

int book_layout_draw_slice(uint8_t *fb,size_t page,EpdRect rect,int px,book_layout_draw_cursor_t *cursor) {
    if(!cursor||!fb||s_idle_draw||page>=s_count||px!=s_px||rect.width!=s_rect.width||rect.height!=s_rect.height)return -1;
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
    visit(context, s_pages);
    visit(context, s_line);
    visit(context, s_images);
    visit(context, s_page_img_start);
    visit(context, s_glyph_maps[0].glyphs);
    visit(context, s_glyph_maps[1].glyphs);
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
void book_layout_memory_stats(reader_memory_stats_t *stats) {
    stats->layout = reader_memory_owned(s_pages) + reader_memory_owned(s_line) +
        reader_memory_owned(s_images) + reader_memory_owned(s_page_img_start) +
        reader_memory_owned(s_glyph_maps[0].glyphs) + reader_memory_owned(s_glyph_maps[1].glyphs);
}
#endif
