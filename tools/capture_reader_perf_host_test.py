#!/usr/bin/env python3
"""中文：用串口替身验证采集器断线停止及显式重连，不访问设备。
English: Verify stop-on-disconnect and explicit reconnection using a serial double, without device access.
"""
import contextlib
import io
from pathlib import Path
import tempfile
import types
import unittest
from unittest.mock import patch

import capture_reader_perf
from summarize_reader_perf import TIMES, MEMORY, COUNTS


class SerialError(Exception):
    pass


class Clock:
    def __init__(self):
        self.now = 0

    def monotonic(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds


class Port:
    def __init__(self, clock, outcomes):
        self.clock, self.outcomes = clock, iter(outcomes)
        self.dtr = self.rts = None
        self.port = None
        self.closed = False

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.closed = True

    def open(self):
        assert self.port == "test-console"
        assert self.dtr is False and self.rts is False

    def read(self, size):
        assert size == 8192
        self.clock.now += .25
        value = next(self.outcomes, b"")
        if isinstance(value, BaseException):
            raise value
        return value


class CaptureTest(unittest.TestCase):
    def run_capture(self, batches, *, reconnect=False, live=False):
        clock = Clock()
        ports = []

        def factory(**kwargs):
            self.assertEqual(kwargs, dict(port=None, baudrate=115200, timeout=.25, exclusive=True))
            port = Port(clock, batches[min(len(ports), len(batches) - 1)])
            ports.append(port)
            return port

        serial = types.SimpleNamespace(Serial=factory, SerialException=SerialError)
        with tempfile.TemporaryDirectory(prefix="capture-test-") as directory:
            output = Path(directory) / "raw.log"
            args = ["capture_reader_perf.py", "--port", "test-console", "--seconds", "2", "--output", str(output)]
            if live:
                args.append("--live")
            if reconnect:
                args.append("--reconnect")
            with patch.dict("sys.modules", {"serial": serial}), patch("sys.argv", args), \
                    patch.object(capture_reader_perf.time, "monotonic", clock.monotonic), \
                    patch.object(capture_reader_perf.time, "sleep", clock.sleep), \
                    contextlib.redirect_stdout(io.StringIO()) as log:
                result = capture_reader_perf.main()
            self.assertTrue(all(port.closed for port in ports))
            return result, ports, output.read_bytes(), log.getvalue()

    def test_live_split_lines_and_incomplete_samples(self):
        fields = dict.fromkeys((*TIMES, *MEMORY, *COUNTS), 0)
        fields.update(total_us=125000, input_us=2500, software_us=35000, display_us=90000)
        row = ("READER_PERF v=1 id=9 op=chapter_turn complete=1 heap_local=0 " +
               " ".join(f"{k}={v}" for k, v in fields.items()) + "\r\n").encode()
        chunks = [b"boot\xff\nI (33) readerperf: " + row[:4], row[4:100], row[100:] +
                  row.replace(b"complete=1", b"complete=0") + b"READER_PERF truncated\n"]
        result, _, data, log = self.run_capture([chunks], live=True)
        self.assertEqual((result, data), (0, b"".join(chunks)))
        self.assertIn("#9 翻页跨章 总耗时 125.0 ms", log)
        self.assertIn("首次推屏前 35.0 ms  推屏 90.0 ms  调度至完成 127.5 ms", log)
        self.assertIn("#9 翻页跨章 未完成", log)
        self.assertIn("Invalid timing record", log)
        self.assertEqual(log.count("总耗时"), 1)

    def test_save_detail_is_nested_and_does_not_count_as_an_operation(self):
        chunks = [b"READER_SAVE v=1 id=12 calls=2 writes=1 reuse=1 save_us=330000 first_us=500 ",
                  b"excerpt_us=1100 record_us=320000 bucket_us=310000 last_us=500\r\nREADER_SAVE partial\n"]
        result, _, data, log = self.run_capture([chunks], live=True)
        self.assertEqual((result, data), (0, b"".join(chunks)))
        self.assertIn("#12 保存 2 次，尝试写入 1 次，复用 1 次", log)
        self.assertIn("进度记录 320.0 ms  其中桶写入 310.0 ms", log)
        extended = [b"".join(chunks).split(b"\r")[0] + b" publish_us=150600\r\n"]
        self.assertIn("桶内发布 150.6 ms", self.run_capture([extended], live=True)[3])
        self.assertIn("Invalid save detail", log)
        self.assertIn("0 records", log)

    def test_close_detail_does_not_increment_operation_count(self):
        chunks = [b"I (33) readerperf: READER_CLO", b"SE v=1 id=12 save_us=8500 ticket_us=10 journal_us=900000 ",
                  b"release_us=5 font_us=30100 covers_us=42\r\nREADER_CLOSE truncated\n"]
        result, _, data, log = self.run_capture([chunks], live=True)
        self.assertEqual((result, data), (0, b"".join(chunks)))
        self.assertIn("#12 关书明细  保存进度 8.5 ms", log)
        self.assertIn("阅读日志 900.0 ms", log)
        self.assertIn("Invalid close detail", log)
        self.assertIn("0 records", log)

    def test_disconnect_stops_without_reopening(self):
        for error in (SerialError("device removed"), OSError("device unavailable")):
            with self.subTest(error=type(error).__name__):
                result, ports, data, log = self.run_capture([[b"READER_PERF first\n", error], [b"unexpected reopen\n"]])
                self.assertEqual(len(ports), 1)
                self.assertEqual(result, 1)
                self.assertEqual(data, b"READER_PERF first\n")
                self.assertIn("automatic reconnect disabled", log)

    def test_reconnect_requires_explicit_flag(self):
        result, ports, data, log = self.run_capture([[b"before\n", SerialError("device removed")], [b"after\n"]], reconnect=True)
        self.assertEqual(result, 0)
        self.assertEqual(len(ports), 2)
        self.assertEqual(data, b"before\nafter\n")
        self.assertIn("Waiting for", log)

    def test_timeout_closes_and_preserves_raw_bytes(self):
        result, ports, data, log = self.run_capture([[b"READER_PERF one\n\x00\xff"]])
        self.assertEqual(result, 0)
        self.assertEqual(len(ports), 1)
        self.assertEqual(data, b"READER_PERF one\n\x00\xff")
        self.assertIn("1 records", log)

    def test_interrupt_closes_without_reopening(self):
        result, ports, data, _ = self.run_capture([[b"saved\n", KeyboardInterrupt()]])
        self.assertEqual(result, 0)
        self.assertEqual(len(ports), 1)
        self.assertEqual(data, b"saved\n")


if __name__ == "__main__":
    unittest.main()
