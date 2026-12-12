#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 chopper1026
# SPDX-License-Identifier: GPL-3.0-only
"""中文：生成自有 AZW3 (KF8) 夹具，验证原生后端与 HUFF/CDIC；外部样书仅显式本机只读核验。
English: Generate original AZW3 (KF8) fixtures and test the native backend and HUFF/CDIC; external samples are opt-in/local.
"""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
BASE32 = '0123456789ABCDEFGHIJKLMNOPQRSTUV'


def b32(value, width=4):
    chars = []
    v = value
    for _ in range(width):
        chars.append(BASE32[v & 31])
        v >>= 5
    return ''.join(reversed(chars))


def png(width, height):
    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 0, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress((b'\0' + bytes([128]) * width) * height)) + chunk(b'IEND', b''))


def webp_vp8l(width, height):
    # 最小合法无损静态 WebP 头（供尺寸探测与签名识别验证）。
    # Minimal valid static lossless WebP header for signature and dimension probing.
    bits = ((width - 1) & 0x3fff) | (((height - 1) & 0x3fff) << 14)
    payload = b'\x2f' + struct.pack('<I', bits) + b'\x00' * 8
    riff_size = 4 + 8 + len(payload)
    return b'RIFF' + struct.pack('<I', riff_size) + b'WEBP' + b'VP8L' + struct.pack('<I', len(payload)) + payload


def jpeg_simple(width, height, app1_pad=0):
    body = b'\xff\xd8'
    if app1_pad:
        rem = app1_pad
        while rem > 0:
            seg = min(rem, 60000)
            body += b'\xff\xe1' + struct.pack('>H', seg + 2) + (b'x' * seg)
            rem -= seg
    body += b'\xff\xc0' + struct.pack('>HBHHB', 11, 8, height, width, 1) + b'\x01\x11\x00\xff\xd9'
    return body


def palmdoc(raw):
    out = bytearray()
    for at in range(0, len(raw), 8):
        part = raw[at:at + 8]
        out.append(len(part))
        out.extend(part)
    return bytes(out)


def build_huff_cdic():
    # 构造 256 个 8 位定长字面字节短语（码 i -> 短语 255 - i），可直接无损编码任意字节流。
    # Build 256 8-bit literal byte phrases (code i -> phrase 255 - i) to encode arbitrary byte streams.
    huff = bytearray(24 + 1024 + 256)
    huff[0:4] = b'HUFF'
    struct.pack_into('>IIII', huff, 4, 24, 24, 24 + 1024, 0)
    for i in range(256):
        # codelen=8, term=0x80, raw_max=255 -> r = 255 - i
        struct.pack_into('>I', huff, 24 + i * 4, (255 << 8) | 0x80 | 8)
    # table2 len=8 entry (optional since term=0x80)
    struct.pack_into('>II', huff, 24 + 1024 + 7 * 8, 0, 255)
    cdic = bytearray()
    cdic += b'CDIC' + struct.pack('>III', 16, 256, 8)
    offsets = bytearray()
    data = bytearray()
    base = 256 * 2
    for idx in range(256):
        byte_val = idx
        offsets += struct.pack('>H', base + len(data))
        data += struct.pack('>HB', 0x8001, byte_val)
    cdic += offsets + data
    return bytes(huff), bytes(cdic)


def vwi_fwd(val):
    parts = [val & 0x7f]
    val >>= 7
    while val:
        parts.append(val & 0x7f)
        val >>= 7
    parts.reverse()
    parts[-1] |= 0x80
    return bytes(parts)


