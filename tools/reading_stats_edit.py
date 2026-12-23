#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
貉在 Where / MOGO 4P 阅读统计（.readpico/reading-stats）离线编辑工具。

用途：在电脑上对 TF 卡中的阅读统计文件做「局部修改」，所有操作只改指定的书，
     其余书和其余日期的数据保持不变：
       · 合并——把两本（或多本）不同版本文件的阅读记录合并到主书名下：
         时长、翻页、天数、章节、起止日期相加；同一天都有记录的，合并为一条
         （时长、翻页相加，已读章节位图取并集，起止进度保留主书的值）。
       · 删除——只删除某一本书（或几本书）的全部阅读记录，并同步修正总索引里
         的每日汇总、书目汇总、连续阅读窗口与月分片。
     两种操作都会同步修正总索引里的每日汇总、书目汇总、连续阅读窗口与月分片。

  不带参数运行（或运行 `gui`）会打开一个简单的图形窗口：选文件夹 → 看表格 →
  选中书设为「主书」并加入其它书 → 核对合并预览 → 执行（自动备份）。
  也支持下面的命令行子命令，便于批处理或核对。

文件格式（与固件 main/services/reading_journal_model.c 一致，均为小端）：
  index.bin (MGS1)  总索引：打卡窗口 + 书目目录 + 全历史日汇总 + 月份目录
  mYYYYMM.bin (MGM1) 月分片：每行 = 某本书某一天的时长/翻页/进度/已读章节位图
  校验和：文件偏移 8..11 处的 4 字节不参与，其余字节做 FNV-1a 32 位。

使用前注意：
  1. 先在设备上正常关机，再拔出 TF 卡插到电脑。
  2. 把 TF 卡里的 .readpico\\reading-stats 文件夹整个复制到电脑上操作（推荐），
     改完再覆盖回 TF 卡；也可以直接指定 TF 卡上的路径。
  3. 工具默认只做演练（dry-run），不会改文件；加 --apply 或点「执行」才真正写入，
     并在同级目录自动生成 reading-stats.backup-时间戳 备份。
  4. 需要 Python 3.8+（图形窗口需要带 tkinter 的 Python），只用标准库。

示例：
  python reading_stats_edit.py                              （打开图形窗口）
  python reading_stats_edit.py gui D:\\reading-stats
  python reading_stats_edit.py list   D:\\reading-stats
  python reading_stats_edit.py verify D:\\reading-stats
  python reading_stats_edit.py merge  D:\\reading-stats --primary 1234567890123456789 --book 9876543210987654321
  python reading_stats_edit.py merge  D:\\reading-stats --primary "三体 新版.epub" --title "三体 旧版" --apply
  python reading_stats_edit.py remove D:\\reading-stats --title 不喜欢
  python reading_stats_edit.py remove D:\\reading-stats --book 1234567890123456789 --apply
  python reading_stats_edit.py rows   D:\\reading-stats --book 1234567890123456789
