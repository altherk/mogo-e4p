#!/usr/bin/env python3
"""中文：验证离线系统日志分析脚本（四类异常归因、ELF SHA-256 核对与 addr2line 符号化）。
English: Verify the offline system-log analyzer across all four fault domains, ELF SHA-256 checks and addr2line symbolization.
"""
import hashlib
import json
from pathlib import Path
import stat
import subprocess
import sys
import tempfile

from analyze_syslog import analyze_lines, format_report

ROOT = Path(__file__).resolve().parents[1]
ANALYZER = ROOT / "tools/analyze_syslog.py"


def main():
    first = "# syslog fmt=1 tz=UTC+8 session=1 boot=a elf=01"
    result = analyze_lines([
        first, "---- +2200ms [DIAG/EPD_UNDERRUN] site=recover_water_turn fault_ms=100 rec=0 rec_ms=2100",
        "---- +101ms [DIAG/EPD_SCAN] fault_ms=100 row=32 cause=QUEUE_EMPTY op=next",
        first, "---- +102ms [DIAG/TRACE] fault_ms=100 prior_ms=next@10",
        first.replace("boot=a", "boot=b"),
        "---- +102ms [DIAG/EPD_UNDERRUN] fault_ms=100 site=retain_failed_frame rec=0",
        "---- +110ms [DIAG/EPD_UNDERRUN] rec=1024",
    ])
    items = result["underrun"]["incidents"]
    assert [i["status"] for i in items] == ["recovered", "deferred", "failed"]
    assert [e["line"] for e in items[0]["events"]] == [3, 5, 2]
    assert "cause=QUEUE_EMPTY" in format_report(result)
    with tempfile.TemporaryDirectory(prefix="analyze-syslog-") as folder:
        work = Path(folder)
        elf = work / "mogo.elf"
        elf.write_bytes(b"\x7fELFfake-mogo-s31-image")
        elf_sha = hashlib.sha256(elf.read_bytes()).hexdigest()

        wrong_elf = work / "other.elf"
        wrong_elf.write_bytes(b"\x7fELFother-image")

        # 伪造 addr2line：回显代码段地址并断言不会传入 PSRAM/标量地址（0x50123456、0x00000042）。
        # Fake addr2line echoing code addresses while asserting PSRAM/scalar values are excluded.
        fake_a2l = work / "fake_addr2line.py"
        fake_a2l.write_text(
            "#!/usr/bin/env python3\n"
            "import sys\n"
            "addrs = [a for a in sys.argv[1:] if a.startswith('0x')]\n"
            "assert '0x50123456' not in addrs, f'unexpected PSRAM addr: {addrs}'\n"
            "assert '0x00000042' not in addrs, f'unexpected scalar: {addrs}'\n"
            "for a in addrs:\n"
            "    if a == '0x2f040000':\n"
            "        print(f'{a}: ?? ??:0')\n"
            "    else:\n"
            "        print(f'{a}: sym_{a[2:]} at main/test.c:42')\n"
        )
        fake_a2l.chmod(fake_a2l.stat().st_mode | stat.S_IXUSR)

        log_dir = work / "logs"
        log_dir.mkdir()
        (log_dir / "sys.log.1").write_text(
            f"# syslog fmt=1 tz=UTC+8 session=1 fw=1.0.2 elf={elf_sha} built=Nov_27_2026T10:00:00 boot=0123456789abcdef seq=4 reset=1(poweron)\n"
            "2026-11-27 20:00:01 +1200ms [DIAG/BOOT] trigger=boot seq=4 reset=1(poweron) recovery=0 interrupted=none int=120000/90000 psram=6000000/5000000\n"
            "2026-11-27 20:00:02 +2300ms W (2300) board_sd: SD_CLOCK_FALLBACK req_khz=40000 got_khz=20000 attempts=2\n"
            "2026-11-27 20:00:03 +3100ms W (3100) board_sd: SD_HEALTH_DROP failures=2\n"
            "2026-11-27 20:00:04 +4100ms E (4100) board_e4p: EPD_PWR_FAIL step=pgood attempt=4 pgood=0x00\n"
            "2026-11-27 20:00:05 +4500ms W (4500) board_e4p: EPD_PWR_WARN event=hold_long hold_ms=2500\n",
            encoding="utf-8",
        )
        (log_dir / "sys.log").write_text(
            f"# syslog fmt=1 tz=UTC+8 session=2 fw=1.0.2 elf={elf_sha} built=Nov_27_2026T10:00:00 boot=fedcba9876543210 seq=5 reset=4(panic)\n"
            "2026-11-27 20:01:00 +900ms [DIAG/BOOT] trigger=boot seq=5 reset=4(panic) recovery=1 interrupted=/sdcard/books/demo.epub int=110000/80000 psram=5900000/4800000\n"
            "2026-11-27 20:01:00 +901ms [DIAG/PREV_PANIC] boot_seq=4 up_ms=95000 core=0 exc=2 pseudo=0 mepc=0x42001234 ra=0x42005678 sp=0x2f040000 s0=0x2f040040 a0=0x00000000 a1=0x00000000 mcause=0x00000005 mtval=0x00000000 mstatus=0x00001880 task=main page=book op=turn reason=Load_access_fault desc=none abort=none\n"
            "2026-11-27 20:01:00 +902ms [DIAG/PREV_PANIC_STACK] n=5 words=[0x42009999 0x50123456 0x2f040000 0x00000042 0x4000abcd]\n"
            "2026-11-27 20:01:00 +903ms [DIAG/PREV_RESTART] boot_seq=4 up_ms=94000 cause=1(tps_pgood_timeout) a0=0x4 a1=0x0 a2=0x0 a3=0x0 detail=power_on\n"
            "2026-11-27 20:01:00 +904ms [DIAG/PREV_SLEEP] boot_reset=4 first_reset=4 phase=15 detail=0 sleeps=12 ticks=3 seq=88\n"
            "2026-11-27 20:01:00 +905ms [RTC_TRAIL] 93.100 lock sleep\n"
            "2026-11-27 20:01:01 +1500ms [DIAG/POWER] BATT_UV_SHUTDOWN mv=3180\n"
            "2026-11-27 20:01:02 +2000ms [DIAG/EPD_UNDERRUN] site=main_recover err=-1 pclk=20->12 rec=1 rec_ms=48 wake_ms=350 bulk=0 pf=0 mf=0 rails=1 vcom=-1500(ok=1) cache=1(00000010/00000010 snap=00000030/00000010) batt=3900mV int=100000/60000 psram=5000000/4000000 wifi=0 ble=0 ota=0 sd=1 extra=none\n"
            "2026-11-27 20:01:03 +2500ms [DIAG/EPD_UNDERRUN] site=guard_draw err=-1 pclk=12->12 rec=0 rec_ms=0 wake_ms=-1 bulk=1 pf=0 mf=0 rails=1 vcom=-1500(ok=1) cache=0(00000000/00000000 snap=00000000/00000000) batt=3900mV int=100000/60000 psram=5000000/4000000 wifi=0 ble=0 ota=0 sd=1 extra=none\n"
            "2026-11-27 20:01:20 +19500ms [DIAG/EPD_PCLK_RECOVER] site=cooldown_ok err=0 pclk=12->20 rec=0 rec_ms=0 wake_ms=17850 bulk=0 pf=0 mf=0 rails=1 vcom=-1500(ok=1) cache=1(00000030/00000010 snap=00000030/00000010) batt=3900mV int=100000/60000 psram=5000000/4000000 wifi=0 ble=0 ota=0 sd=1 extra=probe\n"
            "2026-11-27 20:01:04 +3000ms [DIAG/EPD_FAULT] site=power_ready err=-1 pclk=12->12 rec=0 rec_ms=0 wake_ms=100 bulk=0 pf=1 mf=0 rails=0 vcom=-1500(ok=1) cache=1(00000030/00000010 snap=00000030/00000010) batt=3880mV int=100000/60000 psram=5000000/4000000 wifi=0 ble=0 ota=0 sd=1 extra=none\n"
            "2026-11-27 20:01:05 +3500ms [DIAG/EPD_FALLBACK] site=water_turn err=0 pclk=12->12 rec=0 rec_ms=0 wake_ms=500 bulk=0 pf=0 mf=0 rails=1 vcom=-1500(ok=1) cache=1(00000030/00000010 snap=00000030/00000010) batt=3880mV int=60000/12000 psram=500000/100000 wifi=0 ble=0 ota=0 sd=1 extra=oom\n"
            "2026-11-27 20:01:06 +4000ms [DIAG/MM_PRESSURE] int=50000/12000 psram=500000/100000\n"
            "2026-11-27 20:01:07 +4500ms W (4500) ttf_font: [DIAG/FONT_SCAN] dir=/sdcard/fonts added=2 skip_ext=1 skip_hidden=1 oom=0\n"
            "2026-11-27 20:01:08 +4600ms W (4600) ttf_font: [DIAG/FONT_OPEN] stage=too_many_tables tables=36 path=/sdcard/fonts/bad.ttf\n"
            "2026-11-27 20:01:09 +4700ms W (4700) font_ctx: [DIAG/FONT_CTX] event=rejected_cooldown path=/sdcard/fonts/bad.ttf\n"
            "2026-11-27 20:01:10 +4800ms W (4800) app_book: [DIAG/FONT_SWITCH] result=ok book_fonts=1 embedded=2 path=/sdcard/fonts/good.ttf\n"
            "2026-11-27 20:01:11 +4900ms [DIAG/FONT_SAVE_FAIL] key=font_path err=-1 used=880 free=2 total=882\n"
            "2026-11-27 20:01:12 +5000ms [DIAG/FONT_GLYPH] cp=0x4e2d gid=10 px=32 reason=read\n",
            encoding="utf-8",
        )

        # 1. 目录输入 + 同源 ELF + JSON 断言
        # 1. Directory input + matching ELF + JSON assertions
        proc = subprocess.run(
            [sys.executable, str(ANALYZER), str(log_dir),
             "--elf", str(elf), "--addr2line", str(fake_a2l), "--json"],
            capture_output=True, text=True, check=True,
        )
        data = json.loads(proc.stdout)
        assert len(data["sessions"]) == 2
        assert data["sessions"][0]["session"] == 1 and data["sessions"][1]["session"] == 2
        assert data["elf_check"]["matched"] is True
        assert len(data["reboots"]["abnormal_resets"]) == 1
        assert len(data["reboots"]["panics"]) == 1
        panic = data["reboots"]["panics"][0]
        assert panic["stack"] == ["0x42009999", "0x50123456", "0x2f040000", "0x00000042", "0x4000abcd"]
        assert "0x42001234" in panic["symbols"] and "0x42005678" in panic["symbols"]
        assert "0x42009999" in panic["symbols"] and "0x4000abcd" in panic["symbols"]
        assert "0x50123456" not in panic["symbols"] and "0x2f040000" not in panic["symbols"] and "0x00000042" not in panic["symbols"]
        assert len(data["reboots"]["controlled_restarts"]) == 1
        assert data["reboots"]["prev_sleeps"][0]["phase_name"] == "mpll_enter"
        assert len(data["reboots"]["power_events"]) == 1
        assert len(data["reboots"]["rtc_trails"]) == 1

        assert len(data["underrun"]["epd_underruns"]) == 2
        assert len(data["underrun"]["epd_pclk_recoveries"]) == 1
        assert data["underrun"]["epd_underruns"][0]["cache_mismatch"] is True
        assert data["underrun"]["epd_underruns"][1]["cache_mismatch"] is False
        assert len(data["underrun"]["sd_clock_fallbacks"]) == 1
        assert len(data["underrun"]["sd_health_events"]) == 1

        assert len(data["display"]["pwr_failures"]) == 1
        assert len(data["display"]["pwr_warnings"]) == 1
        assert len(data["display"]["display_faults"]) == 1
        assert len(data["display"]["display_fallbacks"]) == 1
        assert len(data["display"]["mm_pressures"]) == 1

        assert len(data["fonts"]["scan_events"]) == 1
        assert len(data["fonts"]["open_failures"]) == 1
        assert len(data["fonts"]["context_events"]) == 1
        assert len(data["fonts"]["switch_events"]) == 1
        assert len(data["fonts"]["embedded_override_hints"]) == 1
        assert len(data["fonts"]["save_failures"]) == 1
        assert len(data["fonts"]["glyph_failures"]) == 1

        # 2. 文本报告模式与不匹配 ELF 校验
        # 2. Human-readable report and mismatched ELF verification
        text_proc = subprocess.run(
            [sys.executable, str(ANALYZER), str(log_dir), "--elf", str(wrong_elf)],
            capture_output=True, text=True, check=True,
        )
        assert "ELF SHA-256 check: MISMATCH" in text_proc.stdout
        assert "[CACHE_L1_MISMATCH!]" in text_proc.stdout
        assert "[EPD_PCLK_RECOVER]" in text_proc.stdout
        assert "phase=15(mpll_enter)" in text_proc.stdout
        assert "book_fonts=1" in text_proc.stdout

        print("PASS: analyze_syslog directory discovery, 4 fault domains, ELF SHA-256 match/mismatch and addr2line filtering")


if __name__ == "__main__":
    main()
