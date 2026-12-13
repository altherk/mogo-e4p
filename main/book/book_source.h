/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：单实例 TXT/EPUB/MOBI/AZW3 书源与章节进度接口。
 * English: Singleton TXT/EPUB/MOBI/AZW3 source and chapter progress interface.
 * 冻结：正文由调用方释放；不依赖 UI。
 * Frozen: The caller frees loaded text; no UI dependencies.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "html_text.h"
typedef enum {
    BOOK_KIND_TXT, ///< 文本 / Plain text
    BOOK_KIND_EPUB, ///< EPUB 容器 / EPUB container
    BOOK_KIND_MOBI, ///< MOBI6 容器 / MOBI6 container
    BOOK_KIND_AZW3, ///< AZW3 (KF8) 容器 / AZW3 (KF8) container
    BOOK_KIND_PALMDOC, ///< PalmDOC 纯文本容器 / Plain-text PalmDOC container
} book_kind_t;
/// 打开并替换当前书源。/ Open and replace the current source.
esp_err_t book_open(const char *path);
/// 探测 .txt 文件头以确定单个必需 PSRAM 块；零表示未知或不适用。
/// Probe .txt headers for the mandatory contiguous PSRAM block; zero means unknown or not applicable.
size_t book_open_min_psram_block(const char *path);
/// 关闭书源并释放目录。/ Close the source and free its index.
void book_close(void);
/// 当前书是 EPUB 时切换书内自带字体；TXT/MOBI/AZW3 无事发生。改动在下一章解析时生效。
/// Toggle embedded faces when the open book is an EPUB; a no-op for TXT/MOBI/AZW3. The change takes
/// effect when the next chapter is parsed.
void book_set_embedded_fonts(bool on);
/// 当前打开的 EPUB 是否声明为漫画。/ Whether the current EPUB identifies itself as a comic.
bool book_is_epub_comic(void);
/// 返回章节数。/ Return the chapter count.
size_t book_chapter_count(void);
/// 目录映射到原书源章节：EPUB 为 spine，MOBI 为固定分段，AZW3 为 KF8 骨架章节，TXT 为原有章节或 Part。
/// Navigation maps to source chapters: EPUB spine entries, fixed MOBI segments, KF8 skeleton chapters, or original TXT chapters/parts.
size_t book_navigation_count(void);
/// 纯目录分组与越界请求均返回 SIZE_MAX。/ TOC groups and out-of-range requests return SIZE_MAX.
size_t book_navigation_chapter(size_t position);
/// 目录条目层级，自零起。/ Zero-based TOC entry level.
uint8_t book_navigation_level(size_t position);
esp_err_t book_navigation_title(size_t position, char *buf, size_t cap);
/// 仅读取已在内存中的目录标题，不触发磁盘读取。/ Read an already-cached navigation title without disk I/O.
esp_err_t book_navigation_title_cached(size_t position, char *buf, size_t cap);
const char *book_navigation_anchor(size_t position);
/// 目录目标偏移；TXT 的逻辑目录返回 Part 内 UTF-8 偏移。/ TOC target offset; logical TXT entries use UTF-8 bytes within a Part.
size_t book_navigation_source_offset(size_t position);
/// 有独立 TXT 目录时返回 true；首个题头前将 position 设为 SIZE_MAX。
/// Return true for independent TXT navigation; set position to SIZE_MAX before the first heading.
bool book_navigation_txt_position(size_t chapter, size_t text_offset, size_t *position);
/// 复制 UTF-8 标题，空间不足返回错误。/ Copy a UTF-8 title, failing if capacity is insufficient.
esp_err_t book_chapter_title(size_t i, char *buf, size_t cap);
/// 仅复制已在内存中的章节标题，不触发磁盘读取。/ Copy an already-cached chapter title without disk I/O.
esp_err_t book_chapter_title_cached(size_t i, char *buf, size_t cap);
/// 复制该章在容器里的文件名（不含目录）；用于判断正文链接是否指向本章。
/// Copy the chapter's container file name without its directory; body links use it to tell
/// whether a target lives in this chapter.
esp_err_t book_chapter_source_name(size_t i, char *buf, size_t cap);
/// 查找当前已验证小型标记章的精确旧字节，不构造旧正文。/ Find the open small markup chapter's exact legacy byte without building the old body.
/// 未指定目标时（NULL、SIZE_MAX）只计总长度。/ With no target (NULL, SIZE_MAX), count total bytes only.
esp_err_t book_chapter_prose_landing(size_t fragment,const char *id,size_t source,size_t *landing);
/// EPUB/MOBI/AZW3 输出正文流，TXT 仅输出文字；调用方 html_text_free。/ Markup returns a flow, TXT only bytes; the caller uses html_text_free.
esp_err_t book_chapter_load_flow(size_t i, html_text_t *out);
/// 直接读出切片校验所需的历史正文和紧凑边界，不创建兼容排版块。/ Load historical text and compact bounds for slice proof without compatibility layout blocks.
esp_err_t book_chapter_load_slice_proof(size_t i,html_text_t *out);
esp_err_t book_chapter_load_flow_target(size_t i, const char *anchor,
                                           size_t source_offset, size_t *text_offset,
                                           html_text_t *out);
/// 读取当前 EPUB/MOBI/AZW3 章内图片。/ Read an image from the current EPUB/MOBI/AZW3 chapter.
esp_err_t book_chapter_image(size_t chapter, const char *src, uint8_t **data, size_t *size, bool *png);
/// TXT 为源文件字节；EPUB 为 spine 原始 HTML 未压缩累计字节，不是 ZIP 文件大小。
/// TXT uses source-file bytes; EPUB uses cumulative uncompressed spine HTML bytes, not ZIP file size.
/// MOBI 为选定分支的原编码 HTML 总字节；AZW3 为组装章节 HTML 累计字节。
/// MOBI uses original encoded HTML bytes; AZW3 uses cumulative assembled chapter HTML bytes.
uint32_t book_total_bytes(void);
/// TXT 为原文件章起点；EPUB 为前序 spine 原始 HTML 字节总和。
/// TXT uses original chapter offsets; EPUB uses the sum of preceding spine source HTML bytes.
/// MOBI 为该分段在选定分支内的原始字节起点；AZW3 为前序组装章节 HTML 字节总和。
/// MOBI uses the segment's raw byte start; AZW3 uses the sum of preceding assembled chapter HTML bytes.
uint32_t book_chapter_byte_offset(size_t i);
/// 当前类型；关闭时默认 TXT。/ Current kind, defaulting to TXT when closed.
book_kind_t book_kind(void);

/// 按书源能力启用章节题头，MOBI/AZW3 不伪装为 EPUB。/ Enable chapter headings by capability without disguising MOBI/AZW3 as EPUB.
static inline bool book_has_chapter_headings(void) {
    book_kind_t kind = book_kind();
    return kind != BOOK_KIND_TXT && kind != BOOK_KIND_PALMDOC;
}

esp_err_t book_chapter_image_dimensions(size_t chapter, const char *src, unsigned *width, unsigned *height);
/// 返回同书跨章规范化的插图资源键（不执行 I/O）；未知时返回 0。
/// Return a canonical cross-chapter image resource key for the active book without I/O; 0 if unavailable.
uint64_t book_chapter_image_key(size_t chapter, const char *src);