def make_indx(tagx_defs, ctrl_bytes, entries, cncx_strings=None):
    # entries: list of (name_bytes, ctrl_bytes_val, list_of_tag_value_payload_bytes)
    cncx_blob = bytearray()
    if cncx_strings:
        for s in cncx_strings:
            cncx_blob += vwi_fwd(len(s)) + s
    sub = bytearray(192)
    sub[0:4] = b'INDX'
    struct.pack_into('>II', sub, 4, 192, 2)
    eoffs = []
    for name, ctrl, vals in entries:
        eoffs.append(len(sub))
        sub.append(len(name))
        sub += name
        sub += ctrl
        for v in vals:
            sub += v
    idxt_off = len(sub)
    struct.pack_into('>II', sub, 20, idxt_off, len(entries))
    sub += b'IDXT'
    for off in eoffs:
        sub += struct.pack('>H', off)
    if len(sub) & 1:
        sub.append(0)

    head = bytearray(192)
    head[0:4] = b'INDX'
    struct.pack_into('>IIIIIIIIIIIII', head, 4,
                     192, 0, 0, 0, 192 + 12 + len(tagx_defs) * 4,
                     1, 65001, 0xffffffff, len(entries), 0, 0, 0, 1 if cncx_blob else 0)
    tagx = b'TAGX' + struct.pack('>II', 12 + len(tagx_defs) * 4, ctrl_bytes)
    for d in tagx_defs:
        tagx += bytes(d)
    head += tagx
    head += b'IDXT' + struct.pack('>H', 192)
    recs = [bytes(head), bytes(sub)]
    if cncx_blob:
        recs.append(bytes(cncx_blob))
    return recs


