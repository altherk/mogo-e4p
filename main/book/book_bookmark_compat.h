/*
 * 中文：阅读书签兼容入口，拥有旧 NVS 路径与 TF 回退／迁移顺序。
 * English: Reader bookmark compatibility, owning the legacy NVS route and card fallback/migration ordering.
 */
#pragma once
#include "book_bookmark_format.h"
#include "esp_err.h"

/// 分配空的 v3 记录；调用者填写身份与条目并释放。/ Allocate a v3 record; caller fills identity and entries and frees it.
reader_bookmarks_unbounded_t *book_bookmark_alloc(uint32_t count);
/// 先读卡目录，合法缺失才查旧 NVS；返回值由调用方释放。/ Read card first, fall back only if absent; caller frees the returned record.
esp_err_t book_bookmark_compat_load(const char *path,uint32_t file_size,reader_bookmarks_unbounded_t **out);
/// 按记录的完整书路径选择存储；卡提交成功之后才清旧键。/ Route by the complete book path; clear legacy only after committing card data.
esp_err_t book_bookmark_compat_save(const reader_bookmarks_unbounded_t *marks);
/// 先清旧键，成功才删卡侧车，防止书签复活。/ Clear legacy before removing the sidecar so bookmarks cannot reappear.
esp_err_t book_bookmark_compat_remove(const char *path,uint32_t file_size);
/// 仅处理已挂载卡上匹配的书；不从绘制或未挂载路径调用。/ Migrate only matching books on the mounted card; never call from paint or with the card unavailable.
size_t book_bookmark_migrate_card_nvs(void);
