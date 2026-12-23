#!/usr/bin/env python3
"""中文：选择可运行 sanitizer 的宿主编译器并保存阅读回归基线。
English: Select a working sanitizer toolchain and save reader regression results.
"""
import argparse
import locale
import json
import os
from pathlib import Path
import platform
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
SUITES = {
    "home_reading": [sys.executable, "tools/home_reading_preview.py"],
    "calendar": [sys.executable, "tools/calendar_host_test.py"],
    "calendar_ui": [sys.executable, "tools/calendar_ui_host_test.py"],
    "calendar_settings_ui": [sys.executable, "tools/calendar_settings_ui_host_test.py"],
    "lock_cover": [sys.executable, "tools/book_lock_cover_host_test.py"],
    "lock_collage": [sys.executable, "tools/lock_collage_host_test.py"],
    "lock_style_images": [sys.executable, "tools/lock_style_images_host_test.py"],
    "wallpaper_cache": [sys.executable, "tools/wallpaper_cache_host_test.py"],
    "wallpaper_rotation": [sys.executable, "tools/wallpaper_rotation_host_test.py"],
    "power_dialog": [sys.executable, "tools/power_dialog_host_test.py"],
    "shutdown_wallpaper": [sys.executable, "tools/shutdown_wallpaper_host_test.py"],
    "lock_style_ui": [sys.executable, "tools/lock_style_ui_host_test.py"],
    "image_resample": [sys.executable, "tools/book_cover_resample_host_test.py"],
    "text_input": ["bash", "tools/run_text_input_host_tests.sh"],
    "image_stream": [sys.executable, "tools/test_image_files.py"],
    "lock_style": [sys.executable, "tools/lock_style_host_test.py"],
    "ticket_settings_ui": [sys.executable, "tools/ticket_background_ui_host_test.py"],
    "excerpt": [sys.executable, "tools/book_excerpt_host_test.py"],
    "dictionary": ["bash", "tools/run_dictionary_host_tests.sh"],
    "stardict": [sys.executable, "tools/reader_stardict_host_test.py"],
    "book_layout_profile": [sys.executable, "tools/reader_book_layout_profile_host_test.py"],
    "highlight": [sys.executable, "tools/reader_highlight_host_test.py"],
    "reader_presets": [sys.executable, "tools/reader_presets_host_test.py"],
    "flash_fast": [sys.executable, "tools/flash_fast_host_test.py"],
    "weather": [sys.executable, "tools/weather_host_test.py"],
    "theme_bg": [sys.executable, "tools/theme_bg_host_test.py"],
    "theme_release": [sys.executable, "tools/theme_release_test/run.py"],
    "usb_storage": [sys.executable, "tools/test_usb_storage.py"],
    "journal": [sys.executable, "tools/reading_journal_host_test.py"],
    "journal_reader": [sys.executable, "tools/reading_journal_reader_host_test.py"],
    "mini_library": [sys.executable, "tools/mini_library_host_test.py"],
    "home_library": [sys.executable, "tools/home_library_host_test.py"],
    "mini_library_ui": [sys.executable, "tools/mini_library_ui_host_test.py"],
    "dashboard_home": [sys.executable, "tools/dashboard_home_host_test.py"],
    "home_recent": [sys.executable, "tools/test_home_recent.py"],
    "home_cover_cache": [sys.executable, "tools/home_cover_cache_host_test.py"],
    "reading_origin": [sys.executable, "tools/reading_origin_host_test.py"],
    "journal_ui": [sys.executable, "tools/reading_journal_ui_host_test.py"],
    "architecture": [sys.executable, "tools/architecture_host_test.py"],
    "image_page": [sys.executable, "tools/image_page_host_test.py"],
    "builtin_images": [sys.executable, "tools/builtin_image_host_test.py"],
    "compact_assets": [sys.executable, "tools/compact_assets_host_test.py"],
    "icon_generator": [sys.executable, "tools/ui_icon_generator_host_test.py"],
    "search": [sys.executable, "tools/test_search.py"],
    "heading": [sys.executable, "tools/reader_title_style_host_test.py"],
    "orientation": [sys.executable, "tools/reader_orientation_host_test.py"],
    "font_policy": [sys.executable, "tools/lock_font_host_test.py"],
    "memory": [sys.executable, "tools/reader_memory_host_test.py"],
    "memory_peak": [sys.executable, "tools/memory_peak_host_test.py"],
    "memory_manager": [sys.executable, "tools/memory_manager_host_test.py"],
    "memory_inventory": [sys.executable, "tools/memory_inventory_host_test.py"],
    "memory_ui": [sys.executable, "tools/memory_ui_host_test.py"],
    "reader_engine_torture": [sys.executable, "tools/reader_engine_torture_test.py"],
    "reader_native_compat_note": [sys.executable, "tools/reader_native_gallery_host_test.py", "--compat-note"],
    "reader_admitted_replay": [sys.executable, "tools/reader_native_gallery_host_test.py", "--admitted-replay"],
    "reader_epub_identity_links": [sys.executable, "tools/reader_native_gallery_host_test.py", "--identity-links"],
    "reader_palm_identity": [sys.executable, "tools/reader_native_gallery_host_test.py", "--palm-identity"],
    "reader_epub_identity": [sys.executable, "tools/reader_native_gallery_host_test.py", "--identity"],
    "reader_native_gallery": [sys.executable, "tools/reader_native_gallery_host_test.py"],
    "reader_dense_admission": [sys.executable, "tools/reader_native_gallery_host_test.py", "--dense-admission"],
    "reader_slice_reflow": [sys.executable, "tools/reader_native_gallery_host_test.py", "--slice-reflow"],
    "reader_cold_history": [sys.executable, "tools/reader_native_gallery_host_test.py", "--cold-history"],
    "reader_fragmented_layout": [sys.executable, "tools/reader_native_gallery_host_test.py", "--fragmented-layout"],
    "reader_palmdoc_pressure": [sys.executable, "tools/reader_native_gallery_host_test.py", "--palmdoc-pressure"],
    "reader_art_pressure": [sys.executable, "tools/reader_native_gallery_host_test.py", "--art-pressure"],
    "reader_authored_art_pressure": [sys.executable, "tools/reader_native_gallery_host_test.py", "--authored-art-pressure"],
    "reader_hybrid_pressure": [sys.executable, "tools/reader_native_gallery_host_test.py", "--hybrid-pressure"],
    "source_memory": [sys.executable, "tools/reader_source_memory_host_test.py"],
    "mobi": [sys.executable, "tools/test_book_mobi.py"],
    "azw3": [sys.executable, "tools/test_book_kf8.py"],
    "perf": [sys.executable, "tools/reader_perf_host_test.py"],
    "timezone": [sys.executable, "tools/timezone_host_test.py"],
    "clock": [sys.executable, "tools/time_service_host_test.py"],
    "lock_clock": [sys.executable, "tools/lock_clock_host_test.py"],
    "lock_sleep_trace": [sys.executable, "tools/lock_sleep_trace_host_test.py"],
    "lock_clock_ui": [sys.executable, "tools/lock_clock_ui_host_test.py"],
    "time_policy": ["bash", "tools/run_time_sync_host_test.sh"],
    "ota": ["bash", "tools/run_ota_host_tests.sh"],
    "ota_cnb_probe": [sys.executable, "tools/test_ota_cnb_probe.py"],
    "ota_release_gate": [sys.executable, "tools/test_ota_release_gate.py"],
    "ota_signed": [sys.executable, "tools/ota_signed_host_test.py"],
    "ota_auto": [sys.executable, "tools/ota_auto_host_test.py"],
    "ota_auto_ui": [sys.executable, "tools/ota_auto_ui_host_test.py"],
    "storage": ["bash", "tools/run_storage_host_tests.sh"],
    "cloudzao": [sys.executable, "tools/cloudzao_host_test.py"],
    "cloudzao_build_config": [sys.executable, "tools/cloudzao_build_config_test.py"],
    "transfer_storage": ["sh", "tools/run_transfer_storage_host_test.sh"],
    "transfer_web": ["node", "tools/transfer_web_host_test.js"],
    "transfer_assets": [sys.executable, "tools/transfer_assets_host_test.py"],
    "transfer_memory": [sys.executable, "tools/transfer_memory_host_test.py"],
    "wifi_profiles": [sys.executable, "tools/wifi_profiles_host_test.py"],
    "wifi_ui": [sys.executable, "tools/wifi_ui_raster_host_test.py"],
    "capture": [sys.executable, "tools/capture_reader_perf_host_test.py"],
    "reader_body_paint": [sys.executable, "tools/reader_body_paint_host_test.py"],
    "reader_entry_clock": [sys.executable, "tools/settings_entry_clock_host_test.py"],
    "metalio_drivers": [sys.executable, "tools/metalio_drivers_host_test.py"],
    "cellular_startup": [sys.executable, "tools/cellular_startup_host_test.py"],
    "cellular_state": [sys.executable, "tools/cellular_state_host_test.py"],
    "cellular_sim": [sys.executable, "tools/cellular_sim_host_test.py"],
    "cellular_readiness": [sys.executable, "tools/cellular_readiness_host_test.py"],
    "cellular_srdy_ack": [sys.executable, "tools/cellular_srdy_ack_host_test.py"],
    "cellular_rx_queue": [sys.executable, "tools/cellular_rx_queue_host_test.py"],
    "cellular_uhci_buffers": [sys.executable, "tools/cellular_uhci_buffers_host_test.py"],
    "cellular_service": [sys.executable, "tools/cellular_service_host_test.py"],
    "network_route": [sys.executable, "tools/network_route_host_test.py"],
    "network_http": [sys.executable, "tools/network_http_host_test.py"],
    "touch_upgrade": [sys.executable, "tools/ft6336u_upgrade_host_test.py"],
    "sleep_compat": [sys.executable, "tools/s31_sleep_compat_host_test.py"],
    "sleep_power": [sys.executable, "tools/sleep_power_host_test.py"],
    "frontlight": [sys.executable, "tools/frontlight_host_test.py"],
    "board": [sys.executable, "tools/s31_board_host_test.py"],
    "hv_guard": [sys.executable, "tools/epd_power_guard_host_test.py"],
    "hv_bus": [sys.executable, "tools/board_hv_concurrency_host_test.py"],
    "power_gate": [sys.executable, "tools/e4p_vcom_gate_host_test.py"],
    "battery": [sys.executable, "tools/test_pmu_battery.py"],
    "battery_log": [sys.executable, "tools/battery_log_host_test.py"],
    "battery_log_task": [sys.executable, "tools/battery_log_task_host_test.py"],
    "system_log": [sys.executable, "tools/system_log_host_test.py"],
    "system_log_ui": [sys.executable, "tools/system_log_ui_host_test.py"],
    "log_upload": [sys.executable, "tools/log_upload_host_test.py"],
    "analyze_syslog": [sys.executable, "tools/analyze_syslog_host_test.py"],
    "battery_filter": [sys.executable, "tools/test_pmu_soc_filter.py"],
    "battery_calibration": [sys.executable, "tools/battery_calibration_host_test.py"],
    "battery_calibration_ui": [sys.executable, "tools/battery_calibration_ui_host_test.py"],
    "reader_notice": [sys.executable, "tools/reader_notice_ui_host_test.py"],
    "reader_feedback": [sys.executable, "tools/ui_refresh_feedback_host_test.py", "--reader-only"],
    "status_power": [sys.executable, "tools/ui_refresh_feedback_host_test.py", "--status-only"],
    "nav_layout": [sys.executable, "tools/ui_refresh_feedback_host_test.py", "--nav-only"],
    "quick_pixels": [sys.executable, "tools/quick_layer_raster_host_test.py"],
    "media": [sys.executable, "tools/test_sd_media_guard.py"],
    "list_cover_cache": [sys.executable, "tools/list_cover_cache_host_test.py"],
    "shelf_covers": ["bash", "tools/run_shelf_cover_host_tests.sh"],
    "shelf": [sys.executable, "tools/shelf_categories_host_test.py"],
    "shelf_cache": [sys.executable, "tools/book_shelf_cache_host_test.py"],
    "categories": ["bash", "tools/run_category_management_tests.sh"],
    "categories_ui": [sys.executable, "tools/category_ui_host_test.py"],
    "reading_sync": ["bash", "tools/run_read_sync_tests.sh"],
    "reading_sync_ui": [sys.executable, "tools/read_sync_ui_host_test.py"],
    "bookmark_storage": [sys.executable, "tools/reader_bookmark_storage_host_test.py"],
    "reading_bg_gallery": [sys.executable, "tools/reading_bg_gallery_host_test.py"],
    "management": [sys.executable, "tools/book_ui_host_test.py"],
    "files": [sys.executable, "tools/file_listing_host_test.py"],
    "files_ui": [sys.executable, "tools/file_ui_host_test.py"],
    "session": [sys.executable, "tools/reader_session_host_test.py"],
    "chapter": [sys.executable, "tools/reader_chapter_host_test.py"],
    "open": [sys.executable, "tools/reader_open_host_test.py"],
    "present": [sys.executable, "tools/reader_present_host_test.py"],
    "turn": [sys.executable, "tools/reader_turn_host_test.py"],
    "reflow": [sys.executable, "tools/reader_reflow_host_test.py"],
    "font_source": [sys.executable, "tools/ttf_font_source_host_test.py"],
    "english_layout": [sys.executable, "tools/english_layout_host_test.py"],
    "setup_raster": [sys.executable, "tools/setup_ui_raster_host_test.py"],
    "setup_ui": [sys.executable, "tools/setup_ui_host_test.py"],
    "font_download": [sys.executable, "tools/font_download_host_test.py"],
    "font_faces": [sys.executable, "tools/title_font_host_test.py"],
    "font_preview": [sys.executable, "tools/font_preview_host_test.py"],
    "font_catalog": [sys.executable, "tools/font_catalog_host_test.py"],
    "settings_font": [sys.executable, "tools/settings_layout_font_host_test.py"],
    "font_cache": [sys.executable, "tools/ttf_block_cache_host_test.py"],
    "glyph_cache": [sys.executable, "tools/ttf_glyph_cache_host_test.py"],
    "glyph_retry": [sys.executable, "tools/ui_glyph_retry_host_test.py"],
    "font_read_recovery": [sys.executable, "tools/ttf_read_recovery_host_test.py"],
    "builtin_font": [sys.executable, "tools/builtin_font_host_test.py"],
    "ui_hanzi": [sys.executable, "tools/ui_hanzi_host_test.py"],
    "images": [sys.executable, "tools/reader_images_host_test.py"],
    "packed_fill": [sys.executable, "tools/packed_fill_host_test.py"],
    "webp": [sys.executable, "tools/webp_host_test.py"],
    "settings_scroll": [sys.executable, "tools/settings_scroll_host_test.py"],
    "settings_view": ["bash", "tools/run_reader_settings_host_tests.sh"],
    "reader_chrome": [sys.executable, "tools/reader_chrome_host_test.py"],
    "reader_lines": [sys.executable, "tools/reader_toolbar_preview.py"],
    "tap_grid": [sys.executable, "tools/reader_tap_grid_host_test.py"],
    "tap_grid_ui": [sys.executable, "tools/reader_tap_grid_preview.py"],
    "settings_backup": [sys.executable, "tools/settings_backup_host_test.py"],
    "controls": ["bash", "tools/run_reader_controls_host_tests.sh"],
    "prefetch": [sys.executable, "tools/reader_idle_prefetch_host_test.py"],
    "background": [sys.executable, "tools/reader_stability_host_test.py"],
    "loop": ["bash", "tools/run_app_loop_host_tests.sh"],
    "power_key": [sys.executable, "tools/power_key_sampler_host_test.py"],
    "lifecycle": [sys.executable, "tools/app_lifecycle_host_test.py"],
    "platform_input": [sys.executable, "tools/s31_input_host_test.py"],
    "ble": [sys.executable, "tools/ble_turner_host_test.py"],
    "bluetooth_ui": [sys.executable, "tools/bluetooth_ui_host_test.py"],
    "ble_recent": [sys.executable, "tools/ble_recent_host_test.py"],
    "pinpad": [sys.executable, "tools/ui_pinpad_host_test.py"],
    "lock": [sys.executable, "tools/lock_screen_host_test.py"],
    "lock_bookmark": [sys.executable, "tools/book_lock_bookmark_host_test.py"],
    "fullscreen_settings": [sys.executable, "tools/fullscreen_settings_raster_host_test.py", "--output", "build/fullscreen-gestures/preview"],
    "edge_feedback": [sys.executable, "tools/edge_feedback_host_test.py"],
    "fullscreen_navigation": [sys.executable, "tools/fullscreen_navigation_host_test.py"],
    "input": [sys.executable, "tools/app_input_host_test.py"],
    "routing": [sys.executable, "tools/app_navigation_host_test.py"],
    "quick": [sys.executable, "tools/app_quick_layer_host_test.py"],
    "screenshot": [sys.executable, "tools/screenshot_host_test.py"],
    "haptics_shortcut": [sys.executable, "tools/haptics_shortcut_host_test.py"],
    "book": ["bash", "tools/run_book_host_tests.sh"],
    "epub": ["bash", "tools/run_epub_host_tests.sh"],
    "book_toc": [sys.executable, "tools/test_book_toc.py"],
    "toc_progress_jump": [sys.executable, "tools/toc_progress_jump_host_test.py"],
    "lcd_frame": [sys.executable, "tools/test_lcd_frame_lifecycle.py"],
    "lcd_scan": [sys.executable, "tools/lcd_scan_host_test.py"],
    "wake_resources": [sys.executable, "tools/wake_resources_host_test.py"],
    "display": ["bash", "tools/run_display_host_test.sh"],
    "refresh": [sys.executable, "tools/display_refresh_host_test.py"],
    "display_contract": [sys.executable, "tools/display_contract_host_test.py"],
    "navigation": ["bash", "tools/run_display_navigation_tests.sh"],
    "ripple": ["bash", "tools/run_water_turn_host_test.sh"],
}