def make_kf8(path, *, compression=2, encoding=65001, hybrid=False, extra=3,
             oversize_skel=False, long_fragment=False, no_skel=False, encrypted=False,
             pure_mobi6=False, bad_boundary=False, flow0_header_text=False, group_toc=False, html_toc=None, mutate=None,
             paired_body=None, legacy_body=None, paired_spine=None, extra_media=()):
    codec = 'utf-8' if encoding == 65001 else 'cp1252'
    # Build flows
    css_flow = b'.centered { text-align: center; }\nbody { background-image: url(kindle:embed:0001?mime=image/png); }\n'
    svg_flow = (b'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink">'
                b'<image width="17" height="23" xlink:href="kindle:embed:0001?mime=image/png"/></svg>')

    skel_specs = []
    frag_specs = []
    ncx_specs = []
    if paired_body is not None or paired_spine is not None:
        sk = b'<html><body></body></html>'
        data = bytearray()
        for i, body in enumerate((paired_body,) if paired_spine is None else paired_spine):
            start = len(data)
            skel_specs.append((1, start, len(sk)))
            frag_specs.append((start + sk.index(b'</body>'), i, 0, len(body)))
            data += sk + body
        flow0 = bytes(data)
    elif long_fragment:
        sk = b'<html><head><title>Long fragment</title></head><body></body></html>'
        ins = sk.index(b'</body>')
        comments = b'<!--' + b's' * 4089 + b'-->'
        frag = b'<p id="start">Readable start.</p>' + comments * 288 + b'<p id="late">Readable final paragraph.</p>'
        flow0 = sk + frag
        skel_specs = [(1, 0, len(sk))]
        frag_specs = [(ins, 0, 0, len(frag))]
    elif oversize_skel:
        sk = b'<html><head><title>Big</title></head><body></body></html>'
        ins = sk.index(b'</body>')
        p_chunk = (b'<p>Readable paragraph for oversize KF8 skeleton splitting.</p>\n' * 120)
        flow0 = bytearray(sk)
        rel = 0
        cum = 0
        f_list = []
        # 80 frags * ~7.2 KB = ~576 KB (> 512 KB threshold)
        for _ in range(80):
            f_list.append((ins + cum, 0, rel, len(p_chunk)))
            flow0 += p_chunk
            rel += len(p_chunk)
            cum += len(p_chunk)
        skel_specs = [(len(f_list), 0, len(sk))]
        frag_specs = f_list
        flow0 = bytes(flow0)
    elif no_skel:
        flow0 = b'<html><body>' + (b'<p>Readable paragraph in no-SKEL fallback mode.</p>\n' * 3000) + b'</body></html>'
    else:
        # 3 chapters:
        # Ch0: Cover page using SVG Flow 2
        sk0 = b'<html><head><title>Cover</title></head><body></body></html>'
        f0_0 = b'<div><img src="kindle:flow:0002?mime=image/svg+xml"/></div>'
        if html_toc:
            wrap = b'<div>' if html_toc == 'guide' else b'<nav role="doc-toc">'
            close = b'</div>' if html_toc == 'guide' else b'</nav>'
            f0_0 += (wrap + b'<ol><li><a href="#preface">Preface</a></li>'
                     b'<li>Volume A<ol><li><a href="kindle:pos:fid:0001:off:0000000000">Chapter 1</a>'
                     b'<ol><li><a href="kindle:pos:fid:0003:off:0000000000">Chapter 3</a></li></ol></li>'
                     b'<li><a href="https://example.invalid">Ignore outside link</a></li></ol></li></ol>' + close +
                     b'<mbp:pagebreak/><h1 id="preface">Preface</h1>'
                     b'<p><a href="#preface">Ignore outside nav</a></p>')
        # Ch2: Chapter 3 referencing same CSS Flow 1 (verifies cross-chapter CSS cache reuse + cross-chapter footnotes!)
        sk2 = (b'<html><head><link href="kindle:flow:0001?mime=text/css" rel="stylesheet" type="text/css"/>'
               b'</head><body></body></html>')
        f2_0 = (b'<h1>Chapter 3</h1><p>Final chapter text.</p>'
                b'<p><a id="xnote1" href="kindle:pos:fid:0001:off:000000001E">[2]</a> Cross-chapter KF8 pos footnote.</p>'
                b'<aside><p><a id="part-note" href="part0001.html#ref1">[3]</a> Cross-chapter part HTML footnote.</p></aside>')
        xnote_off = f2_0.index(b'<a id="xnote1"')
        # Encode xnote_off in 10-char base32 (0-9A-V)
        b32_digits = '0123456789ABCDEFGHIJKLMNOPQRSTUV'
        xnote_b32 = ''.join(b32_digits[(xnote_off >> (5 * (9 - k))) & 31] for k in range(10))

        # Ch1: Two fragments! Frag 1 has body + CSS + same/cross-chapter footnotes + WebP + GIF + late JPEG;
        #      Frag 2 has the same-chapter footnote target!
        sk1 = (b'<html><head><link href="kindle:flow:0001?mime=text/css" rel="stylesheet" type="text/css"/>'
               b'</head><body></body></html>')
        f1_0 = ('<h1>Chapter 1</h1><p class="centered">Caf\u00e9 \u20ac &amp; words '
                '<a class="fn" id="ref1" href="kindle:pos:fid:0002:off:0000000000">[1]</a> '
                f'<a href="kindle:pos:fid:0003:off:{xnote_b32}">[2]</a> '
                '<a href="part0002.html#part-note">[3]</a> '
                '<a href="kindle:pos:fid:0003:off:0000000000">Next</a></p>'
                '<img src="kindle:embed:0003?mime=image/webp"/>'
                '<img src="kindle:embed:0004?mime=image/jpeg"/>'
                '<img src="kindle:embed:0005?mime=image/gif"/>').encode(codec)
        f1_1 = ('<p id="note1"><a href="kindle:pos:fid:0001:off:0000000000">[1]</a> '
                'A readable KF8 footnote.</p><h2>Chapter 2</h2><p>Second section.</p>').encode(codec)

        flow0 = bytearray()
        # Skel 0
        s0_pos = len(flow0); flow0 += sk0
        i0 = sk0.index(b'</body>')
        flow0 += f0_0
        skel_specs.append((1, s0_pos, len(sk0)))
        frag_specs.append((s0_pos + i0, 0, 0, len(f0_0)))

        # Skel 1 (2 frags)
        s1_pos = len(flow0); flow0 += sk1
        i1 = sk1.index(b'</body>')
        flow0 += f1_0 + f1_1
        skel_specs.append((2, s1_pos, len(sk1)))
        frag_specs.append((s1_pos + i1, 1, 0, len(f1_0)))
        frag_specs.append((s1_pos + i1 + len(f1_0), 1, len(f1_0), len(f1_1)))

        # Skel 2 (1 frag)
        s2_pos = len(flow0); flow0 += sk2
        i2 = sk2.index(b'</body>')
        flow0 += f2_0
        skel_specs.append((1, s2_pos, len(sk2)))
        frag_specs.append((s2_pos + i2, 2, 0, len(f2_0)))
        flow0 = bytes(flow0)

        ch2_off = f1_1.index(b'<h2>Chapter 2</h2>')
        # BFS-ordered NCX:
        # 0: Book A (depth 0, children 2..3)
        # 1: Book B (depth 0, children 4..4)
        # 2: Chapter 1 (depth 1, parent 0, fid=1, off=0)
        # 3: Chapter 2 (depth 1, parent 0, fid=2, off=ch2_off)
        # 4: Chapter 3 (depth 1, parent 1, fid=3, off=0)
        ncx_specs = [
            (s0_pos, '<p>Book A</p>', 0, None, 2, 3, (0, 0)),
            (s2_pos, '<b> Book&nbsp; B </b>', 0, None, 4, 4, (3, 0)),
            (s1_pos, 'Chapter 1', 1, 0, None, None, (1, 0)),
            (s1_pos, 'Chapter 2', 1, 0, None, None, (2, ch2_off)),
            (s2_pos, 'Chapter 3', 1, 1, None, None, (3, 0)),
        ]
        if group_toc:
            ncx_specs[0] = (None, 'Book A', 0, None, 2, 3, None)
            ncx_specs[2] = (s1_pos, 'Chapter 1', 1, 0, 5, 5, (1, 0))
            ncx_specs.extend([(s1_pos, 'Nested', 2, 2, None, None, (1, 0)),
                              (None, 'Empty group', 0, None, None, None, None)])

    # Concatenate FDST flows into rawml
    flows = [(0, len(flow0))]
    rawml = bytearray(flow0)
    if not oversize_skel and not long_fragment and not no_skel:
        s = len(rawml); rawml += css_flow; flows.append((s, len(rawml)))
        s = len(rawml); rawml += svg_flow; flows.append((s, len(rawml)))
    rawml = bytes(rawml)

    # Split rawml into 4096-byte records and compress
    chunk = 4096
    raw_chunks = [rawml[i:i + chunk] for i in range(0, len(rawml), chunk)]
    huff_recs = []
    if compression == 17480:
        h, c = build_huff_cdic()
        huff_recs = [h, c]
    text_recs = []
    for rec_raw in raw_chunks:
        if compression == 2:
            enc_rec = palmdoc(rec_raw)
        elif compression == 17480:
            # Identity 8-bit Huffman code: byte b -> code (255 - b) -> phrase b!
            enc_rec = bytes(255 - b for b in rec_raw)
        else:
            enc_rec = rec_raw
        if extra == 3:
            enc_rec += b'\x00xy\x83'
        text_recs.append(enc_rec)

    # Media records (5 images):
    # 0 (embed 0001): PNG 17x23
    # 1 (embed 0002, cover EXTH 201=1): JPEG 53x71
    # 2 (embed 0003): WebP 13x19
    # 3 (embed 0004): Late-SOF JPEG 64x32 (SOF past 70 KiB -> triggers 1K -> 64K -> full fallback!)
    # 4 (embed 0005): GIF89a (unsupported -> must skip gracefully)
    media_recs = [
        png(17, 23),
        jpeg_simple(53, 71),
        webp_vp8l(13, 19),
        jpeg_simple(64, 32, app1_pad=70000),
        b'GIF89a\x0a\x00\x0a\x00\x80\x00\x00\x00\x00\x00\xff\xff\xff!\xf9\x04\x00\x00\x00\x00\x00;',
    ]

    media_recs.extend(extra_media)

    # Build INDX records
    skel_recs = []
    frag_recs = []
    ncx_recs = []
    if not no_skel:
        # Mimic Calibre's duplicate-group ctrl=0x0a on SKEL to verify TAGX multi-count alignment!
        skel_entries = []
        for idx, (fcnt, spos, slen) in enumerate(skel_specs):
            name = f'SKEL{idx:010d}'.encode('ascii')
            vals = [vwi_fwd(fcnt) + vwi_fwd(fcnt),
                    vwi_fwd(spos) + vwi_fwd(slen) + vwi_fwd(spos) + vwi_fwd(slen)]
            skel_entries.append((name, bytes([0x0a]), vals))
        skel_recs = make_indx([(1, 1, 3, 0), (6, 2, 12, 0), (0, 0, 0, 1)], 1, skel_entries)

        frag_entries = []
        for idx, (ins, sidx, roff, flen) in enumerate(frag_specs):
            name = f'{ins:010d}'.encode('ascii')
            vals = [vwi_fwd(sidx), vwi_fwd(idx), vwi_fwd(roff) + vwi_fwd(flen)]
            frag_entries.append((name, bytes([0x07]), vals))
        frag_recs = make_indx([(3, 1, 1, 0), (4, 1, 2, 0), (6, 2, 4, 0), (0, 0, 0, 1)], 1, frag_entries)

    if ncx_specs and html_toc not in ('nav', 'guide'):
        cncx_strings = []
        cncx_offs = []
        cur_off = 0
        for _, label, *_ in ncx_specs:
            b_lbl = label.encode(codec)
            cncx_offs.append(cur_off)
            cncx_strings.append(b_lbl)
            cur_off += len(vwi_fwd(len(b_lbl))) + len(b_lbl)
        ncx_entries = []
        for idx, (pos, _, depth, parent, fc, lc, target) in enumerate(ncx_specs):
            ctrl = 0x02 | 0x04  # label(3), depth(4)
            vals = [vwi_fwd(cncx_offs[idx]), vwi_fwd(depth)]
            if pos is not None:
                ctrl |= 0x01
                vals.insert(0, vwi_fwd(pos))
            if parent is not None:
                ctrl |= 0x08
                vals.append(vwi_fwd(parent))
            if fc is not None:
                ctrl |= 0x10
                vals.append(vwi_fwd(fc))
            if lc is not None:
                ctrl |= 0x20
                vals.append(vwi_fwd(lc))
            if target is not None:
                ctrl |= 0x40
                vals.append(vwi_fwd(target[0]) + vwi_fwd(target[1]))
            ncx_entries.append((f'{idx:02X}'.encode('ascii'), bytes([ctrl]), vals))
        ncx_recs = make_indx([
            (1, 1, 0x01, 0), (3, 1, 0x02, 0), (4, 1, 0x04, 0),
            (21, 1, 0x08, 0), (22, 1, 0x10, 0), (23, 1, 0x20, 0),
            (6, 2, 0x40, 0), (0, 0, 0, 1),
        ], 1, ncx_entries, cncx_strings)

    if html_toc == 'broken':
        ncx_recs[0] = b'BAD-INDX'
    guide_recs = []
    if html_toc == 'guide':
        guide_recs = make_indx([(1, 1, 1, 0), (3, 1, 2, 0), (0, 0, 0, 1)], 1,
                               [(b'toc', b'\x03', [vwi_fwd(0), vwi_fwd(0)])], [b'Contents'])

    # Build FDST record
    fdst_rec = None
    if len(flows) > 1:
        fdst = bytearray(b'FDST' + struct.pack('>II', 12, len(flows)))
        for s, e in flows:
            fdst += struct.pack('>II', s, e)
        fdst_rec = bytes(fdst)

    def build_mobi_hdr(*, version, text_len, text_cnt, first_img, comp, exth_list,
                       huff_off=0, huff_cnt=0, fdst_off=0xffffffff, fdst_cnt=0,
                       ncx_off=0xffffffff, frag_off=0xffffffff, skel_off=0xffffffff, guide_off=0xffffffff):
        body = b''.join(struct.pack('>II', k, len(v) + 8) + v for k, v in exth_list)
        exth = b'EXTH' + struct.pack('>II', len(body) + 12, len(exth_list)) + body
        hdr = bytearray(16 + 264)
        struct.pack_into('>HHIHHHH', hdr, 0, comp, 0, text_len, text_cnt, 4096, int(encrypted), 0)
        hdr[16:20] = b'MOBI'
        for at, val in [
            (20, 264), (24, 2), (28, encoding), (36, version), (108, first_img),
            (112, huff_off), (116, huff_cnt), (128, 0x40),
            (192, fdst_off), (196, fdst_cnt),
            (244, ncx_off), (248, frag_off), (252, skel_off), (256, 0xffffffff), (260, guide_off),
        ]:
            struct.pack_into('>I', hdr, at, val)
        struct.pack_into('>H', hdr, 242, extra)
        hdr.extend(exth)
        return bytes(hdr)

    exth_kf8 = [
        (100, 'First Author'.encode(codec)),
        (100, 'Second Alias'.encode(codec)),
        (503, 'Original KF8 Title'.encode(codec)),
        (201, struct.pack('>I', 1)),
    ]

    if pure_mobi6:
        r0 = build_mobi_hdr(version=6, text_len=12, text_cnt=1, first_img=0xffffffff, comp=1, exth_list=exth_kf8)
        payload = [r0, b'<p>MOBI6</p>']
    elif hybrid:
        # Layout: [Rec0 MOBI6, Rec1 MOBI6 text, Media 2..6, Rec7 BOUNDARY, Rec8 KF8 hdr, KF8 text..., INDX..., HUFF..., FDST]
        m6_text = b'<p>MOBI6 MUST NOT APPEAR</p>' if legacy_body is None else legacy_body
        if extra == 3:
            m6_text_enc = m6_text + b'\x00xy\x83'
        else:
            m6_text_enc = m6_text
        first_img = 2
        boundary_idx = first_img + len(media_recs)
        kf8_base = boundary_idx + 1
        # Relative indices from kf8_base:
        cursor = 1 + len(text_recs)
        skel_rel = cursor if skel_recs else 0xffffffff; cursor += len(skel_recs)
        frag_rel = cursor if frag_recs else 0xffffffff; cursor += len(frag_recs)
        ncx_rel = cursor if ncx_recs else 0xffffffff; cursor += len(ncx_recs)
        guide_rel = cursor if guide_recs else 0xffffffff; cursor += len(guide_recs)
        huff_rel = cursor if huff_recs else 0; cursor += len(huff_recs)
        fdst_rel = cursor if fdst_rec else 0xffffffff
        exth_r0 = exth_kf8 + [(121, struct.pack('>I', boundary_idx))]
        hdr_text_len = flows[0][1] if flow0_header_text else len(rawml)
        r0 = build_mobi_hdr(version=6, text_len=len(m6_text), text_cnt=1, first_img=first_img, comp=1, exth_list=exth_r0)
        rk = build_mobi_hdr(version=8, text_len=hdr_text_len, text_cnt=len(text_recs), first_img=first_img,
                            comp=compression, exth_list=exth_kf8,
                            huff_off=huff_rel, huff_cnt=len(huff_recs),
                            fdst_off=fdst_rel, fdst_cnt=len(flows) if fdst_rec else 0,
                            ncx_off=ncx_rel, frag_off=frag_rel, skel_off=skel_rel, guide_off=guide_rel)
        boundary_rec = b'BADBOUND' if bad_boundary else b'BOUNDARY'
        payload = [r0, m6_text_enc, *media_recs, boundary_rec, rk, *text_recs, *skel_recs, *frag_recs, *ncx_recs, *guide_recs, *huff_recs]
        if fdst_rec:
            payload.append(fdst_rec)
    else:
        cursor = 1 + len(text_recs)
        skel_rel = cursor if skel_recs else 0xffffffff; cursor += len(skel_recs)
        frag_rel = cursor if frag_recs else 0xffffffff; cursor += len(frag_recs)
        ncx_rel = cursor if ncx_recs else 0xffffffff; cursor += len(ncx_recs)
        guide_rel = cursor if guide_recs else 0xffffffff; cursor += len(guide_recs)
        huff_rel = cursor if huff_recs else 0; cursor += len(huff_recs)
        first_img = cursor; cursor += len(media_recs)
        fdst_rel = cursor if fdst_rec else 0xffffffff
        hdr_text_len = flows[0][1] if flow0_header_text else len(rawml)
        r0 = build_mobi_hdr(version=8, text_len=hdr_text_len, text_cnt=len(text_recs), first_img=first_img,
                            comp=compression, exth_list=exth_kf8,
                            huff_off=huff_rel, huff_cnt=len(huff_recs),
                            fdst_off=fdst_rel, fdst_cnt=len(flows) if fdst_rec else 0,
                            ncx_off=ncx_rel, frag_off=frag_rel, skel_off=skel_rel, guide_off=guide_rel)
        payload = [r0, *text_recs, *skel_recs, *frag_recs, *ncx_recs, *guide_recs, *huff_recs, *media_recs]
        if fdst_rec:
            payload.append(fdst_rec)

    pdb = bytearray(78)
    pdb[:11] = b'KF8 fixture'
    pdb[60:68] = b'BOOKMOBI'
    struct.pack_into('>H', pdb, 76, len(payload))
    offset = len(pdb) + len(payload) * 8 + 2
    table = bytearray()
    for i, rec in enumerate(payload):
        table += struct.pack('>I', offset) + bytes([0, 0, 0, (i + 1) & 255])
        offset += len(rec)
    result = bytearray(pdb + table + b'\0\0' + b''.join(payload))
    if mutate:
        mutate(result, len(pdb) + len(table) + 2)
    Path(path).write_bytes(result)
    return rawml


