/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：有界 EPUB 元数据解析；ZIP 和正文解析由独立后端负责。
 * English: Bounded EPUB metadata parsing; separate backends own ZIP and body conversion.
 *
 * 冻结：只读；不解析外部实体；最多 8192 个清单项与章节；累计原始 HTML 字节用于进度。
 * Frozen: Read-only; no external entity resolution; at most 8192 manifest items and chapters; progress uses source HTML bytes.
 * 普通 CSS 清单项允许重 ID，因为正文按路径加载样式；其他清单 ID 仍须唯一。
 * Allow shared IDs only for ordinary CSS manifest items because chapters load styles by path; all other manifest IDs remain unique.
 * ZIP 尾部截断时仍须读取容器、清单并定位全部正文条目。缺目录的恢复书在开书时准备正文目录，避免首次切章时整书扫描；大书的正文目录与恢复 ZIP 索引分开缓存。
 * After a truncated ZIP tail, still read the container and manifest and resolve all spine entries. Prepare missing TOCs for recovered books during open to avoid a full scan on chapter jumps; cache large body TOCs separately from the rebuilt ZIP index.
 * 当中央目录完整时可跳过无效清单或脊柱项；容器或 OPF 损坏时仅从包内安全路径恢复正文。重复 ID 和资源上限仍严格。
 * With an intact central directory, skip invalid manifest and spine items and recover broken packages from safe archive paths only. Duplicate IDs and resource limits remain strict.
 * 原因：无关坏项不应阻止打开其它有效正文；没有中央目录时不能用猜测替换声明的 spine。
 * Rationale: Unrelated bad items must not block valid content; without a central directory, do not guess the declared spine.
 * OCF 声明仅允许还原内存中的 IDPF/Adobe 字体；受保护正文不得打开或经应急脊柱绕过。
 * OCF declarations permit only in-memory IDPF/Adobe font restoration; never open protected body text or bypass it via the emergency spine.
 * 原因：只有字体混淆属于格式兼容，其余算法不解密。
 * Rationale: Font obfuscation is format compatibility; all other protection remains unsupported.
 * 原书正文可在分片读取上限内超过旧整章物化限额；漫画、普通整条目物化和包元数据保留旧限额。
 * Sliced body text may exceed the flat allocation limit; comics, whole-entry allocation and package metadata keep the old cap.
 * 原因：不再用旧整章分配预算拒绝可流式载入的文本，目录与图片内存合同不变。
 * Rationale: Do not reject streamable prose on the flat allocation budget; metadata and image memory policies do not change.
 * 仅独立 TTF/OTF 可超过 4 MiB，最多一份、上限 8 MiB；连续 PSRAM 不足时允许普通 TTF 使用内存分块。
 * Only one standalone TTF/OTF may exceed 4 MiB, up to 8 MiB; plain TTF may use RAM chunks under fragmentation.
 * 原因：关书重开时连续内存变化不应让同一套字体丢失；分块仍须校验整条目、保留安全余量，不落盘。
 * Rationale: Fragmentation on reopen should not lose a face. Chunks must retain whole-entry validation and reserves without disk writes.
 * 目录严格按 NAV、NCX、HTML、spine 的优先级，不用正文题头覆写原书条目，不过滤书前或书末。
 * TOC precedence is NAV, NCX, HTML, then spine; never overwrite authored entries with body headings or hide front/back matter.
 * 原因：有效作者目录定义可跳转的位置和层级；正文检测只作兜底。
 * Rationale: A valid authored TOC defines order and hierarchy; body detection is fallback only.
 */
#include "../ui/ui_locale.h"
#include "book_source_internal.h"
#include "../diagnostics/reader_memory.h"
#include "../diagnostics/reader_perf.h"
#include "../reader_engine/re_arena.h"
#include "../reader_engine/re_css_lex.h"
#include "../reader_engine/re_doc.h"
#include "../reader_engine/re_font_obfuscation.h"
#include "../reader_engine/re_html.h"
#include "../reader_engine/re_html_entity.h"
#include "../reader_engine/re_legacy_text.h"
#include "../reader_engine/re_woff1.h"
#include "../reader_engine/re_zip.h"
#include "../reader_engine/re_toc.h"
#include "book_cover.h"
#include "book_index_cache.h"
#include "../reader_engine/re_zip_archive.h"
#include "ttf_font.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "miniz.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <ctype.h>

#define EPUB_MANIFEST_MAX 8192
#define EPUB_CHAPTER_MAX 8192
#define EPUB_NAV_MAX RE_TOC_MAX_ENTRIES
#define EPUB_BODY_SCAN_LARGE_THRESHOLD 256U
#define EPUB_XML_DEPTH 64
#define EPUB_PATH_CAP RE_ZIP_PATH_CAP
#define EPUB_ID_CAP 128
#define EPUB_TITLE_CAP 160
#define EPUB_SPINE_STREAM_MAX RE_ZIP_OUTPUT_MAX
// 新载荷只记录源坐标、层级和字符串，不保存指针、运行时布尔值或前缀预览。
// The new payload stores coordinates, levels and strings, never pointers, runtime booleans or prefix previews.
// 容错目录标题由统一 DOM 投影；重建旧索引而非混用两种标题语义。
// Tolerant TOC labels now come from the shared DOM; rebuild rather than mixing the two label policies.
#define EPUB_CACHE_VERSION 20u
#define EPUB_META_CACHE_VERSION 2u
#define EPUB_BODY_CACHE_VERSION 1u
#define EPUB_CSS_MAX (256u * 1024u)
#define EPUB_CSS_FILE_MAX (128u * 1024u)
#define EPUB_CSS_CACHE_MAX (64u * 1024u)
#define EPUB_CSS_CACHE_LINKS_MAX 16u
#define EPUB_FACE_MAX 8
#define EPUB_FACE_NAME_CAP 96
#define EPUB_FACE_SRC_CAP 256

static const char* TAG = "book_epub";

// 书内自带的字体。family 是样式表里写的名字，也可能是字体文件的文件名主干——
// 很多书只把字体丢进包里而不写 @font-face，那时按主干匹配。
// An embedded face. `family` is either the name a stylesheet declares or the font file's
// stem: plenty of books ship the file without any @font-face, and the stem covers those.
typedef struct {
    char family[EPUB_FACE_NAME_CAP];
    char path[EPUB_PATH_CAP]; ///< ZIP 内路径 / In-zip path
    int zip_index;
    size_t size; ///< 解压后的字体字节数 / Uncompressed face size
    uint8_t slot; ///< 装载后的字体槽，0 表示还没装 / Loaded slot, 0 while not loaded
    bool failed; ///< 装过且失败，不再重试 / Tried and failed, never retried
} epub_face_t;

// 标题与锚点原先各占 160/128 字节的定长数组：3884 章加约 3000 条目录就是 1.5 MB 常驻，
// 而真实标题平均只有三十来字节。现在它们按实际长度放进一个块链表池，条目里只留指针。
// 用块链表而不是一段可 realloc 的缓冲，是因为池一旦搬家，已经发出去的指针就全废了。
// Titles and anchors used to be fixed 160/128-byte arrays: 3884 chapters plus ~3000 TOC entries
// is 1.5 MB resident, while a real title averages about thirty bytes. They now live in a pool of
// fixed blocks, sized to their real length, with entries holding pointers.
// A block chain rather than one realloc-able buffer, because moving the pool would invalidate
// every pointer already handed out.
typedef struct text_block {
    struct text_block* next;
    size_t used, cap;
    char data[];
} text_block_t;

typedef struct {
    int zip_index; ///< ZIP 条目 / ZIP entry
    uint32_t offset; ///< spine 累计原始字节 / Cumulative source bytes in spine
    const char* title; ///< 池内标题 / Title inside the pool
    const char* heading_preview; ///< 仅本次打开的前缀标题，不写缓存 / In-memory prefix title, never cached
    bool heading_probed; ///< 本次打开已尝试前缀探测 / Prefix query attempted in this open
    bool titled; ///< 已从目录命名 / Named from navigation
    bool nav_titled; ///< 正式 NCX/NAV 指向本章 / Linked by the authored navigation
    bool heading_checked; ///< 缺目录标题时已检查正文 / Body checked for a missing navigation label
} chapter_t;
typedef struct {
    uint16_t chapter;
    uint8_t level; ///< 层级，自零起 / Zero-based depth
    uint8_t valid; ///< 解析候选位是否有效 / Validity of candidate while parsing
    uint32_t source_offset; ///< XHTML 起始标签偏移；没有时为 UINT32_MAX / Source tag offset or UINT32_MAX
    const char* title;
    const char* anchor;
} nav_entry_t;
struct book_epub {
    re_zip_archive_t *zip; ///< ZIP 所有权 / ZIP ownership
    chapter_t *chapters; ///< 按实际章节数分配的 PSRAM 表 / PSRAM table sized to actual spine
    size_t count; ///< 章节数 / Chapter count
    size_t chapter_capacity;
    uint32_t total; ///< 原始 HTML 字节总量 / Total source HTML bytes
    char source_path[EPUB_PATH_CAP]; ///< 目录缓存来源 / Source for navigation caches
    bool comic; ///< OPF 明确标记为漫画 / Explicit comic classification in OPF
    bool recovered; ///< 恢复书不能使用普通 EPUB 元数据缓存 / Recovery cannot use the regular EPUB metadata cache
    bool emergency_spine; ///< 无可信 OPF 的应急目录不持久化 / Never persist an emergency spine without a trustworthy package
    bool headings_dirty; ///< 标题需要写回 / Titles need caching
    bool navigation_ready; ///< 本次打开已筛选目录 / Navigation prepared for this open
    nav_entry_t *navigation; ///< 独立于 spine 的 NCX/NAV 目录 / Authored TOC, independent of spine
    size_t authored_count; ///< 独立目录条目数，也包括正文兜底 / Independent TOC entries, including a body fallback
    size_t navigation_capacity;
    bool body_scanned; ///< 正文编号标题已检查并缓存 / Numbered body headings already indexed
    uint8_t *protection; ///< 按 ZIP 下标存放保护方式，只有声明存在时分配 / Protection by ZIP index, allocated only when declared
    re_font_keys_t font_keys; ///< 当前包的字体密钥 / Font keys for this package
    uint8_t obfuscation_methods; ///< 实际声明的字体混淆方式 / Declared font obfuscation methods
    epub_face_t *faces; ///< 书内字体表 / Embedded faces
    size_t face_count, face_capacity;
    bool fonts_scanned; ///< 已按文件名扫过包里的字体 / Font files already scanned by name
    bool fonts_enabled; ///< 用户开关，默认开 / User toggle, on by default
    text_block_t* text_blocks; ///< 标题与锚点池 / Pool for titles and anchors
    text_block_t* text_last; ///< 池的尾块 / Tail block of the pool
    char *css_cache; ///< 上一次合并并重定基的章节样式缓存 / Cached merged and rebased chapter CSS
    size_t css_cache_len; ///< 样式缓存字节数 / Byte length of cached CSS
    size_t css_cache_depth; ///< 样式缓存对应的章节目录深度 / Chapter directory depth for cached CSS
    int css_cache_links[EPUB_CSS_CACHE_LINKS_MAX]; ///< 样式缓存对应的有序样式 ZIP 下标 / Ordered stylesheet ZIP indices for cached CSS
    size_t css_cache_link_count; ///< 样式缓存对应的样式表数量 / Stylesheet count for cached CSS
};
typedef struct {
    uint32_t count;
    uint32_t total;
    uint32_t authored_count;
    uint8_t body_scanned;
    uint8_t comic;
} epub_cache_payload_t;
typedef struct {
    uint32_t zip_index, offset;
    uint8_t flags, reserved[3];
} epub_chapter_disk_t;
typedef struct {
    uint32_t source_offset;
    uint16_t chapter;
    uint8_t level, reserved;
} epub_nav_disk_t;
enum { EPUB_CACHE_TITLED = 1u, EPUB_CACHE_NAV_TITLED = 2u, EPUB_CACHE_HEADING_CHECKED = 4u };
typedef struct {
    char title[256];
    char author[160];
} epub_meta_cache_payload_t;
typedef struct {
    char id[EPUB_ID_CAP]; ///< manifest 标识 / Manifest identifier
    int zip_index; ///< 借用 ZIP 条目名称，不为每个项目保存 512 字节路径 / Borrow ZIP name
    bool nav, ncx, html, stylesheet, invalid; ///< 媒体用途 / Media roles
} item_t;
typedef struct { const char *p; size_t n; } span_t;
typedef enum { XML_OPEN, XML_CLOSE, XML_TEXT } xml_kind_t;
enum { PALM_CUT_BEFORE=1, PALM_CUT_AFTER=2, PALM_RECORD_IMAGE=4, PALM_FILEPOS=8 };
typedef struct {
    xml_kind_t kind; ///< token 类型 / Token kind
    span_t name, attrs, text; ///< 输入借用片段 / Borrowed input spans
    size_t depth; ///< 当前元素深度 / Current element depth
    uint32_t filepos; ///< 原始 Palm 字节位置 / Raw Palm byte position
    bool palm_link; ///< 单一有效 filepos / Sole valid filepos
    bool empty, cdata; ///< 自闭合及原文段 / Self-closing and literal text
} token_t;
typedef struct {
    const char *p, *end; ///< 输入范围 / Input bounds
    span_t stack[EPUB_XML_DEPTH]; ///< 嵌套名称 / Nested names
    size_t depth; ///< 当前嵌套 / Current nesting
    size_t roots; ///< 根节点数 / Root element count
    bool failed, proof; ///< 解析错误及受限正文验证 / Parse error and restricted prose proof
    uint8_t palm_cut; ///< 仅 MOBI6 物理章节边界 / Physical MOBI6 chapter boundaries only
} xml_t;
static void *psram(size_t n);
static void navigation_prepare(book_epub_t *book);

/* ---- 标题与锚点池 / Title and anchor pool ---- */

#define TEXT_BLOCK_MIN 4096u

static const char* text_blocks_intern(text_block_t** head, text_block_t** last,
                                      const char* text, size_t len) {
    if (text == NULL) return NULL;
    text_block_t* blk = *last;
    if (blk == NULL || blk->cap - blk->used < len + 1) {
        size_t cap = len + 1 > TEXT_BLOCK_MIN ? len + 1 : TEXT_BLOCK_MIN;
        text_block_t* next = psram(sizeof(*next) + cap);
        if (next == NULL) return NULL;
        next->next = NULL;
        next->used = 0;
        next->cap = cap;
        if (blk != NULL) blk->next = next;
        else *head = next;
        *last = next;
        blk = next;
    }
    char* at = blk->data + blk->used;
    memcpy(at, text, len);
    at[len] = 0;
    blk->used += len + 1;
    return at;
}

static void text_blocks_free(text_block_t** head, text_block_t** last) {
    text_block_t* blk = *head;
    while (blk != NULL) {
        text_block_t* next = blk->next;
        free(blk);
        blk = next;
    }
    *head = NULL;
    *last = NULL;
}

static const char* text_intern(book_epub_t* book, const char* text, size_t len) {
    const char* at = text_blocks_intern(&book->text_blocks, &book->text_last, text, len);
    // 池分配失败时退回一个静态空串：标题在几十处被 strlen/strcmp 直接读，不能是空指针。
    // Falls back to a static empty string if the pool cannot grow: titles are read with
    // strlen/strcmp in dozens of places and must never be null.
    return at != NULL ? at : "";
}

// 定长字段变成指针之后，原先靠 sizeof 兜住的长度要显式截断。
// With fixed fields turned into pointers, the length those sizeof expressions used to bound has
// to be applied explicitly.
static const char* text_intern_cap(book_epub_t* book, const char* text, size_t cap) {
    size_t len = strlen(text);
    if (len > cap - 1) len = cap - 1;
    return text_intern(book, text, len);
}

static void text_pool_free(book_epub_t* book) {
    text_blocks_free(&book->text_blocks, &book->text_last);
}

// 池里的字符串按 uint16 长度加字节写盘；上限就是它替下来的那个定长缓冲。
// A pooled string is written as a uint16 length plus its bytes; the cap is the fixed buffer it
// replaced.
static bool cache_write_text(FILE* cache, const char* text) {
    size_t len = text != NULL ? strlen(text) : 0;
    if (len >= EPUB_TITLE_CAP) return false;
    uint16_t n = (uint16_t)len;
    return fwrite(&n, sizeof(n), 1, cache) == 1 &&
           (len == 0 || fwrite(text, 1, len, cache) == len);
}

static bool cache_read_text(book_epub_t* book, FILE* cache, const char** out) {
    uint16_t n = 0;
    if (fread(&n, sizeof(n), 1, cache) != 1 || n >= EPUB_TITLE_CAP) return false;
    char buf[EPUB_TITLE_CAP];
    if (n != 0 && fread(buf, 1, n, cache) != n) return false;
    if (memchr(buf, 0, n)) return false;
    buf[n] = 0;
    *out = n ? text_blocks_intern(&book->text_blocks, &book->text_last, buf, n) : "";
    return *out != NULL;
}

static bool epub_cache_load(const char* source, book_epub_t* book) {
    char path[112]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, "epub", EPUB_CACHE_VERSION, path, sizeof(path), &key)) return false;
    FILE* cache = book_index_cache_open_read(path, &key);
    if (!cache) return false;
    epub_cache_payload_t payload;
    bool ok = fread(&payload, 1, sizeof(payload), cache) == sizeof(payload) &&
        payload.count > 0 && payload.count <= EPUB_CHAPTER_MAX &&
        payload.authored_count <= EPUB_NAV_MAX && payload.body_scanned <= 1 && payload.comic <= 1;
    if (ok) {
        book->chapters = psram(payload.count * sizeof(*book->chapters));
        ok = book->chapters != NULL;
        if (ok) book->chapter_capacity = payload.count;
    }
    for (size_t i = 0; ok && i < payload.count; ++i) {
        epub_chapter_disk_t disk;
        ok = fread(&disk, sizeof(disk), 1, cache) == 1 &&
             disk.zip_index < re_zip_entry_count(book->zip) && !(disk.flags & ~7u) &&
             !disk.reserved[0] && !disk.reserved[1] && !disk.reserved[2];
        if (!ok) break;
        book->chapters[i] = (chapter_t){ .zip_index = (int)disk.zip_index, .offset = disk.offset,
            .titled = (disk.flags & EPUB_CACHE_TITLED) != 0,
            .nav_titled = (disk.flags & EPUB_CACHE_NAV_TITLED) != 0,
            .heading_checked = (disk.flags & EPUB_CACHE_HEADING_CHECKED) != 0 };
        ok = cache_read_text(book, cache, &book->chapters[i].title);
    }
    if (ok && payload.authored_count) {
        book->navigation = psram(payload.authored_count * sizeof(*book->navigation));
        ok = book->navigation != NULL;
    }
    for (size_t i = 0; ok && i < payload.authored_count; ++i) {
        epub_nav_disk_t disk;
        ok = fread(&disk, sizeof(disk), 1, cache) == 1 && !disk.reserved;
        if (!ok) break;
        book->navigation[i] = (nav_entry_t){ .chapter = disk.chapter, .level = disk.level,
            .source_offset = disk.source_offset, .valid = 1 };
        ok = cache_read_text(book, cache, &book->navigation[i].title) &&
             cache_read_text(book, cache, &book->navigation[i].anchor);
    }
    if (ok) ok = fgetc(cache) == EOF && !ferror(cache);
    fclose(cache);
    uint32_t previous = 0;
    for (size_t i = 0; ok && i < payload.count; ++i) {
        chapter_t *chapter = &book->chapters[i];
        size_t bytes = re_zip_entry_size(book->zip, chapter->zip_index);
        ok = chapter->offset == previous && bytes <= (payload.comic ? BOOK_EPUB_FLAT_CHAPTER_LIMIT : EPUB_SPINE_STREAM_MAX) &&
             bytes <= UINT32_MAX - previous &&
             (!chapter->nav_titled || chapter->titled);
        if (ok) previous += (uint32_t)bytes;
    }
    if (ok) ok = previous == payload.total;
    for (size_t i = 0; ok && i < payload.authored_count; ++i) {
        nav_entry_t *entry = &book->navigation[i];
        bool group = entry->chapter == UINT16_MAX;
        ok = entry->valid == 1 && entry->level < RE_TOC_LEVELS &&
             (i ? entry->level <= book->navigation[i - 1].level + 1u : entry->level == 0) &&
             entry->title && entry->anchor &&
             (group ? entry->title[0] && entry->source_offset == UINT32_MAX && !entry->anchor[0] &&
                      i + 1 < payload.authored_count && book->navigation[i + 1].level > entry->level :
                      entry->chapter < payload.count && (entry->source_offset == UINT32_MAX ||
                      entry->source_offset < re_zip_entry_size(book->zip, book->chapters[entry->chapter].zip_index)));
    }
    if (!ok) {
        // 损坏或写入中断的索引必须释放两张表；随后才重建正文目录。
        // Release both partially loaded tables before rebuilding a damaged index.
        free(book->navigation); book->navigation = NULL; book->navigation_capacity = 0;
        free(book->chapters); book->chapters = NULL; book->chapter_capacity = 0;
        text_pool_free(book);
        return false;
    }
    book->count = payload.count; book->total = payload.total; book->authored_count = payload.authored_count;
    book->navigation_capacity = payload.authored_count;
    book->body_scanned = payload.body_scanned != 0;
    book->navigation_ready = book->authored_count || book->body_scanned;
    book->comic = payload.comic != 0;
    return true;
}

static void epub_cache_save(const char* source, const book_epub_t* book) {
    if (book->protection) return;
    if (book->emergency_spine) return;
    char path[112], temp[120]; book_index_cache_header_t key;
    if (!book_index_cache_prepare(source, "epub", EPUB_CACHE_VERSION, path, sizeof(path), &key)) return;
    FILE* cache = book_index_cache_open_write(path, &key, temp, sizeof(temp));
    if (!cache) return;
    epub_cache_payload_t payload = {.count = (uint32_t)book->count, .total = book->total,
                                    .authored_count = (uint32_t)book->authored_count,
                                    .body_scanned = book->body_scanned ? 1 : 0, .comic = book->comic};
    bool ok = fwrite(&payload, 1, sizeof(payload), cache) == sizeof(payload);
    for (size_t i = 0; ok && i < book->count; ++i) {
        const chapter_t *entry = &book->chapters[i];
        epub_chapter_disk_t disk = { .zip_index = (uint32_t)entry->zip_index, .offset = entry->offset,
            .flags = (entry->titled ? EPUB_CACHE_TITLED : 0) |
                     (entry->nav_titled ? EPUB_CACHE_NAV_TITLED : 0) |
                     (entry->heading_checked ? EPUB_CACHE_HEADING_CHECKED : 0) };
        ok = fwrite(&disk, sizeof(disk), 1, cache) == 1 && cache_write_text(cache, entry->title);
    }
    for (size_t i = 0; ok && i < book->authored_count; ++i) {
        const nav_entry_t *entry = &book->navigation[i];
        epub_nav_disk_t disk = { .source_offset = entry->source_offset, .chapter = entry->chapter, .level = entry->level };
        ok = fwrite(&disk, sizeof(disk), 1, cache) == 1 && cache_write_text(cache, entry->title) &&
             cache_write_text(cache, entry->anchor);
    }
    (void)book_index_cache_finish_write(cache, temp, path, ok);
}

/* ---- XML 边界与实体 / XML bounds and entities ---- */

