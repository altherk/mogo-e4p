/*
 * SPDX-FileCopyrightText: 2026 mogo
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * 中文：TF 卡阅读划线的双轨持久化存储（内部精确索引 + 可读 TXT 导出）与内存合并逻辑，不依赖 UI。
 * English: Dual-track TF-card highlight store (internal coordinate index + readable TXT export)
 *          and in-memory overlap-merging logic, with no UI dependencies.
 *
 * 冻结：仅支持 /sdcard 书籍；不纳入系统配置/历史备份流；清空最后一条划线或删书时同步删除对应 TXT。
 * Frozen: Operate only for /sdcard books; excluded from settings/history backup streams; remove
 *         the exported TXT whenever the last highlight or the book itself is deleted.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "book_path.h"
#include "../reader_engine/re_xpointer_wire.h"

#define BOOK_HIGHLIGHT_NOTE_MAX 500u
#define BOOK_HIGHLIGHT_QUOTE_MAX 4096u
#define BOOK_HIGHLIGHT_CHAPTER_TITLE_MAX 96u
#define BOOK_HIGHLIGHT_TITLE_MAX 128u
#define BOOK_HIGHLIGHT_EXPORT_NAME_MAX 160u

typedef struct {
    uint32_t id;          ///< 书内单调递增唯一标识 / Book-local monotonic unique ID
    uint16_t chapter;     ///< 章节序号 / Chapter index
    uint32_t start_byte;  ///< 章内起始 UTF-8 字节偏移 / Start UTF-8 byte offset within chapter
    uint32_t end_byte;    ///< 章内结束 UTF-8 字节偏移（不含） / Exclusive end UTF-8 byte offset
    int64_t created_at;   ///< Unix 秒；0 表示设备未校时 / Unix seconds; 0 when clock is unsynced
    char chapter_title[BOOK_HIGHLIGHT_CHAPTER_TITLE_MAX]; ///< 章节名快照 / Chapter title snapshot
    char *quote;          ///< 动态分配的划线原文 / Dynamically allocated highlighted quote UTF-8
    char *note;           ///< 可选注释，无注释时为 NULL / Optional note UTF-8, NULL when absent
    re_xpointer_t start_position, end_position; ///< 已验证的同章结构区间 / Verified structural interval in the same fragment
    bool has_position; ///< false 时沿用旧字节坐标 / False retains legacy byte coordinates
} book_highlight_entry_t;

typedef struct {
    char path[BOOK_STORE_PATH_MAX];                   ///< 归属书籍完整路径 / Owning book full path
    uint32_t file_size;                               ///< 归属书籍文件大小 / Owning book file size
    char book_title[BOOK_HIGHLIGHT_TITLE_MAX];        ///< 书名快照 / Book title snapshot
    char export_name[BOOK_HIGHLIGHT_EXPORT_NAME_MAX]; ///< 已绑定的导出文件名 / Bound TXT filename
    uint32_t next_id;                                 ///< 下一可用 ID / Next available ID
    size_t count;                                     ///< 划线数量 / Highlight count
    size_t capacity;                                  ///< 已分配容量 / Allocated capacity
    book_highlight_entry_t *entries;                  ///< 按 (chapter, start_byte) 升序排列 / Sorted ascending
} book_highlights_t;

/// 初始化空划线集合；不分配条目数组。/ Initialize an empty highlight list without allocating entries.
void book_highlights_init(book_highlights_t *list, const char *path, uint32_t file_size, const char *book_title);
/// 释放所有条目及字符串并清零。/ Free all entries/strings and zero the list.
void book_highlights_free(book_highlights_t *list);

/// 新增划线；与同章已有划线重叠时自动合并为并集区间，按序保留并拼接注释。
/// Add a highlight; overlapping ranges in the same chapter merge into their union while preserving notes.
esp_err_t book_highlights_upsert(book_highlights_t *list, uint16_t chapter, uint32_t start_byte, uint32_t end_byte,
                                 int64_t created_at, const char *chapter_title, const char *chapter_text,
                                 size_t chapter_len, const char *note, uint32_t *out_id);

/// 重新划线：调整指定条目范围，保留原注释，并与新产生的同章重叠条目自动合并。
/// Re-highlight: adjust an entry's range, keep its note, and merge any newly overlapping entries in the chapter.
esp_err_t book_highlights_update_range(book_highlights_t *list, uint32_t id, uint32_t new_start, uint32_t new_end,
                                       const char *chapter_text, size_t chapter_len, uint32_t *out_id);

/// 只把当前切片中的条目投影到局部选区；在变更索引前验证合并后区间的两个端点。
/// Project only entries in the active slice; verify both endpoints of the merged range before changing the index.
typedef struct {
    bool (*read)(const book_highlight_entry_t *entry,uint32_t *from,uint32_t *to);
    bool (*write)(uint16_t chapter,uint32_t from,uint32_t to,re_xpointer_t *start,re_xpointer_t *end);
} book_highlight_projection_t;
/// 只借用合并范围的有界前缀；仍验证完整选区，借用失败不得修改记录。
/// Borrow only a bounded prefix of the merged range. Validate the full range; a miss must not mutate records.
typedef const char *(*book_highlight_window_fn)(const void *ctx,uint16_t chapter,uint32_t start,uint32_t end,size_t bytes);
esp_err_t book_highlights_change_window(book_highlights_t *list,uint32_t id,uint16_t chapter,
    uint32_t from,uint32_t to,int64_t created_at,const char *chapter_title,book_highlight_window_fn read,
    const void *ctx,uint32_t *out_id);
/// id 为零新增，否则替换该项目。局部坐标不落盘。/ Insert with id zero, or replace that item. Local byte offsets are not persisted.
esp_err_t book_highlights_change_projected(book_highlights_t *list,uint32_t id,uint16_t chapter,
    uint32_t from,uint32_t to,int64_t created_at,const char *chapter_title,
    const char *text,size_t len,const book_highlight_projection_t *projection,uint32_t *out_id);

/// 更新或清空指定条目的注释（UTF-8 有界截断至 BOOK_HIGHLIGHT_NOTE_MAX）。
/// Set or clear an entry's note (bounded on a UTF-8 boundary to BOOK_HIGHLIGHT_NOTE_MAX).
esp_err_t book_highlights_set_note(book_highlights_t *list, uint32_t id, const char *note);

/// 删除指定 ID 的划线。/ Delete a highlight by ID.
bool book_highlights_delete(book_highlights_t *list, uint32_t id);

/// 查找覆盖指定章节偏移的划线（因禁止重叠，至多一条）。/ Find the unique highlight covering a byte offset.
const book_highlight_entry_t *book_highlights_find_at(const book_highlights_t *list, uint16_t chapter, uint32_t byte_off);
/// 按 ID 查找划线。/ Find a highlight by ID.
book_highlight_entry_t *book_highlights_find_by_id(book_highlights_t *list, uint32_t id);

/// 从 TF 卡加载指定书籍的划线集合；未找到返回 ESP_ERR_NOT_FOUND。
/// Load a book's highlights from TF card; returns ESP_ERR_NOT_FOUND when absent.
esp_err_t book_highlight_store_load(const char *path, uint32_t file_size, book_highlights_t *out);

/// 原子保存内部索引并同步导出 /sdcard/highlights/<书名>.txt；条目数为 0 时同步清理索引与 TXT。
/// Atomically save internal index and export /sdcard/highlights/<title>.txt; removes both when count is zero.
esp_err_t book_highlight_store_save(book_highlights_t *list);
/// 惰性升级只写已存在的内部索引，不重建或改写用户 TXT。/ Lazily upgrade the existing internal index without writing the user's TXT export.
esp_err_t book_highlight_store_save_positions(const book_highlights_t *list);

/// 删除指定书籍的内部索引及对应导出 TXT；不存在也返回 ESP_OK。
/// Remove a book's internal index and exported TXT; absence returns ESP_OK.
esp_err_t book_highlight_store_remove(const char *path);

/// 随书籍重命名或移动迁移内部索引，并按需重命名导出 TXT。
/// Relocate internal index and rename exported TXT when a book is renamed or moved.
esp_err_t book_highlight_store_relocate(const char *old_path, const char *new_path,
                                        uint32_t file_size, const char *new_title);
