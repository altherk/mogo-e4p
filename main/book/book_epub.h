/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 中文：独立 EPUB 书源，按 OPF spine 顺序提供章节与文本块。
 * English: Independent EPUB source exposing chapters and text blocks in OPF spine order.
 *
 * 冻结：进度使用 spine 原始 HTML 未压缩字节的累计值，不是 ZIP 物理偏移；不接入主循环。
 * Frozen: Progress uses cumulative uncompressed source HTML bytes, not physical ZIP offsets; no event-loop integration.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "html_text.h"
#include "../reader_engine/re_doc.h"

/// 旧整章正文和元数据的物化上限；较大正文须分片读取。/ Flat-body and metadata limit; larger spine text requires streaming slices.
#define BOOK_EPUB_FLAT_CHAPTER_LIMIT (4u * 1024u * 1024u)

typedef struct book_epub book_epub_t;
/// 打开 EPUB 并准备恢复书缺失的目录；失败时 out 置空，成功后由 close 释放。
/// Open EPUB and prepare missing TOCs for recovered books; clear out on failure and close on success.
esp_err_t book_epub_open(const char *path, book_epub_t **out);
/// 关闭 ZIP 并释放目录，可传 NULL。/ Close ZIP and free the index; NULL is allowed.
void book_epub_close(book_epub_t *book);
/// 是否使用书内自带字体（CSS @font-face 或包内 TTF）；默认开启。关掉后正文回到系统字体，
/// 已经装进槽的字体要等关书才还回去。/ Whether to use embedded faces (CSS @font-face or a
/// packaged TTF); on by default. Turning it off puts body text back on the system face; faces
/// already in a slot are handed back when the book closes.
void book_epub_set_fonts_enabled(book_epub_t *book, bool on);
/// 借用已装载字体槽名；关闭样式或未装载时返回 NULL。/ Borrow a resident face's family; NULL if disabled or absent.
const char *book_epub_font_family(const book_epub_t *book,unsigned slot);
/// 是否在 OPF 中标明漫画类型。/ Whether the OPF declares a comic.
bool book_epub_is_comic(const book_epub_t *book);
/// 返回 spine 章节数，上限 8192。/ Return the spine chapter count, at most 8192.
size_t book_epub_chapter_count(const book_epub_t *book);
/// 借用完整包内文件名至关书。/ Borrow the full package path until book close.
const char *book_epub_chapter_path(const book_epub_t *book,size_t chapter);
/// 优先使用原书 NAV、NCX、HTML，再回退到 spine；进度含义不变。/ Prefer authored NAV, NCX, then HTML before spine fallback; progress is unchanged.
size_t book_epub_navigation_count(book_epub_t *book);
/// 目录纯分组无可跳目标，返回 SIZE_MAX。/ Pure TOC groups have no destination and return SIZE_MAX.
size_t book_epub_navigation_chapter(book_epub_t *book, size_t position);
/// 返回自零起的目录深度。/ Return zero-based TOC depth.
uint8_t book_epub_navigation_level(book_epub_t *book, size_t position);
esp_err_t book_epub_navigation_title(book_epub_t *book, size_t position, char *buf, size_t cap);
/// 仅读取已在内存中的目录标题，不解压 ZIP；未缓存返回 ESP_ERR_NOT_FOUND。
/// Read an already-cached navigation title without inflating ZIP entries; return ESP_ERR_NOT_FOUND when uncached.
esp_err_t book_epub_navigation_title_cached(book_epub_t *book, size_t position, char *buf, size_t cap);
const char *book_epub_navigation_anchor(book_epub_t *book, size_t position);
size_t book_epub_navigation_source_offset(book_epub_t *book, size_t position);
/// 复制 UTF-8 标题，容量不足报错而不截断。/ Copy a UTF-8 title; report insufficient capacity instead of truncating.
esp_err_t book_epub_chapter_title(book_epub_t *book, size_t index, char *buf, size_t cap);
/// 仅复制已缓存的章节标题，不读取未解析的 ZIP 条目。/ Copy an already-cached chapter title without reading unparsed ZIP entries.
esp_err_t book_epub_chapter_title_cached(const book_epub_t *book, size_t index, char *buf, size_t cap);
/// 复制该章容器文件名（不含目录）；正文内链靠它判断目标是否在本章。
/// Copy the chapter's container file name without its directory; body links use it to decide
/// whether the target lives in this chapter.
esp_err_t book_epub_chapter_name(book_epub_t *book, size_t index, char *buf, size_t cap);
/// 加载 UTF-8 与标题/段落块；调用方 html_text_free。/ Load UTF-8 and heading/paragraph blocks; caller uses html_text_free.
esp_err_t book_epub_load(book_epub_t *book, size_t index, html_text_t *out);
esp_err_t book_epub_load_anchor(book_epub_t *book, size_t index, const char *anchor,
                                 size_t *anchor_offset, html_text_t *out);
/// 按需生成 EPUB 正文流或精简定位证据。/ Produce EPUB flow or compact position evidence as requested.
esp_err_t book_epub_load_projection(book_epub_t *book, size_t i, const char *anchor,
                                size_t source_offset, size_t *anchor_offset, html_text_t *out,html_body_output_t output);
esp_err_t book_epub_load_target(book_epub_t *book, size_t index, const char *anchor,
                                 size_t source_offset, size_t *text_offset, html_text_t *out);