static void *psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
static bool nav_reserve(book_epub_t *book, size_t needed) {
    if (needed <= book->navigation_capacity) return true;
    size_t cap = book->navigation_capacity ? book->navigation_capacity * 2 : 16;
    if (cap < needed) cap = needed;
    if (cap > EPUB_NAV_MAX) cap = EPUB_NAV_MAX;
    nav_entry_t *items = heap_caps_realloc(book->navigation, cap * sizeof(*items),
                                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!items) return false;
    book->navigation = items; book->navigation_capacity = cap;
    return true;
}
static bool equal(span_t s, const char *text) { return s.n == strlen(text) && !memcmp(s.p, text, s.n); }
static bool local_name(span_t s, const char *name) {
    for (size_t i = 0; i < s.n; ++i) if (s.p[i] == ':') { s.n -= i + 1; s.p += i + 1; break; }
    return equal(s, name);
}
static bool begins(const char *p, const char *end, const char *s) {
    size_t n = strlen(s); return (size_t)(end - p) >= n && !memcmp(p, s, n);
}
static const char *find_end(const char *p, const char *end, const char *marker) {
    size_t n = strlen(marker);
    while ((size_t)(end - p) >= n) { if (!memcmp(p, marker, n)) return p; ++p; }
    return NULL;
}
static bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static bool name_char(char c) { return !space(c) && c != '/' && c != '>' && c != '=' && c != '<' && c != '\'' && c != '"'; }
static bool entity(span_t s, uint32_t *cp) {
    if (equal(s, "amp")) *cp = '&';
    else if (equal(s, "lt")) *cp = '<';
    else if (equal(s, "gt")) *cp = '>';
    else if (equal(s, "quot")) *cp = '"';
    else if (equal(s, "apos")) *cp = '\'';
    else if (equal(s, "nbsp")) *cp = 160;
    else if (s.n > 1 && s.p[0] == '#') {
        size_t i = 1; unsigned base = 10;
        if (s.p[i] == 'x' || s.p[i] == 'X') { base = 16; ++i; }
        if (i == s.n) return false;
        uint32_t value = 0;
        for (; i < s.n; ++i) {
            unsigned digit = re_legacy_hex((unsigned char)s.p[i]); if (digit >= base || value > (0x10ffffu - digit) / base) return false;
            value = value * base + digit;
        }
        if (!value || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return false;
        *cp = value;
    } else return false;
    return true;
}
// 属性必须完整容纳；目录标题可在标量边界截断。/ Attributes must fit fully; navigation labels may truncate at scalar boundaries.
static bool decode(span_t s, char *out, size_t cap, bool label, bool literal) {
    size_t used = strlen(out); bool full = false;
    for (size_t i = 0; i < s.n;) {
        uint32_t cp; size_t n;
        if (!literal && s.p[i] == '&') {
            size_t end = i + 1; while (end < s.n && s.p[end] != ';' && end - i < 20) ++end;
            if (end == s.n || s.p[end] != ';' || !entity((span_t){s.p + i + 1, end - i - 1}, &cp)) return false;
            n = end - i + 1;
        } else { n = re_utf8_read_scalar(s.p + i, s.n - i, &cp); if (!n) return false; }
        i += n;
        if (!cp || (cp < 32 && cp != '\n' && cp != '\r' && cp != '\t')) return false;
        if (label && (cp == 160 || cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r')) {
            if (!used || out[used - 1] == ' ') continue;
            cp = ' ';
        }
        char bytes[4]; size_t bytes_n = re_utf8_encode_scalar(cp, bytes);
        if (full || used + bytes_n >= cap) { if (!label) return false; full = true; continue; }
        memcpy(out + used, bytes, bytes_n); used += bytes_n; out[used] = 0;
    }
    return true;
}
static bool attr_next(span_t attrs, size_t *offset, span_t *name, span_t *value) {
    if (*offset==attrs.n) return false;
    const char *at=attrs.p+*offset;
    re_markup_attr_t attr;
    re_markup_result_t result=re_markup_attr_next(&at,attrs.p+attrs.n,RE_MARKUP_XML,&attr);
    *offset=result==RE_MARKUP_INVALID?SIZE_MAX:(size_t)(at-attrs.p);
    if (result!=RE_MARKUP_ATTR) return false;
    *name=(span_t){attr.name,attr.name_len};
    *value=(span_t){attr.value,attr.value_len};
    return true;
}
static bool attribute_match(token_t t, const char *wanted, char *out, size_t cap, bool local) {
    size_t offset = 0; span_t name, value; bool found = false; out[0] = 0;
    while (attr_next(t.attrs, &offset, &name, &value)) if (local ? local_name(name, wanted) : equal(name, wanted)) {
        if (found || !decode(value, out, cap, false, false)) return false;
        found = true;
    }
    return offset != SIZE_MAX;
}
static bool attribute(token_t t, const char *wanted, char *out, size_t cap) {
    return attribute_match(t, wanted, out, cap, false);
}
static bool xml_next_part(xml_t *xml, token_t *t, bool final) {
    memset(t, 0, sizeof(*t));
    while (xml->p < xml->end && !xml->failed) {
        const char *p = xml->p;
        if (*p != '<') {
            const char *start = p; while (p < xml->end && *p != '<') ++p;
            if (!xml->depth) {
                const char *q = start; while (q < p && space(*q)) ++q;
                if (q != p) break;
            }
            t->kind = XML_TEXT; t->text = (span_t){start, (size_t)(p - start)}; t->depth = xml->depth; xml->p = p; return true;
        }
        if (begins(p,xml->end,"<!--")) {
            const char *end=re_markup_find_end(p+4,xml->end,true);
            if (end==xml->end) break;
            // 正文证明只接受两种解析器会同样跳过的无嵌套标记。
            // Prove prose only when both parsers ignore the same unambiguous markup.
            if (xml->proof && memchr(p+4,'<',(size_t)(end-p-4))) { xml->failed=true;break; }
            xml->p=end+1;continue;
        }
        if (begins(p,xml->end,"<?")) {
            const char *end=find_end(p+2,xml->end,"?>");
            if (!end) break;
            if (xml->proof && (!begins(p,end,"<?xml ") || memchr(p+2,'<',(size_t)(end-p-2)) ||
                memchr(p+2,'>',(size_t)(end-p-2)))) { xml->failed=true;break; }
            xml->p=end+2;continue;
        }
        if (begins(p, xml->end, "<![CDATA[")) {
            if (!xml->depth) break;
            const char *end = find_end(p + 9, xml->end, "]]>"); if (!end) break;
            t->kind = XML_TEXT; t->cdata = true; t->text = (span_t){p + 9, (size_t)(end - p - 9)}; t->depth = xml->depth; xml->p = end + 3; return true;
        }
        if (begins(p, xml->end, "<!DOCTYPE")) {
            if (xml->proof) {
                if (!begins(p,xml->end,"<!DOCTYPE html>")) break;
                xml->p=p+sizeof("<!DOCTYPE html>")-1;
                continue;
            }
            // 跳过声明但从不读取外部 DTD；内部实体也不展开。/ Skip declarations without loading external DTDs or expanding internal entities.
            int brackets = 0; char quote = 0; p += 9;
            while (p < xml->end) {
                char c = *p++;
                if (quote) { if (c == quote) quote = 0; continue; }
                if (c == '\'' || c == '"') quote = c;
                else if (c == '[') ++brackets;
                else if (c == ']') { if (!brackets) break; --brackets; }
                else if (c == '>' && !brackets) { xml->p = p; break; }
            }
            if (xml->p != p || quote || brackets) break;
            continue;
        }
        ++p; bool closing = p < xml->end && *p == '/'; if (closing) ++p;
        const char *name = p; while (p < xml->end && name_char(*p)) ++p;
        if (p == name) break;
        t->name = (span_t){name, (size_t)(p - name)};
        const char *attrs=p;
        p=re_markup_find_end(p,xml->end,false);
        if (p==xml->end) break;
        const char *end = p; while (end > attrs && space(end[-1])) --end;
        const bool record=!closing && (xml->palm_cut&PALM_RECORD_IMAGE) && equal(t->name,"img");
        if (record) t->empty=true;
        else if (end > attrs && end[-1] == '/') { t->empty = true; --end; }
        t->attrs = (span_t){attrs, (size_t)(end - attrs)};
        t->palm_link=!closing && !t->empty && (xml->palm_cut&PALM_FILEPOS) && equal(t->name,"a") &&
            re_html_filepos(t->attrs.p,t->attrs.n,&t->filepos);
        if (!record && !t->palm_link) {
            size_t at = 0; span_t an, av; while (attr_next(t->attrs, &at, &an, &av)) {}
            if (at == SIZE_MAX) break;
        }
        if (closing) {
            if (t->empty || t->attrs.n || (!xml->depth && !(xml->palm_cut&PALM_CUT_BEFORE))) break;
            t->kind = XML_CLOSE; t->depth = xml->depth;
            if (xml->depth) {
                span_t top = xml->stack[xml->depth - 1];
                if (top.n != t->name.n || memcmp(top.p, t->name.p, top.n)) break;
                --xml->depth;
            }
        } else {
            if (xml->depth == EPUB_XML_DEPTH) break;
            if (!xml->depth && ++xml->roots!=1 && !(xml->palm_cut&PALM_CUT_BEFORE)) break;
            t->kind = XML_OPEN; t->depth = xml->depth + 1;
            if (!t->empty) xml->stack[xml->depth++] = t->name;
        }
        xml->p = p + 1; return true;
    }
    if (final && (xml->p != xml->end || (xml->depth && !(xml->palm_cut&PALM_CUT_AFTER)) ||
        (xml->roots!=1 && !(xml->palm_cut&PALM_CUT_BEFORE)))) xml->failed = true;
    return false;
}
static bool xml_next(xml_t *xml, token_t *t) { return xml_next_part(xml,t,true); }
static void xml_reader(xml_t *xml, const char *text, size_t n) {
    memset(xml, 0, sizeof(*xml)); xml->p = text; xml->end = text + n;
    if (memchr(text, 0, n)) xml->failed = true;
    if (n >= 3 && !memcmp(text, "\xef\xbb\xbf", 3)) xml->p += 3;
}

/* ---- ZIP 路径及内容 / ZIP paths and content ---- */

static bool resolve_path(const char *base, const char *href, char out[EPUB_PATH_CAP]) {
    return re_zip_path_resolve(base, href, out);
}
enum { EPUB_BAD_RESOURCE_PATH=-2 };
static int epub_resource_index(book_epub_t *book,size_t i,const char *href) {
    const char *base=re_zip_entry_name(book->zip,book->chapters[i].zip_index);
    char path[EPUB_PATH_CAP];
    return base && resolve_path(base,href,path)?re_zip_find_compat(book->zip,path):EPUB_BAD_RESOURCE_PATH;
}

static re_font_method_t protection_at(const book_epub_t *book, int index) {
    return book->protection && index >= 0 && (size_t)index < re_zip_entry_count(book->zip)
        ? (re_font_method_t)book->protection[index] : RE_FONT_PLAIN;
}
// 文本和位图共用同一个只读归档加载入口，但保持各自预算和终止字节规则。
// Text and raster bytes use one read-only archive loader while retaining their own limits and termination rules.
static __attribute__((noinline)) esp_err_t load_entry_bytes(book_epub_t *book,int index,char **out,size_t *len,
    size_t limit,bool text) {
    *out=NULL; *len=0;
    if (index<0) return ESP_ERR_NOT_FOUND;
    if (protection_at(book,index)!=RE_FONT_PLAIN) return RE_ERR_DRM_PROTECTED;
    const size_t n=re_zip_entry_size(book->zip,index);
    if (n>limit || (!text && !n)) return ESP_ERR_INVALID_SIZE;
    char *data=psram(n+text);
    if (!data) return ESP_ERR_NO_MEM;
    const esp_err_t err=re_zip_extract(book->zip,index,data,n);
    if (err!=ESP_OK) { free(data); return err; }
    if (text) data[n]=0;
    *out=data; *len=n;
    return ESP_OK;
}
static esp_err_t load_entry(book_epub_t *book,int index,char **out,size_t *len) {
    return load_entry_bytes(book,index,out,len,BOOK_EPUB_FLAT_CHAPTER_LIMIT,true);
}
// OCF 路径相对于包根；只标记独立的 EncryptedData 资源，不读取或解密 KeyInfo。
// OCF URIs are package-relative; mark only top-level EncryptedData resources and never process KeyInfo.
static esp_err_t protection_read(book_epub_t *book) {
    int metadata = re_zip_find(book->zip, "META-INF/encryption.xml");
    if (metadata < 0) return ESP_OK;
    char *text; size_t len;
    esp_err_t err = load_entry(book, metadata, &text, &len);
    if (err != ESP_OK) return err;
    size_t count = re_zip_entry_count(book->zip);
    book->protection = psram(count);
    if (!book->protection) { free(text); return ESP_ERR_NO_MEM; }
    memset(book->protection, 0, count);
    xml_t xml; xml_reader(&xml, text, len);
    token_t t;
    bool root = false, data = false, cipher = false;
    re_font_method_t method = RE_FONT_PLAIN;
    int target = -1;
    while (xml_next(&xml, &t)) {
        if (t.kind == XML_OPEN && t.depth == 1) {
            root = local_name(t.name, "encryption");
        } else if (root && t.kind == XML_OPEN && t.depth == 2 && local_name(t.name, "EncryptedData")) {
            if (t.empty) { xml.failed = true; break; }
            data = true; method = RE_FONT_PLAIN; target = -1;
        } else if (data && t.depth == 3 && t.kind == XML_OPEN && local_name(t.name, "EncryptionMethod")) {
            char algorithm[256];
            if (method || !attribute(t, "Algorithm", algorithm, sizeof(algorithm)) || !algorithm[0]) {
                xml.failed = true; break;
            }
            method = !strcmp(algorithm, "http://www.idpf.org/2008/embedding") ? RE_FONT_IDPF :
                     !strcmp(algorithm, "http://ns.adobe.com/pdf/enc#RC") ? RE_FONT_ADOBE : RE_FONT_PROTECTED;
        } else if (data && t.depth == 3 && local_name(t.name, "CipherData")) {
            cipher = t.kind == XML_OPEN && !t.empty;
        } else if (data && cipher && t.depth == 4 && t.kind == XML_OPEN && local_name(t.name, "CipherReference")) {
            char uri[EPUB_PATH_CAP], path[EPUB_PATH_CAP];
            if (target >= 0 || !attribute(t, "URI", uri, sizeof(uri)) || strpbrk(uri, "#?") ||
                !resolve_path("", uri, path)) { xml.failed = true; break; }
            target = re_zip_find_compat(book->zip, path);
            // 无法确认资源身份时，不让加密声明在别名冲突或内存不足时悄悄失效。
            // When identity cannot be established, do not silently lose protection on ambiguous aliases or OOM.
            if (target < 0 || target == metadata || book->protection[target]) { xml.failed = true; break; }
        } else if (data && t.kind == XML_CLOSE && t.depth == 2) {
            if (target < 0) { xml.failed = true; break; }
            if (method == RE_FONT_PLAIN) method = RE_FONT_PROTECTED;
            book->protection[target] = (uint8_t)method;
            if (method == RE_FONT_IDPF || method == RE_FONT_ADOBE)
                book->obfuscation_methods |= (uint8_t)(1u << method);
            data = false;
        }
    }
    free(text);
    return root && !xml.failed ? ESP_OK : ESP_ERR_INVALID_ARG;
}

static void identifier_strip_space(char *id) {
    char *out = id;
    for (const char *p = id; *p; ++p) if (!space(*p)) *out++ = *p;
    *out = 0;
}

// IDPF 仅取 package 选定的标识；老 Adobe 书也允许明确的独立 UUID 标识。
// IDPF uses only the package-selected identifier; older Adobe books can declare a separate explicit UUID.
static void package_font_keys(book_epub_t *book, const char *text, size_t len) {
    xml_t xml; xml_reader(&xml, text, len);
    token_t t;
    char unique[EPUB_ID_CAP] = {0}, identifier[1024] = {0};
    bool want_idpf = (book->obfuscation_methods & (1u << RE_FONT_IDPF)) != 0;
    bool want_adobe = (book->obfuscation_methods & (1u << RE_FONT_ADOBE)) != 0;
    bool reading = false, chosen = false, uuid_scheme = false, value_ok = true;
    bool seen_unique = false, adobe_unique = false, adobe_ambiguous = false;
    re_font_keys_t keys = {0};
    while (xml_next(&xml, &t)) {
        if (t.kind == XML_OPEN && t.depth == 1 && local_name(t.name, "package")) {
            if (!attribute(t, "unique-identifier", unique, sizeof(unique))) unique[0] = 0;
        } else if (t.kind == XML_OPEN && t.depth == 3 && local_name(xml.stack[1], "metadata") &&
                   local_name(t.name, "identifier")) {
            char id[EPUB_ID_CAP], scheme[16];
            chosen = unique[0] && attribute(t, "id", id, sizeof(id)) && !strcmp(unique, id);
            uuid_scheme = want_adobe && attribute_match(t, "scheme", scheme, sizeof(scheme), true) && !strcasecmp(scheme, "UUID");
            if (chosen && seen_unique) return;
            if (chosen) seen_unique = true;
            value_ok = true; identifier[0] = 0; reading = !t.empty && (chosen || want_adobe);
        } else if (reading && t.kind == XML_TEXT && t.depth == 3) {
            if (value_ok) value_ok = decode(t.text, identifier, sizeof(identifier), false, t.cdata);
        } else if (reading && t.kind == XML_OPEN && t.depth > 3) {
            value_ok = false;
        } else if (reading && t.kind == XML_CLOSE && t.depth == 3) {
            reading = false;
            if (!value_ok) continue;
            identifier_strip_space(identifier);
            if (chosen && want_idpf) re_font_idpf_key(&keys, identifier);
            if (want_adobe && (chosen || uuid_scheme || !strncasecmp(identifier, "urn:uuid:", 9))) {
                re_font_keys_t candidate = {0};
                if (!re_font_adobe_key(&candidate, identifier)) continue;
                if (chosen || !keys.has_adobe) {
                    memcpy(keys.adobe, candidate.adobe, sizeof(keys.adobe));
                    keys.has_adobe = true; adobe_unique = chosen;
                } else if (memcmp(keys.adobe, candidate.adobe, sizeof(keys.adobe))) adobe_ambiguous = true;
            }
        }
    }
    if (adobe_ambiguous && !adobe_unique) keys.has_adobe = false;
    if (!xml.failed) book->font_keys = keys;
}

static bool word(const char *list, const char *needle) {
    size_t n = strlen(needle);
    while (*list) {
        while (space(*list)) ++list;
        const char *start = list; while (*list && !space(*list)) ++list;
        if ((size_t)(list - start) == n && !memcmp(start, needle, n)) return true;
    }
    return false;
}
static esp_err_t container_path(book_epub_t *book, char out[EPUB_PATH_CAP]) {
    char *text; size_t len; esp_err_t err = load_entry(book, re_zip_find_compat(book->zip, "META-INF/container.xml"), &text, &len);
    if (err != ESP_OK) return err;
    xml_t xml; xml_reader(&xml, text, len); token_t t; bool found = false, root = false;
    while (xml_next(&xml, &t)) if (t.kind == XML_OPEN) {
        if (t.depth == 1 && local_name(t.name, "container")) root = true;
        if (root && local_name(t.name, "rootfile") && !found) {
            char href[EPUB_PATH_CAP], media[80];
            if (!attribute(t, "full-path", href, sizeof(href)) || !attribute(t, "media-type", media, sizeof(media))) { xml.failed = true; break; }
            if ((!media[0] || !strcmp(media, "application/oebps-package+xml")) && href[0]) {
                if (!resolve_path("", href, out)) { xml.failed = true; break; } found = true;
            }
        }
    }
    free(text); return !xml.failed && root && found ? ESP_OK : ESP_ERR_INVALID_ARG;
}

/* ---- manifest 与 spine / Manifest and spine ---- */

static uint32_t item_hash(const char *id) {
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)id; *p; ++p)
        hash = (hash ^ *p) * 16777619u;
    return hash;
}
static int item_find(const item_t *items, const uint16_t *slots, size_t mask, const char *id) {
    size_t slot = item_hash(id) & mask;
    while (slots[slot]) {
        int index = slots[slot] - 1;
        if (!strcmp(items[index].id, id)) return index;
        slot = (slot + 1) & mask;
    }
    return -1;
}
static size_t package_child_count(const char *text, size_t len,
                                  const char *section, const char *child) {
    xml_t xml; token_t t; size_t depth = 0, count = 0;
    xml_reader(&xml, text, len);
    while (xml_next(&xml, &t)) {
        if (t.kind == XML_OPEN && local_name(t.name, section)) depth = t.depth;
        if (t.kind == XML_CLOSE && t.depth == depth) depth = 0;
        if (t.kind == XML_OPEN && depth && t.depth == depth + 1 && local_name(t.name, child)) ++count;
    }
    return xml.failed ? 0 : count;
}
static esp_err_t package_parse(book_epub_t *book, const char *opf, char ncx[EPUB_PATH_CAP],
                               char nav[EPUB_PATH_CAP], char guide[EPUB_PATH_CAP],
                               bool *recoverable) {
    char *text; size_t len; esp_err_t err = load_entry(book, re_zip_find_compat(book->zip, opf), &text, &len);
    *recoverable = false;
    if (err != ESP_OK) {
        *recoverable = err == ESP_ERR_NOT_FOUND || err == ESP_ERR_INVALID_CRC;
        return err;
    }
    if (book->obfuscation_methods) package_font_keys(book, text, len);
    size_t manifest_capacity = package_child_count(text, len, "manifest", "item");
    size_t chapter_capacity = package_child_count(text, len, "spine", "itemref");
    if (manifest_capacity > EPUB_MANIFEST_MAX || chapter_capacity > EPUB_CHAPTER_MAX) {
        free(text); return ESP_ERR_INVALID_SIZE;
    }
    if (!manifest_capacity || !chapter_capacity) {
        *recoverable = true;
        free(text); return ESP_ERR_INVALID_ARG;
    }
    re_arena_t scratch;
    re_arena_init(&scratch, RE_ARENA_BLOCK_SMALL, RE_ARENA_CHAPTER_BUDGET, RE_ARENA_READER_RESERVE);
    item_t *items = re_arena_alloc(&scratch, manifest_capacity * sizeof(*items));
    size_t slot_count = 16;
    while (slot_count < manifest_capacity * 2) slot_count *= 2;
    uint16_t *slots = re_arena_calloc(&scratch, slot_count, sizeof(*slots));
    book->chapters = psram(chapter_capacity * sizeof(*book->chapters));
    if (!items || !slots || !book->chapters) {
        re_arena_reset(&scratch); free(text); return ESP_ERR_NO_MEM;
    }
    memset(book->chapters, 0, chapter_capacity * sizeof(*book->chapters));
    book->chapter_capacity = chapter_capacity;
    size_t count = 0, manifest_depth = 0, skipped_manifest = 0, skipped_spine = 0; bool root = false;
    xml_t xml; xml_reader(&xml, text, len); token_t t;
    while (xml_next(&xml, &t)) {
        if (t.kind == XML_OPEN && t.depth == 1 && local_name(t.name, "package")) root = true;
        if (t.depth == 3 && local_name(xml.stack[1], "metadata") && !book->comic) {
            char value[32];
            if (t.kind == XML_OPEN && local_name(t.name, "meta") &&
                attribute(t, "name", value, sizeof(value)) && !strcasecmp(value, "book-type") &&
                attribute(t, "content", value, sizeof(value))) {
                book->comic = !strcasecmp(value, "comic") || !strcasecmp(value, "manga");
            } else if (t.kind == XML_TEXT && local_name(xml.stack[2], "type")) {
                span_t type = t.text;
                while (type.n && space(*type.p)) { ++type.p; --type.n; }
                while (type.n && space(type.p[type.n - 1])) --type.n;
                book->comic = (type.n == 5 && (!strncasecmp(type.p, "comic", 5) ||
                                              !strncasecmp(type.p, "manga", 5)));
            }
        }
        if (t.kind == XML_OPEN && local_name(t.name, "manifest")) manifest_depth = t.depth;
        if (t.kind == XML_CLOSE && t.depth == manifest_depth) manifest_depth = 0;
        if (t.kind != XML_OPEN || !manifest_depth || t.depth != manifest_depth + 1 || !local_name(t.name, "item")) continue;
        if (count == manifest_capacity) { err = ESP_ERR_INVALID_SIZE; break; }
        item_t *item = &items[count]; memset(item, 0, sizeof(*item));
        char href[EPUB_PATH_CAP], media[80], properties[256];
        char resolved[EPUB_PATH_CAP];
        bool id_ok = attribute(t, "id", item->id, sizeof(item->id)) && item->id[0];
        bool fields_ok = attribute(t, "href", href, sizeof(href)) && href[0] &&
            attribute(t, "media-type", media, sizeof(media)) &&
            attribute(t, "properties", properties, sizeof(properties)) && resolve_path(opf, href, resolved);
        if (!id_ok || !fields_ok) {
            if (book->recovered) { err = ESP_ERR_INVALID_ARG; break; }
            ++skipped_manifest;
            if (!id_ok) continue;
            item->invalid = true;
        } else {
            item->nav = word(properties, "nav");
            item->stylesheet = !item->nav && !strcmp(media, "text/css");
            item->ncx = !strcmp(media, "application/x-dtbncx+xml");
            item->html = !strcmp(media, "application/xhtml+xml") || !strcmp(media, "text/html");
        }
        int previous = item_find(items, slots, slot_count - 1, item->id);
        if (previous >= 0) {
            // 坏 href 也保留 ID 占位，不能把冲突伪装成单个无关坏项。
            // Reserve even a bad href's ID; a collision must not masquerade as one unrelated broken item.
            if (item->stylesheet && items[previous].stylesheet) continue;
            err = ESP_ERR_INVALID_ARG; break;
        }
        item->zip_index = fields_ok ? re_zip_find_compat(book->zip, resolved) : -1;
        size_t slot = item_hash(item->id) & (slot_count - 1);
        while (slots[slot]) slot = (slot + 1) & (slot_count - 1);
        slots[slot] = (uint16_t)(++count);
    }
    if (err == ESP_OK && (xml.failed || !root || !count)) {
        err = ESP_ERR_INVALID_ARG;
        *recoverable = true;
    }
    if (err == ESP_OK) {
        const char *html_toc = NULL;
        for (size_t i = 0; i < count; ++i) {
            const char *name = re_zip_entry_name(book->zip, items[i].zip_index);
            if (!nav[0] && items[i].nav && name && strlen(name) < EPUB_PATH_CAP) strcpy(nav, name);
            if (!ncx[0] && items[i].ncx && name && strlen(name) < EPUB_PATH_CAP) strcpy(ncx, name);
            if (!html_toc && items[i].html && !items[i].nav && name) {
                const char *base = re_zip_path_basename(name);
                static const char *const labels[] = {"toc.xhtml", "toc.html", "toc.htm",
                                                     "contents.xhtml", "contents.html", "contents.htm"};
                for (size_t j = 0; j < sizeof(labels) / sizeof(labels[0]); ++j)
                    if (!strcasecmp(base, labels[j])) { html_toc = name; break; }
            }
        }
        xml_reader(&xml, text, len); size_t spine_depth = 0; bool seen_spine = false;
        while (xml_next(&xml, &t)) {
            if (!guide[0] && t.kind == XML_OPEN && t.depth == 3 &&
                local_name(xml.stack[1], "guide") && local_name(t.name, "reference")) {
                char type[80], href[EPUB_PATH_CAP], resolved[EPUB_PATH_CAP];
                if (attribute(t, "type", type, sizeof(type)) && word(type, "toc") &&
                    attribute(t, "href", href, sizeof(href)) && resolve_path(opf, href, resolved) &&
                    re_zip_find_compat(book->zip, resolved) >= 0) strcpy(guide, resolved);
            }
            if (t.kind == XML_OPEN && local_name(t.name, "spine")) {
                if (seen_spine) { err = ESP_ERR_INVALID_ARG; break; }
                seen_spine = true; spine_depth = t.depth; char toc[EPUB_ID_CAP];
                if (!attribute(t, "toc", toc, sizeof(toc))) {
                    if (book->recovered) { err = ESP_ERR_INVALID_ARG; break; }
                    continue;
                }
                int index = item_find(items, slots, slot_count - 1, toc);
                const char *name = index >= 0 ? re_zip_entry_name(book->zip, items[index].zip_index) : NULL;
                if (name && items[index].ncx && strlen(name) < EPUB_PATH_CAP) strcpy(ncx, name);
            }
            if (t.kind == XML_CLOSE && t.depth == spine_depth) spine_depth = 0;
            if (t.kind != XML_OPEN || !spine_depth || t.depth != spine_depth + 1 || !local_name(t.name, "itemref")) continue;
            if (book->count == book->chapter_capacity) { err = ESP_ERR_INVALID_SIZE; break; }
            char id[EPUB_ID_CAP];
            bool id_ok = attribute(t, "idref", id, sizeof(id)) && id[0];
            int item_index = id_ok ? item_find(items, slots, slot_count - 1, id) : -1;
            int entry = item_index >= 0 ? items[item_index].zip_index : -1;
            if (protection_at(book, entry) != RE_FONT_PLAIN) { err = RE_ERR_DRM_PROTECTED; break; }
            if (item_index >= 0 && !items[item_index].invalid && !items[item_index].html) {
                err = ESP_ERR_NOT_SUPPORTED; break;
            }
            if (entry < 0) {
                if (book->recovered) { err = ESP_ERR_NOT_FOUND; break; }
                ++skipped_spine;
                continue;
            }
            size_t bytes = re_zip_entry_size(book->zip, entry);
            if (bytes > (book->comic ? BOOK_EPUB_FLAT_CHAPTER_LIMIT : EPUB_SPINE_STREAM_MAX) ||
                bytes > UINT32_MAX - book->total) { err = ESP_ERR_INVALID_SIZE; break; }
            chapter_t *chapter = &book->chapters[book->count]; chapter->zip_index = entry; chapter->offset = book->total;
            char fallback[EPUB_TITLE_CAP];
            snprintf(fallback, sizeof(fallback), ui_tr("第 %u 节"), (unsigned)book->count + 1);
            chapter->title = text_intern_cap(book, fallback, sizeof(fallback));
            book->total += (uint32_t)bytes; ++book->count;
        }
        if (!guide[0] && html_toc && strlen(html_toc) < EPUB_PATH_CAP) strcpy(guide, html_toc);
        if (err == ESP_OK && (xml.failed || !book->count)) {
            err = ESP_ERR_INVALID_ARG;
            *recoverable = true;
        }
    }
    if (skipped_manifest || skipped_spine)
        ESP_LOGW(TAG, "EPUB package: skipped %u invalid manifest items and %u unresolved spine items",
                 (unsigned)skipped_manifest, (unsigned)skipped_spine);
    re_arena_reset(&scratch); free(text); return err;
}