def run(command, env, timeout):
    # 总时限可选；无输出达到 30 秒始终停止整组并保留已经收到的字节。
    # In addition to the wall limit, always stop the group after 30 idle seconds and retain its output.
    start = last = time.monotonic()
    chunks = []
    with subprocess.Popen(command, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, start_new_session=True) as process:
        def drain():
            nonlocal last
            while True:
                try:
                    data = os.read(process.stdout.fileno(), 65536)
                except OSError:
                    break
                if not data:
                    break
                chunks.append(data)
                last = time.monotonic()
        reader = threading.Thread(target=drain, daemon=True)
        reader.start()
        try:
            while reader.is_alive():
                remaining = min(start + timeout, last + 30) - time.monotonic()
                if remaining <= 0:
                    raise subprocess.TimeoutExpired(command, timeout)
                reader.join(timeout=min(remaining, 0.05))
            code = process.wait(timeout=max(0, min(start + timeout, last + 30) - time.monotonic()))
        except subprocess.TimeoutExpired:
            try:
                if hasattr(os, "killpg"):
                    os.killpg(process.pid, signal.SIGKILL)
                else:
                    process.kill()
            except (ProcessLookupError, OSError):
                pass
            reader.join(timeout=2)
            chunks.append(b"\nTIMEOUT\n")
            code = 124
    return {"exit_code": code, "seconds": time.monotonic() - start,
            "output": b"".join(chunks).decode(locale.getpreferredencoding(False), errors="replace")}


