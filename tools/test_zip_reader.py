#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 mindreset
# SPDX-License-Identifier: Apache-2.0
"""生成正常/损坏 ZIP 并运行解析器。/ Generate valid/malformed ZIPs and exercise the parser."""
import io
import os
import random
from pathlib import Path
import struct
import subprocess
import tempfile
import warnings
import zlib
import zipfile

ROOT = Path(__file__).resolve().parents[1]


def stored_size_offsets(data, name):
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        pos = archive.start_dir
        for info in archive.infolist():
            assert data[pos:pos + 4] == b"PK\x01\x02"
            if info.filename == name:
                assert info.compress_type == zipfile.ZIP_STORED
                return info.header_offset + 18, pos + 20
            pos += 46 + sum(struct.unpack_from("<3H", data, pos + 28))
    raise ValueError(name)


def empty_stored_size_quirk(data, name):
    data = bytearray(data)
    for offset in stored_size_offsets(data, name):
        struct.pack_into("<I", data, offset, 2)
    return data



def add_zip64_end(data, sentinels=True):
    """补入 ZIP64 结束记录和定位器。/ Insert a ZIP64 end record and locator."""
    end = data.rindex(b"PK\x05\x06")
    count, size, start = struct.unpack_from("<HII", data, end + 10)
    assert start + size == end
    classic = bytearray(data[end:])
    if sentinels:
        struct.pack_into("<HHII", classic, 8, 0xffff, 0xffff, 0xffffffff, 0xffffffff)
    return (data[:end] + struct.pack("<IQHHIIQQQQ", 0x06064b50, 44, 45, 45, 0, 0,
                                    count, count, size, start)
            + struct.pack("<IIQI", 0x07064b50, 0, end, 1) + classic)

