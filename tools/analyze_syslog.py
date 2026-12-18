#!/usr/bin/env python3
"""
SPDX-FileCopyrightText: 2026 mindreset
SPDX-License-Identifier: Apache-2.0

中文：离线分析 mogo 系统日志（sys.log / sys.log.1 / mogo-syslog.log）：
自动汇总异常重启与崩溃栈、欠载降频与 CACHE_L1 偏移、面板供电/灰屏故障、字体扫描与切换失败，
并在提供同源 ELF 时校验 SHA-256 并通过 riscv32-esp-elf-addr2line 解析异常地址。

English: Offline analyzer for mogo system logs (sys.log / sys.log.1 / mogo-syslog.log):
summarizes unexpected reboots/panics, EPD/SD clock fallbacks, HV rail/display faults and font failures,
verifying ELF SHA-256 and symbolizing panic/stack addresses via riscv32-esp-elf-addr2line when given --elf.
"""
import argparse
import glob
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys


SESSION_RE = re.compile(
    r"^#\s*syslog\s+fmt=(\d+)\s+tz=([^\s]+)\s+session=(\d+)\s*(.*)$"
)
KV_RE = re.compile(r"([A-Za-z0-9_]+)=([^\s]+)")
UPTIME_RE = re.compile(r"^.{0,24}\+(\d{1,18})ms ")
DIAG_RE = re.compile(r"\[DIAG/([A-Z0-9_]+)\]\s*(.*)$")
HEX_ADDR_RE = re.compile(r"0x([0-9a-fA-F]{8})")

ABNORMAL_RESETS = {
    "panic", "int_wdt", "task_wdt", "wdt", "brownout", "pwr_glitch", "cpu_lockup"
}

SLEEP_PHASE_NAMES = {
    1: "admission",
    2: "parked",
    3: "sleep_enter",
    4: "sleep_return",
    5: "cache_restored",
    6: "clock_sample",
    7: "clock_draw",
    8: "power_on",
    9: "scan",
    10: "guard",
    11: "power_off",
    12: "clock_done",
    13: "exit",
    14: "pmu_enter",
    15: "mpll_enter",
    16: "mpll_return",
    17: "pmu_return",
}


def parse_kv(text):
    return dict(KV_RE.findall(text))


def is_s31_code_addr(addr):
    # ESP32-S31 memory map (soc/esp32s31/include/soc/soc.h):
    # Flash IROM: 0x4000_0000..0x43ff_ffff, HP IRAM/SRAM: 0x2f00_0000..0x2f07_ffff,
    # ROM IROM: 0x2f80_0000..0x2f84_ffff. Exclude PSRAM (0x5000_0000+) and small scalars.
    return (
        (0x40000000 <= addr < 0x44000000)
        or (0x2F000000 <= addr < 0x2F080000)
        or (0x2F800000 <= addr < 0x2F850000)
    )


def find_addr2line(explicit=None):
    if explicit:
        return explicit if Path(explicit).is_file() or shutil.which(explicit) else None
    found = shutil.which("riscv32-esp-elf-addr2line")
    if found:
        return found
    pattern = str(Path.home() / ".espressif/tools/riscv32-esp-elf/*/riscv32-esp-elf/bin/riscv32-esp-elf-addr2line")
    matches = sorted(glob.glob(pattern))
    return matches[-1] if matches else None


def symbolize_addresses(elf_path, addrs, addr2line_bin):
    if not elf_path or not addr2line_bin or not addrs:
        return {}
    unique = list(dict.fromkeys(addrs))
    cmd = [addr2line_bin, "-pfiaC", "-e", str(elf_path), *unique]
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, check=True, timeout=15)
    except (OSError, subprocess.SubprocessError):
        return {}
    result = {}
    lines = [line.strip() for line in proc.stdout.splitlines() if line.strip()]
    for addr, line in zip(unique, lines):
        result[addr] = line
    return result


def collect_input_paths(inputs):
    paths = []
    for raw in inputs:
        p = Path(raw)
        if p.is_dir():
            for name in ("sys.log.1", "sys.log", "mogo-syslog.log"):
                cand = p / name
                if cand.is_file():
                    paths.append(cand)
        else:
            paths.append(p)
    return paths