def compile_test(folder):
    compiler = os.environ.get('CC', 'cc')
    flags = ['-std=c11', '-D_DEFAULT_SOURCE', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    modern = Path('/Library/Developer/CommandLineTools/usr/bin/clang')
    if sys.platform == 'darwin' and 'CC' not in os.environ and modern.exists():
        compiler = str(modern)
        flags += ['-isysroot', '/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk']
    exe = folder / 'kf8-test'
    subprocess.run([compiler, *flags, '-Itools/book_epub_stubs', '-Itools/zip_host_stubs',
                    '-Itools/book_layout_stubs', '-Icomponents/mobi_codec/include', '-Imain/book',
                    'tools/book_kf8_host_test.c', 'main/book/book_palm_ncx.c', 'main/book/book_palm_toc.c', 'main/book/book_kf8_indx.c',
                    'main/book/book_kf8_markup.c', 'main/book/book_mobi_markup.c',
                    'components/mobi_codec/palm_doc.c', 'components/mobi_codec/huff_cdic.c',
                    'main/book/html_text.c', 'main/reader_engine/re_css_lex.c', 'main/reader_engine/re_css_match.c', 'main/reader_engine/re_legacy_text.c', 'main/reader_engine/re_utf8_scalar.c', 'main/image/book_image_header.c',
                    'tools/book_epub_stubs/reader_arena_mm.c',
                    *[f'main/reader_engine/re_{name}.c' for name in ('arena', 'doc', 'dom', 'html', 'html_entity')],
                    '-o', str(exe)], cwd=ROOT, check=True)
    return exe


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--sample', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='mogo-kf8-') as temp:
        folder = Path(temp)
        exe = compile_test(folder)
        subprocess.run([str(exe), 'codec'], check=True)
        tree = folder / 'tree.azw3'
        make_kf8(tree, group_toc=True)
        subprocess.run([str(exe), 'tree', str(tree)], check=True)
        for mode in ('nav', 'guide', 'broken'):
            path = folder / (mode + '.azw3')
            make_kf8(path, html_toc=mode, hybrid=mode == 'guide')
            subprocess.run([str(exe), 'html-toc', str(path)], check=True)

        # Pure & hybrid KF8 across None / PalmDOC / HUFF-CDIC, UTF-8 / CP1252 and KindleGen Flow-0 header text_length
        for comp, enc, hyb, f0_hdr in [
            (1, 65001, False, False),
            (2, 65001, False, False),
            (2, 1252, False, False),
            (2, 65001, True, False),
            (17480, 65001, False, False),
            (17480, 65001, False, True),
            (17480, 65001, True, True),
        ]:
            p = folder / f'kf8_{comp}_{enc}_{int(hyb)}_{int(f0_hdr)}.azw3'
            make_kf8(p, compression=comp, encoding=enc, hybrid=hyb, flow0_header_text=f0_hdr)
            subprocess.run([str(exe), 'fixture', str(p)], check=True)

        # Oversize (>512 KB) skeleton splitting & no-SKEL fallback
        p_big = folder / 'oversize.azw3'
        make_kf8(p_big, compression=2, oversize_skel=True)
        subprocess.run([str(exe), 'oversize', str(p_big)], check=True)
        p_long_fragment = folder / 'long-fragment.azw3'
        make_kf8(p_long_fragment, compression=2, long_fragment=True)
        subprocess.run([str(exe), 'long-fragment', str(p_long_fragment)], check=True)

        p_fb = folder / 'fallback.azw3'
        make_kf8(p_fb, compression=2, no_skel=True)
        subprocess.run([str(exe), 'fallback', str(p_fb)], check=True)

        # Unsupported cases: DRM encrypted, pure MOBI6 .azw3, bad BOUNDARY
        for name, opts in [
            ('drm', {'encrypted': True}),
            ('mobi6_only', {'pure_mobi6': True}),
            ('bad_boundary', {'hybrid': True, 'bad_boundary': True}),
        ]:
            p = folder / f'{name}.azw3'
            make_kf8(p, **opts)
            subprocess.run([str(exe), 'unsupported', str(p)], check=True)

        # Malformed / truncated inputs
        for name, change in [
            ('bad_offset', lambda b, h: struct.pack_into('>I', b, 78, len(b) + 1)),
            ('bad_text_total', lambda b, h: struct.pack_into('>I', b, h + 4, 0xffffffff)),
            ('bad_exth', lambda b, h: struct.pack_into('>I', b, h + 284, 0xffffffff)),
            ('bad_extra', lambda b, h: b.__setitem__(struct.unpack_from('>I', b, 94)[0] - 1, 0x7f)),
        ]:
            p = folder / f'{name}.azw3'
            make_kf8(p, mutate=change)
            subprocess.run([str(exe), 'invalid', str(p)], check=True)
        for length in (0, 77, 120):
            p = folder / f'trunc_{length}.azw3'
            make_kf8(p)
            with p.open('r+b') as f:
                f.truncate(length)
            subprocess.run([str(exe), 'invalid', str(p)], check=True)

        # Long UTF-8 filename
        p_long = folder / ('Book ' + '字' * 70 + '.azw3')
        make_kf8(p_long)
        subprocess.run([str(exe), 'fixture', str(p_long)], check=True)

        if args.sample:
            subprocess.run([str(exe), 'sample', str(args.sample)], check=True)

        print('PASS: native AZW3/KF8 fixtures, PalmDOC/HUFF-CDIC, hybrids, DFS NCX, CSS/SVG/WebP/footnotes, caches and malformed bounds')


if __name__ == '__main__':
    main()