/* ---- EPUB 包恢复 / EPUB package recovery ---- */

static bool path_suffix(const char *path, const char *suffix) {
    size_t len = strlen(path), tail = strlen(suffix);
    return len >= tail && !strcasecmp(path + len - tail, suffix);
}

// 应急扫描只接受可作为包内文件访问的路径，不把可疑名称当作内容来源。
// Emergency scanning accepts only safe archive member names, never suspicious paths as content sources.
static bool package_member_path(const char *name) {
    char resolved[EPUB_PATH_CAP];
    return strlen(name) < EPUB_PATH_CAP && re_zip_path_normalize(name, false, resolved);
}

static bool find_package_file(book_epub_t *book, char opf[EPUB_PATH_CAP]) {
    for (size_t i = 0; i < re_zip_entry_count(book->zip); ++i) {
        const char *name = re_zip_entry_name(book->zip, (int)i);
        if (path_suffix(name, ".opf") && package_member_path(name)) {
            strcpy(opf, name);
            return true;
        }
    }
    return false;
}

static bool has_epub_mimetype(book_epub_t *book) {
    static const char mime[] = "application/epub+zip";
    char contents[sizeof(mime) - 1];
    int index = re_zip_find(book->zip, "mimetype");
    return index >= 0 && re_zip_entry_size(book->zip, index) == sizeof(contents) &&
        re_zip_extract(book->zip, index, contents, sizeof(contents)) == ESP_OK &&
        !memcmp(contents, mime, sizeof(contents));
}

typedef struct {
    const char *name; ///< 借用 ZIP 路径 / Borrowed ZIP path
    int index; ///< ZIP 条目编号 / ZIP entry number
} emergency_entry_t;

static int emergency_compare(const void *a, const void *b) {
    return re_zip_natural_compare(((const emergency_entry_t *)a)->name, ((const emergency_entry_t *)b)->name);
}

static bool emergency_body_path(const char *name) {
    return (path_suffix(name, ".xhtml") || path_suffix(name, ".html") || path_suffix(name, ".htm")) &&
        package_member_path(name);
}

static esp_err_t build_emergency_spine(book_epub_t *book) {
    const size_t total = re_zip_entry_count(book->zip);
    size_t count = 0;
    // 按安全正文条目数申请排序表，不让大量插图挤掉应急开书空间。
    // Size the sort table by safe body entries so illustration-heavy archives can still recover.
    for (size_t i = 0; i < total; ++i) count += emergency_body_path(re_zip_entry_name(book->zip, (int)i));
    if (!count) return ESP_ERR_NOT_FOUND;
    if (count > EPUB_CHAPTER_MAX) return ESP_ERR_INVALID_SIZE;
    re_arena_t scratch;
    re_arena_init(&scratch, RE_ARENA_BLOCK_SMALL, RE_ARENA_CHAPTER_BUDGET, RE_ARENA_READER_RESERVE);
    emergency_entry_t *entries = re_arena_alloc(&scratch, count * sizeof(*entries));
    if (!entries) return ESP_ERR_NO_MEM;
    for (size_t i = 0, n = 0; i < total; ++i) {
        const char *name = re_zip_entry_name(book->zip, (int)i);
        if (emergency_body_path(name)) entries[n++] = (emergency_entry_t){name, (int)i};
    }
    esp_err_t err;
    qsort(entries, count, sizeof(*entries), emergency_compare);

    // 旧包解析失败可能已分配部分章表；应急顺序从零开始，不覆写原书。
    // A failed package parse may own a partial spine; restart from zero without changing the book.
    free(book->chapters);
    text_pool_free(book);
    book->chapters = psram(count * sizeof(*book->chapters));
    book->count = book->total = book->chapter_capacity = 0;
    book->comic = false;
    if (!book->chapters) { err = ESP_ERR_NO_MEM; goto done; }
    book->chapter_capacity = count;
    memset(book->chapters, 0, count * sizeof(*book->chapters));
    for (size_t i = 0; i < count; ++i) {
        if (protection_at(book, entries[i].index) != RE_FONT_PLAIN) { err = RE_ERR_DRM_PROTECTED; goto done; }
        size_t bytes = re_zip_entry_size(book->zip, entries[i].index);
        if (bytes > EPUB_SPINE_STREAM_MAX || bytes > UINT32_MAX - book->total) { err = ESP_ERR_INVALID_SIZE; goto done; }
        chapter_t *chapter = &book->chapters[i];
        chapter->zip_index = entries[i].index;
        chapter->offset = book->total;
        char fallback[EPUB_TITLE_CAP];
        snprintf(fallback, sizeof(fallback), ui_tr("第 %u 节"), (unsigned)i + 1);
        chapter->title = text_intern_cap(book, fallback, sizeof(fallback));
        book->total += (uint32_t)bytes;
        ++book->count;
    }
    book->emergency_spine = true;
    err = ESP_OK;
    ESP_LOGW(TAG, "EPUB package unavailable; using %u HTML entries in filename order", (unsigned)count);
done:
    re_arena_reset(&scratch);
    return err;
}

static esp_err_t package_open(book_epub_t *book, char opf[EPUB_PATH_CAP],
                              char ncx[EPUB_PATH_CAP], char nav[EPUB_PATH_CAP], char guide[EPUB_PATH_CAP]) {
    esp_err_t err = container_path(book, opf);
    if (err != ESP_ERR_NO_MEM && err != RE_ERR_DRM_PROTECTED && !book->recovered &&
        (err != ESP_OK || re_zip_find_compat(book->zip, opf) < 0)) {
        opf[0] = 0;
        if (find_package_file(book, opf)) err = ESP_OK;
        else if (has_epub_mimetype(book)) return build_emergency_spine(book);
        else if (err == ESP_OK) err = ESP_ERR_NOT_FOUND;
    }
    if (err != ESP_OK) return err;
    int index = re_zip_find_compat(book->zip, opf);
    const char *stored = re_zip_entry_name(book->zip, index);
    if (stored && strlen(stored) < EPUB_PATH_CAP) strcpy(opf, stored);
    bool recoverable;
    err = package_parse(book, opf, ncx, nav, guide, &recoverable);
    if (err != ESP_OK && recoverable && !book->recovered && (opf[0] || has_epub_mimetype(book))) {
        ncx[0] = nav[0] = guide[0] = 0;
        err = build_emergency_spine(book);
    }
    return err;
}

/* ---- NCX 与 EPUB 3 导航 / NCX and EPUB 3 navigation ---- */

typedef enum { TOC_NAV, TOC_NCX, TOC_HTML, TOC_NAV_UNMARKED } toc_format_t;

typedef struct {
    size_t depth, label_depth, slot;
    bool label_seen, descendant;
    char href[EPUB_PATH_CAP];
    char title[EPUB_TITLE_CAP];
} nav_node_t;

typedef struct {
    text_block_t *head, *tail;
    size_t slots, targets;
    int16_t *chapter_by_zip;
} nav_builder_t;

static bool nav_is_toc(token_t t) {
    char value[128];
    if (attribute_match(t, "type", value, sizeof(value), true) && word(value, "toc")) return true;
    return attribute(t, "role", value, sizeof(value)) && word(value, "doc-toc");
}

static bool nav_unmarked(token_t t) {
    char value[128];
    return attribute_match(t, "type", value, sizeof(value), true) && !value[0] &&
           attribute(t, "role", value, sizeof(value)) && !value[0];
}

static esp_err_t nav_add(book_epub_t *book, nav_builder_t *draft, nav_node_t *node,
                         size_t depth, size_t level) {
    if (draft->slots == EPUB_NAV_MAX) return ESP_ERR_INVALID_SIZE;
    if (!nav_reserve(book, draft->slots + 1)) return ESP_ERR_NO_MEM;
    *node = (nav_node_t){ .depth = depth, .slot = draft->slots++ };
    // 解析期保留真实深度，压缩无效父节点之后才限定为六层。/ Retain the raw depth until invalid parents are removed, then cap it to six levels.
    book->navigation[node->slot] = (nav_entry_t){ .chapter = UINT16_MAX,
        .source_offset = UINT32_MAX, .level = (uint8_t)level };
    return ESP_OK;
}

static esp_err_t nav_finish(book_epub_t *book, nav_builder_t *draft, const char *path,
                            nav_node_t *node, bool *has_target) {
    size_t n = strlen(node->title);
    while (n && node->title[n - 1] == ' ') node->title[--n] = 0;
    *has_target = node->descendant;
    if (!n) return ESP_OK;
    int chapter = -1;
    char fragment[EPUB_ID_CAP] = "";
    if (node->href[0]) {
        char resolved[EPUB_PATH_CAP];
        if (!resolve_path(path, node->href, resolved)) return ESP_OK;
        int index = re_zip_find_compat(book->zip, resolved);
        if (index < 0 || (chapter = draft->chapter_by_zip[index]) < 0) return ESP_OK;
        const char *hash = strchr(node->href, '#');
        if (hash && !re_legacy_fragment_id(hash+1,fragment,sizeof(fragment),false)) return ESP_OK;
    } else if (!node->descendant) return ESP_OK;
    nav_entry_t *entry = &book->navigation[node->slot];
    entry->title = text_blocks_intern(&draft->head, &draft->tail, node->title, n);
    entry->anchor = fragment[0] ? text_blocks_intern(&draft->head, &draft->tail, fragment, strlen(fragment)) : "";
    if (!entry->title || !entry->anchor) return ESP_ERR_NO_MEM;
    entry->valid = 1;
    if (chapter >= 0) {
        entry->chapter = (uint16_t)chapter;
        ++draft->targets;
        *has_target = true;
    }
    return ESP_OK;
}

static void nav_commit(book_epub_t *book, nav_builder_t *draft) {
    uint8_t effective[EPUB_XML_DEPTH + 1] = {0};
    size_t write = 0;
    for (size_t i = 0; i < draft->slots; ++i) {
        nav_entry_t entry = book->navigation[i];
        size_t raw = entry.level;
        uint8_t shown = effective[raw];
        effective[raw + 1] = shown + entry.valid;
        if (!entry.valid) continue;
        entry.level = re_toc_bound_level(shown);
        // 第六层的纯分组无法再显示子级，不保留不可点击的空节点；其可跳项仍保留。
        // A sixth-level pure group cannot display children; omit that inert row, retaining its destinations.
        if (entry.chapter == UINT16_MAX && entry.level == RE_TOC_LEVELS - 1) continue;
        book->navigation[write++] = entry;
        if (entry.chapter == UINT16_MAX) continue;
        chapter_t *chapter = &book->chapters[entry.chapter];
        if (!chapter->nav_titled) {
            chapter->title = entry.title;
            chapter->titled = chapter->nav_titled = true;
        }
    }
    book->authored_count = write;
    book->navigation_ready = true;
    if (book->text_last) book->text_last->next = draft->head;
    else book->text_blocks = draft->head;
    if (draft->tail) book->text_last = draft->tail;
    draft->head = draft->tail = NULL;
}

// 拒绝其它 nav/pageList；只有选中的目录范围内才收集链接。/ Collect links only in the selected TOC scope, not landmarks, other navs or page lists.
static esp_err_t nav_parse_xml(book_epub_t *book, nav_builder_t *draft, nav_node_t *nodes,
                               const char *path, const char *text, size_t len, toc_format_t format) {
    xml_t xml; xml_reader(&xml, text, len);
    token_t t;
    size_t count = 0, scope = 0, candidate_count = 0, expected = 0;
    bool ncx = format == TOC_NCX;
    const char *scope_name = ncx ? "navMap" : "nav";
    // 预分配 NCX 的定长记录，使大目录不需要同时持有两份大表。/ Pre-size NCX so a large TOC need not hold two large tables at once.
    if (ncx || format == TOC_NAV_UNMARKED) {
        while (xml_next(&xml, &t)) if (t.kind == XML_OPEN) {
            if (ncx && local_name(t.name, "navPoint") && ++expected > EPUB_NAV_MAX) return ESP_ERR_INVALID_SIZE;
            if (!ncx && local_name(t.name, "nav") && nav_unmarked(t)) ++candidate_count;
        }
        if (xml.failed) return ESP_ERR_INVALID_ARG;
        if (!ncx && candidate_count != 1) return ESP_ERR_NOT_FOUND;
        if (ncx && expected && !nav_reserve(book, expected)) return ESP_ERR_NO_MEM;
        xml_reader(&xml, text, len);
    }
    bool selected = false;
    while (xml_next(&xml, &t)) {
        if (t.kind == XML_OPEN && !selected && !t.empty && local_name(t.name, scope_name) &&
            (ncx || (format == TOC_NAV && nav_is_toc(t)) || (format == TOC_NAV_UNMARKED && nav_unmarked(t)))) {
            scope = t.depth;
            selected = true;
            continue;
        }
        if (format != TOC_HTML && !scope) continue;
        if (t.kind == XML_CLOSE && t.depth == scope) { scope = 0; continue; }
        bool li = !ncx && local_name(t.name, "li");
        bool anchor = !ncx && local_name(t.name, "a");
        bool point = ncx && local_name(t.name, "navPoint");
        if (t.kind == XML_OPEN && !t.empty && (point || li || (anchor && !count))) {
            if (count == EPUB_XML_DEPTH) return ESP_ERR_INVALID_SIZE;
            nav_node_t *child = &nodes[count];
            esp_err_t err = nav_add(book, draft, child, t.depth, count);
            if (err != ESP_OK) return err;
            ++count;
            if (anchor) {
                child->label_depth = t.depth; child->label_seen = true;
                if (!attribute(t, "href", child->href, sizeof(child->href))) child->href[0] = 0;
            }
            continue;
        }
        if (!count) continue;
        nav_node_t *node = &nodes[count - 1];
        if (t.kind == XML_OPEN && !t.empty && !node->label_seen &&
            (ncx ? local_name(t.name, "navLabel") : (anchor || local_name(t.name, "span")))) {
            node->label_seen = true;
            node->label_depth = t.depth;
            if (anchor && !attribute(t, "href", node->href, sizeof(node->href))) node->href[0] = 0;
        } else if (ncx && t.kind == XML_OPEN && local_name(t.name, "content")) {
            if (!attribute(t, "src", node->href, sizeof(node->href))) node->href[0] = 0;
        }
        if (t.kind == XML_TEXT && node->label_depth &&
            !decode(t.text, node->title, sizeof(node->title), true, t.cdata)) return ESP_ERR_INVALID_ARG;
        if (t.kind == XML_CLOSE && t.depth == node->label_depth) node->label_depth = 0;
        if (t.kind == XML_CLOSE && t.depth == node->depth) {
            bool target;
            esp_err_t err = nav_finish(book, draft, path, node, &target);
            if (err != ESP_OK) return err;
            --count;
            if (count && target) nodes[count - 1].descendant = true;
        }
    }
    if (xml.failed) return ESP_ERR_INVALID_ARG;
    return draft->targets ? ESP_OK : ESP_ERR_NOT_FOUND;
}

static bool nav_label_break(unsigned tag) {
    return (tag >= RE_TAG_H1 && tag <= RE_TAG_H6) || tag == RE_TAG_BR || tag == RE_TAG_HR ||
           tag == RE_TAG_P || tag == RE_TAG_DIV || tag == RE_TAG_LI || tag == RE_TAG_TR ||
           tag == RE_TAG_BLOCKQUOTE;
}

typedef struct {
    char *out;
    size_t cap, used;
    bool gap, clipped;
} epub_label_t;

static bool epub_label_append(epub_label_t *label, const re_dom_t *dom, uint32_t id) {
    const re_node_t *node = re_dom_node(dom, id);
    const char *text = re_dom_text(dom, id);
    for (size_t i = 0; i < node->text_len;) {
        uint32_t cp;
        size_t n = re_utf8_read_scalar(text + i, node->text_len - i, &cp);
        if (!n || (cp < 32 && !space((char)cp))) return false;
        if (cp == 160 || (cp < 128 && space((char)cp))) label->gap = label->used != 0;
        else {
            if (n + label->gap >= label->cap - label->used) { label->clipped = true; break; }
            if (label->gap) label->out[label->used++] = ' ';
            memcpy(label->out + label->used, text + i, n);
            label->used += n;
            label->out[label->used] = 0;
            label->gap = false;
        }
        i += n;
    }
    return true;
}

// 按子树顺序向前，标记返回途中结束的块；隐藏节点及其子树只占一个步进。
// Walk a subtree in order and flag blocks closed while ascending; a hidden subtree takes one step.
static uint32_t epub_label_next(const re_dom_t *dom, const re_node_t *node, uint32_t root, bool *boundary) {
    if (!(node->flags & RE_NODE_HIDDEN) && node->first_child) return node->first_child;
    for (;;) {
        if (!(node->flags & RE_NODE_HIDDEN) && nav_label_break(node->tag)) *boundary = true;
        if (node->next_sibling || node->parent == root) return node->next_sibling;
        node = re_dom_node(dom, node->parent);
    }
}

// 目录内联标记不断词，块与换行形成空白。/ Inline TOC markup keeps words together; blocks and breaks add whitespace.
static bool nav_html_label(const re_dom_t *dom, uint32_t anchor, char out[EPUB_TITLE_CAP]) {
    epub_label_t label = {.out = out, .cap = EPUB_TITLE_CAP};
    for (uint32_t id = re_dom_node(dom, anchor)->first_child; id && !label.clipped;) {
        const re_node_t *node = re_dom_node(dom, id);
        bool boundary = false;
        if (!(node->flags & RE_NODE_HIDDEN)) {
            boundary = nav_label_break(node->tag);
            if (boundary) label.gap = label.used != 0;
            if (node->tag == RE_TAG_TEXT && !epub_label_append(&label, dom, id)) return false;
        }
        id = epub_label_next(dom, node, anchor, &boundary);
        if (boundary) label.gap = label.used != 0;
    }
    return label.used != 0;
}

