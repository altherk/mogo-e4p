/* SPDX-License-Identifier: Apache-2.0
 * 中文：阅读字号与行高倍率的统一范围；设置、备份、进度和滑杆必须使用相同边界。
 * English: Shared reader type-size and line-height limits for settings, backups, progress and slider controls.
 */
#pragma once
#define BOOK_READER_PX_MIN 18
#define BOOK_READER_PX_MAX 90
#define BOOK_READER_PX_DEFAULT 48

// 持久化行高倍率；界面只显示超过 100% 的部分。/ Store total pitch; show only leading above 100%.
#define BOOK_READER_LINE_MIN 100
#define BOOK_READER_LINE_MAX 200
#define BOOK_READER_LINE_DEFAULT 130