def toolchain(folder):
    env = os.environ.copy()
    peak_stubs = str(ROOT / "tools/memory_peak_stubs")
    env["CPATH"] = os.pathsep.join(filter(None, (peak_stubs, env.get("CPATH"))))
    compiler = shlex.split(env.get("CC", "cc"))
    if platform.system() == "Darwin" and "CC" not in env:
        developer = Path("/Library/Developer/CommandLineTools")
        candidate = developer / "usr/bin/clang"
        if candidate.exists():
            compiler = [str(candidate)]
            env["DEVELOPER_DIR"] = str(developer)
            if not env.get("SDKROOT"):
                env["SDKROOT"] = subprocess.check_output(
                    ["xcrun", "--show-sdk-path"], env=env, text=True).strip()
    if env.get("SDKROOT"):
        compiler += ["-isysroot", env["SDKROOT"]]
    compiler[0] = shutil.which(compiler[0]) or compiler[0]
    if platform.system() == "Windows":
        # llvm-mingw 的 cc/clang/gcc 是 13KB 启动包装器，经由 _execv 转发时可能不传回编译退出码；
        # 直接使用真实驱动 clang-23.exe。
        # llvm-mingw's cc/clang/gcc are thin launcher wrappers that may not propagate exit codes
        # through _execv; invoke the real clang-23.exe driver directly.
        real_driver = Path(compiler[0]).with_name("clang-23.exe")
        if real_driver.is_file():
            compiler[0] = str(real_driver)
        # ASan/UBSan 运行库 DLL 位于工具链 bin 下，宿主测试子进程需要能找到它。
        # ASan/UBSan runtime DLLs live next to the compiler; host test children must find them.
        env["PATH"] = str(Path(compiler[0]).parent) + os.pathsep + env["PATH"]
    source, binary = folder / "probe.c", folder / "probe"
    source.write_text("int main(void) { return 0; }\n")
    deadline = time.monotonic() + 10
    result = run(compiler + ["-fsanitize=address,undefined", str(source),
                            "-o", str(binary)], env, 10)
    if result["exit_code"] == 0:
        result = run([str(binary)], env, max(0, deadline - time.monotonic()))
    if result["exit_code"]:
        raise RuntimeError("Sanitizer compiler/runtime probe failed:\n" + result["output"])
    # 源码切片夹具没有翻译单元的 include；共享默认语言契约，不修改其断言。
    # Extracted C fixtures lack TU includes; share the default locale contract without changing assertions.
    fixture_flags = ["-idirafter", str(ROOT / "main/ui"), "-include", str(ROOT / "main/ui/ui_locale.h")]
    if platform.system() == "Windows":
        compat = Path("D:/toolchains/compat/host_posix_compat.h")
        if compat.is_file():
            fixture_flags += ["-include", str(compat)]
        # clang -Wall 比 CI 的 GCC 多一项静态全局已赋值未使用告警；只降级不报错，避免被后续 -Werror 覆盖。
        # Downgrade clang's unused-but-set-global warning; -Wno-error survives a later -Werror.
        fixture_flags += ["-Wno-error=unused-but-set-global", "-Wno-error=sign-compare"]
    # 旧测试直接调用 cc/gcc；仅本次子进程使用同一编译器。/ Legacy tests invoke cc/gcc directly; share one compiler only within this run.
    if platform.system() == "Windows":
        # CreateProcess 不接受无扩展名 shebang 包装器；生成原生 exe 转发器。
        # CreateProcess cannot run extensionless shebang wrappers; build a native exe forwarder.
        prefix = ", ".join(json.dumps(part) for part in compiler + fixture_flags)
        suffix = ['-Wno-error=unused-but-set-global', '-Wno-error=sign-compare']
        suffix_c = ", ".join(json.dumps(part) for part in suffix)
        source = folder / "cc_forwarder.c"
        source.write_text(
            "#include <process.h>\n#include <stdio.h>\n#include <stdlib.h>\n"
            "int main(int argc, char **argv) {\n"
            f"    const char *prefix[] = {{{prefix}}};\n"
            f"    const char *suffix[] = {{{suffix_c}}};\n"
            "    int pn = (int)(sizeof(prefix) / sizeof(prefix[0]));\n"
            "    int sn = (int)(sizeof(suffix) / sizeof(suffix[0]));\n"
            "    char **args = (char **)calloc((size_t)pn + (size_t)argc + (size_t)sn + 1, sizeof(char *));\n"
            "    if (!args) return 127;\n"
            "    for (int i = 0; i < pn; ++i) args[i] = (char *)prefix[i];\n"
            "    for (int i = 1; i < argc; ++i) args[pn + i - 1] = argv[i];\n"
            "    for (int i = 0; i < sn; ++i) args[pn + argc - 1 + i] = (char *)suffix[i];\n"
            "    args[pn + argc - 1 + sn] = NULL;\n"
            "    _execv(prefix[0], args);\n"
            "    fprintf(stderr, \"execv failed: %s\\n\", prefix[0]);\n"
            "    return 127;\n}\n", encoding="utf-8")
        probe = run(compiler + [str(source), "-o", str(folder / "cc.exe")], env, 10)
        if probe["exit_code"]:
            raise RuntimeError("Windows compiler wrapper build failed:\n" + probe["output"])
        for name in ("gcc.exe", "clang.exe"):
            shutil.copyfile(folder / "cc.exe", folder / name)
    else:
        for name in ("cc", "gcc", "clang"):
            wrapper = folder / name
            wrapper.write_text("#!" + sys.executable + "\nimport os,sys\ncommand=" +
                               repr(compiler + fixture_flags) + "\nos.execv(command[0],command+sys.argv[1:])\n"
                               if Path(compiler[0]).is_absolute() else
                               "#!/bin/sh\nexec " + shlex.join(compiler) + ' "$@"\n')
            wrapper.chmod(0o755)
    # 默认 cc 先解析为绝对路径，避免包装器再次找到自己。/ Resolve a default compiler before its wrapper can find itself.
    env["PATH"] = str(folder) + os.pathsep + env["PATH"]
    # Windows CreateProcess 按父进程 PATH 查找无扩展名命令；同步父进程 PATH 让包装器生效。
    # CreateProcess searches the parent PATH for extensionless commands; sync it so wrappers take effect.
    if platform.system() == "Windows":
        os.environ["PATH"] = env["PATH"]
    return env, compiler + fixture_flags


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("suites", nargs="*", choices=tuple(SUITES))
    parser.add_argument("--output", type=Path, default=ROOT / "build/reader-baseline")
    parser.add_argument("--timeout", type=int, default=180, help="wall time per suite, with a fixed 30-second idle limit")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="reader-cc-") as directory:
        env, compiler = toolchain(Path(directory))
        report = {"schema": 1, "compiler": compiler, "sanitizer_probe": "passed",
                  "platform": platform.platform(), "suites": {}}
        for name in args.suites or SUITES:
            result = run(SUITES[name], env, args.timeout)
            (args.output / (name + ".log")).write_text(result.pop("output"))
            report["suites"][name] = result
            print(name + ": " + ("PASS" if result["exit_code"] == 0 else "FAIL"), flush=True)
        (args.output / "results.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
    return int(any(r["exit_code"] for r in report["suites"].values()))


if __name__ == "__main__":
    raise SystemExit(main())