"""
import argparse
import calendar
import datetime as _dt
import os
import shutil
import struct
import sys
import time
from pathlib import Path

try:  # 避免中文 Windows 控制台 GBK 编码打印书名/路径时报错
    sys.stdout.reconfigure(errors="replace")
    sys.stderr.reconfigure(errors="replace")
except Exception:
    pass

INDEX_LIMIT = 512 * 1024
MONTH_LIMIT = 640 * 1024
MAX_BOOKS = 512
MAX_DAYS = 4096
MAX_MONTHS = 256
MAX_ROWS = 512
STREAK_DAYS = 7
STREAK_GOAL_MS = 30 * 60000
PCT_UNKNOWN = 0xFF
SERIAL_MIN = 19723  # 2024-01-01，与固件一致
SERIAL_MAX = 47481  # 2099-12-31
_EPOCH = _dt.date(1970, 1, 1)


class FormatError(Exception):
    pass


# ---------------- 基础工具 ----------------
def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def i32(b, o):
    return struct.unpack_from("<i", b, o)[0]


def u64(b, o):
    return struct.unpack_from("<Q", b, o)[0]


def p16(n):
    return struct.pack("<H", n & 0xFFFF)


def p32(n):
    return struct.pack("<I", n & 0xFFFFFFFF)


def p64(n):
    return struct.pack("<Q", n & 0xFFFFFFFFFFFFFFFF)


def fnv_skip8(data):
    """FNV-1a 32，跳过偏移 8..11（校验和自身所在位置）。"""
    value = 2166136261
    for i, byte in enumerate(data):
        if 8 <= i < 12:
            continue
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def serial_valid(s):
    return SERIAL_MIN <= s <= SERIAL_MAX


def month_valid(ym):
    if ym < 202401 or ym > 209912:
        return False
    return 1 <= ym % 100 <= 12


def month_start_serial(ym):
    y, m = divmod(ym, 100)
    return _dt.date(y, m, 1).toordinal() - _EPOCH.toordinal()


def serial_from(ym, day):
    return month_start_serial(ym) + day - 1


def serial_to_date(serial):
    if not serial_valid(serial):
        return None
    return _EPOCH + _dt.timedelta(days=serial)


def fmt_ms(ms):
    total_min = ms // 60000
    h, m = divmod(total_min, 60)
    if h:
        return "%d小时%02d分" % (h, m)
    if m:
        return "%d分" % m
    return "%d秒" % (ms // 1000)


def dec_text(raw):
    return raw.decode("utf-8", errors="replace")


def sat_add(a, b, bits):
    return min((1 << bits) - 1, a + b)


def popcount(raw):
    return sum(bin(x).count("1") for x in raw)


def fmt_size(n):
    if n >= 1024 * 1024:
        return "%.1f MB" % (n / (1024.0 * 1024.0))
    if n >= 1024:
        return "%.1f KB" % (n / 1024.0)
    return "%d B" % n


def fmt_date(serial):
    d = serial_to_date(serial)
    return d.isoformat() if d else "—"


def fmt_pct(v):
    if v == PCT_UNKNOWN or v > 100:
        return "未知"
    return "%d%%" % v


# ---------------- MGS1 总索引 ----------------
def parse_index(data):
    if len(data) < 64 or data[:4] != b"MGS1":
        raise FormatError("index.bin 不是有效的 MGS1 文件")
    length = u32(data, 4)
    if length != len(data) or len(data) > INDEX_LIMIT:
        raise FormatError("index.bin 长度字段不符（%d != %d）" % (length, len(data)))
    if fnv_skip8(data) != u32(data, 8):
        raise FormatError("index.bin 校验和不匹配，文件可能损坏")
    ext = data[54]
    if ext > 1:
        raise FormatError("index.bin 扩展标志非法：%d" % ext)
    book_bytes = 52 if ext else 44
    streak = {
        "day": i32(data, 12),
        "before": u32(data, 16),
        "ms": [u32(data, 20 + 4 * i) for i in range(STREAK_DAYS)],
    }
    bcount, dcount, mcount = u16(data, 48), u16(data, 50), u16(data, 52)
    if bcount > MAX_BOOKS or dcount > MAX_DAYS or mcount > MAX_MONTHS:
        raise FormatError("index.bin 头部计数越界")
    at = 64
    books = []
    for _ in range(bcount):
        if len(data) - at < book_bytes:
            raise FormatError("index.bin 书目区被截断")
        b = {
            "id": u64(data, at),
            "file_size": u32(data, at + 8),
            "total_ms": u64(data, at + 12),
            "total_turns": u32(data, at + 20),
            "total_chapters": u32(data, at + 24),
            "reading_days": u16(data, at + 28),
            "first_pct": data[at + 30],
            "last_pct": data[at + 31],
            "first_day": i32(data, at + 32),
            "last_day": i32(data, at + 36),
            "title_len": data[at + 40],
            "path_len": u16(data, at + 41),
            "legacy": u64(data, at + 44) if book_bytes == 52 else 0,
        }
        tlen, plen = b["title_len"], b["path_len"]
        if not b["id"] or not tlen or tlen >= 128 or plen >= 288:
            raise FormatError("index.bin 书目条目非法")
        if len(data) - at - book_bytes < tlen + plen:
            raise FormatError("index.bin 书目字符串越界")
        at += book_bytes
        b["title"] = data[at:at + tlen]
        at += tlen
        b["path"] = data[at:at + plen]
        at += plen
        books.append(b)
    days = []
    if len(data) - at < dcount * 16:
        raise FormatError("index.bin 日汇总区被截断")
    prev = 0
    for _ in range(dcount):
        d = {
            "serial": u32(data, at),
            "ms": u32(data, at + 4),
            "turns": u32(data, at + 8),
            "chapters": u16(data, at + 12),
            "books": u16(data, at + 14),
        }
        if not serial_valid(d["serial"]) or d["serial"] <= prev:
            raise FormatError("index.bin 日汇总排序或日期非法")
        prev = d["serial"]
        days.append(d)
        at += 16
    months = []
    if len(data) - at < mcount * 4:
        raise FormatError("index.bin 月份目录被截断")
    prev_m = 0
    for _ in range(mcount):
        ym = u32(data, at)
        if not month_valid(ym) or ym <= prev_m:
            raise FormatError("index.bin 月份目录非法")
        prev_m = ym
        months.append(ym)
        at += 4
    if at != len(data):
        raise FormatError("index.bin 尾部有多余字节")
    return {"ext": ext, "streak": streak, "books": books, "days": days, "months": months}


def encode_index(idx):
    has_legacy = any(b["legacy"] for b in idx["books"])
    book_bytes = 52 if (idx["ext"] or has_legacy) else 44
    size = 64
    for b in idx["books"]:
        size += book_bytes + len(b["title"]) + len(b["path"])
    size += len(idx["days"]) * 16 + len(idx["months"]) * 4
    if size > INDEX_LIMIT:
        raise FormatError("index.bin 超过 512KB 上限")
    if len(idx["books"]) > MAX_BOOKS or len(idx["days"]) > MAX_DAYS or len(idx["months"]) > MAX_MONTHS:
        raise FormatError("index.bin 条目计数超过固件上限")
    out = bytearray(size)
    out[0:4] = b"MGS1"
    out[4:8] = p32(size)
    out[12:16] = struct.pack("<i", idx["streak"]["day"])
    out[16:20] = p32(idx["streak"]["before"])
    for i in range(STREAK_DAYS):
        out[20 + 4 * i:24 + 4 * i] = p32(idx["streak"]["ms"][i])
    out[48:50] = p16(len(idx["books"]))
    out[50:52] = p16(len(idx["days"]))
    out[52:54] = p16(len(idx["months"]))
    out[54] = 1 if book_bytes == 52 else 0
    at = 64
    for b in idx["books"]:
        out[at:at + 8] = p64(b["id"])
        out[at + 8:at + 12] = p32(b["file_size"])
        out[at + 12:at + 20] = p64(b["total_ms"])
        out[at + 20:at + 24] = p32(b["total_turns"])
        out[at + 24:at + 28] = p32(b["total_chapters"])
        out[at + 28:at + 30] = p16(b["reading_days"])
        out[at + 30] = b["first_pct"] & 0xFF
        out[at + 31] = b["last_pct"] & 0xFF
        out[at + 32:at + 36] = struct.pack("<i", b["first_day"])
        out[at + 36:at + 40] = struct.pack("<i", b["last_day"])
        out[at + 40] = len(b["title"])
        out[at + 41:at + 43] = p16(len(b["path"]))
        out[at + 43] = 0
        if book_bytes == 52:
            out[at + 44:at + 52] = p64(b["legacy"])
        at += book_bytes
        out[at:at + len(b["title"])] = b["title"]
        at += len(b["title"])
        out[at:at + len(b["path"])] = b["path"]
        at += len(b["path"])
    for d in idx["days"]:
        out[at:at + 4] = p32(d["serial"])
        out[at + 4:at + 8] = p32(d["ms"])
        out[at + 8:at + 12] = p32(d["turns"])
        out[at + 12:at + 14] = p16(d["chapters"])
        out[at + 14:at + 16] = p16(d["books"])
        at += 16
    for ym in idx["months"]:
        out[at:at + 4] = p32(ym)
        at += 4
    out[8:12] = p32(fnv_skip8(bytes(out)))
    return bytes(out)


# ---------------- MGM1 月分片 ----------------
def parse_month(data, name=""):
    if len(data) < 24 or data[:4] != b"MGM1":
        raise FormatError("%s 不是有效的 MGM1 文件" % name)
    length = u32(data, 4)
    if length != len(data) or len(data) > MONTH_LIMIT:
        raise FormatError("%s 长度字段不符" % name)
    if fnv_skip8(data) != u32(data, 8):
        raise FormatError("%s 校验和不匹配，文件可能损坏" % name)
    month = u32(data, 12)
    rows_n = u16(data, 16)
    if not month_valid(month) or rows_n > MAX_ROWS:
        raise FormatError("%s 月份或行数非法" % name)
    max_day = calendar.monthrange(month // 100, month % 100)[1]
    rows = []
    seen = set()
    at = 24
    for _ in range(rows_n):
        if len(data) - at < 22:
            raise FormatError("%s 行区被截断" % name)
        book = u64(data, at)
        ms = u32(data, at + 8)
        turns = u32(data, at + 12)
        day = data[at + 16]
        sp, ep = data[at + 17], data[at + 18]
        tlen = data[at + 19]
        blen = u16(data, at + 20)
        if (not book or not day or day > max_day or not tlen or tlen >= 128 or
                not blen or blen > 1024 or len(data) - at - 22 < tlen + blen or
                (sp > 100 and sp != PCT_UNKNOWN) or (ep > 100 and ep != PCT_UNKNOWN)):
            raise FormatError("%s 行内容非法" % name)
        if (book, day) in seen:
            raise FormatError("%s 存在重复的 (书, 日) 行" % name)
        seen.add((book, day))
        at += 22
        title = data[at:at + tlen]
        at += tlen
        bits = data[at:at + blen]
        at += blen
        chapters = sum(bin(x).count("1") for x in bits)
        if not chapters:
            raise FormatError("%s 行已读章节位图为空" % name)
        rows.append({
            "book": book, "ms": ms, "turns": turns, "day": day,
            "start_pct": sp, "end_pct": ep, "title": title, "bits": bits,
            "chapters": chapters,
        })
    if at != len(data):
        raise FormatError("%s 尾部有多余字节" % name)
    return {"month": month, "rows": rows}


def encode_month(shard):
    ym = shard["month"]
    rows = shard["rows"]
    if len(rows) > MAX_ROWS:
        raise FormatError("月分片行数超过 512 上限")
    size = 24 + sum(22 + len(r["title"]) + len(r["bits"]) for r in rows)
    if size > MONTH_LIMIT:
        raise FormatError("月分片超过 640KB 上限")
    out = bytearray(size)
    out[0:4] = b"MGM1"
    out[4:8] = p32(size)
    out[12:16] = p32(ym)
    out[16:18] = p16(len(rows))
    at = 24
    for r in rows:
        bits = r["bits"].rstrip(b"\x00")  # 与固件 bits_length 一致
        out[at:at + 8] = p64(r["book"])
        out[at + 8:at + 12] = p32(r["ms"])
        out[at + 12:at + 16] = p32(r["turns"])
        out[at + 16] = r["day"]
        out[at + 17] = r["start_pct"]
        out[at + 18] = r["end_pct"]
        out[at + 19] = len(r["title"])
        out[at + 20:at + 22] = p16(len(bits))
        at += 22
        out[at:at + len(r["title"])] = r["title"]
        at += len(r["title"])
        out[at:at + len(bits)] = bits
        at += len(bits)
    out[8:12] = p32(fnv_skip8(bytes(out)))
    return bytes(out)


# ---------------- 目录读写 ----------------
def index_path(d):
    return d / "index.bin"


def shard_path(d, ym):
    return d / ("m%06d.bin" % ym)


def load_all(d):
    p = index_path(d)
    if not p.exists():
        raise FormatError("找不到 %s" % p)
    idx = parse_index(p.read_bytes())
    shards = {}
    for ym in idx["months"]:
        sp = shard_path(d, ym)
        if not sp.exists():
            raise FormatError("月份目录列出了 %d，但找不到 %s" % (ym, sp.name))
        sh = parse_month(sp.read_bytes(), sp.name)
        if sh["month"] != ym:
            raise FormatError("%s 的月份字段 %d 与文件名不符" % (sp.name, sh["month"]))
        shards[ym] = sh
    # 额外检查目录里是否有未登记的月分片
    extras = []
    for f in sorted(d.glob("m[0-9]" * 6 + ".bin")):
        try:
            ym = int(f.stem[1:])
        except ValueError:
            continue
        if ym not in shards:
            extras.append(ym)
    return idx, shards, extras


def check_txn_state(d):
    """检查是否有未完成的写入事务；有则需先在设备上开机一次让它收尾。"""
    leftovers = [n for n in ("commit.bin", "commit.tmp") if (d / n).exists()]
    if leftovers:
        raise FormatError(
            "目录中存在未完成的保存事务文件（%s）。请先插回设备开机一次再正常关机后重试，"
            "以免丢失上次未提交的阅读记录。" % ", ".join(leftovers))


# ---------------- 打卡窗口重建（对齐固件 streak_rebuild_from_days） ----------------
def rebuild_streak(idx):
    st = idx["streak"]
    today = st["day"]
    if not serial_valid(today):
        return
    day_map = {d["serial"]: d for d in idx["days"]}
    for i in range(STREAK_DAYS):
        s = today - STREAK_DAYS + 1 + i
        d = day_map.get(s)
        if d:
            st["ms"][i] = min(d["ms"], STREAK_GOAL_MS)
    edge = today - STREAK_DAYS
    known = 0
    s = edge
    while serial_valid(s):
        d = day_map.get(s)
        if not d or d["ms"] < STREAK_GOAL_MS:
            break
        known += 1
        s -= 1
    before = max(known, st["before"])
    for d in reversed(idx["days"]):
        if d["serial"] > edge:
            continue
        distance = edge - d["serial"]
        if distance >= before:
            break
        if d["ms"] < STREAK_GOAL_MS:
            before = distance
            break
    st["before"] = before


# ---------------- 书目与汇总 ----------------
def summarize_book_rows(ym_rows):
    """由 [(月份, 行), ...] 重新计算书目汇总，与固件按事件累加后的结果一致。"""
    total_ms = 0
    total_turns = 0
    total_chapters = 0
    serials = set()
    ordered = []
    for ym, r in ym_rows:
        s = serial_from(ym, r["day"])
        ordered.append((s, r))
        total_ms = sat_add(total_ms, r["ms"], 64)
        total_turns = sat_add(total_turns, r["turns"], 32)
        total_chapters = sat_add(total_chapters, r["chapters"], 32)
        serials.add(s)
    ordered.sort(key=lambda x: x[0])
    first_pct = PCT_UNKNOWN
    last_pct = PCT_UNKNOWN
    first_day = last_day = 0
    if ordered:
        first_day = ordered[0][0]
        last_day = ordered[-1][0]
        # 首次已知进度取时间最早的已知 start_pct，最近进度取时间最晚的已知 end_pct（与固件一致）。
        for _, r in ordered:
            if r["start_pct"] != PCT_UNKNOWN:
                first_pct = r["start_pct"]
                break
        for _, r in reversed(ordered):
            if r["end_pct"] != PCT_UNKNOWN:
                last_pct = r["end_pct"]
                break
    return {
        "total_ms": total_ms,
        "total_turns": total_turns,
        "total_chapters": total_chapters,
        "reading_days": len(serials),
        "first_day": first_day,
        "last_day": last_day,
        "first_pct": first_pct,
        "last_pct": last_pct,
    }


def list_books(idx, shards):
    """汇总书目列表：有书目条目用条目里的统计，只存在于月分片里的书用行重算。"""
    catalog = {b["id"]: b for b in idx["books"]}
    rows_by_book = {}
    for ym in idx["months"]:
        for r in shards[ym]["rows"]:
            rows_by_book.setdefault(r["book"], []).append((ym, r))
    infos = []
    for bid, b in catalog.items():
        infos.append({
            "in_index": True,
            "id": bid,
            "title": dec_text(b["title"]),
            "path": dec_text(b["path"]),
            "file_size": b["file_size"],
            "legacy": b["legacy"],
            "total_ms": b["total_ms"],
            "total_turns": b["total_turns"],
            "total_chapters": b["total_chapters"],
            "reading_days": b["reading_days"],
            "first_day": b["first_day"],
            "last_day": b["last_day"],
            "first_pct": b["first_pct"],
            "last_pct": b["last_pct"],
            "rows": len(rows_by_book.get(bid, [])),
        })
    for bid, pairs in rows_by_book.items():
        if bid in catalog:
            continue
        stats = summarize_book_rows(pairs)
        pairs_sorted = sorted(pairs, key=lambda x: serial_from(x[0], x[1]["day"]))
        info = {
            "id": bid,
            "title": dec_text(pairs_sorted[0][1]["title"]),
            "path": "",
            "file_size": 0,
            "legacy": 0,
            "rows": len(pairs),
        }
        info.update(stats)
        info["in_index"] = False
        infos.append(info)
    infos.sort(key=lambda x: (-x["last_day"], -x["total_ms"], x["title"]))
    return infos


# ---------------- 子命令 ----------------
def resolve_books(idx, shards, args):
    """按 --book/--title/--path 解析要删除的书，返回 id -> 展示名。"""
    titles = {}
    for b in idx["books"]:
        titles[b["id"]] = dec_text(b["title"])
    for sh in shards.values():
        for r in sh["rows"]:
            titles.setdefault(r["book"], dec_text(r["title"]))
    selected = {}

    def add(bid):
        if bid not in titles:
            raise FormatError("找不到书籍 ID %d" % bid)
        selected[bid] = titles[bid]

    for raw in args.book or []:
        try:
            bid = int(raw, 0)
        except ValueError:
            raise FormatError("--book 需要十进制或 0x 开头的十六进制书籍 ID：%r" % raw)
        if bid not in titles:
            raise FormatError("书中没有 ID 为 %d 的记录" % bid)
        add(bid)
    for key, label in (("title", "书名"), ("path", "路径")):
        for sub in getattr(args, key) or []:
            if not sub:
                raise FormatError("--%s 不能为空" % key)
            hits = []
            if key == "title":
                hits = [bid for bid, t in titles.items() if sub in t]
            else:
                for b in idx["books"]:
                    if sub in dec_text(b["path"]):
                        hits.append(b["id"])
            if not hits:
                raise FormatError("没有%s包含「%s」的书籍" % (label, sub))
            for bid in hits:
                add(bid)
    return selected


def cmd_list(args):
    d = Path(args.dir)
    idx, shards, extras = load_all(d)
    print("目录：%s" % d)
    print("书目 %d 本、日汇总 %d 天、月份 %d 个" % (len(idx["books"]), len(idx["days"]), len(idx["months"])))
    if idx["books"]:
        print("\n%-3s %-20s %-10s %-6s %-6s  %s" % ("序号", "书籍ID", "累计时长", "阅读天", "翻页", "书名 / 路径"))
        for i, b in enumerate(idx["books"], 1):
            print("%-3d %-20d %-10s %-6d %-6d  %s" % (
                i, b["id"], fmt_ms(b["total_ms"]), b["reading_days"], b["total_turns"],
                dec_text(b["title"])))
            print("    %s%s" % (dec_text(b["path"]), "  [%d 字节]" % b["file_size"]))
    else:
        print("（索引里没有书目）")
    print("\n月份分片：")
    for ym in idx["months"]:
        sh = shards[ym]
        ms = sum(r["ms"] for r in sh["rows"])
        print("  m%06d.bin  %d 行  %s" % (ym, len(sh["rows"]), fmt_ms(ms)))
    if extras:
        print("警告：以下月分片未登记在 index.bin 的月份目录中：%s" % ", ".join("m%06d.bin" % x for x in extras))
    return 0


def cmd_rows(args):
    d = Path(args.dir)
    idx, shards, _ = load_all(d)
    selected = resolve_books(idx, shards, args)
    for bid in sorted(selected):
        print("\n=== %s  (ID %d) ===" % (selected[bid], bid))
        b = next((x for x in idx["books"] if x["id"] == bid), None)
        if b:
            print("累计：%s，%d 天，%d 次翻页；路径：%s" % (
                fmt_ms(b["total_ms"]), b["reading_days"], b["total_turns"], dec_text(b["path"])))
        else:
            print("（书目目录中无此 ID，仅月分片里有行）")
        for ym in idx["months"]:
            for r in shards[ym]["rows"]:
                if r["book"] == bid:
                    print("  %d-%02d: %s  %d 页  进度 %s" % (
                        ym // 100, ym % 100, fmt_ms(r["ms"]), r["turns"],
                        ("%d%%→%d%%" % (r["start_pct"], r["end_pct"])
                         if r["start_pct"] != PCT_UNKNOWN and r["end_pct"] != PCT_UNKNOWN else "未知")))
    return 0


def collect_problems(idx, shards, extras):
    """检查文件内部一致性，返回 (problems, warnings) 两个字符串列表。"""
    problems = []
    warnings = []
    day_map = {x["serial"]: x for x in idx["days"]}
    if extras:
        warnings.append("存在未登记月份的月分片：%s" % ", ".join("m%06d.bin" % x for x in extras))
    # 书目汇总 vs 月分片
    book_rows = {}
    row_days = {}
    for ym in idx["months"]:
        for r in shards[ym]["rows"]:
            s = serial_from(ym, r["day"])
            acc = row_days.setdefault(s, {"ms": 0, "turns": 0, "chapters": 0, "books": 0})
            acc["ms"] += r["ms"]
            acc["turns"] += r["turns"]
            acc["chapters"] += r["chapters"]
            acc["books"] += 1
            b = book_rows.setdefault(r["book"], {"ms": 0, "turns": 0, "chapters": 0, "serials": set(),
                                                 "first": None, "last": None})
            b["ms"] += r["ms"]
            b["turns"] += r["turns"]
            b["chapters"] += r["chapters"]
            b["serials"].add(s)
            b["first"] = s if b["first"] is None else min(b["first"], s)
            b["last"] = s if b["last"] is None else max(b["last"], s)
    index_ids = set()
    for b in idx["books"]:
        index_ids.add(b["id"])
        rows = book_rows.get(b["id"])
        if not rows:
            warnings.append("书目「%s」在索引中但没有月分片行（可能已清空）" % dec_text(b["title"]))
            continue
        diffs = []
        if b["total_ms"] != rows["ms"] and rows["ms"] < 0xFFFFFFFFFFFFFFFF:
            diffs.append("时长 %d≠%d" % (b["total_ms"], rows["ms"]))
        if b["total_turns"] != rows["turns"]:
            diffs.append("翻页 %d≠%d" % (b["total_turns"], rows["turns"]))
        if b["total_chapters"] != rows["chapters"]:
            diffs.append("章节 %d≠%d" % (b["total_chapters"], rows["chapters"]))
        if b["reading_days"] != len(rows["serials"]):
            diffs.append("天数 %d≠%d" % (b["reading_days"], len(rows["serials"])))
        if b["first_day"] != (rows["first"] or 0):
            diffs.append("首读日 %d≠%d" % (b["first_day"], rows["first"]))
        if b["last_day"] != (rows["last"] or 0):
            diffs.append("末读日 %d≠%d" % (b["last_day"], rows["last"]))
        if diffs:
            problems.append("书目「%s」(%d)：%s" % (dec_text(b["title"]), b["id"], "；".join(diffs)))
    for bid, rows in book_rows.items():
        if bid not in index_ids:
            problems.append("月分片里的书籍 ID %d 不在 index.bin 书目目录中" % bid)
    # 日汇总 vs 月分片
    all_serials = sorted(set(day_map) | set(row_days))
    for s in all_serials:
        d0 = day_map.get(s)
        r0 = row_days.get(s)
        if d0 and not r0:
            warnings.append("%s 在日汇总中有记录（%s），但月分片无对应行" % (
                serial_to_date(s), fmt_ms(d0["ms"])))
            continue
        if r0 and not d0:
            problems.append("%s 月分片有记录，但 index.bin 日汇总缺失" % serial_to_date(s))
            continue
        diffs = []
        if d0["ms"] != r0["ms"]:
            diffs.append("时长 %d≠%d" % (d0["ms"], r0["ms"]))
        if d0["turns"] != r0["turns"]:
            diffs.append("翻页 %d≠%d" % (d0["turns"], r0["turns"]))
        if d0["chapters"] != r0["chapters"]:
            diffs.append("章节 %d≠%d" % (d0["chapters"], r0["chapters"]))
        if d0["books"] != r0["books"]:
            diffs.append("书籍数 %d≠%d" % (d0["books"], r0["books"]))
        if diffs:
            problems.append("%s 日汇总与月分片不一致：%s" % (serial_to_date(s), "；".join(diffs)))
    # 数量上限
    if len(idx["books"]) > MAX_BOOKS:
        problems.append("书目数超过固件上限")
    if len(idx["days"]) > MAX_DAYS:
        problems.append("日汇总数超过固件上限")
    if len(idx["months"]) > MAX_MONTHS:
        problems.append("月份数超过固件上限")
    return problems, warnings


def cmd_verify(args):
    d = Path(args.dir)
    idx, shards, extras = load_all(d)
    problems, warnings = collect_problems(idx, shards, extras)
    for w in warnings:
        print("提示：" + w)
    if problems:
        print("发现 %d 处不一致：" % len(problems))
        for p in problems[:80]:
            print("  - " + p)
        if len(problems) > 80:
            print("  ...（其余 %d 处省略）" % (len(problems) - 80))
        return 1
    print("校验通过：index.bin 与 %d 个月分片校验和正确，书目/日汇总与月分片一致。" % len(idx["months"]))
    return 0


def build_remove(idx, shards, selected):
    """计算删除若干本书后的新索引与月分片，不修改原数据。

    返回 (new_idx, touched, removed_months, stats)：
      touched: {ym: 该月保留的行列表}（仅含有改动的月份，删空时为空列表）
      removed_months: 删空后应整个移除的月份
    """
    delta = {}
    touched = {}
    removed_rows = 0
    for ym in idx["months"]:
        sh = shards[ym]
        keep = []
        removed_here = 0
        for r in sh["rows"]:
            if r["book"] in selected:
                s = serial_from(ym, r["day"])
                acc = delta.setdefault(s, {"ms": 0, "turns": 0, "chapters": 0, "books": 0})
                acc["ms"] += r["ms"]
                acc["turns"] += r["turns"]
                acc["chapters"] += r["chapters"]
                acc["books"] += 1
                removed_here += 1
            else:
                keep.append(r)
        if removed_here:
            touched[ym] = keep
            removed_rows += removed_here
    new_days = []
    dropped_days = 0
    for d0 in idx["days"]:
        acc = delta.get(d0["serial"])
        if not acc:
            new_days.append(d0)
            continue
        nd = {
            "serial": d0["serial"],
            "ms": max(0, d0["ms"] - acc["ms"]),
            "turns": max(0, d0["turns"] - acc["turns"]),
            "chapters": max(0, d0["chapters"] - acc["chapters"]),
            "books": max(0, d0["books"] - acc["books"]),
        }
        if nd["ms"] == 0 and nd["turns"] == 0 and nd["chapters"] == 0 and nd["books"] == 0:
            dropped_days += 1
            continue
        new_days.append(nd)
    new_books = [b for b in idx["books"] if b["id"] not in selected]
    removed_months = [ym for ym, keep in touched.items() if not keep]
    new_months = [ym for ym in idx["months"] if ym not in removed_months]
    new_idx = {
        "ext": idx["ext"],
        "streak": {"day": idx["streak"]["day"], "before": idx["streak"]["before"],
                   "ms": list(idx["streak"]["ms"])},
        "books": new_books,
        "days": new_days,
        "months": new_months,
    }
    rebuild_streak(new_idx)
    stats = {"removed_rows": removed_rows, "delta_days": len(delta), "dropped_days": dropped_days}
    return new_idx, touched, removed_months, stats


def write_reading_stats(d, new_index_bytes, shard_bytes, removed_months):
    """把修改写回目录：先整目录备份，再原子替换月分片与 index.bin，并清理旧残留。"""
    stamp = time.strftime("%Y%m%d-%H%M%S")
    backup = d.with_name(d.name + ".backup-" + stamp)
    n = 1
    while backup.exists():
        backup = d.with_name("%s.backup-%s-%d" % (d.name, stamp, n))
        n += 1
    shutil.copytree(d, backup)
    # 写月分片
    for ym, data in shard_bytes.items():
        tmp = d / ("m%06d.tmp" % ym)
        tmp.write_bytes(data)
        os.replace(tmp, shard_path(d, ym))
        extra = d / ("m%06d.bak" % ym)
        if extra.exists():
            extra.unlink()
    for ym in removed_months:
        for name in ("m%06d.bin" % ym, "m%06d.bak" % ym, "m%06d.tmp" % ym, "m%06d.new" % ym):
            f = d / name
            if f.exists():
                f.unlink()
    # 写 index
    tmp = d / "index.tmp"
    tmp.write_bytes(new_index_bytes)
    os.replace(tmp, index_path(d))
    # 清理旧备份与事务残留，防止设备回退到旧数据
    for pat in ("index.bak", "index.new", "index.tmp", "commit.bin", "commit.tmp", "*.new", "*.tmp"):
        for f in d.glob(pat):
            try:
                f.unlink()
            except OSError:
                pass
    return backup


def cmd_remove(args):
    d = Path(args.dir)
    check_txn_state(d)
    idx, shards, _ = load_all(d)
    selected = resolve_books(idx, shards, args)
    if not selected:
        raise FormatError("请用 --book / --title / --path 指定要删除记录的书")
    print("将删除以下书籍的阅读记录：")
    for bid in sorted(selected):
        b = next((x for x in idx["books"] if x["id"] == bid), None)
        rows = sum(1 for ym in idx["months"] for r in shards[ym]["rows"] if r["book"] == bid)
        print("  - ID %d  %s%s（%d 行日记录%s）" % (
            bid, selected[bid], "" if b else " [仅月分片有行]",
            rows, "，累计 %s" % fmt_ms(b["total_ms"]) if b else ""))
    new_idx, touched, removed_months, stats = build_remove(idx, shards, set(selected))
    print("\n影响范围：")
    print("  - 书目目录：删除 %d 条，保留 %d 条" % (len(idx["books"]) - len(new_idx["books"]), len(new_idx["books"])))
    print("  - 月分片：%d 个月有改动%s" % (
        len(touched),
        "，其中 %s 删空后整个分片移除" % ", ".join("m%06d" % m for m in removed_months) if removed_months else ""))
    print("  - 日汇总：%d 天数值减少，%d 天清零后移除，剩余 %d 天" % (
        stats["delta_days"], stats["dropped_days"], len(new_idx["days"])))
    # 预编码检查
    new_index_bytes = encode_index(new_idx)
    new_shard_bytes = {}
    for ym, keep in touched.items():
        if keep:
            new_shard_bytes[ym] = encode_month({"month": ym, "rows": keep})
    # 合理性检查：重新解析一次
    parse_index(new_index_bytes)
    for ym, data in new_shard_bytes.items():
        parse_month(data, "m%06d.bin" % ym)
    if not args.apply:
        print("\n以上为演练结果，未修改任何文件。确认无误后请加 --apply 执行（会自动先备份原目录）。")
        return 0
    backup = write_reading_stats(d, new_index_bytes, new_shard_bytes, removed_months)
    print("\n已备份原目录到：%s" % backup)
    print("写入完成：已更新 index.bin 与 %d 个月分片%s。" % (
        len(new_shard_bytes), "，删除 %d 个空分片" % len(removed_months) if removed_months else ""))
    print("请把修改后的 reading-stats 文件夹放回 TF 卡原位置（确保设备已关机），再开机查看。")
    return 0


# ---------------- 合并书籍记录 ----------------
def merge_two_rows(primary_row, other_row, title):
    """同一天的两条记录合成一条：时长/翻页相加，已读章节位图取并集，进度优先主书。"""
    max_len = max(len(primary_row["bits"]), len(other_row["bits"]))
    bits = bytearray(max_len)
    for i, v in enumerate(primary_row["bits"]):
        bits[i] |= v
    for i, v in enumerate(other_row["bits"]):
        bits[i] |= v
    bits_bytes = bytes(bits).rstrip(b"\x00")
    chapters = popcount(bits_bytes)
    sp = primary_row["start_pct"] if primary_row["start_pct"] != PCT_UNKNOWN else other_row["start_pct"]
    ep = primary_row["end_pct"] if primary_row["end_pct"] != PCT_UNKNOWN else other_row["end_pct"]
    return {
        "book": primary_row["book"],
        "ms": sat_add(primary_row["ms"], other_row["ms"], 32),
        "turns": sat_add(primary_row["turns"], other_row["turns"], 32),
        "day": primary_row["day"],
        "start_pct": sp,
        "end_pct": ep,
        "title": title,
        "bits": bits_bytes,
        "chapters": chapters,
    }


def merge_books(idx, shards, primary_id, other_ids, extras=()):
    """把 other_ids 的阅读记录并入主书 primary_id（纯计算，不修改入参）。

    返回 (new_idx, changed_shards, report)：
      changed_shards: {ym: {"month": ym, "rows": 合并后该月全部行}}，仅含有改动的月份
      report: 合并前后的书目信息与重叠日说明，用于预览与控制台输出
    """
    others = []
    for oid in other_ids:
        if oid != primary_id and oid not in others:
            others.append(oid)
    if not others:
        raise FormatError("至少要选择一本要并入主书的书")

    catalog = {b["id"]: b for b in idx["books"]}
    known_titles = {b["id"]: b["title"] for b in idx["books"]}
    rows_by_book = {}
    for ym in idx["months"]:
        for r in shards[ym]["rows"]:
            rows_by_book.setdefault(r["book"], []).append((ym, r))
            known_titles.setdefault(r["book"], r["title"])
    if primary_id not in known_titles:
        raise FormatError("找不到主书 ID %d" % primary_id)
    for oid in others:
        if oid not in known_titles:
            raise FormatError("找不到要并入的书籍 ID %d" % oid)

    before_map = {inf["id"]: inf for inf in list_books(idx, shards)}
    pcat = catalog.get(primary_id)
    if pcat is not None:
        primary_title = pcat["title"]
    else:
        pairs = rows_by_book.get(primary_id) or []
        primary_title = pairs[0][1]["title"] if pairs else b""
    if not primary_title:
        raise FormatError("主书书名为空，无法作为合并后的书名")
    other_set = set(others)

    warnings = []
    if extras:
        warnings.append("以下月分片未登记在总索引的月份目录中，未参与合并：%s" % ", ".join("m%06d.bin" % x for x in extras))
    for oid in others:
        ocat = catalog.get(oid)
        if pcat is not None and ocat is not None and pcat["legacy"] and ocat["legacy"] and pcat["legacy"] != ocat["legacy"]:
            warnings.append("「%s」带有与主书不同的旧版迁移标识，合并后只保留主书的标识。" % dec_text(ocat["title"]))
    # 如果所选书的书目汇总与逐日记录本来就不一致，提醒合并后按逐日记录重算。
    for bid in [primary_id] + others:
        pairs = rows_by_book.get(bid) or []
        if not pairs:
            if bid == primary_id:
                warnings.append("主书「%s」在书目索引中有汇总，但没有任何逐日记录行；合并后主书汇总只看逐日记录。" % before_map[bid]["title"])
            continue
        st = summarize_book_rows(pairs)
        before = before_map[bid]
        diffs = []
        if before["total_ms"] != st["total_ms"]:
            diffs.append("时长")
        if before["total_turns"] != st["total_turns"]:
            diffs.append("翻页")
        if before["total_chapters"] != st["total_chapters"]:
            diffs.append("章节")
        if before["reading_days"] != st["reading_days"]:
            diffs.append("天数")
        if diffs:
            warnings.append("「%s」的书目汇总与逐日记录本来就不一致（%s），合并后主书汇总将按逐日记录重新计算。" % (
                before["title"], "、".join(diffs)))

    changed = {}
    day_delta = {}
    overlap_days = set()
    overlap_merge_count = 0
    moved_rows = 0
    chapter_overlap = 0
    for ym in idx["months"]:
        rows = shards[ym]["rows"]
        if not any(r["book"] in other_set for r in rows):
            continue
        new_rows = []
        primary_pos = {}  # day -> 主书行在 new_rows 中的位置
        for r in rows:
            bid = r["book"]
            if bid == primary_id:
                primary_pos[r["day"]] = len(new_rows)
                new_rows.append(dict(r))
            elif bid in other_set:
                day = r["day"]
                if day in primary_pos:
                    pos = primary_pos[day]
                    old = new_rows[pos]
                    merged = merge_two_rows(old, r, primary_title)
                    serial = serial_from(ym, day)
                    acc = day_delta.setdefault(serial, {"ms": 0, "turns": 0, "chapters": 0, "books": 0})
                    acc["ms"] += merged["ms"] - old["ms"] - r["ms"]
                    acc["turns"] += merged["turns"] - old["turns"] - r["turns"]
                    acc["chapters"] += merged["chapters"] - old["chapters"] - r["chapters"]
                    acc["books"] -= 1
                    chapter_overlap += old["chapters"] + r["chapters"] - merged["chapters"]
                    overlap_days.add(serial)
                    overlap_merge_count += 1
                    new_rows[pos] = merged
                else:
                    nr = dict(r)
                    nr["book"] = primary_id
                    nr["title"] = primary_title
                    primary_pos[day] = len(new_rows)
                    new_rows.append(nr)
                    moved_rows += 1
            else:
                new_rows.append(dict(r))
        changed[ym] = {"month": ym, "rows": new_rows}

    # 更新每日汇总（重叠合并日减少书籍计数、去重重复章节）
    day_map = {d0["serial"]: d0 for d0 in idx["days"]}
    missing = [s0 for s0 in day_delta if s0 not in day_map]
    if missing:
        raise FormatError("日汇总缺少 %s 的记录，文件本身可能不一致，请先执行校验。" % "、".join(fmt_date(x) for x in sorted(missing)))
    new_days = []
    for d0 in idx["days"]:
        acc = day_delta.get(d0["serial"])
        if not acc:
            new_days.append(dict(d0))
            continue
        new_days.append({
            "serial": d0["serial"],
            "ms": max(0, d0["ms"] + acc["ms"]),
            "turns": max(0, d0["turns"] + acc["turns"]),
            "chapters": max(0, d0["chapters"] + acc["chapters"]),
            "books": max(0, d0["books"] + acc["books"]),
        })

    # 按合并后的逐日记录重算主书汇总，并移除并入书的书目条目
    merged_pairs = []
    for ym in idx["months"]:
        src_rows = changed[ym]["rows"] if ym in changed else shards[ym]["rows"]
        for r in src_rows:
            if r["book"] == primary_id:
                merged_pairs.append((ym, r))
    merged_stats = summarize_book_rows(merged_pairs)

    new_books = []
    primary_entry = None
    for b in idx["books"]:
        if b["id"] == primary_id:
            nb = dict(b)
            nb.update(merged_stats)
            new_books.append(nb)
            primary_entry = nb
        elif b["id"] in other_set:
            continue
        else:
            new_books.append(dict(b))
    if primary_entry is None:
        nb = {
            "id": primary_id, "file_size": 0, "total_ms": 0, "total_turns": 0,
            "total_chapters": 0, "reading_days": 0, "first_pct": PCT_UNKNOWN,
            "last_pct": PCT_UNKNOWN, "first_day": 0, "last_day": 0,
            "legacy": 0, "title": primary_title, "path": b"",
        }
        nb.update(merged_stats)
        new_books.append(nb)
        primary_entry = nb

    new_idx = {
        "ext": idx["ext"],
        "streak": {"day": idx["streak"]["day"], "before": idx["streak"]["before"],
                   "ms": list(idx["streak"]["ms"])},
        "books": new_books,
        "days": new_days,
        "months": list(idx["months"]),
    }
    rebuild_streak(new_idx)

    after_info = {
        "in_index": True,
        "id": primary_id,
        "title": dec_text(primary_entry["title"]),
        "path": dec_text(primary_entry["path"]),
        "file_size": primary_entry["file_size"],
        "legacy": primary_entry["legacy"],
        "rows": len(merged_pairs),
    }
    for key in ("total_ms", "total_turns", "total_chapters", "reading_days",
                "first_day", "last_day", "first_pct", "last_pct"):
        after_info[key] = primary_entry[key]

    report = {
        "primary_before": before_map[primary_id],
        "others_before": [before_map[oid] for oid in others],
        "after": after_info,
        "overlap_days": sorted(overlap_days),
        "overlap_merge_count": overlap_merge_count,
        "moved_rows": moved_rows,
        "chapter_overlap": chapter_overlap,
        "changed_months": sorted(changed),
        "warnings": warnings,
    }
    return new_idx, changed, report


def _book_block_lines(title_line, info, pad="  "):
    if info["in_index"]:
        meta = "书籍ID %d，文件大小 %s" % (info["id"], fmt_size(info["file_size"]))
    else:
        meta = "书籍ID %d，书目索引中缺失（仅月分片有逐日记录）" % info["id"]
    lines = [title_line + "（%s）" % meta]
    lines.append(pad + "累计 %s · 阅读 %d 天 · 首读 %s · 末读 %s" % (
        fmt_ms(info["total_ms"]), info["reading_days"],
        fmt_date(info["first_day"]), fmt_date(info["last_day"])))
    lines.append(pad + "翻页 %d · 章节 %d" % (info["total_turns"], info["total_chapters"]))
    if info["in_index"]:
        lines.append(pad + "路径 %s" % (info["path"] or "（空）"))
    return lines


def format_merge_report(report):
    p = report["primary_before"]
    others = report["others_before"]
    a = report["after"]
    lines = ["【合并后】（以主书「%s」为主）" % p["title"]]
    lines.append("  书名/路径/文件大小/书籍ID  沿用主书（ID %d）" % a["id"])
    before_total = p["total_ms"] + sum(o["total_ms"] for o in others)
    if len(others) >= 1 and before_total == a["total_ms"]:
        parts = [fmt_ms(p["total_ms"])] + [fmt_ms(o["total_ms"]) for o in others]
        lines.append("  累计时长    %s（%s）" % (fmt_ms(a["total_ms"]), " + ".join(parts)))
    else:
        lines.append("  累计时长    %s" % fmt_ms(a["total_ms"]))
    days_before = p["reading_days"] + sum(o["reading_days"] for o in others)
    if len(others) >= 1 and days_before - report["overlap_merge_count"] == a["reading_days"]:
        lines.append("  阅读天数    %d 天（主书 %d + 并入 %d - 重叠合并 %d）" % (
            a["reading_days"], p["reading_days"], sum(o["reading_days"] for o in others),
            report["overlap_merge_count"]))
    else:
        lines.append("  阅读天数    %d 天" % a["reading_days"])
    lines.append("  阅读日期    %s 至 %s" % (fmt_date(a["first_day"]), fmt_date(a["last_day"])))
    lines.append("  翻页        %d 页" % a["total_turns"])
    if report["chapter_overlap"]:
        lines.append("  章节        %d 章（各书行内章节相加后，减去同一天重复的 %d 章）" % (
            a["total_chapters"], report["chapter_overlap"]))
    else:
        lines.append("  章节        %d 章" % a["total_chapters"])
    rows_before = p["rows"] + sum(o["rows"] for o in others)
    lines.append("  日记录      %d 条（合并前各书合计 %d 条，重叠合并掉 %d 条）" % (
        a["rows"], rows_before, report["overlap_merge_count"]))
    lines.append("")

    lines.append("【参与合并的书】")
    lines += _book_block_lines("主书（保留）：" + p["title"], p)
    lines.append("")
    lines.append("并入（%d 本，并入后从书目中移除）：" % len(others))
    for o in others:
        lines += _book_block_lines("  · " + o["title"], o, pad="      ")
    lines.append("")

    lines.append("【说明】")
    if report["overlap_merge_count"]:
        days = report["overlap_days"]
        shown = "、".join(fmt_date(x) for x in days[:8])
        if len(days) > 8:
            shown += " 等 %d 天" % len(days)
        lines.append("  · 有 %d 天两本或多本书都有记录（%s）。" % (len(days), shown))
        lines.append("    这些天会合成一条记录：时长、翻页相加；已读章节位图取并集，")
        lines.append("    重复的章节只算一次（共少计 %d 章）；起止进度保留主书的值（主书未知时取并入书）。" % report["chapter_overlap"])
        lines.append("  · 每日汇总相应减少 %d 个书籍计数、%d 个章节计数；连续阅读打卡按合并后的每日时长重算。" % (
            report["overlap_merge_count"], report["chapter_overlap"]))
    else:
        lines.append("  · 没有两本书在同一天都有记录的情况。")
        lines.append("    并入书的逐日记录只是改记到主书名下：时长、翻页、章节、天数全部直接相加，")
        lines.append("    阅读日期与每日汇总的数值不变。")
    lines.append("  · 主书的书名、路径、文件大小、书籍ID保持不变；并入书的书目条目会从索引中移除。")
    lines.append("  · 合并不会删除任何书文件，也不影响未选中的书和日期的数据。")
    if report["warnings"]:
        lines.append("")
        lines.append("【注意】")
        for w in report["warnings"]:
            lines.append("  · " + w)
    return "\n".join(lines)


def resolve_primary(idx, shards, raw):
    """解析主书：支持书籍 ID（十进制或 0x 十六进制）、完整书名或唯一书名子串。"""
    infos = list_books(idx, shards)
    raw = (raw or "").strip()
    if not raw:
        raise FormatError("请用 --primary 指定主书（书籍 ID 或书名）")
    bid = None
    try:
        bid = int(raw, 0)
    except ValueError:
        bid = None
    if bid is not None:
        if any(i["id"] == bid for i in infos):
            return bid
        raise FormatError("找不到书籍 ID %d" % bid)
    hits = [i for i in infos if i["title"] == raw]
    if not hits:
        hits = [i for i in infos if raw in i["title"]]
    if not hits:
        raise FormatError("找不到书名为「%s」的书" % raw)
    if len(hits) > 1:
        raise FormatError("书名「%s」匹配到多本书，请改用 --primary <书籍ID>：%s" % (
            raw, "；".join("%d %s" % (i["id"], i["title"]) for i in hits)))
    return hits[0]["id"]


def cmd_merge(args):
    d = Path(args.dir)
    check_txn_state(d)
    idx, shards, extras = load_all(d)
    primary_id = resolve_primary(idx, shards, args.primary)
    selected = resolve_books(idx, shards, args)
    others = [bid for bid in selected if bid != primary_id]
    if not others:
        raise FormatError("请用 --book / --title / --path 指定至少一本要并入主书的书（不能只有主书）")
    new_idx, changed, report = merge_books(idx, shards, primary_id, others, extras)
    print(format_merge_report(report))

    new_index_bytes = encode_index(new_idx)
    new_shard_bytes = {ym: encode_month(sh) for ym, sh in changed.items()}
    # 预编码检查：重新解析一次，确保写出的字节合法
    parse_index(new_index_bytes)
    for ym, data in new_shard_bytes.items():
        parse_month(data, "m%06d.bin" % ym)
    if not args.apply:
        print("\n以上为演练结果，未修改任何文件。确认无误后请加 --apply 执行（会自动先备份原目录）。")
        return 0
    backup = write_reading_stats(d, new_index_bytes, new_shard_bytes, [])
    print("\n已备份原目录到：%s" % backup)
    print("写入完成：已更新 index.bin 与 %d 个月分片。" % len(new_shard_bytes))
    print("请把修改后的 reading-stats 文件夹放回 TF 卡原位置（确保设备已关机），再开机查看。")
    return 0


# ---------------- 图形界面 ----------------
def _make_gui_class(tk, ttk, filedialog, messagebox, tkfont):
    class StatsApp:
        TREE_COLUMNS = (
            ("plan", "计划", 55, "center"),
            ("title", "书名", 280, "w"),
            ("ms", "累计时长", 105, "e"),
            ("days", "阅读天数", 95, "center"),
            ("first", "首读日期", 122, "center"),
            ("last", "末读日期", 122, "center"),
            ("turns", "翻页", 62, "e"),
            ("chapters", "章节", 62, "e"),
            ("path", "路径", 320, "w"),
        )

        def __init__(self, root, initial_dir=None):
            self.root = root
            self.dir = None
            self.idx = None
            self.shards = None
            self.extras = []
            self.infos = []
            self.info_map = {}
            self.plan_primary = None
            self.plan_others = []
            self._build_ui()
            if initial_dir:
                self.dir_var.set(str(initial_dir))
                self.load_dir(str(initial_dir))
            else:
                self.render_preview()

        # ---------- 界面搭建 ----------
        def _build_ui(self):
            root = self.root
            root.title("貉在 Where · 阅读统计管理工具")
            root.geometry("1280x900")
            root.minsize(1000, 700)
            try:
                style = ttk.Style(root)
                for name in ("vista", "xpnative", "clam", "default"):
                    if name in style.theme_names():
                        style.theme_use(name)
                        break
                family = "Microsoft YaHei UI" if sys.platform == "win32" else None
                if family:
                    for name in ("TkDefaultFont", "TkTextFont", "TkMenuFont", "TkHeadingFont"):
                        try:
                            tkfont.nametofont(name).configure(family=family, size=10)
                        except Exception:
                            pass
                    style.configure("Treeview", rowheight=28, font=(family, 10))
                    style.configure("Treeview.Heading", font=(family, 10, "bold"))
                style.configure("TButton", padding=(10, 5))
            except Exception:
                pass

            root.columnconfigure(0, weight=1)
            root.rowconfigure(2, weight=2)
            root.rowconfigure(4, weight=3)

            # 顶部：文件夹选择
            top = ttk.Frame(root, padding=(12, 12, 12, 4))
            top.grid(row=0, column=0, sticky="ew")
            top.columnconfigure(1, weight=1)
            ttk.Label(top, text="统计文件夹：").grid(row=0, column=0, sticky="w")
            self.dir_var = tk.StringVar()
            entry = ttk.Entry(top, textvariable=self.dir_var)
            entry.grid(row=0, column=1, sticky="ew", padx=(4, 8))
            entry.bind("<Return>", lambda _e: self.load_dir())
            ttk.Button(top, text="浏览…", command=self.on_browse).grid(row=0, column=2, padx=(0, 6))
            ttk.Button(top, text="读取", command=self.load_dir).grid(row=0, column=3, padx=(0, 6))
            ttk.Button(top, text="校验文件", command=self.on_verify).grid(row=0, column=4)

            # 状态行
            self.status_var = tk.StringVar(value="请选择 TF 卡上的 .readpico\\reading-stats 文件夹（或复制到电脑上的副本）。")
            ttk.Label(root, textvariable=self.status_var, padding=(14, 2, 14, 6), anchor="w").grid(row=1, column=0, sticky="ew")

            # 书目表格
            tree_frame = ttk.LabelFrame(root, text="① 书籍列表（单击选中；按住 Ctrl 或 Shift 可多选）", padding=6)
            tree_frame.grid(row=2, column=0, sticky="nsew", padx=12, pady=(0, 6))
            tree_frame.columnconfigure(0, weight=1)
            tree_frame.rowconfigure(0, weight=1)
            cols = [c[0] for c in self.TREE_COLUMNS]
            self.tree = ttk.Treeview(tree_frame, columns=cols, show="headings", selectmode="extended", height=8)
            for key, title, width, anchor in self.TREE_COLUMNS:
                self.tree.heading(key, text=title, anchor=anchor)
                self.tree.column(key, width=width, minwidth=45, anchor=anchor, stretch=(key == "path"))
            ysb = ttk.Scrollbar(tree_frame, orient="vertical", command=self.tree.yview)
            xsb = ttk.Scrollbar(tree_frame, orient="horizontal", command=self.tree.xview)
            self.tree.configure(yscrollcommand=ysb.set, xscrollcommand=xsb.set)
            self.tree.grid(row=0, column=0, sticky="nsew")
            ysb.grid(row=0, column=1, sticky="ns")
            xsb.grid(row=1, column=0, sticky="ew")
            family = "Microsoft YaHei UI" if sys.platform == "win32" else "TkDefaultFont"
            try:
                self.tree.tag_configure("primary", font=(family, 10, "bold"))
            except Exception:
                pass

            # 计划按钮
            plan_bar = ttk.Frame(root, padding=(12, 4, 12, 4))
            plan_bar.grid(row=3, column=0, sticky="ew")
            ttk.Button(plan_bar, text="设为主书（选中 1 本）", command=self.on_set_primary).pack(side="left")
            ttk.Button(plan_bar, text="加入合并（可多选）", command=self.on_add_others).pack(side="left", padx=(8, 0))
            ttk.Button(plan_bar, text="移出计划", command=self.on_remove_plan).pack(side="left", padx=(8, 0))
            ttk.Button(plan_bar, text="清空计划", command=self.on_clear_plan).pack(side="left", padx=(8, 0))

            # 预览区
            preview_frame = ttk.LabelFrame(root, text="② 合并预览（先核对数据，再决定是否执行）", padding=6)
            preview_frame.grid(row=4, column=0, sticky="nsew", padx=12, pady=(6, 4))
            preview_frame.columnconfigure(0, weight=1)
            preview_frame.rowconfigure(0, weight=1)
            text_font = ("Microsoft YaHei UI", 10) if sys.platform == "win32" else "TkFixedFont"
            self.preview = tk.Text(preview_frame, height=12, wrap="word", relief="solid", borderwidth=1,
                                   font=text_font, padx=10, pady=8)
            psb = ttk.Scrollbar(preview_frame, orient="vertical", command=self.preview.yview)
            self.preview.configure(yscrollcommand=psb.set, state="disabled")
            self.preview.grid(row=0, column=0, sticky="nsew")
            psb.grid(row=0, column=1, sticky="ns")

            # 底部操作栏
            action_bar = ttk.Frame(root, padding=(12, 4, 12, 12))
            action_bar.grid(row=5, column=0, sticky="ew")
            self.btn_apply = ttk.Button(action_bar, text="③ 执行合并（自动备份）", command=self.on_apply_merge)
            self.btn_apply.pack(side="left")
            ttk.Label(action_bar, text="  只对上面「合并计划」里的书生效；原文件夹会先备份。").pack(side="left")
            ttk.Button(action_bar, text="退出", command=root.destroy).pack(side="right")
            self.btn_delete = ttk.Button(action_bar, text="删除所选书的记录…", command=self.on_delete_selected)
            self.btn_delete.pack(side="right", padx=(0, 12))

        # ---------- 基础辅助 ----------
        def set_preview(self, text):
            self.preview.configure(state="normal")
            self.preview.delete("1.0", "end")
            self.preview.insert("1.0", text)
            self.preview.configure(state="disabled")
            self.preview.yview_moveto(0.0)

        def selected_ids(self):
            out = []
            for iid in self.tree.selection():
                try:
                    out.append(int(iid))
                except ValueError:
                    pass
            return out

        def refresh_tree(self):
            selected = set(self.tree.selection())
            self.tree.delete(*self.tree.get_children())
            for info in self.infos:
                bid = info["id"]
                if bid == self.plan_primary:
                    role = "主书"
                elif bid in self.plan_others:
                    role = "并入"
                else:
                    role = ""
                values = (
                    role,
                    info["title"],
                    fmt_ms(info["total_ms"]),
                    info["reading_days"],
                    fmt_date(info["first_day"]),
                    fmt_date(info["last_day"]),
                    info["total_turns"],
                    info["total_chapters"],
                    info["path"] or "（无路径）",
                )
                tags = ("primary",) if role == "主书" else ()
                self.tree.insert("", "end", iid=str(bid), values=values, tags=tags)
            for iid in selected:
                if self.tree.exists(iid):
                    self.tree.selection_add(iid)

        def instructions(self):
            return (
                "操作步骤：\n"
                "  1. 在表格中单击选中要保留的那本书，点击「设为主书」。\n"
                "  2. 再选中要并入它的书（按住 Ctrl 或 Shift 可多选），点击「加入合并」。\n"
                "  3. 这里会显示合并前后的数据对照（时长、日期、天数、翻页、章节）；确认无误后点「执行合并」。\n"
                "  4. 执行时会先把整个文件夹备份到旁边（名字带 .backup-日期时间），再写入修改。\n"
                "\n"
                "说明：\n"
                "  · 适合「一本书看了一半、换了另一个文件接着看」：把旧文件的记录并入新文件（或反过来）。\n"
                "  · 只对加入合并计划的书生效，其它书和日期的数据不变；不会删除任何书文件。\n"
                "  · 主书的书名、路径、文件大小、书籍ID保持不变；并入书的书目条目会被移除。\n"
                "  · 两本书在同一天都有记录时：时长与翻页相加，已读章节取并集，起止进度保留主书。\n"
            )

        # ---------- 读取与预览 ----------
        def on_browse(self):
            cur = self.dir_var.get().strip()
            initial = cur if cur and Path(cur).is_dir() else str(Path.home())
            chosen = filedialog.askdirectory(parent=self.root, title="选择 reading-stats 文件夹", initialdir=initial)
            if chosen:
                self.dir_var.set(chosen)
                self.load_dir(chosen)

        def load_dir(self, path=None):
            if path is None:
                path = self.dir_var.get()
            raw = str(path or "").strip().strip('"')
            if not raw:
                messagebox.showinfo("提示", "请先选择或填写 reading-stats 文件夹路径。", parent=self.root)
                return False
            p = Path(raw)
            try:
                if not p.is_dir():
                    raise FormatError("文件夹不存在：%s" % p)
                idx, shards, extras = load_all(p)
            except Exception as e:
                self.dir = None
                self.idx = self.shards = None
                self.infos = []
                self.info_map = {}
                self.plan_primary = None
                self.plan_others = []
                self.tree.delete(*self.tree.get_children())
                self.status_var.set("读取失败：%s" % e)
                self.render_preview()
                messagebox.showerror("读取失败", str(e), parent=self.root)
                return False
            self.dir = p
            self.idx, self.shards, self.extras = idx, shards, extras
            self.plan_primary = None
            self.plan_others = []
            self.infos = list_books(idx, shards)
            self.info_map = {i["id"]: i for i in self.infos}
            self.refresh_tree()
            self.dir_var.set(str(p))
            msg = "已读取：%d 本书，%d 天日汇总，%d 个月份分片" % (
                len(idx["books"]), len(idx["days"]), len(idx["months"]))
            txn = [n for n in ("commit.bin", "commit.tmp") if (p / n).exists()]
            if txn:
                msg += "。注意：存在未完成的保存事务文件（%s），请先让设备开机收尾再修改。" % ", ".join(txn)
            if extras:
                msg += "。警告：有未登记的月分片 %s" % ", ".join("m%06d.bin" % x for x in extras)
            self.status_var.set(msg)
            self.render_preview()
            return True

        def render_preview(self):
            if self.idx is None:
                self.set_preview("请先选择 TF 卡上的 .readpico\\reading-stats 文件夹（或复制到电脑上的副本），点击「读取」。\n\n所有修改只写入这个文件夹；执行前会自动备份，不会直接写入设备。")
                return
            if not self.plan_primary:
                self.set_preview("已读取书 %d 本。\n\n" % len(self.infos) + self.instructions())
                return
            p = self.info_map.get(self.plan_primary)
            if not self.plan_others:
                self.set_preview("【合并计划】\n\n主书（保留）：%s\n\n请在表格中继续选中要并入它的书（按住 Ctrl 或 Shift 可多选），再点「加入合并」。\n\n" % p["title"] + self.instructions())
                return
            try:
                _new_idx, _changed, report = merge_books(
                    self.idx, self.shards, self.plan_primary, self.plan_others, self.extras)
            except Exception as e:
                self.set_preview("【合并计划无法计算】\n\n%s\n\n请调整选择后重试。" % e)
                return
            self.set_preview(format_merge_report(report))

        # ---------- 计划按钮 ----------
        def on_set_primary(self):
            sel = self.selected_ids()
            if len(sel) != 1:
                if not sel:
                    messagebox.showinfo("设为主书", "请先在表格中选中 1 本书（要保留的那本），再点「设为主书」。", parent=self.root)
                else:
                    messagebox.showinfo("设为主书", "一次只能设 1 本主书，请只选中 1 本书。", parent=self.root)
                return
            new = sel[0]
            old = self.plan_primary
            if old is not None and old != new and old not in self.plan_others:
                self.plan_others.insert(0, old)
            self.plan_primary = new
            self.plan_others = [x for x in self.plan_others if x != new]
            self.refresh_tree()
            self.render_preview()

        def on_add_others(self):
            sel = self.selected_ids()
            if not sel:
                messagebox.showinfo("加入合并", "请先在表格中选中要并入的书（可多选）。", parent=self.root)
                return
            if not self.plan_primary:
                messagebox.showinfo("加入合并", "请先选中要保留的那本书，点击「设为主书」。", parent=self.root)
                return
            added = 0
            for bid in sel:
                if bid == self.plan_primary or bid in self.plan_others:
                    continue
                self.plan_others.append(bid)
                added += 1
            if not added:
                messagebox.showinfo("加入合并", "所选的书已经在合并计划中（或只有主书本身）。", parent=self.root)
            self.refresh_tree()
            self.render_preview()

        def on_remove_plan(self):
            sel = self.selected_ids()
            if not sel:
                messagebox.showinfo("移出计划", "请先在表格中选中要移出计划的书。", parent=self.root)
                return
            if self.plan_primary in sel:
                if len(sel) == 1:
                    messagebox.showinfo("移出计划", "主书不能单独移出。要换主书请重新「设为主书」，或点击「清空计划」。", parent=self.root)
                    return
                messagebox.showinfo("移出计划", "所选里包含主书：主书保留，只移出其它并入书。", parent=self.root)
            self.plan_others = [x for x in self.plan_others if x not in sel]
            self.refresh_tree()
            self.render_preview()

        def on_clear_plan(self):
            self.plan_primary = None
            self.plan_others = []
            self.refresh_tree()
            self.render_preview()

        # ---------- 执行合并 ----------
        def _encode_merge(self):
            new_idx, changed, report = merge_books(
                self.idx, self.shards, self.plan_primary, self.plan_others, self.extras)
            new_index_bytes = encode_index(new_idx)
            new_shard_bytes = {ym: encode_month(sh) for ym, sh in changed.items()}
            # 预检查：重新解析一次，确保写出的字节合法
            parse_index(new_index_bytes)
            for ym, data in new_shard_bytes.items():
                parse_month(data, "m%06d.bin" % ym)
            return new_index_bytes, new_shard_bytes, report

        def on_apply_merge(self):
            if self.idx is None or not self.plan_primary or not self.plan_others:
                messagebox.showinfo("执行合并", "请先读取文件夹，并设好主书、加入要并入的书。", parent=self.root)
                return
            try:
                check_txn_state(self.dir)
                new_index_bytes, new_shard_bytes, report = self._encode_merge()
            except Exception as e:
                messagebox.showerror("无法合并", str(e), parent=self.root)
                return
            p = report["primary_before"]
            a = report["after"]
            others = report["others_before"]
            confirm = (
                "将把以下 %d 本书并入主书：\n\n"
                "主书：%s\n%s\n\n"
                "合并后：累计 %s，%d 天，翻页 %d，章节 %d\n"
                "（%d 天有重叠记录，会合并成一条）\n\n"
                "确认后先自动备份原文件夹，再写入修改。继续？"
            ) % (
                len(others), p["title"], "\n".join("并入：" + o["title"] for o in others),
                fmt_ms(a["total_ms"]), a["reading_days"], a["total_turns"], a["total_chapters"],
                len(report["overlap_days"]),
            )
            if not messagebox.askyesno("确认合并", confirm, parent=self.root):
                return
            try:
                backup = write_reading_stats(self.dir, new_index_bytes, new_shard_bytes, [])
            except Exception as e:
                messagebox.showerror("写入失败", str(e), parent=self.root)
                return
            target = self.dir
            self.load_dir(str(target))
            self.set_preview(
                "【合并完成】\n\n" + format_merge_report(report) +
                "\n\n已备份原文件夹到：\n  %s\n\n已写入 index.bin 与 %d 个月份分片。\n"
                "请把修改后的 reading-stats 文件夹放回 TF 卡原位置（确保设备已关机），再开机查看。" % (
                    backup, len(new_shard_bytes)))
            messagebox.showinfo("合并完成",
                                "合并完成，已写入 index.bin 与 %d 个月分片。\n\n原文件夹备份在：\n%s" % (
                                    len(new_shard_bytes), backup), parent=self.root)

        # ---------- 校验 ----------
        def on_verify(self):
            if self.idx is None:
                messagebox.showinfo("校验文件", "请先读取文件夹。", parent=self.root)
                return
            try:
                idx, shards, extras = load_all(self.dir)
            except Exception as e:
                self.set_preview("【校验结果】\n\n读取失败：%s" % e)
                return
            problems, warnings = collect_problems(idx, shards, extras)
            lines = ["【校验结果】", "", "文件夹：%s" % self.dir,
                     "书目 %d 本，日汇总 %d 天，月份分片 %d 个" % (
                         len(idx["books"]), len(idx["days"]), len(idx["months"])), ""]
            if warnings:
                lines.append("提示：")
                lines += ["  · " + w for w in warnings]
                lines.append("")
            if problems:
                lines.append("发现 %d 处不一致：" % len(problems))
                lines += ["  · " + x for x in problems[:60]]
                if len(problems) > 60:
                    lines.append("  …（其余 %d 处省略）" % (len(problems) - 60))
            else:
                lines.append("校验通过：index.bin 与月分片校验和正确，书目、日汇总与月分片数值一致。")
            self.set_preview("\n".join(lines))

        # ---------- 删除所选书 ----------
        def on_delete_selected(self):
            if self.idx is None:
                messagebox.showinfo("删除记录", "请先读取文件夹。", parent=self.root)
                return
            sel = self.selected_ids()
            if not sel:
                messagebox.showinfo("删除记录", "请先在表格中选中要删除记录的书（可多选）。", parent=self.root)
                return
            names = [self.info_map[i]["title"] for i in sel if i in self.info_map]
            confirm = (
                "将删除以下 %d 本书的全部阅读统计记录：\n\n%s\n\n"
                "只删除统计记录，不删除书文件；删除后无法单独恢复（可用自动备份还原整个文件夹）。\n\n确认删除？"
            ) % (len(names), "\n".join(names))
            if not messagebox.askyesno("确认删除", confirm, parent=self.root):
                return
            try:
                check_txn_state(self.dir)
                new_idx, touched, removed_months, stats = build_remove(self.idx, self.shards, set(sel))
                new_index_bytes = encode_index(new_idx)
                new_shard_bytes = {ym: encode_month({"month": ym, "rows": keep})
                                   for ym, keep in touched.items() if keep}
                parse_index(new_index_bytes)
                for ym, data in new_shard_bytes.items():
                    parse_month(data, "m%06d.bin" % ym)
                backup = write_reading_stats(self.dir, new_index_bytes, new_shard_bytes, removed_months)
            except Exception as e:
                messagebox.showerror("删除失败", str(e), parent=self.root)
                return
            self.load_dir(str(self.dir))
            self.set_preview(
                "【删除完成】\n\n已删除 %d 本书的阅读记录：\n%s\n\n"
                "共删除 %d 条日记录；%d 天从日汇总中清零移除%s。\n\n"
                "已备份原文件夹到：\n  %s\n\n"
                "请把修改后的 reading-stats 文件夹放回 TF 卡原位置（确保设备已关机），再开机查看。" % (
                    len(sel), "\n".join("  · " + n for n in names), stats["removed_rows"],
                    stats["dropped_days"],
                    "；移除 %d 个空月分片" % len(removed_months) if removed_months else "",
                    backup))
            messagebox.showinfo("删除完成", "已删除所选的 %d 本书的统计记录。" % len(sel), parent=self.root)

    return StatsApp


def run_gui(initial_dir=None):
    try:
        import tkinter as tk
        from tkinter import ttk, filedialog, messagebox
        import tkinter.font as tkfont
    except Exception as e:
        print("当前 Python 没有可用的 tkinter 图形库，无法打开窗口。")
        print("请安装带 tkinter 的 Python 3（python.org 官方安装包默认包含），或改用命令行子命令：list / rows / verify / merge / remove。")
        print("详细错误：%s" % e)
        return 2
    try:
        if sys.platform == "win32":
            import ctypes
            try:
                ctypes.windll.shcore.SetProcessDpiAwareness(1)
            except Exception:
                try:
                    ctypes.windll.user32.SetProcessDPIAware()
                except Exception:
                    pass
    except Exception:
        pass
    App = _make_gui_class(tk, ttk, filedialog, messagebox, tkfont)
    root = tk.Tk()
    App(root, initial_dir)
    root.mainloop()
    return 0


def main(argv=None):
    if argv is None:
        argv = sys.argv[1:]
    if not argv:
        argv = ["gui"]
    ap = argparse.ArgumentParser(
        description="离线编辑貉在 Where / MOGO 4P 的阅读统计（.readpico/reading-stats）：合并多版本同一本书的记录，或只删除某本书的记录。",
        formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("gui", help="打开图形界面（不带参数运行时默认打开）")
    p.add_argument("dir", nargs="?", help="reading-stats 目录路径（可选）")
    p.set_defaults(func=lambda a: run_gui(a.dir))

    p = sub.add_parser("list", help="列出书目、月份分片与统计概要")
    p.add_argument("dir", help="reading-stats 目录路径（TF 卡 \\.readpico\\reading-stats 或电脑上的副本）")
    p.set_defaults(func=cmd_list)

    p = sub.add_parser("verify", help="校验所有文件校验和及一致性")
    p.add_argument("dir")
    p.set_defaults(func=cmd_verify)

    p = sub.add_parser("rows", help="查看某本书的逐日记录")
    p.add_argument("dir")
    p.add_argument("--book", action="append", help="书籍 ID（十进制或 0x 十六进制）")
    p.add_argument("--title", action="append", help="书名包含的子串")
    p.add_argument("--path", action="append", help="书路径包含的子串")
    p.set_defaults(func=cmd_rows)

    p = sub.add_parser("remove", help="删除指定书籍的阅读记录（默认演练，加 --apply 写入）")
    p.add_argument("dir")
    p.add_argument("--book", action="append", help="书籍 ID（十进制或 0x 十六进制），可重复")
    p.add_argument("--title", action="append", help="书名包含的子串，可重复")
    p.add_argument("--path", action="append", help="书路径包含的子串，可重复")
    p.add_argument("--apply", action="store_true", help="真正写入修改（自动先备份原目录）")
    p.set_defaults(func=cmd_remove)

    p = sub.add_parser("merge", help="把一本书（或多本书）的阅读记录并入主书（默认演练，加 --apply 写入）")
    p.add_argument("dir")
    p.add_argument("--primary", required=True, help="主书：书籍 ID（十进制或 0x 十六进制）或书名（完整书名，或唯一匹配的子串）")
    p.add_argument("--book", action="append", help="要并入主书的书籍 ID，可重复")
    p.add_argument("--title", action="append", help="要并入主书的书名子串，可重复")
    p.add_argument("--path", action="append", help="要并入主书的书路径子串，可重复")
    p.add_argument("--apply", action="store_true", help="真正写入修改（自动先备份原目录）")
    p.set_defaults(func=cmd_merge)

    args = ap.parse_args(argv)
    try:
        return args.func(args)
    except FormatError as e:
        print("错误：" + str(e), file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