#ifdef MOGO_EPUB_TEST_PROSE
/// 对已完整校验的无样式、无链接 XHTML 源，逐字节验证候选正文是否可沿用旧书位；不物化旧正文或元数据表。
/// 可选 ID 与原始字节二选一（无原始目标传 SIZE_MAX）。失败不改 landing；不证明版面、链接或可见性。
/// Compare candidate bytes against legacy normalization of an already validated unstyled XHTML entry without links without materializing it.
/// Optionally supply either ID or raw byte position (SIZE_MAX for none). Failure leaves landing intact; this does not prove layout, links, or visibility.
bool book_epub_verify_prose_bytes(const char *source, size_t len, const char *expected, size_t bytes,
                                 const char *id, size_t source_offset, size_t *landing);
#endif
#define BOOK_PROSE_IDENTITY_BYTES (128u*1024u)
/// 核验原始 ID、链接或图片，区间采用旧字节坐标。同步借用源属性；不得读书源或在源流校验前发布数据。
/// Check an authored ID, link or image using legacy byte coordinates. Raw attributes are borrowed synchronously; no source reads or publication before validation.
typedef enum { BOOK_EPUB_SITE_ID, BOOK_EPUB_SITE_LINK, BOOK_EPUB_SITE_IMAGE, BOOK_EPUB_SITE_FILEPOS } book_epub_site_kind_t;
typedef bool (*book_epub_prose_site_fn)(void *ctx,book_epub_site_kind_t kind,size_t source,
                                        const char *value,size_t len,size_t start,size_t end);
typedef struct {
    uint32_t hashes[32]; ///< 本片目录题头的历史摘要 / Historical seals for this fragment's TOC headings
    unsigned count; ///< 已经收集的题头数 / Number of collected headings
} book_prose_headings_t;
/// 核验受限标记章的旧正文、目标与资源；无候选文本时只计数，无 ID 或源偏移时返回正文长度。
/// Prove legacy text, targets and resources in bounded markup. Count only without candidate text; return body length without an ID or source offset.
esp_err_t book_verify_prose(const struct re_doc *doc,size_t fragment,const char *id,size_t source,size_t *landing,
    const char *text,size_t bytes,book_epub_prose_site_fn site,void *ctx,const book_prose_headings_t *headings);
/// 加载章内 JPEG/PNG/WebP；仅允许 ZIP 内相对路径，调用方释放数据；png 仅标记 PNG。
/// Load an in-book JPEG/PNG/WebP from a relative path; caller frees data, png marks PNG only.
esp_err_t book_epub_image(book_epub_t *book, size_t chapter, const char *src, uint8_t **data, size_t *size, bool *png);
/// spine 原始 HTML 未压缩字节总量，不等于 EPUB 文件大小。/ Total uncompressed source HTML bytes in the spine, not EPUB file size.
uint32_t book_epub_total_bytes(const book_epub_t *book);
/// 该章之前所有 spine 原始 HTML 字节累计值。/ Sum of source HTML bytes preceding this chapter in the spine.
uint32_t book_epub_chapter_byte_offset(const book_epub_t *book, size_t index);
/// 从 OPF 封面声明读取 JPEG/PNG/WebP 原始数据；调用方 free。/ Read declared JPEG/PNG/WebP cover bytes; caller frees data.
esp_err_t book_epub_cover(const char *path, uint8_t **data, size_t *size, bool *is_png);
/// 在分配封面前检查调用方的内存预算；不改变阅读器原有封面接口。
/// Check the caller's cover budget before allocating, preserving the reader's existing API.
esp_err_t book_epub_cover_bounded(const char *path, uint8_t **data, size_t *size,
                                  bool *is_png, size_t budget);
/// 只读 OPF 的书名和作者；供书架显示。/ Read OPF title and creator for the shelf.
esp_err_t book_epub_metadata(const char *path, char *title, size_t title_cap, char *author, size_t author_cap);
/// 只读取已有元数据缓存，锁屏路径不打开和解析 EPUB。
/// Read an existing metadata cache only; the lock path must not open or parse an EPUB.
esp_err_t book_epub_metadata_cached(const char *path, char *title, size_t title_cap,
                                    char *author, size_t author_cap);

/// 有界头部读取，仅探测插图尺寸。/ Probe image dimensions from a bounded header.
esp_err_t book_epub_image_dimensions(book_epub_t *book, size_t chapter, const char *src, unsigned *width, unsigned *height);
/// 返回插图在 ZIP 中的规范资源键（不执行 I/O），同包跨章复用相同键；未命中返回 0。
/// Return the canonical in-ZIP resource key for an illustration without I/O so chapters sharing an asset reuse one key; 0 on miss.
uint64_t book_epub_image_key(book_epub_t *book, size_t chapter, const char *src);

/// 片段的标记/原编码。/ Fragment markup and source encoding.
re_fragment_kind_t book_epub_fragment_kind(const book_epub_t *book);
/// 顺序读取片段原文，不经旧排版规范化。/ Stream the fragment without legacy layout normalization.
esp_err_t book_epub_stream(book_epub_t *book, size_t i, re_doc_sink_fn sink, void *ctx);

/// 读取包目录中的资源长度提示，不读载荷；找不到时返回 SIZE_MAX。/ Resource size hint from the package directory, without reading payload; SIZE_MAX if unknown.
size_t book_epub_resource_size(book_epub_t *book,size_t i,const char *href);

/// 流式读取章节本地资源，不接受网络地址或外部文件。/ Stream a local chapter resource, never a network URL or external file.
esp_err_t book_epub_resource(book_epub_t *book, size_t i, const char *href, size_t limit,
                              re_doc_sink_fn sink, void *ctx);
