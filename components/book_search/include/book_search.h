/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 离线书名匹配；不读取文件或修改输入。
 * Offline filename matching without file access or input mutation.
 * 冻结：逐字多音候选，不做词语分词；查询最多64字节，书名最多255字节。
 * Frozen: per-character polyphonic alternatives, no word segmentation; query <=64 bytes, filename <=255 bytes.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// 中文原文、英文不区分大小写子串、全拼或中英首字母匹配；忽略 TXT/EPUB 扩展名。
/// Match Chinese text, ASCII-insensitive substrings, full pinyin or Chinese/English initials; ignore TXT/EPUB extensions.
/// 拼音查询可空格分隔，v表示ü；空查询匹配全部。无效UTF-8、NULL或超长输入返回false。
/// Pinyin queries may contain separating spaces; v represents ü. Empty queries match all; invalid UTF-8, NULL or oversized input returns false.
bool book_search_match(const char* filename, const char* query);
/// 精确无声调拼音的单字候选；先常用字，再 GB2312 常用字和其余基本汉字；skip 用于候选翻页。
/// Single-character candidates for an exact toneless syllable; common glyphs first, then GB2312 and other basic Han; skip pages.
size_t book_search_candidates(const char* syllable, uint32_t* out, size_t cap, size_t skip);

/// 只读音节枚举，越界返回 NULL；与单字输入共享字表。/ Enumerate shared immutable syllables; NULL past the end.
const char *book_search_syllable(size_t index);

/// 首字母位掩码：bit 0..25 对应 A..Z，bit 26 对应 #（数字或其他无拼音开头）。
/// Initials bitmask: bits 0..25 map to A..Z and bit 26 maps to # (digits or non-pinyin tokens).
#define BOOK_SEARCH_INITIAL_OTHER (UINT32_C(1) << 26)
#define BOOK_SEARCH_INITIAL_MASK_ALL ((UINT32_C(1) << 27) - 1u)

/// 书架首字母连续前缀匹配：跳过前导空白与常见书名号/括号后，从首个有效词起按多音首字母严格前缀匹配；
/// 成功时把紧邻下一有效词的可选首字母写入 *next_mask（末尾为 0）；空前缀返回 true 并给出首字掩码。
/// Consecutive initials prefix match for shelf quick search: skips leading whitespace/brackets, matches
/// polyphonic initials strictly from the first meaningful token, and writes the next token's mask to *next_mask.
bool book_search_initials_prefix(const char* filename, const char* prefix, uint32_t* next_mask);

/// 按拼音字母序比较书名：跳过前导空白与常见书名号/括号，字母与拼音排在数字/符号之前，同键按原文顺序决胜。
/// Compare display titles in pinyin/alphabetical order, placing letters/pinyin before digits/symbols with a deterministic tie-break.
int book_search_compare_name(const char* a, const char* b);