// 旧 EPUB 的 guide 可指向非 XML HTML；使用已封装的容错 DOM，不发布坏 XML 的半棵目录。
// A legacy guide may point to non-XML HTML; use the sealed tolerant DOM, never a partial XML directory.
static esp_err_t nav_parse_legacy_html(book_epub_t *book, nav_builder_t *draft, nav_node_t *node,
                                       const char *path, const char *text, size_t len, re_arena_t *scratch) {
    re_html_t *parser = re_html_begin(scratch, RE_FRAGMENT_HTML_DETECT);
    if (!parser) return ESP_ERR_NO_MEM;
    re_dom_t *dom = NULL;
    esp_err_t err = re_html_feed(parser, (const uint8_t *)text, len);
    if (err == ESP_OK) err = re_html_finish(parser, &dom);
    if (err != ESP_OK) return err;
    uint32_t count = re_dom_count(dom);
    for (uint32_t id = 1; id < count; ++id) {
        const re_node_t *entry = re_dom_node(dom, id);
        if (entry->tag != RE_TAG_A || (entry->flags & RE_NODE_HIDDEN)) continue;
        const char *href = re_dom_attr(dom, id, "href");
        if (!href || !*href || strlen(href) >= EPUB_PATH_CAP) continue;
        err = nav_add(book, draft, node, 0, 0);
        if (err != ESP_OK) break;
        if (!nav_html_label(dom, id, node->title)) continue;
        strcpy(node->href, href);
        bool target;
        err = nav_finish(book, draft, path, node, &target);
        if (err != ESP_OK) break;
    }
    return err == ESP_OK && !draft->targets ? ESP_ERR_NOT_FOUND : err;
}

static esp_err_t navigation_parse(book_epub_t *book, const char *path, toc_format_t format) {
    int index = re_zip_find_compat(book->zip, path);
    char *text; size_t len;
    esp_err_t err = load_entry(book, index, &text, &len);
    if (err != ESP_OK) return err;
    const char *stored = re_zip_entry_name(book->zip, index);
    if (stored) path = stored;
    re_arena_t scratch;
    re_arena_init(&scratch, RE_ARENA_BLOCK_SMALL, RE_ARENA_CHAPTER_BUDGET, RE_ARENA_READER_RESERVE);
    nav_builder_t draft = {0};
    size_t count = re_zip_entry_count(book->zip);
    draft.chapter_by_zip = re_arena_alloc(&scratch, count * sizeof(*draft.chapter_by_zip));
    nav_node_t *nodes = re_arena_alloc(&scratch, EPUB_XML_DEPTH * sizeof(*nodes));
    if (!nodes || !draft.chapter_by_zip) err = ESP_ERR_NO_MEM;
    else {
        memset(draft.chapter_by_zip, 0xff, count * sizeof(*draft.chapter_by_zip));
        for (size_t i = book->count; i; --i) draft.chapter_by_zip[book->chapters[i - 1].zip_index] = (int16_t)(i - 1);
        err = nav_parse_xml(book, &draft, nodes, path, text, len, format);
        if (err == ESP_ERR_INVALID_ARG && format == TOC_HTML) {
            text_blocks_free(&draft.head, &draft.tail);
            draft.slots = draft.targets = 0;
            err = nav_parse_legacy_html(book, &draft, nodes, path, text, len, &scratch);
        }
    }
    if (err == ESP_OK) nav_commit(book, &draft);
    else {
        free(book->navigation);
        book->navigation = NULL;
        book->navigation_capacity = 0;
    }
    text_blocks_free(&draft.head, &draft.tail);
    re_arena_reset(&scratch);
    free(text);
    return err;
}

// ZIP 恢复载荷变化时递增版本；与普通 EPUB 元数据缓存隔离。
// Bump when the ZIP recovery payload changes; separate from the normal EPUB metadata cache.
#define EPUB_RECOVERY_CACHE_TAG "epub-rzip"
#define EPUB_RECOVERY_CACHE_VERSION 1U

typedef struct {
    const char *source;
    char path[112];
    book_index_cache_header_t key;
    bool ready, skip_read;
} epub_recovery_cache_t;

static FILE *epub_recovery_cache_open(void *ctx) {
    epub_recovery_cache_t *cache = ctx;
    cache->ready = book_index_cache_prepare(cache->source, EPUB_RECOVERY_CACHE_TAG,
        EPUB_RECOVERY_CACHE_VERSION, cache->path, sizeof(cache->path), &cache->key);
    return cache->ready && !cache->skip_read ? book_index_cache_open_read(cache->path, &cache->key) : NULL;
}

static void epub_recovery_cache_save(const epub_recovery_cache_t *cache, const re_zip_archive_t *zip) {
    char path[112], temp[120];
    book_index_cache_header_t key;
    if (!cache->ready || !book_index_cache_prepare(cache->source, EPUB_RECOVERY_CACHE_TAG,
        EPUB_RECOVERY_CACHE_VERSION, path, sizeof(path), &key) || key.source_size != cache->key.source_size ||
        key.modified != cache->key.modified || key.path_hash != cache->key.path_hash) return;
    FILE *file = book_index_cache_open_write(path, &key, temp, sizeof(temp));
    if (!file) return;
    bool ok = re_zip_write_epub_recovery_cache(zip, file);
    (void)book_index_cache_finish_write(file, temp, path, ok);
}

static esp_err_t epub_open_attempt(const char *path, book_epub_t **out, bool skip_recovery_cache, bool *retry) {
    book_epub_t *book = psram(sizeof(*book)); if (!book) return ESP_ERR_NO_MEM;
    memset(book, 0, sizeof(*book));
    // 内嵌字体默认开启；读设置是阅读页的事，这里只给默认值。
    // Embedded faces are on by default; reading the setting is the reader page's job.
    book->fonts_enabled = true;
    char (*paths)[EPUB_PATH_CAP] = psram(4 * EPUB_PATH_CAP);
    if (!paths) { free(book); return ESP_ERR_NO_MEM; }
    memset(paths, 0, 4 * EPUB_PATH_CAP);
    char *opf = paths[0], *ncx = paths[1], *nav = paths[2], *guide = paths[3];
    epub_recovery_cache_t cache = { .source = path, .skip_read = skip_recovery_cache };
    re_zip_epub_open_mode_t mode;
    esp_err_t err = re_zip_open_epub(path, &book->zip, &mode, epub_recovery_cache_open, &cache);
    if (err == ESP_OK) {
        book->recovered = mode != RE_ZIP_EPUB_STRICT;
        if (strlen(path) < sizeof(book->source_path)) strcpy(book->source_path, path);
    }
    if (err == ESP_OK) err = protection_read(book);
    // 有保护声明的书须重新核对 OPF 与 spine，不从采样索引信任旧的解码状态。
    // Recheck the OPF and spine when protection is declared; a sampled index cannot vouch for old decoding state.
    if (err == ESP_OK && mode == RE_ZIP_EPUB_STRICT && !book->protection && epub_cache_load(path, book)) {
        free(paths);
        *out = book;
        return ESP_OK;
    }
    if (err == ESP_OK) err = package_open(book, opf, ncx, nav, guide);
    if (err == ESP_OK) {
        if (nav[0]) (void)navigation_parse(book, nav, TOC_NAV);
        if (!book->authored_count && ncx[0]) (void)navigation_parse(book, ncx, TOC_NCX);
        if (!book->authored_count && guide[0]) (void)navigation_parse(book, guide, TOC_HTML);
        if (!book->authored_count && nav[0]) (void)navigation_parse(book, nav, TOC_NAV_UNMARKED);
        if (book->navigation) {
            if (!book->authored_count) { free(book->navigation); book->navigation = NULL; book->navigation_capacity = 0; }
            else {
                nav_entry_t *compact = heap_caps_realloc(book->navigation,
                    book->authored_count * sizeof(*book->navigation), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (compact) { book->navigation = compact; book->navigation_capacity = book->authored_count; }
            }
        }
        if (mode == RE_ZIP_EPUB_STRICT) epub_cache_save(path, book);
        else if (mode == RE_ZIP_EPUB_REBUILT) epub_recovery_cache_save(&cache, book->zip);
    }
    free(paths);
    if (err != ESP_OK) {
        // 源文件中段的改动若未触发采样失效，容器或清单读取失败后也重扫一次。
        // If a middle edit escaped the samples, retry once when container or package reading fails.
        *retry = mode == RE_ZIP_EPUB_CACHED && err != ESP_ERR_NO_MEM;
        book_epub_close(book);
        return err;
    }
    *out = book; return ESP_OK;
}

esp_err_t book_epub_open(const char *path, book_epub_t **out) {
    if (!out) return ESP_ERR_INVALID_ARG;
    *out = NULL;
    if (!path || !*path) return ESP_ERR_INVALID_ARG;
    bool retry = false;
    esp_err_t err = epub_open_attempt(path, out, false, &retry);
    if (retry) err = epub_open_attempt(path, out, true, &retry);
    // 缺目录的恢复书在进入正文前完成目录准备，首次切章不再等待整书扫描。
    // Prepare missing TOCs for recovered books before reading so the first chapter jump never scans the book.
    if (err == ESP_OK && (*out)->recovered && !(*out)->authored_count) navigation_prepare(*out);
    return err;
}

void book_epub_close(book_epub_t *book) {
    if (!book) return;
    if (!book->recovered && book->headings_dirty && book->source_path[0]) epub_cache_save(book->source_path, book);
    // 书内字体装在全局槽里，关书必须还回去，否则下一本书会读到上一本的字形。
    // Embedded faces live in global slots: closing the book must hand them back, or the next
    // book would read the previous one's glyphs.
    if (book->face_count) ttf_font_close_embedded();
    text_pool_free(book);
    re_zip_close(book->zip); free(book->css_cache); free(book->navigation);
    free(book->chapters); free(book->faces); free(book->protection); free(book);
}
// 书内字体装在全局字体槽里，换书由阅读页自己收尾；缺省的 close 也还回去。
// Embedded faces live in global font slots; the reader page closes the old book first, and
// the default close hands them back as well.
void book_epub_set_fonts_enabled(book_epub_t *book, bool on) {
    if (book) book->fonts_enabled = on;
}
const char *book_epub_font_family(const book_epub_t *book,unsigned slot) {
    if (!book || !book->fonts_enabled || !slot || slot>=TTF_FONT_SLOTS) return NULL;
    for (size_t i=0;i<book->face_count;++i) if (book->faces[i].slot==slot) return book->faces[i].family;
    return NULL;
}
bool book_epub_is_comic(const book_epub_t *book) { return book && book->comic; }
size_t book_epub_chapter_count(const book_epub_t *book) { return book ? book->count : 0; }
// 复用解析出的同一题头元素，段内换行以空格保留词边界。
// Reuse one parsed heading element, with spaces between its rendered text blocks.
static bool chapter_heading_text(const html_text_t *text, char title[EPUB_TITLE_CAP]) {
    size_t used = 0;
    for (size_t i = text->heading_first; i < text->heading_end; ++i) {
        const html_slice_block_t *span=&text->slice_blocks[i];
        if (span->end_flags&HTML_SLICE_IMAGE) continue;
        const size_t offset=span->start;
        const size_t len=html_span_end(span)-offset;
        if (!len) continue;
        if (!used && offset>=65536u) break;
        const char *label=text->utf8+offset;
        if (used && used + 1 >= EPUB_TITLE_CAP - 1) break;
        size_t room = EPUB_TITLE_CAP - 1 - used - (used != 0);
        size_t n = len < room ? len : room;
        while (n < len && n && ((unsigned char)label[n] & 0xc0) == 0x80) --n;
        if (!n) break;
        if (used) title[used++] = ' ';
        memcpy(title + used, label, n);
        used += n;
        if (n < len) break;
    }
    title[used] = 0;
    return used != 0;
}

static void chapter_heading_from_projection(book_epub_t *book, size_t i, const html_text_t *text) {
    chapter_t *chapter = &book->chapters[i];
    if (chapter->titled || chapter->heading_checked) return;
    chapter->heading_checked = true;
    chapter->heading_preview = NULL;
    char title[EPUB_TITLE_CAP];
    if (!chapter_heading_text(text, title)) return;
    const char *stored = text_intern_cap(book, title, EPUB_TITLE_CAP);
    if (stored) {
        chapter->title = stored;
        chapter->titled = book->headings_dirty = true;
    }
}

// 冷查只读一次有界前缀；不完整、未校验的输入不产生可持久化章名。
// Read a bounded prefix once; unchecked partial input must not produce a persistent title.
static void chapter_heading(book_epub_t *book, size_t i) {
    chapter_t *chapter = &book->chapters[i];
    if (chapter->titled || chapter->heading_checked || chapter->heading_probed) return;
    chapter->heading_probed = true;
    size_t size = re_zip_entry_size(book->zip, chapter->zip_index);
    if (!size || size > EPUB_SPINE_STREAM_MAX) return;
    size_t prefix = size < RE_HTML_HEADING_PREFIX_MAX ? size : RE_HTML_HEADING_PREFIX_MAX;
    char *html = psram(prefix);
    if (!html) return;
    esp_err_t err = prefix == size ? re_zip_extract(book->zip, chapter->zip_index, html, prefix)
                                   : re_zip_extract_prefix(book->zip, chapter->zip_index, html, prefix);
    char title[EPUB_TITLE_CAP];
    if (err == ESP_OK && re_html_heading_prefix((const uint8_t *)html, prefix, title, sizeof(title)) == ESP_OK && title[0]) {
        const char *stored = text_intern_cap(book, title, EPUB_TITLE_CAP);
        if (stored && prefix == size) {
            chapter->title = stored;
            chapter->heading_checked = chapter->titled = book->headings_dirty = true;
        } else if (stored) chapter->heading_preview = stored;
    }
    free(html);
}

static const char *chapter_display_title(const chapter_t *chapter) {
    return !chapter->titled && chapter->heading_preview ? chapter->heading_preview : chapter->title;
}

static bool front_matter_title(const char *title) {
    // 标题字段是指针：目录里没被写过的条目留的是空指针，这里先兜住。
    // The title field is a pointer now, and entries the parser never touched keep a null one.
    if (title == NULL) return false;
    static const char *const chinese[] = {
        "封面", "扉页", "书名页", "版权", "出版信息", "出版社", "作者信息",
        "作者简介", "关于作者", "图书信息", "书籍信息", "制作信息", NULL
    };
    static const char *const english[] = {
        "cover", "title page", "copyright", "publisher", "publication information",
        "about the author", "author information", "imprint", "colophon", NULL
    };
    while (*title == ' ' || *title == '\t') ++title;
    if (!strcmp(title, "目录") || !strcmp(title, "目次") || !strcmp(title, "简介") ||
        !strcmp(title, "内容简介") || !strcasecmp(title, "contents") ||
        !strcasecmp(title, "table of contents")) return true;
    if (!strcmp(title, "作者") || !strcmp(title, "出版") || !strcmp(title, "出版者")) return true;
    for (int i = 0; chinese[i]; ++i)
        if (!strncmp(title, chinese[i], strlen(chinese[i]))) return true;
    for (int i = 0; english[i]; ++i)
        if (!strncasecmp(title, english[i], strlen(english[i]))) return true;
    return false;
}

static bool front_matter_path(const char *path) {
    const char *name = re_zip_path_basename(path);
    static const char *const names[] = {
        "cover", "front", "titlepage", "copyright", "publisher", "imprint",
        "colophon", "bookinfo", "authorinfo", "metadata", "toc.", "nav.", "contents.", NULL
    };
    for (int i = 0; names[i]; ++i)
        if (!strncasecmp(name, names[i], strlen(names[i]))) return true;
    return false;
}

typedef struct {
    nav_entry_t *items;
    size_t count, capacity;
    // 正文标题扫描是临时的，它的字符串用一块自己的池，扫完随表一起释放。
    // The body-heading scan is temporary, so its strings get a pool of their own that is
    // released with the table.
    text_block_t *text_blocks, *text_last;
} body_headings_t;

static bool chinese_number(uint32_t cp) {
    if ((cp >= '0' && cp <= '9') || (cp >= 0xff10 && cp <= 0xff19)) return true;
    switch (cp) {
        case 0x3007: case 0x96f6: case 0x4e00: case 0x4e8c: case 0x4e09:
        case 0x56db: case 0x4e94: case 0x516d: case 0x4e03: case 0x516b:
        case 0x4e5d: case 0x5341: case 0x767e: case 0x5343: case 0x4e07:
        case 0x4e24: case 0x58f9: case 0x8d30: case 0x53c1: case 0x8086:
        case 0x4f0d: case 0x9646: case 0x67d2: case 0x634c: case 0x7396:
        case 0x62fe: case 0x4f70: case 0x4edf: return true;
        default: return false;
    }
}

static bool explicit_chapter_title(const char *title, bool heading_tag) {
    const char *p = title;
    while (*p == ' ' || *p == '\t' || !strncmp(p, "　", 3))
        p += *p == ' ' || *p == '\t' ? 1 : 3;
    if (strncmp(p, "第", 3)) return false;
    p += 3;
    while (*p == ' ' || *p == '\t' || !strncmp(p, "　", 3))
        p += *p == ' ' || *p == '\t' ? 1 : 3;
    unsigned digits = 0;
    while (*p && digits < 12) {
        uint32_t cp; size_t n = re_utf8_read_scalar(p, strlen(p), &cp);
        if (!n || !chinese_number(cp)) break;
        p += n; ++digits;
    }
    if (!digits) return false;
    while (*p == ' ' || *p == '\t' || !strncmp(p, "　", 3))
        p += *p == ' ' || *p == '\t' ? 1 : 3;
    uint32_t unit; size_t n = re_utf8_read_scalar(p, strlen(p), &unit);
    if (!n || (unit != 0x7ae0 && unit != 0x8282 && unit != 0x5377 &&
               unit != 0x56de && unit != 0x7bc7 && unit != 0x90e8 && unit != 0x96c6)) return false;
    p += n;
    size_t length = strlen(title);
    if (length > (heading_tag ? EPUB_TITLE_CAP - 1 : 96)) return false;
    // 普通段落必须像独立标题，防止“第一章说到……”被误作目录。
    // Plain paragraphs need a heading separator or a standalone chapter number.
    return heading_tag || !*p || *p == ' ' || *p == '\t' || *p == ':' ||
           !strncmp(p, "　", 3) || !strncmp(p, "：", 3) ||
           !strncmp(p, "、", 3) || *p == '-';
}

static bool pagination_numbered_title(const char *title, bool heading_tag) {
    if (explicit_chapter_title(title, heading_tag)) return true;
    const char *p = title;
    while (*p == ' ' || *p == '\t') ++p;
    if (!strncasecmp(p, "chapter", 7) && (p[7] == ' ' || p[7] == '\t')) {
        p += 7;
        while (*p == ' ' || *p == '\t') ++p;
        unsigned digits = 0;
        while (*p && ((*p >= '0' && *p <= '9') || strchr("IVXLCDMivxlcdm", *p))) {
            if (++digits > 12) break;
            ++p;
        }
        return digits && digits <= 12 && strlen(title) < (heading_tag ? EPUB_TITLE_CAP : 97) &&
            (!*p || *p == ' ' || *p == '\t' || *p == ':' || *p == '-' || *p == '.');
    }
    return false;
}

static bool authored_body_title(const book_epub_t *book, size_t chapter, const char *title,
                                size_t first, size_t last) {
    for (size_t i = first; i < last; ++i) {
        const nav_entry_t *entry = &book->navigation[i];
        if (entry->valid && entry->chapter == chapter && !front_matter_title(entry->title) &&
            !strcmp(entry->title, title)) return true;
    }
    return false;
}

static bool auxiliary_xml(token_t t) {
    if (local_name(t.name, "nav")) return true;
    char value[160];
    static const char *const attrs[] = {"epub:type", "type", "role", "id", "class"};
    static const char *const types[] = {"toc", "contents", "doc-toc", "copyright", "doc-copyright",
        "titlepage", "cover", "frontmatter", "colophon", "imprint", "dedication", "abstract"};
    for (size_t a = 0; a < sizeof(attrs) / sizeof(attrs[0]); ++a) {
        if (!attribute(t, attrs[a], value, sizeof(value))) continue;
        for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); ++i)
            if (word(value, types[i])) return true;
    }
    return false;
}

static bool body_heading_add(body_headings_t *found, size_t chapter, size_t source_offset,
                             const char *title) {
    if (found->count == EPUB_NAV_MAX) return false;
    if (found->count) {
        const nav_entry_t *last = &found->items[found->count - 1];
        if (last->chapter == chapter && !strcmp(last->title, title) &&
            source_offset >= last->source_offset && source_offset - last->source_offset < 1024)
            return true;
    }
    if (found->count == found->capacity) {
        size_t cap = found->capacity ? found->capacity * 2 : 16;
        if (cap > EPUB_NAV_MAX) cap = EPUB_NAV_MAX;
        nav_entry_t *items = heap_caps_realloc(found->items, cap * sizeof(*items),
                                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!items) return false;
        found->items = items; found->capacity = cap;
    }
    nav_entry_t *entry = &found->items[found->count++];
    memset(entry, 0, sizeof(*entry));
    entry->chapter = (uint16_t)chapter;
    entry->source_offset = (uint32_t)source_offset;
    entry->anchor = "";
    entry->valid = true;
    entry->title = text_blocks_intern(&found->text_blocks, &found->text_last,
                                      title, strlen(title));
    if (entry->title == NULL) { --found->count; return false; }
    return true;
}

static bool body_headings_scan(book_epub_t *book, body_headings_t *found) {
    for (size_t chapter = 0; chapter < book->count; ++chapter) {
        const char *chapter_path = re_zip_entry_name(book->zip, book->chapters[chapter].zip_index);
        const char *name = re_zip_path_basename(chapter_path);
        if (front_matter_path(name)) continue;
        char *html = NULL; size_t length = 0;
        if (load_entry(book, book->chapters[chapter].zip_index, &html, &length) != ESP_OK) return false;
        size_t before = found->count;
        xml_t xml; token_t t;
        xml_reader(&xml, html, length);
        size_t skipped = 0, candidate = 0, source_offset = 0;
        bool strong = false, label_ok = true, auxiliary_section = false, pending_strong = false;
        bool plain_text = false;
        size_t pending_offset = 0, link_depth = 0;
        char pending_title[EPUB_TITLE_CAP] = "";
        char title[EPUB_TITLE_CAP] = "";
        while (xml_next(&xml, &t)) {
            if (t.kind == XML_CLOSE && t.depth == link_depth) link_depth = 0;
            if (t.kind == XML_OPEN && (local_name(t.name, "head") ||
                local_name(t.name, "script") || local_name(t.name, "style") ||
                auxiliary_xml(t))) {
                if (!skipped && !t.empty) skipped = t.depth;
            }
            if (skipped) {
                if (t.kind == XML_CLOSE && t.depth == skipped) skipped = 0;
                continue;
            }
            if (t.kind == XML_OPEN && !candidate && !t.empty) {
                bool heading = local_name(t.name, "h1") || local_name(t.name, "h2") ||
                               local_name(t.name, "h3") || local_name(t.name, "h4");
                bool paragraph = local_name(t.name, "p");
                if (heading || paragraph) {
                    candidate = t.depth; strong = heading; label_ok = true; plain_text = false; link_depth = 0;
                    source_offset = (size_t)(t.name.p - html - 1); title[0] = 0;
                }
            } else if (candidate && t.kind == XML_OPEN && local_name(t.name, "a")) {
                size_t offset = 0; span_t key, value;
                while (attr_next(t.attrs, &offset, &key, &value))
                    if (equal(key, "href") && value.n) { label_ok = false; link_depth = t.depth; }
            } else if (candidate && t.kind == XML_TEXT && t.depth >= candidate) {
                if (!link_depth) for (size_t i = 0; i < t.text.n; ++i)
                    if (!space(t.text.p[i])) { plain_text = true; break; }
                if (label_ok) label_ok = decode(t.text, title, sizeof(title), true, t.cdata);
            } else if (candidate && t.kind == XML_CLOSE && t.depth == candidate) {
                size_t n = strlen(title);
                while (n && title[n - 1] == ' ') title[--n] = 0;
                if (strong && front_matter_title(title)) {
                    auxiliary_section = true;
                    pending_title[0] = 0;
                }
                bool numbered = label_ok && explicit_chapter_title(title, strong);
                // 编号列表本身不够：等到随后出现正文才收录，连续编号目录项不会互相作证。
                // Wait for following prose; consecutive numbered TOC labels cannot validate each other.
                if (numbered) {
                    pending_title[0] = 0;
                    if (strong || !auxiliary_section) {
                        strcpy(pending_title, title);
                        pending_offset = source_offset;
                        pending_strong = strong;
                    }
                } else if (!strong && plain_text && !front_matter_title(title) && pending_title[0]) {
                    if (!auxiliary_section || pending_strong) {
                        if (!body_heading_add(found, chapter, pending_offset, pending_title)) {
                            free(html); return false;
                        }
                        auxiliary_section = false;
                    }
                    pending_title[0] = 0;
                } else if (!label_ok) {
                    pending_title[0] = 0;
                }
                candidate = 0;
            }
        }
        if (xml.failed) found->count = before;
        free(html);
    }
    return true;
}