def main():
    with tempfile.TemporaryDirectory(prefix="zip-reader-") as temp:
        work = Path(temp)
        exe = work / "test"
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-g",
                        "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                        "-I" + str(ROOT / "tools/zip_host_stubs"), "-I" + str(ROOT / "main"),
                        str(ROOT / "tools/zip_reader_host_test.c"), str(ROOT / "main/reader_engine/re_zip_archive.c"),
                        str(ROOT / "main/reader_engine/re_zip.c"),
                        "-lz", "-o", str(exe)], check=True)
        cases = 0

        def run(mode, data, name="entry.txt", expected=None, cache=None):
            nonlocal cases
            path = work / "test.zip"
            path.write_bytes(data)
            command = [str(exe), mode, str(path), name]
            if expected is not None:
                payload = work / "expected"
                payload.write_bytes(expected)
                command.append(str(payload))
            if cache is not None:
                command.append(str(cache))
            subprocess.run(command, check=True)
            cases += 1

        def archive(content, method=zipfile.ZIP_DEFLATED, comment=b"", stream=False, epub=False):
            class Streaming(io.BytesIO):
                def seekable(self): return False
                def seek(self, *args): raise OSError("stream")
            buffer = Streaming() if stream else io.BytesIO()
            with zipfile.ZipFile(buffer, "w", compression=method) as z:
                if epub:
                    z.writestr("mimetype", b"application/epub+zip", compress_type=zipfile.ZIP_STORED)
                z.writestr("entry.txt", content)
                z.comment = comment
            return buffer.getvalue()

        payload = ("中文文本\n" * 1000).encode()
        for method in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
            for data in (b"", b"hello", payload, bytes(range(256)) * 100, os.urandom(128 * 1024)):
                run("read", archive(data, method), expected=data)
                run("prefix", archive(data, method), expected=data)
        run("read", archive(payload, stream=True), expected=payload)
        run("read", archive(payload, comment=b"x" * 65535), expected=payload)
        # 非对齐首块、交错的输入/输出边界和末尾短块；两份 CRC 同时损坏仍须拒绝。
        # Exercise unaligned input, interleaved read/output boundaries and a short tail. Reject matching bad CRCs.
        noisy = random.Random(42).randbytes(512 * 1024 + 73)
        large = noisy + b"a" * (512 * 1024) + noisy[:12345]
        packed = bytearray(archive(large))
        run("read", packed, expected=large)
        run("prefix", packed, expected=large[:257])
        packed[14] ^= 1
        packed[packed.rindex(b"PK\x01\x02") + 16] ^= 1
        run("reject-extract", packed)
        run("read", archive(b"x" * (8 * 1024 * 1024)), expected=b"x" * (8 * 1024 * 1024))
        run("reject-extract", archive(b"x" * (8 * 1024 * 1024 + 1)))
        run("prefix", archive(b"x" * (8 * 1024 * 1024 + 1)), expected=b"x" * 257)
        good = archive(payload)
        cd = good.index(b"PK\x01\x02")
        eocd = good.rindex(b"PK\x05\x06")

        # Some EPUB producers set general-purpose bit 4 even on valid DEFLATE and stored entries.
        # 有些 EPUB 同时为合法的压缩和直存条目标记 bit 4，仍需逐条解压并核对 CRC。
        for method in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
            flagged = bytearray(archive(payload, method))
            central = flagged.index(b"PK\x01\x02")
            for offset in (6, central + 8):
                flags = struct.unpack_from("<H", flagged, offset)[0]
                struct.pack_into("<H", flagged, offset, flags | 0x10)
            run("read", flagged, expected=payload)

        def changed(offset, fmt, value):
            data = bytearray(good)
            struct.pack_into(fmt, data, offset, value)
            return data

        for offset, fmt, value in ((cd + 8, "<H", 1), (cd + 10, "<H", 99),
                                   (cd + 20, "<I", 0xffffffff), (cd + 24, "<I", 0xffffffff),
                                   (cd + 42, "<I", cd), (cd + 34, "<H", 1),
                                   (eocd + 4, "<H", 1), (eocd + 10, "<H", 513),
                                   (eocd + 16, "<I", 0xffffffff), (cd + 28, "<H", 1025)):
            run("reject-open", changed(offset, fmt, value))
        for offset, fmt, value in ((0, "<I", 0), (8, "<H", 0), (26, "<H", 500),
                                   (28, "<H", 65535), (14, "<I", 0), (30, "<B", 33)):
            run("reject-extract", changed(offset, fmt, value))
        # EPUB 仅放宽局部头数值；签名、名字、flags、method 和载荷仍要匹配。
        # EPUB relaxes local numeric metadata only; signature, name, flags, method and payload still match.
        for method in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
            original = archive(payload, method)
            for values in ((0, 0, 0), (1, 2, 3)):
                local = bytearray(original)
                struct.pack_into("<III", local, 14, *values)
                run("reject-extract", local)
                run("epub-read", local, expected=payload)
                central = local.index(b"PK\x01\x02")
                struct.pack_into("<I", local, central + 16, 42)
                run("epub-reject-extract", local)
        for offset, fmt, value in ((0, "<I", 0), (6, "<H", 1), (8, "<H", 0),
                                   (26, "<H", 500), (28, "<H", 65535), (30, "<B", 33)):
            run("epub-reject-extract", changed(offset, fmt, value))

        for sentinels in (True, False):
            full64 = add_zip64_end(good, sentinels=sentinels)
            run("reject-open", full64)
            run("epub-read", full64, expected=payload)
        full64 = add_zip64_end(good)
        for offset, fmt, value in ((eocd + 4, "<Q", 43), (eocd + 16, "<I", 1),
                                   (eocd + 24, "<Q", 2), (eocd + 32, "<Q", 1 << 32),
                                   (eocd + 40, "<Q", 1 << 32), (eocd + 48, "<Q", 1 << 32),
                                   (eocd + 56 + 8, "<Q", 1 << 32), (eocd + 56 + 16, "<I", 2),
                                   (eocd + 76 + 16, "<I", 1)):
            invalid = bytearray(full64)
            struct.pack_into(fmt, invalid, offset, value)
            run("epub-reject-open", invalid)

        # Python 的 force_zip64 会生成只有本地头使用 ZIP64 的合法小文件。
        # Python's force_zip64 produces a legal small archive with ZIP64 only in the local header.
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_DEFLATED) as z:
            with z.open("entry.txt", "w", force_zip64=True) as stream:
                stream.write(payload)
        local64 = buffer.getvalue()
        run("reject-extract", local64)
        run("epub-read", local64, expected=payload)
        invalid = bytearray(local64)
        struct.pack_into("<H", invalid, 30 + len("entry.txt"), 0)
        run("epub-reject-extract", invalid)

        # 单项中央目录的哨兵成员可以独立出现，按规范顺序解码。
        # Central-directory entry sentinels can occur independently and are decoded in spec order.
        with zipfile.ZipFile(io.BytesIO(local64)) as z:
            info = z.getinfo("entry.txt")
            central = z.start_dir
        classic = local64.rindex(b"PK\x05\x06")
        slots = ((24, "<I", "<Q", info.file_size), (20, "<I", "<Q", info.compress_size),
                 (42, "<I", "<Q", info.header_offset), (34, "<H", "<I", 0))
        for mask in range(1, 16):
            record = bytearray(local64[central:classic])
            extension = b""
            for bit, (offset, short, wide, value) in enumerate(slots):
                if mask & (1 << bit):
                    struct.pack_into(short, record, offset, 0xffff if short == "<H" else 0xffffffff)
                    extension += struct.pack(wide, value)
            struct.pack_into("<H", record, 30, len(extension) + 4)
            record.extend(struct.pack("<HH", 1, len(extension)) + extension)
            trailer = bytearray(local64[classic:])
            struct.pack_into("<I", trailer, 12, len(record))
            archive64 = local64[:central] + record + trailer
            run("epub-read", archive64, expected=payload)
        run("epub-read", add_zip64_end(archive64), expected=payload)
        extra = central + 46 + len("entry.txt")
        for offset, fmt, value in ((extra, "<H", 0), (extra + 2, "<H", 27),
                                   (extra + 4, "<Q", 1 << 32), (extra + 20, "<Q", 1 << 32),
                                   (extra + 28, "<I", 1)):
            invalid = bytearray(archive64)
            struct.pack_into(fmt, invalid, offset, value)
            run("epub-reject-open", invalid)

        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as z:
            z.writestr("dir/", b"")
            z.writestr("empty.txt", b"")
            z.writestr("entry.txt", payload)
            z.writestr("last/", b"")
        original = buffer.getvalue()
        patched = empty_stored_size_quirk(empty_stored_size_quirk(original, "dir/"), "last/")
        run("read", original, name="dir/", expected=b"")
        run("read", patched, expected=payload)
        for name in ("dir/", "last/"):
            run("reject-extract", patched, name=name)
            run("reject-prefix", patched, name=name)
        run("reject-open", empty_stored_size_quirk(original, "empty.txt"))
        local, central = stored_size_offsets(original, "dir/")
        for offset, value in ((local, 0), (central, 3), (central + 4, 1), (central - 4, 1)):
            invalid = bytearray(patched)
            struct.pack_into("<I", invalid, offset, value)
            run("reject-open", invalid)
        wrong_local_name = bytearray(patched)
        wrong_local_name[local + 12] = ord("x")
        run("reject-open", wrong_local_name)
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as z:
            z.writestr("dir/", b"xx")
            z.writestr("entry.txt", payload)
        data = bytearray(buffer.getvalue())
        local, central = stored_size_offsets(data, "dir/")
        for offset in (local, central):
            struct.pack_into("<III", data, offset - 4, 0, 2, 0)
        run("reject-open", data)
        damaged = bytearray(good)
        damaged[40] ^= 0xff
        run("reject-extract", damaged)
        wrong_crc = changed(cd + 16, "<I", 42)
        struct.pack_into("<I", wrong_crc, 14, 42)
        run("reject-extract", wrong_crc)
        too_small = changed(cd + 24, "<I", 1)
        struct.pack_into("<I", too_small, 22, 1)
        run("reject-extract", too_small)
        run("reject-extract", changed(18, "<I", 0xffffffff))
        run("reject-open", good[:-1])
        run("reject-open", b"not a ZIP")
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w"): pass
        run("empty", buffer.getvalue())
        for count in (8192, 8193):
            buffer = io.BytesIO()
            with zipfile.ZipFile(buffer, "w") as z:
                for i in range(count): z.writestr(f"entry{i}.txt", b"")
            run("empty" if count == 8192 else "reject-open", buffer.getvalue())
        # ZIP64 扩展不依赖哨兵值也必须拒绝。/ Reject ZIP64 extras even without sentinel sizes.
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as z:
            info = zipfile.ZipInfo("entry.txt")
            info.extra = struct.pack("<HHQQ", 1, 16, 0, 0)
            z.writestr(info, b"")
        run("reject-open", buffer.getvalue())
        run("epub-reject-open", buffer.getvalue())
        buffer = io.BytesIO()
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            with zipfile.ZipFile(buffer, "w") as z:
                z.writestr("entry.txt", b"one")
                z.writestr("entry.txt", b"two")
        run("reject-open", buffer.getvalue())
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_DEFLATED) as z:
            z.writestr("正文/第一章.xhtml", payload)
        run("read", buffer.getvalue(), name="正文/第一章.xhtml", expected=payload)
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as z:
            z.writestr(r"OPS\text\.\part%20%E6%AD%A3%E6%96%87.xhtml", b"aliases")
            z.writestr("OPS/tmp/../plain", b"normalized")
            z.writestr("OPS/PLAIN", b"upper")
            z.writestr("OPS/COLLIDE/./leaf", b"ambiguous one")
            z.writestr("OPS/COLLIDE/tmp/../leaf", b"ambiguous two")
            z.writestr("OPS/TMP2/../../%2e%2e/escape", b"escape")
            z.writestr("OPS/./%2500leaf", b"literal percent")
            z.writestr("OPS/ignored-dir/", b"")
        data = buffer.getvalue()
        run("epub-compat-read", data, name="OPS/text/part 正文.xhtml", expected=b"aliases")
        run("epub-compat-read", data, name="ops/TEXT/part 正文.XHTML", expected=b"aliases")
        run("compat-miss", data, name="OPS/text/part 正文.xhtml")
        run("epub-compat-read", data, name="OPS/plain", expected=b"normalized")
        run("epub-compat-read", data, name="OPS/PLAIN", expected=b"upper")
        run("epub-compat-miss", data, name="ops/plain")
        run("epub-compat-miss", data, name="OPS/COLLIDE/leaf")
        run("epub-compat-miss", data, name="escape")
        run("epub-compat-read", data, name="OPS/%00leaf", expected=b"literal percent")
        run("epub-compat-miss", data, name="OPS/ignored-dir")

        epub = archive(payload, zipfile.ZIP_STORED, epub=True)
        with zipfile.ZipFile(io.BytesIO(epub)) as z:
            epub_cd = z.start_dir
            chapter = z.getinfo("entry.txt").header_offset
        epub_eocd = epub.rindex(b"PK\x05\x06")
        run("epub-read", epub, expected=payload)
        for cut in (epub_cd, epub_cd + 23, epub_eocd):
            run("reject-open", epub[:cut])
            run("recover-read", epub[:cut], expected=payload)
        cache = work / "recovery-index.bin"
        cold = epub[:epub_cd]
        run("cache-miss-read", cold, expected=payload, cache=cache)
        run("cache-write-read", cold, expected=payload, cache=cache)
        saved = cache.read_bytes()
        run("cache-use-read", cold, expected=payload, cache=cache)
        run("cache-ignore-read", epub, expected=payload, cache=cache)
        run("cache-ignore-reject-open", epub[:epub_eocd + 9], cache=cache)
        for invalid in (saved[:-1], saved + b"extra", saved[:-1] + bytes([saved[-1] ^ 1])):
            cache.write_bytes(invalid)
            run("cache-miss-read", cold, expected=payload, cache=cache)
        for field, value in ((12, 0xFFFFFFFF), (16, 8193), (20, 2), (40, 1025)):
            invalid = bytearray(saved)
            struct.pack_into("<I", invalid, field, value)
            struct.pack_into("<I", invalid, len(invalid) - 4, zlib.crc32(invalid[:-4]))
            cache.write_bytes(invalid)
            run("cache-miss-read", cold, expected=payload, cache=cache)
        cache.write_bytes(saved)
        run("cache-miss-read", epub[:epub_cd + 23], expected=payload, cache=cache)

        large = b"a" * 160_000
        large_epub = archive(large, zipfile.ZIP_STORED, epub=True)
        with zipfile.ZipFile(io.BytesIO(large_epub)) as z:
            large_cd = z.start_dir
            entry = z.getinfo("entry.txt").header_offset
        large_cold = large_epub[:large_cd]
        run("cache-write-read", large_cold, expected=large, cache=cache)
        run("cache-use-read", large_cold, expected=large, cache=cache)
        text_at = entry + 30 + len("entry.txt")
        # 首尾同长更换应使缓存失效；中段正文仍由实际提取的 CRC 把关。
        # Same-size replacements at either end invalidate the cache; extraction CRC guards the middle.
        for no, mode in ((0, "cache-miss-reject-extract"), (-1, "cache-miss-reject-extract"),
                         (10_000, "cache-use-reject-extract")):
            changed = bytearray(large_cold)
            changed[text_at + no if no >= 0 else no] ^= 1
            run(mode, changed, cache=cache)
        run("recover-reject-open", good[:cd])
        run("recover-reject-open", epub[:epub_eocd + 9])
        run("recover-reject-open", epub[:epub_cd - 1])
        damaged = bytearray(epub[:epub_eocd])
        struct.pack_into("<H", damaged, epub_cd + 34, 1)
        run("recover-reject-open", damaged)
        damaged = bytearray(epub[:epub_eocd])
        struct.pack_into("<I", damaged, epub_cd + 42, chapter)
        run("recover-reject-open", damaged)
        damaged = bytearray(epub)
        struct.pack_into("<H", damaged, epub_eocd + 4, 1)
        run("epub-reject-open", damaged)
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w") as z:
            z.writestr("mimetype", b"application/epub+zip")
            info = zipfile.ZipInfo("entry.txt")
            info.extra = struct.pack("<HHQQ", 1, 16, 0, 0)
            z.writestr(info, b"")
            end = buffer.tell()
        run("recover-reject-open", buffer.getvalue()[:end])
        for flags in (1, 8):
            damaged = bytearray(epub[:epub_cd])
            struct.pack_into("<H", damaged, chapter + 6, flags)
            run("recover-reject-open", damaged)
        damaged = bytearray(epub[:epub_cd])
        damaged[-1] ^= 1
        run("recover-reject-extract", damaged)
        damaged = bytearray(epub[:epub_cd])
        damaged[38] ^= 1
        run("recover-reject-open", damaged)
        damaged = bytearray(epub[:epub_cd])
        damaged[14] ^= 1
        run("recover-reject-open", damaged)
        run("recover-reject-open", epub[:epub_cd] + epub[chapter:epub_cd])
        for count in (8191, 8192):
            buffer = io.BytesIO()
            with zipfile.ZipFile(buffer, "w") as z:
                z.writestr("mimetype", b"application/epub+zip")
                for i in range(count): z.writestr(f"entry{i}.txt", b"")
                end = buffer.tell()
            run("recover-empty" if count == 8191 else "recover-reject-open", buffer.getvalue()[:end])
        # 横跨输入与字典窗口；只在最终 CRC 通过后方可采用回调数据。
        # Cross input and dictionary windows; callback data commits only once the final CRC passes.
        rnd = random.Random(1729).randbytes(118_093)
        for data, method in ((rnd * 3, zipfile.ZIP_DEFLATED), (rnd, zipfile.ZIP_STORED),
                             (b"", zipfile.ZIP_STORED), (b"", zipfile.ZIP_DEFLATED),
                             (b"x" * (9 * 1024 * 1024 + 7), zipfile.ZIP_DEFLATED)):
            stream_zip = archive(data, method)
            run("stream-read", stream_zip, expected=data)
            if data:
                run("stream-cancel", stream_zip)
        for data, method in ((rnd, zipfile.ZIP_DEFLATED), (rnd, zipfile.ZIP_STORED)):
            stream_zip = bytearray(archive(data, method, epub=True))
            with zipfile.ZipFile(io.BytesIO(stream_zip)) as z:
                cd = z.start_dir + 46 + len("mimetype")
            struct.pack_into("<I", stream_zip, cd + 16, 0)
            run("epub-stream-crc", stream_zip)
            struct.pack_into("<I", stream_zip, cd + 24, 1)
            run("epub-stream-reject" if method == zipfile.ZIP_DEFLATED else "epub-reject-open", stream_zip)
        print(f"ZIP parser: {cases} normal, limit and malformed cases passed (host zlib inflate adapter)")


if __name__ == "__main__":
    main()