def analyze_lines(lines, elf_path=None, addr2line_bin=None):
    report = {
        "total_lines": 0,
        "sessions": [],
        "elf_check": None,
        "reboots": {
            "boots": [],
            "abnormal_resets": [],
            "panics": [],
            "controlled_restarts": [],
            "prev_sleeps": [],
            "power_events": [],
            "rtc_trails": [],
        },
        "underrun": {
            "epd_underruns": [],
            "incidents": [],
            "epd_pclk_recoveries": [],
            "sd_clock_fallbacks": [],
            "sd_health_events": [],
        },
        "display": {
            "pwr_failures": [],
            "pwr_warnings": [],
            "display_faults": [],
            "display_fallbacks": [],
            "mm_pressures": [],
        },
        "fonts": {
            "scan_events": [],
            "open_failures": [],
            "context_events": [],
            "switch_events": [],
            "save_failures": [],
            "glyph_failures": [],
            "embedded_override_hints": [],
        },
    }

    last_panic = None
    session = 0
    previous_key = None
    incidents = {}
    for idx, raw_line in enumerate(lines, 1):
        line = raw_line.rstrip("\r\n")
        if not line:
            continue
        report["total_lines"] += 1

        sm = SESSION_RE.match(line)
        if sm:
            meta = parse_kv(sm.group(4))
            meta["fmt"] = int(sm.group(1))
            meta["tz"] = sm.group(2)
            meta["session"] = int(sm.group(3))
            meta["line"] = idx
            # 轮转会重写同一会话头；不同启动即使序号和时间相同也不串联。
            # Rotation repeats headers. Never join different boots with equal session IDs or uptime.
            key = meta.get("boot"), meta["session"], meta.get("elf")
            if not key[0] or key != previous_key:
                session += 1
                last_panic = None
            previous_key = key
            report["sessions"].append(meta)
            continue

        if "[RTC_TRAIL]" in line:
            report["reboots"]["rtc_trails"].append({"line": idx, "raw": line})
            continue

        if "EPD_PWR_FAIL" in line:
            item = parse_kv(line)
            item["line"] = idx
            item["raw"] = line
            report["display"]["pwr_failures"].append(item)
        elif "EPD_PWR_WARN" in line:
            item = parse_kv(line)
            item["line"] = idx
            item["raw"] = line
            report["display"]["pwr_warnings"].append(item)

        if "SD_CLOCK_FALLBACK" in line:
            item = parse_kv(line)
            item["line"] = idx
            item["raw"] = line
            report["underrun"]["sd_clock_fallbacks"].append(item)
        elif "SD_HEALTH_DROP" in line or "SD_HEALTH_OK" in line:
            item = parse_kv(line)
            item["line"] = idx
            item["raw"] = line
            report["underrun"]["sd_health_events"].append(item)

        dm = DIAG_RE.search(line)
        if not dm:
            continue
        cat, body = dm.group(1), dm.group(2)
        kv = parse_kv(body)
        entry = {"line": idx, "category": cat, "kv": kv, "raw": line}

        if cat in {"EPD_SCAN", "TRACE", "EPD_UNDERRUN"}:
            stamp = UPTIME_RE.match(line)
            uptime = int(stamp[1]) if stamp else None
            token = kv.get("fault_ms", "")
            # 旧日志没有关联键：独立展示，不按相邻行猜测。/ Never guess links for legacy entries.
            valid = re.fullmatch(r"[0-9]{1,18}", token)
            if valid or cat == "EPD_UNDERRUN":
                key = (session, token if valid else f"line:{idx}")
                item = incidents.setdefault(key, {"session_index": session,
                    "fault_ms": int(token) if valid else uptime, "status": "unknown", "events": []})
                item["events"].append({"line": idx, "uptime_ms": uptime, "category": cat, "kv": kv})
                if cat == "EPD_UNDERRUN":
                    if kv.get("site") == "retain_failed_frame":
                        item["status"] = "deferred"
                    elif kv.get("rec") == "0":
                        item["status"] = "recovered"
                    elif re.fullmatch(r"-?[0-9]+", kv.get("rec", "")):
                        item["status"] = "failed"
        if cat == "BOOT":
            report["reboots"]["boots"].append(entry)
            rst = kv.get("reset", "")
            rst_name = rst[rst.find("(") + 1:rst.find(")")] if "(" in rst and ")" in rst else rst
            if rst_name in ABNORMAL_RESETS or kv.get("recovery") == "1" or kv.get("interrupted", "none") != "none":
                report["reboots"]["abnormal_resets"].append(entry)
        elif cat == "PREV_PANIC":
            entry["stack"] = []
            entry["symbols"] = {}
            report["reboots"]["panics"].append(entry)
            last_panic = entry
        elif cat == "PREV_PANIC_STACK":
            words = ["0x" + m for m in HEX_ADDR_RE.findall(body)]
            if last_panic is not None:
                last_panic["stack"] = words
        elif cat == "PREV_RESTART":
            report["reboots"]["controlled_restarts"].append(entry)
        elif cat == "PREV_SLEEP":
            phase_num = int(kv["phase"]) if kv.get("phase", "").isdigit() else -1
            entry["phase_name"] = SLEEP_PHASE_NAMES.get(phase_num, f"phase_{phase_num}")
            report["reboots"]["prev_sleeps"].append(entry)
        elif cat == "POWER":
            report["reboots"]["power_events"].append(entry)
        elif cat == "EPD_UNDERRUN":
            cache_val = kv.get("cache", "")
            snap_val = kv.get("snap", "")
            # Highlight CACHE_L1 mismatch after wake only when cache snapshot is valid (cache=1(...))
            m_now = re.search(r"^1\(([0-9a-fA-F]+)/([0-9a-fA-F]+)", cache_val)
            m_snap = re.search(r"([0-9a-fA-F]+)/([0-9a-fA-F]+)", snap_val)
            if m_now and m_snap:
                entry["cache_mismatch"] = (m_now.group(1), m_now.group(2)) != (m_snap.group(1), m_snap.group(2))
            else:
                entry["cache_mismatch"] = False
            report["underrun"]["epd_underruns"].append(entry)
        elif cat == "EPD_PCLK_RECOVER":
            report["underrun"]["epd_pclk_recoveries"].append(entry)
        elif cat == "EPD_FAULT":
            report["display"]["display_faults"].append(entry)
        elif cat == "EPD_FALLBACK":
            report["display"]["display_fallbacks"].append(entry)
        elif cat == "MM_PRESSURE":
            report["display"]["mm_pressures"].append(entry)
        elif cat == "FONT_SCAN":
            report["fonts"]["scan_events"].append(entry)
        elif cat == "FONT_OPEN":
            report["fonts"]["open_failures"].append(entry)
        elif cat == "FONT_CTX":
            report["fonts"]["context_events"].append(entry)
        elif cat == "FONT_SWITCH":
            report["fonts"]["switch_events"].append(entry)
            if kv.get("result") == "ok" and kv.get("book_fonts") == "1" and kv.get("embedded", "0") != "0":
                report["fonts"]["embedded_override_hints"].append(entry)
        elif cat == "FONT_SAVE_FAIL":
            report["fonts"]["save_failures"].append(entry)
        elif cat == "FONT_GLYPH":
            report["fonts"]["glyph_failures"].append(entry)

    ordered = sorted(incidents.values(), key=lambda x: (x["session_index"], x["fault_ms"] or 0))
    for incident in ordered:
        incident["events"].sort(key=lambda x: (x["uptime_ms"] or 0, x["line"]))
    report["underrun"]["incidents"] = ordered

    if elf_path:
        elf = Path(elf_path)
        elf_sha = hashlib.sha256(elf.read_bytes()).hexdigest() if elf.is_file() else None
        log_shas = sorted({s.get("elf", "") for s in report["sessions"] if s.get("elf")})
        report["elf_check"] = {
            "elf_path": str(elf),
            "elf_sha256": elf_sha,
            "log_elf_sha256": log_shas,
            "matched": bool(elf_sha and log_shas and elf_sha in log_shas),
        }
        tool = find_addr2line(addr2line_bin)
        if elf_sha and tool:
            addrs = []
            for panic in report["reboots"]["panics"]:
                for key in ("mepc", "ra"):
                    val = panic["kv"].get(key)
                    if val and val.startswith("0x"):
                        addrs.append(val)
                for word in panic["stack"]:
                    if is_s31_code_addr(int(word, 16)):
                        addrs.append(word)
            sym_map = symbolize_addresses(elf, addrs, tool)
            for panic in report["reboots"]["panics"]:
                primary = {panic["kv"].get("mepc"), panic["kv"].get("ra")}
                panic["symbols"] = {
                    a: sym_map[a]
                    for a in sym_map
                    if a in (panic["kv"].get("mepc"), panic["kv"].get("ra"), *panic["stack"])
                    and (a in primary or "?? ??:0" not in sym_map[a])
                }

    return report