// 只缓存扫描出的标题及正文位置；每次仍用现有目录规则决定显示哪些条目。
// Cache only discovered titles and source offsets; existing navigation rules still choose what to show.
static uint32_t body_headings_spine_crc(const book_epub_t *book) {
    uint32_t crc = MZ_CRC32_INIT;
    for (size_t i = 0; i < book->count; ++i) {
        int index = book->chapters[i].zip_index;
        const char *name = re_zip_entry_name(book->zip, index);
        uint32_t info[] = {(uint32_t)re_zip_entry_size(book->zip, index), re_zip_entry_crc32(book->zip, index)};
        crc = (uint32_t)mz_crc32(crc, (const uint8_t *)info, sizeof(info));
        crc = (uint32_t)mz_crc32(crc, (const uint8_t *)name, strlen(name) + 1u);
    }
    return crc;
}

static bool body_cache_io(FILE *f, void *data, size_t len, uint32_t *crc, bool write) {
    if ((write ? fwrite(data, 1, len, f) : fread(data, 1, len, f)) != len) return false;
    *crc = (uint32_t)mz_crc32(*crc, data, len);
    return true;
}

static bool body_headings_cache_read(const book_epub_t *book, body_headings_t *found, FILE *f, uint32_t spine_crc) {
    uint32_t crc = MZ_CRC32_INIT, header[2], trailer;
    if (!body_cache_io(f, header, sizeof(header), &crc, false) ||
        header[0] != spine_crc || header[1] > EPUB_NAV_MAX) return false;
    uint32_t previous = 0;
    for (uint32_t i = 0; i < header[1]; ++i) {
        uint32_t fields[3];
        char title[EPUB_TITLE_CAP];
        if (!body_cache_io(f, fields, sizeof(fields), &crc, false)) return false;
        uint32_t chapter = fields[0], offset = fields[1], length = fields[2];
        if (chapter < previous || chapter >= book->count ||
            offset >= re_zip_entry_size(book->zip, book->chapters[chapter].zip_index) ||
            !length || length >= sizeof(title) || !body_cache_io(f, title, length, &crc, false) ||
            memchr(title, 0, length)) return false;
        title[length] = 0;
        if (!body_heading_add(found, chapter, offset, title) || found->count != i + 1u) return false;
        previous = chapter;
    }
    return fread(&trailer, sizeof(trailer), 1, f) == 1 && trailer == crc && fgetc(f) == EOF && !ferror(f);
}

static bool body_headings_cache_write(const body_headings_t *found, FILE *f, uint32_t spine_crc) {
    uint32_t crc = MZ_CRC32_INIT, header[] = {spine_crc, (uint32_t)found->count};
    if (!body_cache_io(f, header, sizeof(header), &crc, true)) return false;
    for (size_t i = 0; i < found->count; ++i) {
        const nav_entry_t *item = &found->items[i];
        uint32_t length = (uint32_t)strlen(item->title);
        uint32_t fields[] = {item->chapter, item->source_offset, length};
        if (!body_cache_io(f, fields, sizeof(fields), &crc, true) ||
            !body_cache_io(f, (void *)item->title, length, &crc, true)) return false;
    }
    return fwrite(&crc, sizeof(crc), 1, f) == 1;
}

static void body_headings_free(body_headings_t *found) {
    free(found->items);
    text_blocks_free(&found->text_blocks, &found->text_last);
    *found = (body_headings_t){0};
}

static bool body_headings_load(book_epub_t *book, body_headings_t *found) {
    char path[112], temp[120];
    book_index_cache_header_t key;
    if (!book->recovered || book->authored_count || book->count <= EPUB_BODY_SCAN_LARGE_THRESHOLD ||
        !book_index_cache_prepare(book->source_path, "epub-body", EPUB_BODY_CACHE_VERSION, path, sizeof(path), &key))
        return body_headings_scan(book, found);
    uint32_t spine_crc = body_headings_spine_crc(book);
    FILE *f = book_index_cache_open_read(path, &key);
    if (f) {
        bool hit = body_headings_cache_read(book, found, f, spine_crc);
        fclose(f);
        if (hit) return true;
        body_headings_free(found);
    }
    if (!body_headings_scan(book, found)) return false;
    f = book_index_cache_open_write(path, &key, temp, sizeof(temp));
    if (f) {
        bool ok = body_headings_cache_write(found, f, spine_crc);
        (void)book_index_cache_finish_write(f, temp, path, ok);
    }
    return true;
}

static void body_headings_prepare(book_epub_t *book) {
    if (book->body_scanned || book->authored_count) return;
    book->body_scanned = true;
    if (book->count > EPUB_BODY_SCAN_LARGE_THRESHOLD && !book->recovered) return;
    body_headings_t found = {0};
    if (!body_headings_load(book, &found)) { body_headings_free(&found); return; }
    size_t represented = 0;
    for (size_t i = 0; i < found.count; ++i) {
        nav_entry_t *entry = &found.items[i];
        if (i && found.items[i - 1].chapter == entry->chapter) continue;
        ++represented;
        chapter_t *chapter = &book->chapters[entry->chapter];
        chapter->title = text_intern_cap(book, entry->title, EPUB_TITLE_CAP);
        chapter->titled = true;
        chapter->heading_checked = true;
    }
    // 正文题头可以细分 spine，但不能删掉未识别的扉页、序言或书末。/ Body headings may subdivide the spine but must not remove unmatched front or back matter.
    size_t total = found.count + book->count - represented;
    if (found.count && total <= EPUB_NAV_MAX) {
        if (total > found.capacity) {
            nav_entry_t *grown = heap_caps_realloc(found.items, total * sizeof(*found.items),
                                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!grown) { body_headings_free(&found); return; }
            found.items = grown; found.capacity = total;
        }
        size_t read = found.count, write = total;
        for (size_t i = book->count; i; --i) {
            size_t chapter = i - 1;
            if (read && found.items[read - 1].chapter == chapter) {
                do { found.items[--write] = found.items[--read]; }
                while (read && found.items[read - 1].chapter == chapter);
            } else {
                found.items[--write] = (nav_entry_t){ .chapter = (uint16_t)chapter, .valid = 1,
                    .source_offset = UINT32_MAX, .title = "", .anchor = "" };
            }
        }
        book->navigation = found.items;
        book->authored_count = total;
        book->navigation_capacity = found.capacity;
        found.items = NULL;
        if (book->text_last) book->text_last->next = found.text_blocks;
        else book->text_blocks = found.text_blocks;
        book->text_last = found.text_last;
        found.text_blocks = found.text_last = NULL;
    }
    body_headings_free(&found);
    if (!book->recovered && book->source_path[0]) epub_cache_save(book->source_path, book);
}

static void navigation_prepare(book_epub_t *book) {
    if (!book || book->navigation_ready) return;
    body_headings_prepare(book);
    book->navigation_ready = true;
}

size_t book_epub_navigation_count(book_epub_t *book) {
    navigation_prepare(book);
    return book ? (book->authored_count ? book->authored_count : book->count) : 0;
}

size_t book_epub_navigation_chapter(book_epub_t *book, size_t position) {
    if (position >= book_epub_navigation_count(book)) return SIZE_MAX;
    if (!book->authored_count) return position;
    uint16_t chapter = book->navigation[position].chapter;
    return chapter == UINT16_MAX ? SIZE_MAX : chapter;
}

static const nav_entry_t *navigation_entry(book_epub_t *book, size_t position) {
    navigation_prepare(book);
    return book && position < book->authored_count ? &book->navigation[position] : NULL;
}

uint8_t book_epub_navigation_level(book_epub_t *book, size_t position) {
    const nav_entry_t *entry = navigation_entry(book, position);
    return entry ? entry->level : 0;
}

esp_err_t book_epub_navigation_title(book_epub_t *book, size_t position, char *buf, size_t cap) {
    if (!buf || !cap) return ESP_ERR_INVALID_ARG;
    const nav_entry_t *entry = navigation_entry(book, position);
    if (!entry || !entry->title[0]) {
        size_t chapter = book_epub_navigation_chapter(book, position);
        return chapter == SIZE_MAX ? ESP_ERR_INVALID_ARG : book_epub_chapter_title(book, chapter, buf, cap);
    }
    size_t n = strlen(entry->title);
    if (n >= cap) return ESP_ERR_INVALID_SIZE;
    memcpy(buf, entry->title, n + 1);
    return ESP_OK;
}

esp_err_t book_epub_navigation_title_cached(book_epub_t *book, size_t position, char *buf, size_t cap) {
    if (!buf || !cap) return ESP_ERR_INVALID_ARG;
    buf[0] = 0;
    if (!book || !book->navigation_ready) return ESP_ERR_NOT_FOUND;
    const nav_entry_t *entry = navigation_entry(book, position);
    if (!entry || !entry->title[0]) {
        size_t chapter = book_epub_navigation_chapter(book, position);
        if (chapter == SIZE_MAX) return ESP_ERR_INVALID_ARG;
        const chapter_t *item = &book->chapters[chapter];
        if (!item->heading_preview) return book_epub_chapter_title_cached(book, chapter, buf, cap);
        size_t n = strlen(item->heading_preview);
        if (n >= cap) return ESP_ERR_INVALID_SIZE;
        memcpy(buf, item->heading_preview, n + 1);
        return ESP_OK;
    }
    size_t n = strlen(entry->title);
    if (n >= cap) return ESP_ERR_INVALID_SIZE;
    memcpy(buf, entry->title, n + 1);
    return ESP_OK;
}

const char *book_epub_navigation_anchor(book_epub_t *book, size_t position) {
    const nav_entry_t *entry = navigation_entry(book, position);
    return entry && entry->anchor && entry->anchor[0] ? entry->anchor : NULL;
}
size_t book_epub_navigation_source_offset(book_epub_t *book, size_t position) {
    const nav_entry_t *entry = navigation_entry(book, position);
    return entry && entry->source_offset != UINT32_MAX ? entry->source_offset : SIZE_MAX;
}

esp_err_t book_epub_chapter_title(book_epub_t *book, size_t i, char *buf, size_t cap) {
    if (!book || i >= book->count || !buf || !cap) return ESP_ERR_INVALID_ARG;
    chapter_heading(book, i);
    const char *label = chapter_display_title(&book->chapters[i]);
    buf[0] = 0; size_t n = strlen(label);
    if (n >= cap) return ESP_ERR_INVALID_SIZE;
    memcpy(buf, label, n + 1); return ESP_OK;
}
esp_err_t book_epub_chapter_title_cached(const book_epub_t *book, size_t i, char *buf, size_t cap) {
    if (!book || i >= book->count || !buf || !cap) return ESP_ERR_INVALID_ARG;
    buf[0] = 0;
    if (!book->chapters[i].titled || !book->chapters[i].title[0]) return ESP_ERR_NOT_FOUND;
    size_t n = strlen(book->chapters[i].title);
    if (n >= cap) return ESP_ERR_INVALID_SIZE;
    memcpy(buf, book->chapters[i].title, n + 1);
    return ESP_OK;
}
const char *book_epub_chapter_path(const book_epub_t *book,size_t chapter) {
    return book && chapter<book->count ? re_zip_entry_name(book->zip,book->chapters[chapter].zip_index) : NULL;
}
esp_err_t book_epub_chapter_name(book_epub_t *book, size_t i, char *buf, size_t cap) {
    if (!book || i >= book->count || !buf || !cap) return ESP_ERR_INVALID_ARG;
    buf[0] = 0;
    const char *path = re_zip_entry_name(book->zip, book->chapters[i].zip_index);
    if (!path) return ESP_ERR_NOT_FOUND;
    const char *base = re_zip_path_basename(path);
    size_t n = strlen(base);
    if (n >= cap) return ESP_ERR_INVALID_SIZE;
    memcpy(buf, base, n + 1);
    return ESP_OK;
}
/* ---- 书内字体 / Embedded faces ---- */

// 普通字体及 WOFF1 原件和展开结果仍限 4 MiB。完整单字库可在额外预算内直接使用 ZIP 输出。
// Keep the 4 MiB cap for regular faces and both WOFF1 buffers. Large standalone fonts use ZIP output in place.
#define EPUB_FACE_SIZE_MAX (4u * 1024u * 1024u)
#define EPUB_LARGE_FACE_MAX (8u * 1024u * 1024u)
_Static_assert(EPUB_LARGE_FACE_MAX <= RE_ZIP_OUTPUT_MAX, "font extraction exceeds ZIP budget");

static bool font_entry_name(const char* name) {
    static const char* const exts[] = {".ttf", ".otf", ".ttc", ".otc", ".woff", ".woff2"};
    size_t n = strlen(name);
    for (size_t i = 0; i < sizeof(exts) / sizeof(exts[0]); ++i) {
        size_t e = strlen(exts[i]);
        if (n > e && !strncasecmp(name + n - e, exts[i], e)) return true;
    }
    return false;
}

static void font_stem_of(const char* name, char out[EPUB_FACE_NAME_CAP]) {
    const char* base = re_zip_path_basename(name);
    size_t n = strlen(base);
    for (size_t i = 0; i < n; ++i) {
        if (base[i] == '.') { n = i; break; }
    }
    if (n >= EPUB_FACE_NAME_CAP) n = EPUB_FACE_NAME_CAP - 1;
    memcpy(out, base, n);
    out[n] = 0;
}

// 同名只留先到的那条：样式表声明的名字比文件名主干更权威，而扫描在前。
// Keep the first entry per name: a declared name is more authoritative than a file stem, and
// the scan runs first.
static void face_add(book_epub_t* book, const char* family, const char* path, int zip_index) {
    if (!family[0] || !path[0] || book->face_count >= EPUB_FACE_MAX) return;
    re_font_method_t method = protection_at(book, zip_index);
    if (method == RE_FONT_PROTECTED || (method == RE_FONT_IDPF && !book->font_keys.has_idpf) ||
        (method == RE_FONT_ADOBE && !book->font_keys.has_adobe)) return;
    size_t size = re_zip_entry_size(book->zip, zip_index);
    if (size < 64 || size > EPUB_LARGE_FACE_MAX) return;
    if (size > EPUB_FACE_SIZE_MAX) {
        const char *ext = strrchr(path, '.');
        if (!ext || (strcasecmp(ext, ".ttf") && strcasecmp(ext, ".otf"))) return;
    }
    for (size_t i = 0; i < book->face_count; ++i) {
        if (!strcasecmp(book->faces[i].family, family)) return;
    }
    if (book->face_count == book->face_capacity) {
        size_t cap = book->face_capacity ? book->face_capacity * 2 : 4;
        if (cap > EPUB_FACE_MAX) cap = EPUB_FACE_MAX;
        epub_face_t* faces = heap_caps_realloc(
            book->faces, cap * sizeof(*faces), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
        );
        if (!faces) return;
        book->faces = faces;
        book->face_capacity = cap;
    }
    epub_face_t* face = &book->faces[book->face_count++];
    memset(face, 0, sizeof(*face));
    snprintf(face->family, sizeof(face->family), "%s", family);
    snprintf(face->path, sizeof(face->path), "%s", path);
    face->zip_index = zip_index;
    face->size = size;
}

// 按文件名认一遍包里的字体。按魔数逐条嗅探要给每个条目解压一次，代价太高，
// 所以文件名先筛；真正的字体校验交给装载时的 stb 初始化。
// Name-scan the package for faces. Sniffing magic bytes would inflate every entry, so the
// file name filters first and stb's initialisation rejects impostors at load time.
static void epub_scan_faces(book_epub_t* book) {
    book->fonts_scanned = true;
    size_t n = re_zip_entry_count(book->zip);
    for (size_t i = 0; i < n; ++i) {
        const char* name = re_zip_entry_name(book->zip, i);
        if (name == NULL || !font_entry_name(name)) continue;
        char stem[EPUB_FACE_NAME_CAP];
        font_stem_of(name, stem);
        face_add(book, stem, name, (int)i);
    }
}

// 真正把字体装进槽：解压到 PSRAM 后交给字体引擎，引擎接管这块内存。
// Load a face into a slot: inflate into PSRAM and hand it to the font engine, which takes
// ownership of the bytes.
// 装载字体前要留出来的 PSRAM。实测：插图解码单张要 384–414 KB，章节文本约 500 KB，
// 字形缓存 320 KB，再留一点周转。留不够的症状不是字体差，而是翻几页之后插图整页消失
// （诊断日志：`no PSRAM for 393408 px (free 269720)`）。
// PSRAM held back before loading a face. Measured: one illustration needs 384-414 KB to decode,
// chapter text about 500 KB, the glyph cache 320 KB, plus some slack. Being short does not show
// up as a worse face but as illustrations vanishing after a few page turns (diagnostics:
// `no PSRAM for 393408 px (free 269720)`).
#define EPUB_FACE_RESERVE (1600u * 1024u)
#define EPUB_LARGE_FACE_RESERVE (3u * 1024u * 1024u)

// 大字库只占一槽；后续小字体也不得吃掉为分页、字形表和插图留下的空间。
// Admit at most one large face. Preserve the higher layout, font-table and image reserve for later faces too.
static bool epub_has_large_face(const book_epub_t* book) {
    for (size_t i = 0; i < book->face_count; ++i)
        if (book->faces[i].slot && book->faces[i].size > EPUB_FACE_SIZE_MAX) return true;
    return false;
}

