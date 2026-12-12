#!/usr/bin/env python3
"""中文：有时限的串口日志采集，默认断线停止，结束关闭端口。
English: Bounded serial log capture, stopping on disconnect by default and closing on exit.
"""
import argparse
import re
from pathlib import Path
import time

from summarize_reader_perf import parse_samples


OPERATIONS = {"open": "开书", "close_shelf": "关书回书架", "close_home": "关书回首页",
              "close_exit": "离开阅读", "turn": "同章翻页", "chapter_turn": "翻页跨章",
              "chapter_jump": "上/下一章", "chapter_toc": "目录选章", "reflow": "重排"}


SAVE_DETAIL = re.compile(
    rb"READER_SAVE v=1 id=(\d{1,10}) calls=(\d{1,10}) writes=(\d{1,10}) reuse=(\d{1,10}) "
    rb"save_us=(\d{1,20}) first_us=(\d{1,20}) excerpt_us=(\d{1,20}) record_us=(\d{1,20}) "
    rb"bucket_us=(\d{1,20}) last_us=(\d{1,20})(?: publish_us=(\d{1,20}))?\s*$")
CLOSE_DETAIL = re.compile(
    rb"READER_CLOSE v=1 id=(\d{1,10}) save_us=(\d{1,20}) ticket_us=(\d{1,20}) journal_us=(\d{1,20}) "
    rb"release_us=(\d{1,20}) font_us=(\d{1,20}) covers_us=(\d{1,20})\s*$")


def show_sample(line):
    if b"READER_SAVE " in line:
        match = SAVE_DETAIL.search(line)
        if match:
            ident, calls, writes, reuse, *times = (int(v) for v in match.groups() if v is not None)
            labels = ("总计", "首次", "书摘", "进度记录", "其中桶写入", "最近路径", "桶内发布")
            detail = "  ".join(f"{name} {value/1000:.1f} ms" for name, value in zip(labels, times))
            print(f"#{ident} 保存 {calls} 次，尝试写入 {writes} 次，复用 {reuse} 次  {detail}", flush=True)
        else:
            print("跳过损坏的保存明细 / Invalid save detail", flush=True)
        return
    if b"READER_CLOSE " in line:
        match = CLOSE_DETAIL.search(line)
        if match:
            labels = ("保存进度", "阅读统计", "阅读日志", "释放文档", "系统字体", "等待封面")
            detail = "  ".join(f"{name} {int(value)/1000:.1f} ms" for name, value in zip(labels, match.groups()[1:]))
            print(f"#{int(match[1])} 关书明细  {detail}", flush=True)
        else:
            print("跳过损坏的关书明细 / Invalid close detail", flush=True)
        return
    if b"READER_PERF " not in line:
        return
    try:
        row, = parse_samples(line.decode("utf-8", "replace"))
    except ValueError:
        print("跳过损坏的计时记录 / Invalid timing record", flush=True)
        return
    label = OPERATIONS.get(row["op"], row["op"])
    prefix = f"#{row['id']} {label}"
    if not row["complete"]:
        print(f"{prefix} 未完成", flush=True)
        return
    print(f"{prefix} 总耗时 {row['total_us']/1000:.1f} ms  "
          f"首次推屏前 {row['software_us']/1000:.1f} ms  推屏 {row['display_us']/1000:.1f} ms  "
          f"调度至完成 {(row['input_us'] + row['total_us'])/1000:.1f} ms", flush=True)


def main():
    import serial
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--live", action="store_true", help="Print reader timings in milliseconds while saving raw bytes")
    parser.add_argument("--reconnect", action="store_true",
                        help="Opt in to reopening a disconnected port; native USB devices may reset")
    args = parser.parse_args()
    if args.seconds <= 0:
        parser.error("--seconds must be positive")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    deadline = time.monotonic() + args.seconds
    samples = 0
    result = 0
    try:
        with args.output.open("xb", buffering=0) as output:
            while time.monotonic() < deadline:
                try:
                    # 打开前禁用控制线，避免主动复位。/ Disable control lines before opening to avoid requesting reset.
                    with serial.Serial(port=None, baudrate=115200, timeout=.25, exclusive=True) as port:
                        port.dtr = False
                        port.rts = False
                        port.port = args.port
                        port.open()
                        pending = b""
                        while time.monotonic() < deadline:
                            data = port.read(8192)
                            output.write(data)
                            if args.live:
                                # 跨读保留半行，断线即丢弃；原始日志不变。/ Buffer split lines per connection without changing raw bytes.
                                *lines, pending = (pending + data).split(b"\n")
                                pending = pending[-4096:]
                                for line in lines:
                                    samples += line.count(b"READER_PERF ")
                                    show_sample(line)
                            else:
                                samples += data.count(b"READER_PERF ")
                except (serial.SerialException, OSError) as error:
                    if not args.reconnect:
                        print(f"Serial disconnected; automatic reconnect disabled: {error}", flush=True)
                        result = 1
                        break
                    print(f"Waiting for {args.port}: {error}", flush=True)
                    time.sleep(min(1, max(0, deadline - time.monotonic())))
    except KeyboardInterrupt:
        pass
    print(f"Capture closed; approximately {samples} records saved to {args.output}")
    return result


if __name__ == "__main__":
    raise SystemExit(main())