def format_report(report):
    out = []
    out.append(f"=== mogo System Log Triage ({report['total_lines']} lines, {len(report['sessions'])} sessions) ===")
    for s in report["sessions"]:
        out.append(f"  Session #{s['session']} (L{s['line']}): fw={s.get('fw', '?')} seq={s.get('seq', '?')} "
                   f"reset={s.get('reset', '?')} elf={s.get('elf', '?')[:16]}...")
    if report["elf_check"]:
        ec = report["elf_check"]
        status = "MATCH" if ec["matched"] else "MISMATCH"
        out.append(f"  ELF SHA-256 check: {status} ({ec['elf_path']})")

    rb = report["reboots"]
    out.append(f"\n[1] 异常重启与崩溃 / Reboots & Panics: abnormal_boots={len(rb['abnormal_resets'])}, "
               f"panics={len(rb['panics'])}, restarts={len(rb['controlled_restarts'])}, "
               f"prev_sleeps={len(rb['prev_sleeps'])}, power_events={len(rb['power_events'])}")
    for b in rb["abnormal_resets"]:
        kv = b["kv"]
        out.append(f"  - L{b['line']} BOOT reset={kv.get('reset')} recovery={kv.get('recovery')} "
                   f"interrupted={kv.get('interrupted')} int={kv.get('int')} psram={kv.get('psram')}")
    for p in rb["panics"]:
        kv = p["kv"]
        out.append(f"  - L{p['line']} PANIC task={kv.get('task')} page={kv.get('page')} op={kv.get('op')} "
                   f"mepc={kv.get('mepc')} ra={kv.get('ra')} mcause={kv.get('mcause')} mtval={kv.get('mtval')} "
                   f"reason={kv.get('reason')} abort={kv.get('abort')}")
        for addr, sym in p["symbols"].items():
            out.append(f"      addr2line {addr}: {sym}")
    for r in rb["controlled_restarts"]:
        kv = r["kv"]
        out.append(f"  - L{r['line']} PREV_RESTART cause={kv.get('cause')} detail={kv.get('detail')} "
                   f"a0={kv.get('a0')} a1={kv.get('a1')}")
    for sl in rb["prev_sleeps"]:
        kv = sl["kv"]
        out.append(f"  - L{sl['line']} PREV_SLEEP boot_reset={kv.get('boot_reset')} phase={kv.get('phase')}({sl['phase_name']}) "
                   f"detail={kv.get('detail')} sleeps={kv.get('sleeps')}")
    for pw in rb["power_events"]:
        out.append(f"  - L{pw['line']} POWER {pw['raw']}")

    ur = report["underrun"]
    out.append(f"\n[2] 欠载降频 / Underrun & Clock Fallbacks: epd_underruns={len(ur['epd_underruns'])}, "
               f"epd_pclk_recoveries={len(ur['epd_pclk_recoveries'])}, "
               f"sd_fallbacks={len(ur['sd_clock_fallbacks'])}, sd_health={len(ur['sd_health_events'])}")
    for incident in ur["incidents"]:
        out.append(f"  + session={incident['session_index']} fault_ms={incident['fault_ms']} "
                   f"status={incident['status']}")
        for event in incident["events"]:
            kv = event["kv"]
            fields = " ".join(f"{k}={kv[k]}" for k in ("op", "chapter", "page", "cause", "row", "phase",
                               "producer", "prefill", "cached", "prep", "log_io", "prior_ms", "site", "rec_ms") if k in kv)
            out.append(f"      L{event['line']} +{event['uptime_ms']}ms {event['category']} {fields}")
    for u in ur["epd_underruns"]:
        kv = u["kv"]
        flag = " [CACHE_L1_MISMATCH!]" if u.get("cache_mismatch") else ""
        out.append(f"  - L{u['line']} site={kv.get('site')} err={kv.get('err')} pclk={kv.get('pclk')} "
                   f"wake_ms={kv.get('wake_ms')} bulk={kv.get('bulk')} rec={kv.get('rec')} "
                   f"rec_ms={kv.get('rec_ms')} batt={kv.get('batt')} psram={kv.get('psram')}{flag}")
    for r in ur["epd_pclk_recoveries"]:
        kv = r["kv"]
        out.append(f"  - L{r['line']} [EPD_PCLK_RECOVER] reason={kv.get('site')} pclk={kv.get('pclk')} "
                   f"backoff={kv.get('rec')} extra={kv.get('extra')}")
    for s in ur["sd_clock_fallbacks"]:
        out.append(f"  - L{s['line']} {s['raw']}")

    dp = report["display"]
    out.append(f"\n[3] 刷屏变灰与面板供电 / Display & HV Power: pwr_fail={len(dp['pwr_failures'])}, "
               f"pwr_warn={len(dp['pwr_warnings'])}, faults={len(dp['display_faults'])}, "
               f"fallbacks={len(dp['display_fallbacks'])}, mm_pressure={len(dp['mm_pressures'])}")
    for x in dp["pwr_failures"] + dp["pwr_warnings"]:
        out.append(f"  - L{x['line']} {x['raw']}")
    for x in dp["display_faults"] + dp["display_fallbacks"] + dp["mm_pressures"]:
        out.append(f"  - L{x['line']} [{x['category']}] {x['raw']}")

    ft = report["fonts"]
    out.append(f"\n[4] 字体扫描与切换 / Fonts: scan={len(ft['scan_events'])}, open_fail={len(ft['open_failures'])}, "
               f"ctx={len(ft['context_events'])}, switch={len(ft['switch_events'])}, "
               f"save_fail={len(ft['save_failures'])}, glyph_fail={len(ft['glyph_failures'])}")
    for x in ft["scan_events"] + ft["open_failures"] + ft["context_events"] + ft["switch_events"] + ft["save_failures"] + ft["glyph_failures"]:
        out.append(f"  - L{x['line']} [{x['category']}] {x['raw']}")
    if ft["embedded_override_hints"]:
        out.append(f"  * 提示 / Hint: 检测到 {len(ft['embedded_override_hints'])} 次换字体成功但 book_fonts=1 且存在书内内嵌字体，书内样式可能覆盖用户所选阅读字体。")

    return "\n".join(out) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description="Analyze exported mogo system logs (sys.log / mogo-syslog.log).")
    parser.add_argument("inputs", nargs="+", help="Log file(s) or directory containing sys.log(.1)")
    parser.add_argument("--elf", help="Firmware ELF path for SHA-256 verification and addr2line symbolization")
    parser.add_argument("--addr2line", help="Path to riscv32-esp-elf-addr2line binary")
    parser.add_argument("--json", action="store_true", help="Emit JSON report instead of human summary")
    args = parser.parse_args(argv)

    paths = collect_input_paths(args.inputs)
    if not paths:
        print("No log files found.", file=sys.stderr)
        return 1

    all_lines = []
    for p in paths:
        if not p.is_file():
            print(f"Missing file: {p}", file=sys.stderr)
            return 1
        all_lines.extend(p.read_text(encoding="utf-8", errors="replace").splitlines())

    report = analyze_lines(all_lines, elf_path=args.elf, addr2line_bin=args.addr2line)
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        print(format_report(report), end="")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