static bool epub_face_contiguous(const epub_face_t *face, size_t available, bool large_resident) {
    size_t reserve=face->size>EPUB_FACE_SIZE_MAX || large_resident ? EPUB_LARGE_FACE_RESERVE : EPUB_FACE_RESERVE;
    return face->size+reserve<=available &&
        face->size<=heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

// 只给未混淆的大 TTF 尝试分块，保留解码、工作表与分页余量。不接受改名的 WOFF、集合或 CFF。
// Chunk only plain large TTFs, keeping decoder, table and layout headroom. Reject renamed WOFF, collections and CFF.
static bool epub_face_chunkable(const book_epub_t *book,const epub_face_t *face,size_t available) {
    const char *ext=strrchr(face->path,'.');
    return face->size>EPUB_FACE_SIZE_MAX && ext && !strcasecmp(ext,".ttf") &&
        protection_at(book,face->zip_index)==RE_FONT_PLAIN && available>=EPUB_LARGE_FACE_RESERVE+2u*1024u*1024u;
}

static esp_err_t feed_font_chunk(void *ctx,const uint8_t *data,size_t n) {
    return ttf_font_chunks_push(ctx,data,n)?ESP_OK:ESP_ERR_NO_MEM;
}

static void epub_load_face(book_epub_t* book, epub_face_t* face) {
    size_t size = face->size;
    bool large_resident = epub_has_large_face(book);
    if (large_resident && size>EPUB_FACE_SIZE_MAX) return;
    const size_t available=heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t* data = epub_face_contiguous(face,available,large_resident) ?
        heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : NULL;
    if (!data) {
        if (!epub_face_chunkable(book,face,available)) return;
        ttf_font_chunks_t *chunks=ttf_font_chunks_begin(size,EPUB_LARGE_FACE_RESERVE+768u*1024u);
        if (!chunks) return;
        esp_err_t result=re_zip_extract_stream(book->zip,face->zip_index,feed_font_chunk,chunks);
        int slot=ttf_font_chunks_finish(chunks,result==ESP_OK?face->family:NULL);
        if (slot>0) face->slot=(uint8_t)slot;
        else if (result==ESP_ERR_INVALID_CRC) face->failed=true;
        return;
    }
    esp_err_t err = re_zip_extract(book->zip, face->zip_index, data, size);
    if (err != ESP_OK) {
        heap_caps_free(data);
        face->failed = err != ESP_ERR_NO_MEM;
        return;
    }
    if (!re_font_unwrap(&book->font_keys, protection_at(book, face->zip_index), data, size)) {
        heap_caps_free(data);
        face->failed = true;
        return;
    }
    // 扩展限额不适用于改名的压缩字体或集合。/ A renamed compressed face or collection cannot use the larger limit.
    if (size > EPUB_FACE_SIZE_MAX && memcmp(data, "\0\1\0\0", 4) && memcmp(data, "OTTO", 4)) {
        heap_caps_free(data);
        face->failed = true;
        return;
    }
    if (!memcmp(data, "wOFF", 4)) {
        size_t reserve = large_resident ? EPUB_LARGE_FACE_RESERVE : EPUB_FACE_RESERVE;
        size_t expanded;
        err = re_woff1_size(data, size, EPUB_FACE_SIZE_MAX, &expanded);
        uint8_t *sfnt = NULL;
        if (err == ESP_OK) {
            size_t available = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (available >= expanded + reserve + RE_WOFF1_WORK_BUDGET)
                sfnt = heap_caps_malloc(expanded, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            err = sfnt ? re_woff1_unpack(data, size, sfnt, expanded, reserve) : ESP_ERR_NO_MEM;
        }
        heap_caps_free(data);
        if (err != ESP_OK) {
            if (sfnt) heap_caps_free(sfnt);
            face->failed = err != ESP_ERR_NO_MEM;
            return;
        }
        data = sfnt;
        size = expanded;
    }
    int slot = ttf_font_open_mem(data, size, face->family);
    if (slot <= 0) {
        // 引擎在失败时已经释放了这块内存，这里不能再碰。
        // The engine already freed the bytes on failure; they must not be touched again.
        face->failed = true;
        ESP_LOGW(TAG, "embedded face %s rejected (%u KB)", face->family, (unsigned)(size / 1024));
        return;
    }
    face->slot = (uint8_t)slot;
    ESP_LOGI(TAG, "embedded face %s -> slot %d (%u KB)", face->family, slot,
             (unsigned)(size / 1024));
}

#define EPUB_FACE_MASK_COUNT (1u << EPUB_FACE_MAX)
#define EPUB_FACE_MASK_WORD_BITS 32u
_Static_assert(EPUB_FACE_MAX <= 32u / HTML_FONT_CANDIDATE_BITS,
               "font candidates must fit in one packed list");

typedef struct {
    book_epub_t* book;
    // 下标为此前候选的集合；只有集合里的字体全部不可用，当前字体才有需求。
    // Index by the set of preceding candidates; all of them must be unavailable for this demand.
    uint32_t prefixes[EPUB_FACE_MAX][EPUB_FACE_MASK_COUNT / EPUB_FACE_MASK_WORD_BITS];
    unsigned order[EPUB_FACE_MAX];
    unsigned seen;
} epub_font_plan_t;

static uint8_t epub_face_id(void* ctx, const char* family, size_t len) {
    const epub_font_plan_t* plan = ctx;
    if (len == 0 || len >= EPUB_FACE_NAME_CAP) return 0;
    for (size_t i = 0; i < plan->book->face_count; ++i) {
        const epub_face_t* face = &plan->book->faces[i];
        if (!face->failed && strlen(face->family) == len && !strncasecmp(face->family, family, len))
            return (uint8_t)(i + 1);
    }
    return 0;
}

static void epub_note_faces(void* ctx, uint32_t candidates) {
    epub_font_plan_t* plan = ctx;
    unsigned prefix = 0;
    for (; candidates; candidates >>= HTML_FONT_CANDIDATE_BITS) {
        unsigned index = (candidates & HTML_FONT_CANDIDATE_MASK) - 1u;
        if (!plan->order[index]) plan->order[index] = ++plan->seen;
        plan->prefixes[index][prefix / EPUB_FACE_MASK_WORD_BITS] |=
            UINT32_C(1) << (prefix % EPUB_FACE_MASK_WORD_BITS);
        if (plan->book->faces[index].slot) break;
        prefix |= 1u << index;
    }
}

static bool epub_face_needed(const epub_font_plan_t* plan, size_t index, unsigned unavailable) {
    if (!plan->order[index]) return false;
    // 枚举不可用集合的子集，最多 256 种，不依赖章节文字或标签数量。
    // Enumerate subsets of the unavailable faces, at most 256 regardless of chapter size.
    for (unsigned prior = unavailable;; prior = (prior - 1u) & unavailable) {
        if (plan->prefixes[index][prior / EPUB_FACE_MASK_WORD_BITS] &
            (UINT32_C(1) << (prior % EPUB_FACE_MASK_WORD_BITS))) return true;
        if (!prior) return false;
    }
}

// 优先让较小的当前候选占用 PSRAM；候选失败时才考虑同一段的下一套字体。
// Admit smaller eligible faces first; a run's fallback only competes once its preferred faces fail.
static void epub_admit_faces(const epub_font_plan_t* plan, size_t resident) {
    book_epub_t* book = plan->book;
    unsigned unavailable = 0;
    while (resident < TTF_FONT_SLOTS - 1u) {
        size_t best = book->face_count;
        size_t free_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        bool large_resident = epub_has_large_face(book);
        unsigned original = unavailable;
        for (size_t i = 0; i < book->face_count; ++i) {
            const epub_face_t* face = &book->faces[i];
            if (face->slot || (unavailable & (1u << i)) || !epub_face_needed(plan, i, unavailable)) continue;
            if (large_resident && face->size>EPUB_FACE_SIZE_MAX) { unavailable|=1u<<i; continue; }
            if (!epub_face_contiguous(face,free_bytes,large_resident) && !epub_face_chunkable(book,face,free_bytes)) {
                ESP_LOGW(TAG, "face %s needs %u KB; PSRAM left is short of the reserve",
                         face->family, (unsigned)(face->size / 1024));
                unavailable |= 1u << i;
                continue;
            }
            if (best == book->face_count || face->size < book->faces[best].size ||
                (face->size == book->faces[best].size && plan->order[i] < plan->order[best])) best = i;
        }
        // 先重扫刚解锁的回退项，再用 PSRAM；它们可能比当前候选更小。
        // Rescan newly unblocked fallbacks before spending PSRAM: they may be smaller than the current choice.
        if (unavailable != original) continue;
        if (best == book->face_count) return;
        epub_load_face(book, &book->faces[best]);
        if (book->faces[best].slot) ++resident;
        else unavailable |= 1u << best;
    }
}

static void epub_bind_faces(void *ctx,uint8_t slots[HTML_FONT_CANDIDATE_MASK+1u]) {
    const epub_font_plan_t *plan=ctx;
    size_t resident=0;
    for (size_t i=0;i<plan->book->face_count;++i) resident+=plan->book->faces[i].slot!=0;
    epub_admit_faces(plan,resident);
    for (size_t i=0;i<plan->book->face_count;++i) slots[i+1u]=plan->book->faces[i].slot;
}

static uint8_t epub_face_slot(void* ctx, const char* family, size_t len) {
    const epub_font_plan_t* plan = ctx;
    uint8_t id = epub_face_id(ctx, family, len);
    return id ? plan->book->faces[id - 1u].slot : 0;
}

static const char* css_find_key(const char* at, const char* end, const char* key) {
    size_t n = strlen(key);
    for (const char* p = at; p + n < end; ++p) {
        if (strncasecmp(p, key, n)) continue;
        const char* q = p + n;
        while (q < end && space(*q)) ++q;
        if (q < end && *q == ':') return q + 1;
    }
    return NULL;
}

static void css_trim_copy(const char* at, const char* end, char* out, size_t cap) {
    while (at < end && (space(*at) || *at == '"' || *at == '\'')) ++at;
    while (end > at && (space(end[-1]) || end[-1] == '"' || end[-1] == '\'')) --end;
    size_t n = (size_t)(end - at);
    if (n >= cap) n = cap - 1;
    memcpy(out, at, n);
    out[n] = 0;
}

static bool css_declaration(const char* at, const char* end, const char* key,
                            char* out, size_t cap) {
    const char* value = css_find_key(at, end, key);
    if (value == NULL) return false;
    const char* stop = value;
    while (stop < end && *stop != ';') ++stop;
    css_trim_copy(value, stop, out, cap);
    return out[0] != 0;
}

// src 可以是 local(...) 与 url(...) 的列表，取第一个 url。
// A src is a list of local(...) and url(...) entries; take the first url.
static bool css_first_url(const char* src, char* out, size_t cap) {
    for (const char* at = src; *at; ++at) {
        if (strncasecmp(at, "url(", 4)) continue;
        const char* close = strchr(at + 4, ')');
        if (close == NULL) return false;
        css_trim_copy(at + 4, close, out, cap);
        if (out[0] != 0) return true;
        at = close;
    }
    return false;
}

// @font-face 的解析缓冲。四个数组加起来 1.4 KB，而 chapter_css 自己的 1.2 KB 还压在同一个
// 栈帧下面，两条一起就把开书路径的栈吃掉一大截；放 PSRAM。
// Parse buffers for @font-face. The four arrays are 1.4 KB, and chapter_css's own 1.2 KB sits
// below them in the same stack, so the pair eats a large slice of the open path's stack; they
// live in PSRAM instead.
typedef struct {
    char family[EPUB_FACE_NAME_CAP];
    char src[EPUB_FACE_SRC_CAP];
    char url[EPUB_PATH_CAP];
    char path[EPUB_PATH_CAP];
} face_scratch_t;

// 从一份样式表里挑出 @font-face 的名字与来源。url 相对样式表自身解析，所以每份文件
// 都要在拼接前单独处理，不能等合并成一大块再找。
// Pick the family name and source out of each @font-face. A url resolves against its own
// stylesheet, so every file is handled before the CSS is concatenated.
static void css_add_faces(book_epub_t* book, const char* css_path, const char* css, size_t len) {
    face_scratch_t* sc = heap_caps_malloc(sizeof(*sc), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (sc == NULL) return;
    const char* end = css + len;
    for (const char* at = css; at + 10 <= end;) {
        const char* face = NULL;
        for (const char* p = at; p + 10 <= end; ++p) {
            if (!strncasecmp(p, "@font-face", 10)) { face = p; break; }
        }
        if (face == NULL) break;
        const char* open = memchr(face + 10, '{', (size_t)(end - face - 10));
        if (open == NULL) break;
        const char* shut = memchr(open + 1, '}', (size_t)(end - open - 1));
        if (shut == NULL) break;
        at = shut + 1;

        sc->family[0] = sc->src[0] = sc->url[0] = 0;
        if (!css_declaration(open + 1, shut, "font-family", sc->family, sizeof(sc->family))) continue;
        if (!css_declaration(open + 1, shut, "src", sc->src, sizeof(sc->src))) continue;
        if (!css_first_url(sc->src, sc->url, sizeof(sc->url))) continue;   // 只有 local(...)，不是内嵌字体
        if (!resolve_path(css_path, sc->url, sc->path)) continue;
        int index = re_zip_find_compat(book->zip, sc->path);
        if (index >= 0) face_add(book, sc->family, sc->path, index);
    }
    free(sc);
}

// <link> 的解析缓冲。1.2 KB 压在解析循环的每一轮上，而 css_add_faces 就在下面被调用，
// 两条叠加正是开书路径的栈大头；放 PSRAM。
// Parse buffers for <link>. 1.2 KB rides on every loop iteration and css_add_faces is called
// right below it, so the pair is the open path's stack hog; they live in PSRAM.
typedef struct {
    char rel[80];
    char href[EPUB_PATH_CAP];
    char type[80];
    char path[EPUB_PATH_CAP];
} css_link_scratch_t;

static size_t path_depth(const char *path) {
    char canonical[EPUB_PATH_CAP];
    size_t depth = 0;
    if (path && re_zip_path_normalize(path, false, canonical))
        for (const char *p = canonical; *p; ++p) if (*p == '/') ++depth;
    return depth;
}

// 合并样式前将 url 相对样式表解析，再编码为相对正文的路径，不能误用正文目录。
// Resolve stylesheet URLs before merging, then encode paths relative to the chapter.
static char *css_rebase_urls(const char *css, size_t len, const char *base,
                             const char *chapter, size_t cap, size_t *out_len) {
    char *out = psram(cap), *paths = psram(2 * EPUB_PATH_CAP);
    if (!out || !paths) { free(out); free(paths); return NULL; }
    size_t used = 0, i = 0, depth = path_depth(chapter);
    char quote = 0;
    bool comment = false;
    while (i < len) {
        if (!quote && !comment && i + 4 <= len && !strncasecmp(css + i, "url(", 4) &&
            (!i || !(isalnum((unsigned char)css[i - 1]) || css[i - 1] == '_' || css[i - 1] == '-'))) {
            size_t at = i + 4;
            while (at < len && space(css[at])) ++at;
            char q = at < len && (css[at] == '\'' || css[at] == '"') ? css[at++] : 0;
            size_t start = at;
            while (at < len && (q ? css[at] != q : css[at] != ')')) ++at;
            size_t stop = at;
            if (q && at < len) ++at;
            while (at < len && space(css[at])) ++at;
            while (stop > start && space(css[stop - 1])) --stop;
            size_t n = stop - start;
            if (at < len && css[at] == ')' && n && n < EPUB_PATH_CAP) {
                memcpy(paths, css + start, n); paths[n] = 0;
                if (resolve_path(base, paths, paths + EPUB_PATH_CAP)) {
                    const char *resolved = paths + EPUB_PATH_CAP;
                    size_t need = 7 + 3 * depth;
                    for (const unsigned char *p = (const unsigned char *)resolved; *p; ++p)
                        need += *p <= 32 || *p == '%' || *p == '\'' || *p == '"' || *p == '#' ? 3 : 1;
                    if (need > cap - used) goto fail;
                    memcpy(out + used, "url('", 5); used += 5;
                    for (size_t d = 0; d < depth; ++d) {
                        memcpy(out + used, "../", 3); used += 3;
                    }
                    static const char digits[] = "0123456789ABCDEF";
                    for (const unsigned char *p = (const unsigned char *)resolved; *p; ++p) {
                        if (*p <= 32 || *p == '%' || *p == '\'' || *p == '"' || *p == '#') {
                            out[used++] = '%'; out[used++] = digits[*p >> 4]; out[used++] = digits[*p & 15];
                        } else out[used++] = (char)*p;
                    }
                    memcpy(out + used, "')", 2); used += 2;
                    i = at + 1;
                    continue;
                }
            }
        }
        if (used == cap) goto fail;
        char c = css[i++]; out[used++] = c;
        if (comment) {
            if (c == '/' && i >= 2 && css[i - 2] == '*') comment = false;
        } else if (quote) {
            if (c == '\\' && i < len) {
                if (used == cap) goto fail;
                out[used++] = css[i++];
            } else if (c == quote) quote = 0;
        } else if (c == '/' && i < len && css[i] == '*') comment = true;
        else if (c == '\'' || c == '"') quote = c;
    }
    free(paths); *out_len = used; return out;
fail:
    free(paths); free(out); return NULL;
}

static int css_link_index(book_epub_t *book,const char *path,const char *begin,const char *end,css_link_scratch_t *sc) {
    while (end>begin && space(end[-1])) --end;
    if (end>begin && end[-1]=='/') --end;
    token_t t={.attrs={begin,(size_t)(end-begin)}};
    if (!attribute(t,"rel",sc->rel,sizeof(sc->rel)) || !attribute(t,"href",sc->href,sizeof(sc->href)) ||
        !attribute(t,"type",sc->type,sizeof(sc->type)) || !sc->href[0] ||
        (!word(sc->rel,"stylesheet") && strcasecmp(sc->type,"text/css")) || !resolve_path(path,sc->href,sc->path)) return -1;
    const int index=re_zip_find_compat(book->zip,sc->path);
    const size_t n=index>=0?re_zip_entry_size(book->zip,index):0;
    return n && n<=EPUB_CSS_FILE_MAX?index:-1;
}

static bool css_append_entry(book_epub_t *book, int index, const char *chapter_path,
                             char **css, size_t *css_len) {
    const char *css_path = re_zip_entry_name(book->zip, index);
    size_t n = re_zip_entry_size(book->zip, index);
    if (!css_path || !n || n > EPUB_CSS_FILE_MAX || protection_at(book, index) != RE_FONT_PLAIN) return true;
    if (*css_len >= EPUB_CSS_MAX || n >= EPUB_CSS_MAX - *css_len) return false;
    char *next = heap_caps_realloc(*css, *css_len + n + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!next) return false;
    *css = next;
    if (re_zip_extract(book->zip, index, *css + *css_len, n) != ESP_OK) return false;
    css_add_faces(book, css_path, *css + *css_len, n);
    size_t rebased_len = 0;
    char *rebased = css_rebase_urls(*css + *css_len, n, css_path,
        chapter_path, EPUB_CSS_MAX - *css_len - 1, &rebased_len);
    if (!rebased) return false;
    next = heap_caps_realloc(*css, *css_len + rebased_len + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!next) { free(rebased); return false; }
    *css = next;
    memcpy(*css + *css_len, rebased, rebased_len);
    *css_len += rebased_len;
    (*css)[(*css_len)++] = '\n';
    free(rebased);
    return true;
}

// 仅提取章节引用的本地样式，超过预算的 CSS 忽略但不阻断正文；同深度且样式表序列一致时复用跨章缓存。
// 顺便把 @font-face 记进字体表：样式表已经解压到手上，再单独读一遍是浪费。
// Load bounded in-book stylesheets; oversized CSS never blocks chapter text, and matching stylesheet
// sequences at the same directory depth reuse the cross-chapter cache. The same pass records @font-face
// entries because the stylesheet is already in hand.
static char *chapter_css(book_epub_t *book,const char *chapter_path,const int *links,size_t link_count,
    size_t *css_len,bool *borrowed) {
    if (!book->fonts_scanned) epub_scan_faces(book);
    if (!link_count) return NULL;
    const size_t depth=path_depth(chapter_path);
    if (book->css_cache && book->css_cache_depth==depth && book->css_cache_link_count==link_count &&
        !memcmp(book->css_cache_links,links,link_count*sizeof(links[0]))) {
        *css_len=book->css_cache_len;
        *borrowed=true;
        return book->css_cache;
    }
    char *css=NULL;
    bool complete=link_count<=EPUB_CSS_CACHE_LINKS_MAX;
    for (size_t k=0;k<link_count;++k) {
        if (!css_append_entry(book,links[k],chapter_path,&css,css_len)) complete=false;
    }
    if (complete && css && *css_len > 0 && *css_len <= EPUB_CSS_CACHE_MAX) {
        free(book->css_cache);
        book->css_cache = css;
        book->css_cache_len = *css_len;
        book->css_cache_depth = depth;
        memcpy(book->css_cache_links, links, link_count * sizeof(links[0]));
        book->css_cache_link_count = link_count;
        *borrowed = true;
        return book->css_cache;
    }
    return css;
}

/* ---- XHTML 的有界旧书位验证 / Bounded XHTML legacy-position verification ---- */

typedef enum {
    PROSE_INVALID, PROSE_HTML, PROSE_HEAD, PROSE_TITLE, PROSE_META, PROSE_BODY, PROSE_DIV,
    PROSE_BLOCK, PROSE_INLINE, PROSE_BREAK, PROSE_STYLE, PROSE_LINK, PROSE_IMAGE,
} prose_tag_t;

typedef struct {
    html_prose_size_t text;
    const char *expected;
    book_epub_t *book;
    const re_doc_t *record_source;
    uint32_t palm_start,palm_end;
    size_t fragment, css_bytes, image_bytes;
    span_t anchor;
    size_t source, landing, start, link_start, link_source, href_len, expected_len;
    book_epub_prose_site_fn site;
    void *site_ctx;
    char href[HTML_LINK_HREF_MAX];
    uint8_t sheet_count, image_count;
    const book_prose_windows_t *windows;
    const book_prose_headings_t *headings;
    char *title;
    re_legacy_fold_t fold;
    bool in_anchor, note_link, filepos_link, identity, cp1252, kf8;
} prose_projection_t;

static prose_tag_t prose_tag(span_t name, uint8_t *heading) {
    static const char *const tags[] = {"html", "head", "title", "meta", "body", "div", "p"};
    static const char *const inline_tags[] = {"span", "em", "strong", "b", "i", "u", "s", "small", "sub", "sup", "a"};
    for (unsigned i = 0; i < sizeof(tags) / sizeof(*tags); ++i)
        if (equal(name, tags[i])) return (prose_tag_t)(PROSE_HTML + i);
    if (name.n == 2 && name.p[0] == 'h' && name.p[1] >= '1' && name.p[1] <= '6') {
        *heading = (uint8_t)(name.p[1] - '0');
        return PROSE_BLOCK;
    }
    if (equal(name, "br")) return PROSE_BREAK;
    if (equal(name, "style")) return PROSE_STYLE;
    if (equal(name,"link")) return PROSE_LINK;
    if (equal(name,"img")) return PROSE_IMAGE;
    for (unsigned i = 0; i < sizeof(inline_tags) / sizeof(*inline_tags); ++i)
        if (equal(name, inline_tags[i])) return PROSE_INLINE;
    return PROSE_INVALID;
}

static bool prose_tag_allowed(prose_tag_t tag, prose_tag_t parent, bool empty,bool linked_image) {
    switch (tag) {
    case PROSE_HTML: return !parent && !empty;
    case PROSE_HEAD: case PROSE_BODY: return parent == PROSE_HTML && !empty;
    case PROSE_LINK: case PROSE_META: return parent==PROSE_HEAD && empty;
    case PROSE_TITLE: case PROSE_STYLE: return parent==PROSE_HEAD && !empty;
    case PROSE_DIV: case PROSE_BLOCK: return parent == PROSE_BODY || parent == PROSE_DIV;
    case PROSE_IMAGE: return empty && parent>=PROSE_BODY && (parent<=PROSE_BLOCK || (parent==PROSE_INLINE && linked_image));
    case PROSE_BREAK: case PROSE_INLINE:
        return (tag != PROSE_BREAK || empty) && parent >= PROSE_BODY && parent <= PROSE_INLINE;
    default: return false;
    }
}

// 只证明不改变正文投影的展示属性。禁实体、转义、注释和 at-rule，避免两种词法解释不同的声明边界。
// Prove presentation-only properties. Exclude entities, escapes, comments and at-rules so both lexers agree on declaration boundaries.
static bool prose_css_declarations(const char *at,const char *end) {
    static const char *const safe[]={"color","text-align","text-indent","text-decoration","font-style",
        "font-weight","font-size","line-height","margin-top","margin-bottom"};
    re_css_property_token_t prop;
    while (re_css_decl_next(&at,end,true,&prop)) {
        unsigned i=0;
        while (i<sizeof(safe)/sizeof(*safe) && !re_css_eq(prop.name,safe[i])) ++i;
        if (i==sizeof(safe)/sizeof(*safe)) return false;
    }
    return true;
}

static bool prose_paint_css(span_t css,bool sheet) {
    const char *at=css.p,*end=at+css.n;
    for (const char *p=at;p<end;++p)
        if (strchr("&\\/@\"'()[]",*p) || (!sheet && (*p=='{' || *p=='}'))) return false;
    if (!sheet) return prose_css_declarations(at,end);
    re_css_rule_token_t rule;
    while (re_css_rule_next(&at,end,true,&rule)) {
        const char *start=rule.body.ptr,*last=start+rule.body.len;
        if (memchr(rule.prefix.ptr,'}',rule.prefix.len) || memchr(start,'{',rule.body.len) ||
            !prose_css_declarations(start,last)) return false;
    }
    return true;
}

typedef struct { char *at; size_t left; } prose_input_t;
static esp_err_t read_prose_prefix(void *ctx,const uint8_t *data,size_t len) {
    prose_input_t *input=ctx;
    if (len>input->left) len=input->left;
    memcpy(input->at,data,len);
    input->at+=len; input->left-=len;
    return ESP_OK;
}

static bool raster_signature(const uint8_t *bytes,size_t n,bool *png);
// 只核验本包中的完整样式及栅格资源，不构造旧 CSS 缓存或预解码图片。
// Verify complete in-package style and raster bytes without populating the legacy CSS cache or decoding pixels.
static bool prose_resource(prose_projection_t *proof,int index,bool image) {
    size_t *used=image?&proof->image_bytes:&proof->css_bytes;
    const size_t remaining=(image?2u*1024u*1024u:EPUB_CSS_MAX)-*used;
    const size_t cap=image?512u*1024u:EPUB_CSS_FILE_MAX;
    const size_t limit=remaining<cap?remaining:cap;
    if (image) {
        const size_t len=re_zip_entry_size(proof->book->zip,index);
        if (!len || len>limit || protection_at(proof->book,index)!=RE_FONT_PLAIN) return false;
        char prefix[12];
        prose_input_t head={prefix,sizeof(prefix)};
        bool png;
        // 不保留整张图，但完整流仍必须校验长度与 CRC。/ Keep only the signature, but require full stream length and CRC validation.
        if (re_zip_extract_stream(proof->book->zip,index,read_prose_prefix,&head)!=ESP_OK ||
            !raster_signature((const uint8_t *)prefix,sizeof(prefix)-head.left,&png)) return false;
        *used+=len;
        return true;
    }
    char *bytes;
    size_t len;
    if (load_entry_bytes(proof->book,index,&bytes,&len,limit,true)!=ESP_OK) return false;
    const bool valid=prose_paint_css((span_t){bytes,len},true);
    free(bytes);
    *used+=len;
    return valid;
}

typedef enum { PROSE_COMIC_ATTRS=-1, PROSE_PLAIN_ATTRS, PROSE_AUTHORED_ATTRS, PROSE_NOTE_ATTRS } prose_attr_policy_t;

static bool prose_attrs(token_t t, prose_tag_t tag, span_t *id, span_t *href,prose_attr_policy_t policy) {
    size_t at = 0;
    span_t name, value;
    bool type=false;
    while (attr_next(t.attrs, &at, &name, &value)) {
        if (memchr(value.p, '\f', value.n)) return false;
        if (tag==PROSE_LINK) {
            if (equal(name,"href") && !href->p) *href=value;
            else if (equal(name,"rel") && equal(value,"stylesheet") && !id->p) *id=value;
            else if (equal(name,"type") && equal(value,"text/css") && !type) type=true;
            else return false;
        } else if (tag==PROSE_IMAGE) {
            if (equal(name,"src") && !href->p) *href=value;
            else if (!equal(name,"alt") && (policy==PROSE_COMIC_ATTRS || (!equal(name,"width") && !equal(name,"height")))) return false;
        } else if (equal(name, "id") || equal(name, "xml:id") || equal(name, "name")) {
            if (id->p || tag < PROSE_BODY || !value.n || value.n > HTML_ANCHOR_ID_MAX ||
                re_legacy_auxiliary_label(value.p, value.n)) return false;
            *id = value;
        } else if (equal(name, "href") && equal(t.name, "a")) {
            if (href->p) return false;
            *href = value;
        } else if (equal(name, "class")) {
            if (re_legacy_auxiliary_label(value.p, value.n)) return false;
        } else if (policy==PROSE_NOTE_ATTRS && equal(t.name,"a") &&
                   ((equal(name,"epub:type") && equal(value,"noteref")) ||
                    (equal(name,"role") && equal(value,"doc-noteref")))) {
            continue;
        } else if (policy>=PROSE_AUTHORED_ATTRS && equal(name,"style") && tag>=PROSE_BODY && tag<=PROSE_INLINE) {
            if (!prose_paint_css(value,false)) return false;
        } else if (equal(name, "lang") || equal(name, "xml:lang") ||
                   (tag==PROSE_STYLE && equal(name,"type") && equal(value,"text/css")) ||
                   (tag == PROSE_HTML && (equal(name, "xmlns") || begins(name.p, name.p + name.n, "xmlns:"))) ||
                   (tag == PROSE_META && equal(name, "charset"))) {
            continue;
        } else return false;
    }
    return at!=SIZE_MAX && (tag!=PROSE_LINK || (id->p && href->p)) && (tag!=PROSE_IMAGE || href->n);
}

static bool prose_heading(const book_epub_t *book,size_t fragment,const char *title) {
    return pagination_numbered_title(title,false) || authored_body_title(book,fragment,title,0,book->authored_count);
}

static bool prose_block(prose_projection_t *p,uint32_t flags) {
    html_prose_size_t *out = &p->text;
    p->fold.pending = false;
    if (!p->fold.active) return true;
    if (out->count == HTML_TEXT_MAX_BLOCKS) return false;
    const size_t n=out->len-p->start;
    // 在已证明的块边界拒绝旧章题，不再回头扫描整份投影。/ Reject legacy titles at proven block boundaries, without rescanning the full projection.
    if (p->title && n<EPUB_TITLE_CAP) {
        if (p->expected) memcpy(p->title,p->expected+p->start,n);
        p->title[n]=0;
        if (p->book) {
            if (prose_heading(p->book,p->fragment,p->title)) return false;
        } else {
            const uint32_t hash=re_legacy_hash(2166136261u,p->title,n);
            for (unsigned i=0;i<p->headings->count;++i) if (hash==p->headings->hashes[i]) return false;
        }
    }
    if (p->windows && !p->windows->block(p->windows->ctx,(uint32_t)p->start,(uint32_t)out->len|flags)) return false;
    ++out->count;
    p->fold.active = false;
    return true;
}

static bool prose_text(prose_projection_t *p,span_t s,size_t consumed,const char **tail,bool marker) {
    const bool cp1252=p->cp1252 && !marker;
    html_prose_size_t *out = &p->text;
    for (size_t at = 0; at < s.n;) {
        uint32_t cp;
        const size_t n=re_legacy_scalar_next(s.p+at,s.n-at,tail!=NULL,cp1252,&cp);
        if (n==SIZE_MAX) { *tail=s.p+at; return true; }
        if (!n) return false;
        if (n==1 && cp1252) cp=re_html_cp1252((uint8_t)cp);
        at += n;
        const bool active=p->fold.active;
        char scalar[5];
        size_t prefix;
        const size_t bytes=re_legacy_fold_scalar(&p->fold,out->count!=0,cp,scalar,&prefix);
        if (!bytes) continue;
        // 原地写出预检不得越过已读范围，历史证明仍使用同一折叠规则。/ Preflight enforces the in-place frontier; historical proof uses the same folding rules.
        const size_t next=out->len+bytes;
        if ((!p->cp1252 && next>consumed+at) ||
            (p->expected && (next>p->expected_len || memcmp(p->expected+out->len,scalar,bytes)))) return false;
        if (!active) p->start=out->len+prefix;
        if (p->windows) {
            if (next>RE_LEGACY_BODY_BYTES || !p->windows->append(p->windows->ctx,scalar,bytes)) return false;
            if (p->title && next-p->start<EPUB_TITLE_CAP) {
                const size_t text_start=active?0:prefix;
                memcpy(p->title+out->len+text_start-p->start,scalar+text_start,bytes-text_start);
            }
        }
        out->len=next;
    }
    return true;
}

static bool prose_string_room(const prose_projection_t *p, size_t length) {
    return length <= HTML_STRING_MAX - p->text.strings_len;
}

static bool prose_close_anchor(prose_projection_t *p) {
    html_prose_size_t *out = &p->text;
    p->in_anchor = false;
    size_t n = p->href_len;
    p->href_len = 0;
    if (!n) return true;
    if (out->len <= p->link_start) return !p->identity;
    if (out->link_count == HTML_LINK_MAX || !prose_string_room(p,n)) return false;
    if (p->site && !p->site(p->site_ctx,p->filepos_link?BOOK_EPUB_SITE_FILEPOS:BOOK_EPUB_SITE_LINK,p->link_source,p->href,n,p->link_start,out->len)) return false;
    ++out->link_count;
    out->strings_len += n;
    return true;
}

// Palm 只放行可验证的本章片段或记录落点；EPUB 还可引用包内真实条目。
// Palm admits only provable local fragments or record positions; EPUB also permits exact package entries.
// 包内路径使用与脚注相同的相对解析器；不以归一/大小写别名代替目录里的实际资源。
// Use the same relative resolver as the footnote path; normalized aliases must not stand in for actual entry names.
static bool prose_href(const prose_projection_t *p,span_t href) {
    char uri[HTML_LINK_HREF_MAX],path[EPUB_PATH_CAP];
    if (href.n>=sizeof(uri) || memchr(href.p,'&',href.n)) return false;
    memcpy(uri,href.p,href.n); uri[href.n]=0;
    const char *hash=strchr(uri,'#');
    if (hash && !re_legacy_fragment_id(hash+1,path,HTML_ANCHOR_ID_MAX,true)) return false;
    if (hash==uri) return true;
    book_epub_t *book=p->book;
    if (!book) return p->kf8 && !hash && begins(href.p,href.p+href.n,"kindle:pos:fid:") && p->text.link_count<32;
    const char *base=re_zip_entry_name(book->zip,book->chapters[p->fragment].zip_index);
    if (!base || !resolve_path(base,uri,path)) return false;
    const int index=re_zip_find(book->zip,path);
    return index>=0 && protection_at(book,index)==RE_FONT_PLAIN;
}

typedef struct {
    xml_t xml;
    char (*names)[6];
    int resources[64];
    uint32_t targets[8];
    unsigned targets_used;
    size_t resources_used;
    uint8_t roles[EPUB_XML_DEPTH+1];
    uint8_t tail;
    bool head,body;
} prose_walk_t;

static bool prose_queue(prose_projection_t *p,prose_walk_t *w,span_t name,bool image) {
    char href[EPUB_PATH_CAP];
    if (!p->book || !name.n || name.n>=sizeof(href) || memchr(name.p,'&',name.n) ||
        w->resources_used==sizeof(w->resources)/sizeof(w->resources[0])) return false;
    memcpy(href,name.p,name.n); href[name.n]=0;
    const int index=epub_resource_index(p->book,p->fragment,href);
    if (index<0) return false;
    // 回调期间只记条目下标；源流校验后再读取 CSS 或图片，不重入归档。/ Queue indices; read CSS and art only after source verification, without reentering the archive.
    w->resources[w->resources_used++]=image?~index:index;
    return true;
}

static bool prose_walk(prose_projection_t *p,prose_walk_t *walk,const char *source,size_t base,bool final) {
    const bool comic=p->book && p->book->comic;
    xml_t *xml=&walk->xml;
    for (;;) {
        const char *before = xml->p;
        const bool in_style=walk->roles[xml->depth]==PROSE_STYLE;
        token_t t;
        bool have = xml_next_part(xml,&t,final);
        const char *at = !have ? xml->p : t.kind == XML_TEXT ? t.text.p : t.name.p - (t.kind == XML_OPEN ? 1 : 2);
        if (xml->failed || (in_style && before!=at)) return false;
        if (!have) break;
        const size_t raw=base+(size_t)(at-source);
        if (t.kind == XML_TEXT) {
            if (t.cdata) return false;
            const bool partial=!final && xml->p==xml->end;
            if (in_style) {
                if (partial) { xml->p=at; break; }
                if (!prose_paint_css(t.text,true)) return false;
            } else if (!walk->tail && walk->roles[t.depth] >= PROSE_BODY) {
                if (!prose_text(p,t.text,raw,partial?&xml->p:NULL,false)) return false;
                if (partial) break;
            } else if (walk->roles[t.depth] != PROSE_TITLE) {
                for (size_t i = 0; i < t.text.n; ++i) if (!space(t.text.p[i])) return false;
            }
            continue;
        }
        // 旧词法要求 `/` 紧邻 `>`；不猜测空元素之后的段落和链接范围。
        // The historical lexer requires `/` immediately before `>`; do not infer following scopes for other spellings.
        uint8_t heading = 0;
        prose_tag_t tag = prose_tag(t.name, &heading);
        const bool record_image=tag==PROSE_IMAGE && p->record_source;
        if (t.empty && !record_image && xml->p[-2]!='/') return false;
        // 在真实 MOBI6 切口处，旧正文只投影本段；缺失的外壳不产字、不产节点。
        // MOBI6 projects each actual cut independently; missing envelope tags add neither text nor nodes.
        if (xml->palm_cut&PALM_CUT_BEFORE) {
            if (!t.depth) {
                if (walk->roles[1]==PROSE_HTML || (walk->tail && (walk->tail!=PROSE_BODY || tag!=PROSE_HTML)) ||
                    (tag!=PROSE_BODY && tag!=PROSE_HTML)) return false;
                walk->tail=(uint8_t)tag;
                continue;
            }
            if (t.kind==XML_OPEN && t.depth==1) {
                if (walk->roles[1]==PROSE_HTML) return false;
                if (tag!=PROSE_HTML) walk->roles[0]=PROSE_BODY;
            }
        }
        if (walk->tail) return false;
        if ((xml->palm_cut&PALM_CUT_AFTER) && t.empty && equal(t.name,"mbp:pagebreak")) {
            if (t.attrs.n) return false;
            walk->tail=PROSE_BREAK;
            tag=PROSE_BREAK;
        }
        if (!tag || ((tag==PROSE_STYLE || tag==PROSE_LINK || tag==PROSE_IMAGE) &&
            (!p->identity || (!p->book && !record_image))) ||
            (t.kind == XML_OPEN && !prose_tag_allowed(tag,walk->roles[t.depth-1],t.empty,p->windows && p->href_len))) return false;
        if (t.kind==XML_OPEN && (tag==PROSE_STYLE || tag==PROSE_LINK) && ++p->sheet_count>32) return false;
        if (t.kind == XML_OPEN) {
            if (tag == PROSE_HEAD) { if (walk->head || walk->body) return false; walk->head = true; }
            if (tag == PROSE_BODY) { if (walk->body) return false; walk->body = true; }
            if (!t.empty) {
                walk->roles[t.depth]=(uint8_t)tag;
                if (walk->names) {
                    if (t.name.n>sizeof(*walk->names)) return false;
                    char *name=walk->names[t.depth-1];
                    memcpy(name,t.name.p,t.name.n);
                    xml->stack[t.depth-1].p=name;
                }
            }
        }
        // 记录锚点插在段标记之前；有未结束的段外正文时，会落在换行符的另一侧。
        // Record anchors precede the opening tag, so loose preceding text would land before the block separator.
        if (!p->book && p->identity && t.kind==XML_OPEN && tag==PROSE_BLOCK && p->fold.active) return false;
        if ((tag == PROSE_BLOCK || tag == PROSE_DIV || tag == PROSE_BREAK) && !prose_block(p,0)) return false;
        if (p->identity && heading) return false;
        const bool anchor_tag = tag == PROSE_INLINE && equal(t.name, "a");
        if (t.kind != XML_OPEN) {
            if (anchor_tag && !prose_close_anchor(p)) return false;
            continue;
        }
        span_t id = {0}, href = {0};
        // 漫画只验证无自定义尺寸的独立原图，不把旧整页图的规则套到作者排版上。
        // Prove only a standalone comic raster without authored sizing; do not apply the full-page art policy to markup.
        if (comic && (tag==PROSE_LINK || tag==PROSE_STYLE)) return false;
        const prose_attr_policy_t attrs=comic?PROSE_COMIC_ATTRS:p->book && p->identity && !p->expected?PROSE_NOTE_ATTRS:
            p->identity?PROSE_AUTHORED_ATTRS:PROSE_PLAIN_ATTRS;
        char uri[RE_LEGACY_MOBI_LINK_CAP];
        if (t.palm_link) {
            unsigned i=0;
            while (i<walk->targets_used && walk->targets[i]!=t.filepos) ++i;
            if (i==walk->targets_used) {
                if (i==sizeof(walk->targets)/sizeof(*walk->targets)) return false;
                walk->targets[walk->targets_used++]=t.filepos;
            }
            href=(span_t){uri,re_legacy_mobi_link_uri(uri,t.filepos,t.filepos>=p->palm_start && t.filepos<p->palm_end)};
        } else if (!record_image && !prose_attrs(t,tag,&id,&href,attrs)) return false;
        if (tag==PROSE_LINK) {
            if (!prose_queue(p,walk,href,false)) return false;
            continue;
        }
        if (tag == PROSE_HEAD || tag == PROSE_TITLE || tag == PROSE_META || tag == PROSE_STYLE) continue;
        if (tag==PROSE_IMAGE) {
            // 栅格图沿用独立的 U+FFFC 块；图链只在能核对热区范围的窗口路径中接收。
            // Keep the raster's U+FFFC block; admit linked art only in the window path that proves hit bounds.
            if ((p->in_anchor && (!p->windows || !p->href_len || p->note_link)) || ++p->image_count>32 || !prose_block(p,0)) return false;
            const size_t start=p->text.len+(p->text.count!=0);
            char uri[RE_LEGACY_RECORD_URI_CAP];
            int record=-1;
            if (record_image) {
                record=re_html_image_record(p->record_source,t.attrs.p,t.attrs.n,uri);
                if (record<0) return false;
                href=(span_t){uri,strlen(uri)};
            }
            if (p->expected || p->windows) {
                if (record>=0) {
                    if (walk->resources_used==sizeof(walk->resources)/sizeof(walk->resources[0])) return false;
                    walk->resources[walk->resources_used++]=record;
                } else if (!prose_queue(p,walk,href,true)) return false;
                if (!p->site || !p->site(p->site_ctx,BOOK_EPUB_SITE_IMAGE,raw,href.p,href.n,start,start+3)) return false;
            }
            if (raw==p->source) p->landing=start;
            if (!prose_text(p,(span_t){"\xef\xbf\xbc",3},base+(size_t)(xml->p-source)-3,NULL,true) || !prose_block(p,HTML_SLICE_IMAGE)) return false;
            continue;
        }
        const size_t off = p->text.len + (!p->fold.active && p->text.count != 0);
        if (anchor_tag) {
            if (p->in_anchor || (href.n && (t.empty || (p->expected && !p->site))) ||
                (p->identity && href.p && !t.palm_link && !prose_href(p,href))) return false;
            p->in_anchor = !t.empty;
            p->filepos_link=t.palm_link;
            // 只有保留原标签文字的脚注可直接沿用坐标；旧图标会生成正文中不存在的字节。
            // Authored note labels retain their coordinates; legacy icons can synthesize bytes absent from the body.
            p->note_link = p->windows && href.n && re_legacy_image_noteref(t.attrs.p,t.attrs.p+t.attrs.n,href.p,href.n);
            p->link_start = off;
            p->link_source = raw;
            p->href_len = href.n < sizeof(p->href) ? href.n : sizeof(p->href);
            // 滑动窗回收已读标签；只有请求站点证明的调用者需要保留 href。
            // The rolling window discards consumed tags; only a site proof needs to retain the href.
            if (p->site && p->href_len) memcpy(p->href,href.p,p->href_len);
        }
        // Palm 旧流程把目标 ID 插在源标签前：仅对段标签开始证明等价。
        // The old Palm path inserts a synthetic ID before the source tag. Prove equality at paragraph starts only.
        if (!p->book && p->identity && id.n &&
            (begins(id.p,id.p+id.n,"mobi-") || begins(id.p,id.p+id.n,"kf8-"))) return false;
        if (((p->book || !p->identity || tag==PROSE_BLOCK) && raw==p->source) ||
            (id.n && id.n==p->anchor.n && !memcmp(id.p,p->anchor.p,id.n))) {
            if ((p->expected || p->identity) && p->landing != SIZE_MAX) return false;
            p->landing = off;
        }
        if (id.n) {
            if (p->site && !p->site(p->site_ctx,BOOK_EPUB_SITE_ID,raw,id.p,id.n,off,off)) return false;
            if (p->text.anchor_count == HTML_ANCHOR_MAX || !prose_string_room(p,id.n)) return false;
            ++p->text.anchor_count;
            p->text.strings_len += id.n;
        }
    }
    if (!final) return true;
    if (xml->depth && (walk->roles[1]!=PROSE_HTML || xml->depth>2 ||
        (xml->depth==2 && walk->roles[2]!=PROSE_BODY))) return false;
    return (walk->body || walk->roles[0]==PROSE_BODY) && prose_block(p,0);
}

#ifdef MOGO_EPUB_TEST_PROSE
static bool prose_read(prose_projection_t *p,const char *source,size_t len) {
    prose_walk_t walk={0};
    xml_reader(&walk.xml,source,len);
    walk.xml.proof=true;
    return prose_walk(p,&walk,source,0,true);
}

bool book_epub_verify_prose_bytes(const char *source,size_t len,const char *expected,size_t bytes,
    const char *id,size_t source_offset,size_t *landing) {
    if (!source || !expected || !bytes || (id && (!*id || source_offset!=SIZE_MAX))) return false;
    const bool exact=id || source_offset!=SIZE_MAX;
    prose_projection_t proof={.expected=expected,.expected_len=bytes,.anchor={id,id?strlen(id):0},
        .source=source_offset,.landing=SIZE_MAX};
    if (!prose_read(&proof,source,len) || proof.text.len!=bytes ||
        (exact && proof.landing>=bytes)) return false;
    if (landing) *landing=exact?proof.landing:0;
    return true;
}
#endif

// 保留不完整标记与字符尾部，不物化章源。/ Retain incomplete markup and scalar tails, without materializing chapter source.
#define PROSE_WINDOW_MAX (48u*1024u)
typedef struct {
    prose_projection_t *proof;
    prose_walk_t walk;
    html_window_t window;
    size_t base,left;
    esp_err_t rejected;
} prose_stream_t;

static esp_err_t prose_window(void *ctx,const char *data,size_t len,bool final,size_t *used) {
    prose_stream_t *s=ctx;
    if (!s->base && !final && len<3) return ESP_OK;
    xml_t *xml=&s->walk.xml;
    xml->p=data; xml->end=data+len;
    if (!s->base && begins(xml->p,xml->end,"\xef\xbb\xbf")) {
        // Windows-1252 中相同的三字节是正文，不声明 UTF-8 身份。/ Those three bytes are text in Windows-1252, not a UTF-8 BOM.
        if (s->proof->cp1252) return ESP_ERR_NOT_SUPPORTED;
        xml->p+=3;
    }
    if (!prose_walk(s->proof,&s->walk,data,s->base,final)) return ESP_ERR_NOT_SUPPORTED;
    *used=(size_t)(xml->p-data);
    s->base+=*used;
    return ESP_OK;
}

static esp_err_t feed_prose(void *ctx,const uint8_t *data,size_t len) {
    prose_stream_t *s=ctx;
    if (len>s->left) return ESP_ERR_INVALID_SIZE;
    s->left-=len;
    if (!s->rejected) {
        s->rejected=memchr(data,0,len)?ESP_ERR_NOT_SUPPORTED:
            html_window_push(&s->window,data,len,PROSE_WINDOW_MAX,prose_window,s);
        if (s->rejected==ESP_ERR_INVALID_SIZE) s->rejected=ESP_ERR_NOT_SUPPORTED;
    }
    // 文法拒绝后仍读完，让传输错误或损坏 CRC 优先返回。/ Drain grammar rejections so transport errors or a corrupt CRC still win.
    return ESP_OK;
}

static esp_err_t end_prose(void *ctx) {
    prose_stream_t *s=ctx;
    if (s->left) return ESP_ERR_INVALID_SIZE;
    if (s->rejected) return s->rejected;
    return html_window_push(&s->window,NULL,0,PROSE_WINDOW_MAX,prose_window,s);
}

// 仅证明明确段首，不将标签、实体或字符内部的旧位置近似成跳转。
// Prove real paragraph starts; never approximate interior tags, entities or characters as jumps.
static esp_err_t __attribute__((cold)) prose_filepos_target(const re_doc_t *doc,uint32_t absolute) {
    char uri[RE_LEGACY_MOBI_LINK_CAP];
    re_legacy_mobi_link_uri(uri,absolute,false);
    size_t fragment;
    uint32_t offset,node;
    if (!re_doc_link_target(doc,uri,&fragment,&offset)) return ESP_ERR_NOT_SUPPORTED;
    re_arena_t target;
    re_arena_init(&target,RE_ARENA_BLOCK_SMALL,RE_ARENA_CHAPTER_BUDGET,RE_ARENA_READER_RESERVE);
    re_html_slice_t slice={0};
    esp_err_t err=re_html_find_slice(doc,fragment,NULL,offset,&target,&slice,&node);
    if (err==ESP_OK) {
        const re_node_t *p=re_dom_node(slice.dom,node);
        if (p->tag!=RE_TAG_P || p->flags&(RE_NODE_HIDDEN|RE_NODE_TAIL_OPEN) || !p->first_child)
            err=ESP_ERR_NOT_SUPPORTED;
    }
    re_arena_reset(&target);
    return err==ESP_ERR_NOT_FOUND?ESP_ERR_NOT_SUPPORTED:err;
}

static esp_err_t __attribute__((cold)) stream_prose(const re_doc_t *doc,size_t fragment,prose_projection_t *proof) {
    const re_doc_ops_t *ops=doc->ops;
    const size_t count=ops->count(doc->state);
    if (fragment>=count || doc->hybrid) return ESP_ERR_NOT_SUPPORTED;
    const book_prose_windows_t *windows=proof->windows;
    char title[EPUB_TITLE_CAP];
    book_epub_t *book=doc->format==RE_DOC_EPUB?doc->state:NULL;
    if (book) {
        if (fragment>=book->count || (windows && book->comic)) return ESP_ERR_NOT_SUPPORTED;
        if ((windows || proof->expected) && !front_matter_path(re_zip_entry_name(book->zip,book->chapters[fragment].zip_index)))
            proof->title=title;
    } else {
        if (doc->format!=RE_DOC_MOBI6 && doc->format!=RE_DOC_KF8) return ESP_ERR_NOT_SUPPORTED;
        proof->kf8=doc->format==RE_DOC_KF8;
        proof->cp1252=ops->kind(doc->state)==RE_FRAGMENT_HTML_CP1252;
        if (proof->headings && proof->headings->count) proof->title=title;
    }
    proof->book=book;
    if (doc->format==RE_DOC_MOBI6 && ops->verify_image_record) proof->record_source=doc;
    proof->fragment=fragment;
    proof->identity=true;
    const uint32_t start=ops->offset(doc->state,fragment);
    const uint32_t end=fragment+1<count?ops->offset(doc->state,fragment+1):ops->total(doc->state);
    const bool large=proof->windows || (!proof->expected && !proof->anchor.n && proof->source==SIZE_MAX);
    if (end<=start || end-start>(large?RE_LEGACY_BODY_BYTES:BOOK_PROSE_IDENTITY_BYTES)) return ESP_ERR_NOT_SUPPORTED;
    char names[EPUB_XML_DEPTH][6];
    prose_stream_t input={.proof=proof,.walk.names=names,.walk.xml.proof=true,.left=end-start};
    if (doc->format==RE_DOC_MOBI6) {
        input.walk.xml.palm_cut=(fragment?PALM_CUT_BEFORE:0)|(fragment+1<count?PALM_CUT_AFTER:0)|
            (proof->record_source?PALM_RECORD_IMAGE:0)|(windows?PALM_FILEPOS:0);
        proof->palm_start=start;proof->palm_end=end;
    }
    esp_err_t err;
    if (proof->windows) {
        const re_html_slice_input_t observer={feed_prose,end_prose,&input};
        err=re_html_walk_observed(doc,fragment,&observer,proof->windows->visit,proof->windows->ctx);
    } else {
        err=ops->stream(doc->state,fragment,feed_prose,&input);
        if (err==ESP_OK) err=end_prose(&input);
    }
    free(input.window.data);
    for (unsigned i=0;err==ESP_OK && i<input.walk.targets_used;++i) err=prose_filepos_target(doc,input.walk.targets[i]);
    for (size_t i=0;err==ESP_OK && i<input.walk.resources_used;++i) {
        const int entry=input.walk.resources[i];
        if (!book) err=ops->verify_image_record(doc->state,(unsigned)entry,&proof->image_bytes);
        else if (!prose_resource(proof,entry<0?~entry:entry,entry<0)) err=ESP_ERR_NOT_SUPPORTED;
    }
    return err;
}

esp_err_t book_walk_prose(const re_doc_t *doc,size_t fragment,const book_prose_windows_t *windows) {
    prose_projection_t proof={.source=SIZE_MAX,.landing=SIZE_MAX,.windows=windows,
        .headings=windows->headings,.site=windows->site,.site_ctx=windows->ctx};
    return stream_prose(doc,fragment,&proof);
}

esp_err_t book_verify_prose(const re_doc_t *doc,size_t fragment,const char *id,
    size_t source,size_t *landing,const char *expected,size_t bytes,book_epub_prose_site_fn site,void *ctx,const book_prose_headings_t *headings) {
    const size_t id_len=id?strlen(id):0;
    if (id_len>HTML_ANCHOR_ID_MAX) return ESP_ERR_NOT_FOUND;
    prose_projection_t proof={.anchor={id,id_len},.source=source,.landing=SIZE_MAX,
        .expected=expected,.expected_len=bytes,.site=site,.site_ctx=ctx,.headings=headings};
    const esp_err_t err=stream_prose(doc,fragment,&proof);
    if (err!=ESP_OK) return err;
    if ((expected && proof.text.len!=bytes) ||
        (proof.book && proof.book->comic && (proof.image_count!=1 || proof.text.len!=3))) return ESP_ERR_NOT_SUPPORTED;
    if (landing) {
        if (!id && source==SIZE_MAX) proof.landing=proof.text.len;
        else if (proof.landing>=proof.text.len) return ESP_ERR_NOT_FOUND;
        *landing=proof.landing;
    }
    return ESP_OK;
}

// 样式预读只复制旧规则需要的标签与内嵌样式，不保留正文。两个扫描器各保留自己的词法尾部。
// The styling prepass copies only historical link tags and inline sheets, never body markup. Each lexer retains its own suffix.
#define EPUB_STYLE_TOKEN_MAX (64u*1024u)
typedef struct {
    book_epub_t *book;
    size_t chapter;
    const char *path;
    html_styles_t sheet;
    html_window_t link;
    css_link_scratch_t *scratch;
    int *links;
    size_t count,cap;
    esp_err_t rejected;
} epub_chapter_read_t;

static esp_err_t link_window(void *ctx,const char *data,size_t len,bool final,size_t *used) {
    (void)final;
    epub_chapter_read_t *r=ctx;
    const char *at=data,*end=data+len;
    while (at<end) {
        const char *p=memchr(at,'<',(size_t)(end-at));
        at=p?p:end;
        if (end-at<5) break;
        if (strncasecmp(at,"<link",5)) { ++at; continue; }
        const char *close=memchr(at+5,'>',(size_t)(end-at-5));
        if (!close) break;
        if (!r->scratch) {
            r->scratch=psram(sizeof(*r->scratch));
            if (!r->scratch) return ESP_ERR_NO_MEM;
        }
        int index=css_link_index(r->book,r->path,at+5,close,r->scratch);
        at=close+1;
        if (index<0) continue;
        if (r->count==r->cap) {
            const size_t cap=r->cap?r->cap*2u:16u;
            int *links=heap_caps_realloc(r->links,cap*sizeof(*links),MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!links) return ESP_ERR_NO_MEM;
            r->links=links; r->cap=cap;
        }
        r->links[r->count++]=index;
    }
    *used=(size_t)(at-data);
    return ESP_OK;
}

static esp_err_t feed_chapter_styles(void *ctx,const uint8_t *data,size_t len) {
    epub_chapter_read_t *r=ctx;
    if (r->rejected==ESP_OK)
        r->rejected=html_styles_feed(&r->sheet,data,len);
    if (r->rejected==ESP_OK && data)
        r->rejected=html_window_push(&r->link,data,len,EPUB_STYLE_TOKEN_MAX,link_window,r);
    return ESP_OK;
}

static esp_err_t replay_epub_chapter(void *ctx,re_doc_sink_fn sink,void *out) {
    epub_chapter_read_t *r=ctx;
    return book_epub_stream(r->book,r->chapter,sink,out);
}

esp_err_t book_epub_load_projection(book_epub_t *book, size_t i, const char *anchor,
                                size_t source_offset, size_t *anchor_offset, html_text_t *out,html_body_output_t output) {
    if (!out) return ESP_ERR_INVALID_ARG;
    memset(out, 0, sizeof(*out)); if (!book || i >= book->count) return ESP_ERR_INVALID_ARG;
    const int index=book->chapters[i].zip_index;
    if (re_zip_entry_size(book->zip,index)>BOOK_EPUB_FLAT_CHAPTER_LIMIT) return ESP_ERR_INVALID_SIZE;
    if (anchor_offset) *anchor_offset=0;
    epub_chapter_read_t r={.book=book,.chapter=i,.path=re_zip_entry_name(book->zip,index)};
    esp_err_t err=replay_epub_chapter(&r,feed_chapter_styles,&r);
    if (err==ESP_OK) { feed_chapter_styles(&r,NULL,0); err=r.rejected; }
    free(r.sheet.window.data);
    free(r.link.data);
    free(r.scratch);
    if (err!=ESP_OK) goto done;
    size_t css_len=0;
    bool css_borrowed=false;
    char *css=chapter_css(book,r.path,r.links,r.count,&css_len,&css_borrowed);
    epub_font_plan_t plan = {.book = book};
    html_font_map_t fonts = {.resolve = epub_face_slot, .ctx = &plan};
    bool use_fonts = book->fonts_enabled && book->face_count != 0;
    size_t resident = 0;
    if (use_fonts) {
        for (size_t j = 0; j < book->face_count; ++j) if (book->faces[j].slot) ++resident;
    }
    // 槽满时不会装入新字体，直接用实际槽解析，不分配待绑定候选。
    // Full slots cannot admit another face; use resident slots directly without staging candidates.
    if (use_fonts && resident < TTF_FONT_SLOTS - 1u) {
        for (size_t j = 0; j < book->face_count; ++j) {
            const epub_face_t* face = &book->faces[j];
            if (!face->slot && !face->failed) {
                fonts.resolve = epub_face_id;
                fonts.observe = epub_note_faces;
                fonts.bind = epub_bind_faces;
                break;
            }
        }
    }
    err=html_read_flow(replay_epub_chapter,&r,r.sheet.saved,r.sheet.len,css,css_len,
        use_fonts?&fonts:NULL,anchor,source_offset,anchor_offset,out,output);
    if (!css_borrowed) free(css);
done:
    free(r.links);
    free(r.sheet.saved);
    if (err==ESP_OK) chapter_heading_from_projection(book,i,out);
    return err;
}

esp_err_t book_epub_load_target(book_epub_t *book, size_t i, const char *anchor,
                                size_t source_offset, size_t *anchor_offset, html_text_t *out) {
    return book_epub_load_projection(book,i,anchor,source_offset,anchor_offset,out,HTML_BODY_FLOW);
}
esp_err_t book_epub_load_anchor(book_epub_t *book, size_t i, const char *anchor,
                                size_t *anchor_offset, html_text_t *out) {
    return book_epub_load_target(book, i, anchor, SIZE_MAX, anchor_offset, out);
}
esp_err_t book_epub_load(book_epub_t *book, size_t i, html_text_t *out) {
    return book_epub_load_anchor(book, i, NULL, NULL, out);
}

static bool raster_signature(const uint8_t *bytes,size_t n,bool *png) {
    *png=n>=8 && !memcmp(bytes,"\x89PNG\r\n\x1a\n",8);
    return *png || (n>=3 && bytes[0]==0xff && bytes[1]==0xd8 && bytes[2]==0xff) ||
        (n>=12 && !memcmp(bytes,"RIFF",4) && !memcmp(bytes+8,"WEBP",4));
}

esp_err_t book_epub_image(book_epub_t *book, size_t chapter, const char *src,
                          uint8_t **data, size_t *size, bool *png) {
    if (!book || chapter >= book->count || !src || !data || !size || !png) return ESP_ERR_INVALID_ARG;
    *data = NULL; *size = 0; *png = false;
    int entry=epub_resource_index(book,chapter,src);
    if (entry==EPUB_BAD_RESOURCE_PATH) return ESP_ERR_INVALID_ARG;
    size_t n;
    char *image;
    esp_err_t err=load_entry_bytes(book,entry,&image,&n,RE_ZIP_OUTPUT_MAX,false);
    if (err!=ESP_OK) return err;
    bool is_png;
    if (!raster_signature((const uint8_t *)image,n,&is_png)) {
        // SVG 单图包装可引用 JPEG/PNG/静态 WebP，解析一层后复用有界解码器。
        // Resolve one SVG wrapper reference to JPEG/PNG/static WebP through the bounded decoder.
        char nested[EPUB_PATH_CAP] = {0};
        for (size_t i = 0; i + 4 < n && !nested[0]; ++i) {
            if (strncasecmp((const char *)image + i, "href", 4)) continue;
            size_t p = i + 4;
            while (p < n && space(image[p])) ++p;
            if (p >= n || image[p++] != '=') continue;
            while (p < n && space(image[p])) ++p;
            if (p >= n || (image[p] != '\'' && image[p] != '"')) continue;
            uint8_t quote = image[p++]; size_t start = p;
            while (p < n && image[p] != quote) ++p;
            size_t length = p - start;
            if (!length || length >= sizeof(nested)) continue;
            char href[EPUB_PATH_CAP] = {0};
            if (!decode((span_t){(const char *)image + start, length}, href, sizeof(href), false, false) ||
                !resolve_path(re_zip_entry_name(book->zip, entry), href, nested)) nested[0] = 0;
        }
        free(image); image = NULL;
        if (!nested[0]) return ESP_ERR_NOT_SUPPORTED;
        entry=re_zip_find_compat(book->zip,nested);
        err=load_entry_bytes(book,entry,&image,&n,RE_ZIP_OUTPUT_MAX,false);
        if (err!=ESP_OK) return err;
        if (!raster_signature((const uint8_t *)image,n,&is_png)) { free(image); return ESP_ERR_NOT_SUPPORTED; }
    }
    *data=(uint8_t *)image; *size=n; *png=is_png;
    return ESP_OK;
}
uint32_t book_epub_total_bytes(const book_epub_t *book) { return book ? book->total : 0; }
uint32_t book_epub_chapter_byte_offset(const book_epub_t *book, size_t i) { return book && i < book->count ? book->chapters[i].offset : 0; }

esp_err_t book_epub_metadata_cached(const char *path, char *title, size_t title_cap,
                                    char *author, size_t author_cap) {
    if (!path || !title || !title_cap || !author || !author_cap) return ESP_ERR_INVALID_ARG;
    title[0] = author[0] = 0;
    char cache_path[112]; book_index_cache_header_t cache_key;
    bool cacheable = book_index_cache_prepare(path, "epmeta", EPUB_META_CACHE_VERSION,
                                              cache_path, sizeof(cache_path), &cache_key);
    if (cacheable) {
        FILE* cache = book_index_cache_open_read(cache_path, &cache_key);
        if (cache) {
            epub_meta_cache_payload_t payload;
            bool ok = fread(&payload, 1, sizeof(payload), cache) == sizeof(payload) &&
                fgetc(cache) == EOF && memchr(payload.title, 0, sizeof(payload.title)) &&
                memchr(payload.author, 0, sizeof(payload.author));
            fclose(cache);
            if (ok) {
                size_t tn = strlen(payload.title), an = strlen(payload.author);
                if (tn >= title_cap || an >= author_cap) return ESP_ERR_INVALID_SIZE;
                memcpy(title, payload.title, tn + 1); memcpy(author, payload.author, an + 1);
                return ESP_OK;
            }
        }
    }
    return ESP_ERR_NOT_FOUND;
}

// 首页/书架封面入口使用受检 PSRAM 工作区，不能在嵌套 ZIP 调用上叠加大块栈数组。
// Home/shelf artwork uses checked PSRAM scratch instead of stacking large arrays above nested ZIP calls.
typedef struct {
    char opf[EPUB_PATH_CAP];
    xml_t xml;
    epub_meta_cache_payload_t payload;
} metadata_scratch_t;
typedef struct {
    char opf[EPUB_PATH_CAP], cover_path[EPUB_PATH_CAP], href[EPUB_PATH_CAP];
    char cover_id[EPUB_ID_CAP], id[EPUB_ID_CAP], media[80], props[256], name[64], content[EPUB_ID_CAP];
    xml_t xml;
} cover_scratch_t;

esp_err_t book_epub_metadata(const char *path, char *title, size_t title_cap, char *author, size_t author_cap) {
    if (!path || !title || !title_cap || !author || !author_cap) return ESP_ERR_INVALID_ARG;
    if (book_epub_metadata_cached(path, title, title_cap, author, author_cap) == ESP_OK) return ESP_OK;
    char cache_path[112]; book_index_cache_header_t cache_key;
    bool cacheable = book_index_cache_prepare(path, "epmeta", EPUB_META_CACHE_VERSION,
                                              cache_path, sizeof(cache_path), &cache_key);
    book_epub_t *book = psram(sizeof(*book));
    if (!book) return ESP_ERR_NO_MEM;
    metadata_scratch_t *scratch = psram(sizeof(*scratch));
    if (!scratch) { free(book); return ESP_ERR_NO_MEM; }
    memset(scratch, 0, sizeof(*scratch));
    memset(book, 0, sizeof(*book));
    esp_err_t err = re_zip_open(path, &book->zip);
    if (err == ESP_OK) err = protection_read(book);

    if (err == ESP_OK) err = container_path(book, scratch->opf);
    char *text = NULL; size_t len = 0;
    if (err == ESP_OK) err = load_entry(book, re_zip_find_compat(book->zip, scratch->opf), &text, &len);
    if (err == ESP_OK) {
        token_t t; xml_reader(&scratch->xml, text, len);
        // 只读元数据中的对应元素；空 creator 后的出版者或简介不是作者。/ Only consume the matching metadata element, never a sibling after an empty creator.
        while (xml_next(&scratch->xml, &t)) {
            if (t.kind != XML_TEXT || t.depth < 3 || !local_name(scratch->xml.stack[1], "metadata")) continue;
            span_t field = scratch->xml.stack[t.depth - 1];
            if (!title[0] && local_name(field, "title")) {
                if (!decode(t.text, title, title_cap, true, t.cdata)) title[0] = 0;
            } else if (!author[0] && local_name(field, "creator")) {
                if (!decode(t.text, author, author_cap, true, t.cdata)) author[0] = 0;
            }
            if (title[0] && author[0]) break;
        }
        if (!title[0] && !author[0]) err = ESP_ERR_NOT_FOUND;
        else if (cacheable) {
            epub_meta_cache_payload_t *payload = &scratch->payload;
            snprintf(payload->title, sizeof(payload->title), "%s", title);
            snprintf(payload->author, sizeof(payload->author), "%s", author);
            char temp[120];
            FILE* cache = book_index_cache_open_write(cache_path, &cache_key, temp, sizeof(temp));
            if (cache) {
                bool ok = fwrite(payload, 1, sizeof(*payload), cache) == sizeof(*payload);
                (void)book_index_cache_finish_write(cache, temp, cache_path, ok);
            }
        }
    }
    free(scratch); free(text); book_epub_close(book);
    return err;
}

esp_err_t book_epub_cover_bounded(const char *path, uint8_t **data, size_t *size,
                                  bool *is_png, size_t budget) {
    if (!path || !data || !size || !is_png) return ESP_ERR_INVALID_ARG;
    *data = NULL; *size = 0; *is_png = false;
    book_epub_t *book = psram(sizeof(*book));
    if (!book) return ESP_ERR_NO_MEM;
    cover_scratch_t *scratch = psram(sizeof(*scratch));
    if (!scratch) { free(book); return ESP_ERR_NO_MEM; }
    memset(scratch, 0, sizeof(*scratch));
    memset(book, 0, sizeof(*book));
    esp_err_t err = re_zip_open(path, &book->zip);
    if (err == ESP_OK) err = protection_read(book);

    if (err == ESP_OK) err = container_path(book, scratch->opf);
    char *xml_text = NULL; size_t xml_len = 0;
    if (err == ESP_OK) err = load_entry(book, re_zip_find_compat(book->zip, scratch->opf), &xml_text, &xml_len);
    if (err == ESP_OK) {

        bool cover_png = false;
        token_t t; xml_reader(&scratch->xml, xml_text, xml_len);
        while (xml_next(&scratch->xml, &t)) {
            if (t.kind == XML_OPEN && local_name(t.name, "meta")) {

                if (attribute(t, "name", scratch->name, sizeof(scratch->name)) && attribute(t, "content", scratch->content, sizeof(scratch->content)) && !strcmp(scratch->name, "cover"))
                    snprintf(scratch->cover_id, sizeof(scratch->cover_id), "%s", scratch->content);
            }
        }
        if (!scratch->xml.failed) {
            xml_reader(&scratch->xml, xml_text, xml_len);
            while (xml_next(&scratch->xml, &t)) {
                if (t.kind != XML_OPEN || !local_name(t.name, "item")) continue;

                if (!attribute(t, "id", scratch->id, sizeof(scratch->id)) || !attribute(t, "href", scratch->href, sizeof(scratch->href)) ||
                    !attribute(t, "media-type", scratch->media, sizeof(scratch->media)) || !attribute(t, "properties", scratch->props, sizeof(scratch->props))) continue;
                bool png = !strcmp(scratch->media, "image/png"), jpeg = !strcmp(scratch->media, "image/jpeg") || !strcmp(scratch->media, "image/jpg");
                bool webp = !strcmp(scratch->media, "image/webp");
                if (!(png || jpeg || webp) || !(word(scratch->props, "cover-image") || (scratch->cover_id[0] && !strcmp(scratch->id, scratch->cover_id)))) continue;
                if (resolve_path(scratch->opf, scratch->href, scratch->cover_path)) { cover_png = png; break; }
            }
        }
        if (!scratch->cover_path[0]) err = ESP_ERR_NOT_FOUND;
        else {
            int index = re_zip_find_compat(book->zip, scratch->cover_path);
            char *image;
            err=load_entry_bytes(book,index,&image,size,budget<RE_ZIP_OUTPUT_MAX?budget:RE_ZIP_OUTPUT_MAX,false);
            if (err==ESP_OK) { *data=(uint8_t *)image; *is_png=cover_png; }
        }
    }
    free(scratch); free(xml_text); book_epub_close(book); return err;
}

esp_err_t book_epub_cover(const char *path, uint8_t **data, size_t *size, bool *is_png) {
    return book_epub_cover_bounded(path, data, size, is_png, RE_ZIP_OUTPUT_MAX);
}

esp_err_t book_epub_image_dimensions(book_epub_t *book, size_t chapter, const char *src, unsigned *width, unsigned *height) {
    if (!book || chapter >= book->count || !src || !width || !height) return ESP_ERR_INVALID_ARG;
    *width = *height = 0;
    int entry=epub_resource_index(book,chapter,src);
    if (entry==EPUB_BAD_RESOURCE_PATH) return ESP_ERR_INVALID_ARG;
    if (entry < 0) return ESP_ERR_NOT_FOUND;
    if (protection_at(book, entry) != RE_FONT_PLAIN) return RE_ERR_DRM_PROTECTED;
    size_t full_size = re_zip_entry_size(book->zip, entry);
    if (!full_size || full_size > RE_ZIP_OUTPUT_MAX) return ESP_ERR_INVALID_SIZE;
    // 先探测前 1 KiB（覆盖 PNG/WebP 与绝大多数 JPEG）；仅当 JPEG 帧头更晚时升级到 64 KiB，
    // 其余晚帧头与 SVG 包装仍走完整读取回退。
    // Probe the first 1 KiB first (covers PNG/WebP and most JPEGs); escalate to 64 KiB only for
    // JPEGs whose frame header lies past 1 KiB, retaining full reads for very late headers or SVG wrappers.
    static const size_t probe_caps[] = {1024u, 65536u};
    esp_err_t err = ESP_ERR_NOT_SUPPORTED;
    for (size_t pass = 0; pass < sizeof(probe_caps) / sizeof(probe_caps[0]); ++pass) {
        size_t size = full_size < probe_caps[pass] ? full_size : probe_caps[pass];
        uint8_t *header = psram(size);
        if (!header) return ESP_ERR_NO_MEM;
        err = re_zip_extract_prefix(book->zip, entry, header, size);
        bool retry_jpeg = false;
        if (err == ESP_OK) {
            bool png = size >= 8 && !memcmp(header, "\x89PNG\r\n\x1a\n", 8);
            if (!book_image_dimensions(header, size, png, width, height) || !*width || !*height) {
                *width = *height = 0;
                err = ESP_ERR_NOT_SUPPORTED;
                retry_jpeg = pass == 0 && full_size > size &&
                    size >= 2 && header[0] == 0xff && header[1] == 0xd8;
            }
        }
        free(header);
        if (err != ESP_ERR_NOT_SUPPORTED || !retry_jpeg) break;
    }
    if (err == ESP_ERR_NOT_SUPPORTED) {
        // 头部不足或 SVG 包装时，复用插图读取路径。/ For a late frame header or SVG wrapper, reuse image loading.
        uint8_t *image = NULL; size_t bytes = 0; bool png = false;
        err = book_epub_image(book, chapter, src, &image, &bytes, &png);
        if (err == ESP_OK && (!book_image_dimensions(image, bytes, png, width, height) || !*width || !*height)) {
            *width = *height = 0;
            err = ESP_ERR_NOT_SUPPORTED;
        }
        free(image);
    }
    return err;
}

uint64_t book_epub_image_key(book_epub_t *book, size_t chapter, const char *src) {
    if (!book || chapter >= book->count || !src) return 0;
    const int entry = epub_resource_index(book, chapter, src);
    if (entry < 0) return 0;
    return UINT64_C(0x4550554200000000) | (uint64_t)(unsigned)entry;
}

#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
void book_epub_memory_stats(const book_epub_t *book, reader_source_memory_stats_t *stats) {
    if (!book) return;
    stats->epub_state = reader_memory_owned(book);
    stats->epub_index = reader_memory_owned(book->chapters) + reader_memory_owned(book->navigation);
    stats->epub_faces = reader_memory_owned(book->faces) + reader_memory_owned(book->protection);
    stats->epub_text = reader_memory_owned(book->css_cache);
    for (const text_block_t *block = book->text_blocks; block; block = block->next)
        stats->epub_text += reader_memory_owned(block);
    re_zip_archive_memory_stats(book->zip, stats);
}
#endif

re_fragment_kind_t book_epub_fragment_kind(const book_epub_t *book) {
    (void)book;
    return RE_FRAGMENT_HTML_DETECT;
}

esp_err_t book_epub_stream(book_epub_t *book, size_t i, re_doc_sink_fn sink, void *ctx) {
    if (!book || i >= book->count || !sink) return ESP_ERR_INVALID_ARG;
    int index = book->chapters[i].zip_index;
    if (index < 0) return ESP_ERR_NOT_FOUND;
    if (protection_at(book, index) != RE_FONT_PLAIN) return RE_ERR_DRM_PROTECTED;
    return re_zip_extract_stream(book->zip, index, sink, ctx);
}

size_t book_epub_resource_size(book_epub_t *book,size_t i,const char *href) {
    if (!book || i>=book->count || !href || !*href) return SIZE_MAX;
    int index=epub_resource_index(book,i,href);
    return index<0?SIZE_MAX:re_zip_entry_size(book->zip,index);
}

esp_err_t book_epub_resource(book_epub_t *book, size_t i, const char *href, size_t limit,
                              re_doc_sink_fn sink, void *ctx) {
    if (!book || i >= book->count || !href || !*href || !limit || !sink) return ESP_ERR_INVALID_ARG;
    int index=epub_resource_index(book,i,href);
    if (index < 0) return ESP_ERR_NOT_FOUND;
    if (protection_at(book, index) != RE_FONT_PLAIN) return RE_ERR_DRM_PROTECTED;
    if (re_zip_entry_size(book->zip, index) > limit) return ESP_ERR_INVALID_SIZE;
    return re_zip_extract_stream(book->zip, index, sink, ctx);
}
