# 产品只支持 S31；在组件依赖解析时拒绝其他目标，避免使用不匹配的板级配置。
# The product supports S31 only; reject other targets during dependency discovery before selecting incompatible board settings.
if(NOT IDF_TARGET STREQUAL "esp32s31")
    message(FATAL_ERROR "mogo E-INK4 Plus requires IDF_TARGET=esp32s31")
endif()

set(main_requires
    protocomm
    protobuf-c
    http_parser
    board_support
    frontlight
    wifi_transfer
    book_search
    mobi_codec
    espressif__qrcode
    espressif__esp_jpeg
    # 渐进式 JPEG；基线仍走 esp_jpeg。/ Progressive JPEG; baseline stays on esp_jpeg.
    jpegdec
    espressif__libpng
    webp_decoder
    espressif__zlib
    espressif__esp_tinyusb
    # BLE HID 主机（蓝牙翻页器）。本仓库开了 MINIMAL_BUILD，组件不进依赖图的话连它的
    # Kconfig 都不会加载，sdkconfig.defaults 里的 CONFIG_BT_* 会被判为未知符号而丢弃。
    # BLE HID host (Bluetooth page-turner). This tree sets MINIMAL_BUILD, so a component
    # outside the dependency graph does not even load its Kconfig and the CONFIG_BT_*
    # entries in sdkconfig.defaults are dropped as unknown symbols.
    bt
    # 蓝牙翻页器本体。/ The page-turner itself.
    ble_page_turner
    memory_peak
    e0470_epaper_waveform
    e0470_page_turn
    device_power
    fatfs
    wear_levelling
    bootloader_support
    spi_flash
    heap
    nvs_flash
    restore_nvs
    esp_hw_support
    esp_rom
    esp_driver_gpio
    esp_driver_usb_serial_jtag
    esp_driver_jpeg
    esp_app_format
    app_update
    esp_http_client
    esp-tls
    mbedtls
    espressif__cjson
    78__uart-uhci
    espressif__iot_eth
)

# One OTA image carries the modem transport on both hardware variants. The
# service performs an asynchronous AT probe and hides cellular when absent.
set(cellular_sources
    "services/cellular/cellular_service.cc"
    "services/cellular/uart_eth_modem.cc")
if(CONFIG_MOGO_READING_SYNC)
    set(read_sync_sources
        "apps/reading_sync_ui.c"
        "services/read_sync.c"
        "services/read_sync_secure.c"
        "services/read_sync_exchange.c")
endif()
if(CONFIG_MOGO_CLOUDZAO_TRANSFER)
    set(cloudzao_sources "services/cloudzao_receive.c" "services/cloudzao_wire.c" "services/cloudzao_service.c"
        "services/cloudzao_history.c" "services/cloudzao_partner.c")
endif()

# 原始位图保留在源码中，只把可复现的压缩资源嵌入 app。/ Retain source bitmaps and embed only reproducible compressed resources in the app.
idf_build_get_property(image_python PYTHON)
set(builtin_image_dir "${CMAKE_CURRENT_BINARY_DIR}/builtin_images")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/assets/lock_4bpp.bin"
    "${CMAKE_CURRENT_LIST_DIR}/assets/weather_backgrounds.bin"
    "${CMAKE_CURRENT_LIST_DIR}/../tools/compress_builtin_images.py")
execute_process(COMMAND "${image_python}" "${CMAKE_CURRENT_LIST_DIR}/../tools/compress_builtin_images.py"
    --source "${CMAKE_CURRENT_LIST_DIR}/assets" --output "${builtin_image_dir}"
    RESULT_VARIABLE builtin_image_result)
if(NOT builtin_image_result EQUAL 0)
    message(FATAL_ERROR "Built-in image compression failed")
endif()
# 保留原始授权字体；固件只嵌入可重复生成的无损轮廓包。/ Keep the original licensed face; embed only its reproducible lossless outline pack.
set(builtin_font_source "${CMAKE_CURRENT_LIST_DIR}/assets/builtin.ttf")
set(builtin_font_pack "${CMAKE_CURRENT_BINARY_DIR}/builtin_font.btf")
set(builtin_font_packer "${CMAKE_CURRENT_LIST_DIR}/../tools/pack_builtin_font.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${builtin_font_source}" "${builtin_font_packer}")
execute_process(COMMAND "${image_python}" "${builtin_font_packer}" "${builtin_font_source}" "${builtin_font_pack}"
    RESULT_VARIABLE builtin_font_result)
if(NOT builtin_font_result EQUAL 0)
    message(FATAL_ERROR "Built-in font compression failed")
endif()
file(SIZE "${CMAKE_CURRENT_LIST_DIR}/assets/weather_backgrounds.bin" weather_background_size)
if(NOT weather_background_size EQUAL 310464)
    message(FATAL_ERROR "Weather masks must be regenerated with tools/generate_weather_backgrounds.py")
endif()
idf_component_register(
    SRCS
        "app_main.c"
        ${cloudzao_sources}
        "factory/epd_test.c"
        "boot/boot_state.c"
        "apps/app_boot_recovery.c"
        "ota/ota_update.c"
        "ota/ota_online.c"
        "ota/ota_auto.c"
        "ota/ota_release.c"
        "ota/ota_signed.c"
        "ota/ota_receipt.c"
        "display/display.c"
        "display/display_orientation.c"
        "book/reader_orientation.c"
        "display/display_refresh.c"
        "display/display_refresh_policy.c"
        "display/display_refresh_context.c"
        "display/display_waveform_catalog.c"
        "diagnostics/reader_perf.c"
        "diagnostics/network_diagnostics.c"
        "diagnostics/lock_sleep_trace.c"
        "diagnostics/system_log_core.c"
        "diagnostics/system_log.c"
        "diagnostics/log_snapshot.c"
        "services/log_upload.c"
        "display/display_main_waveform.c"
        "display/display_reader_waveform.c"
        "display/display_normalize.c"
        "display/display_static_black.c"
        "power/cache_wake_restore.c"
        "power/s31_sleep_compat.c"
        "services/storage_jobs.c"
        "services/memory_manager.c"
        "services/memory_inventory.c"
        "services/network_policy.c"
        "services/network_service.c"
        "services/network_http.c"
        ${cellular_sources}
        "services/lock_style_images.c"
        "services/wallpaper_order.c"
        "lock/lock_wallpaper.c"
        "services/shutdown_wallpaper.c"
        "services/weather_model.c"
        "services/weather_service.c"
        "services/weather_bg_model.c"
        "services/weather_bg_service.c"
        "services/theme_bg_model.c"
        "services/theme_bg_release.c"
        "services/theme_bg_service.c"
        "services/reading_journal_model.c"
        "services/reading_journal.c"
        "services/home_library.c"
        "power/sleep.c"
        "time/time_service.c"
        "lock/lock_pin.c"
        "lock/lock_pin_flow.c"
        "lock/lock_screen.c"
        "lock/lock_calendar.c"
        "lock/lock_clock.c"
        "ui/ui_lock_clock.c"
        "ui/ui_lock_style.c"
        "time/calendar.c"
        "time/device_zone.c"
        "ui/ui_calendar.c"
        "settings/settings.c"
        "settings/reader_presets.c"
        "settings/home_components.c"
        "services/haptics.c"
        "app/app_loop.c"
        "app/app_lifecycle.c"
        "app/app_input.c"
        "app/app_edge_feedback.c"
        "app/app_media.c"
        "app/app_navigation.c"
        "platform/s31_input.c"
        "platform/s31_cache_safe.c"
        "app/app_quick_layer.c"
        "app/app_screenshot.c"
        "app/touch_sampler.c"
        "app/crash_note.c"
        "app/app_registry.c"
        "ui/ui_kit.c"
        "ui/ui_weather.c"
        "ui/ui_reading_journal.c"
        "ui/ui_reading_streak.c"
        "ui/ui_mini_library.c"
        "ui/ui_shelf_initials.c"
        "ui/ui_shelf_notepad.c"
        "ui/ui_reader_heading.c"
        "ui/ui_reader_settings.c"
        "ui/ui_reader_presets.c"
        "ui/ui_reader_tap_grid.c"
        "ui/ui_reader_notice.c"
        "ui/ui_builtin_image.c"
        "ui/ui_text_edit.c"
        "ui/ui_text_input.c"
        "ui/ui_ime.c"
        "ui/ui_keyboard.c"
        "ui/ui_gesture.c"
        "ui/ui_pinpad.c"
        "ui/ui_power_dialog.c"
        "ui/ui_quick_menu.c"
        "ui/ui_lock_feedback.c"
        "ui/ui_quick_menu_input.c"
        "ui/ui_click_feedback.c"
        "ui/ui_wifi_qr.c"
        "ui/datamatrix.c"
        "ui/ui_menu.c"
        "ui/ui_nav.c"
        "ui/ui_image_dither.c"
        "ui/ui_wallpaper.c"
        "ui/ui_avatar.c"
        "ui/ui_header_bg.c"
        "ui/ui_reader_background.c"
        "ui/ui_reader_bg_settings.c"
        "apps/app_book.c"
        "apps/reader_footnote_ui.c"
        "apps/reader_view.c"
        "apps/reader_selection_ui.c"
        "apps/reader_annotations.c"
        "apps/reader_controller.c"
        "apps/reader_motion.c"
        "apps/reader_controls_ui.c"
        "apps/reader_controls_settings.c"
        "apps/reader_style_settings.c"
        "apps/reader_typography_ui.c"
        "apps/reader_font_picker.c"
        "apps/reader_presets_panel.c"
        "apps/reader_preset_apply.c"
        "apps/reader_bookmarks_panel.c"

        "apps/book_toc.c"
        "apps/app_dashboard.c"
        "apps/app_components.c"
        "apps/app_setup.c"
        "ui/ui_locale.c"
        "services/font_download.c"
        "apps/app_reading_journal.c"
        "apps/app_files.c"
        "apps/file_tree.c"
        "apps/app_device_settings.c"
        "apps/settings_bluetooth.c"
        "apps/app_image.c"
        "apps/app_transfer.c"
        "services/usb_storage.c"
        "book/book_store.c"
        "book/book_shelf_model.c"
        "book/book_shelf_category_state.c"
        "book/book_collection.c"
        "book/book_shelf_cache.c"
        "book/book_shelf_scan.c"
        "book/book_mini_library.c"
        "book/book_shelf_manage.c"
        "book/reader_session.c"
        "book/reader_art.c"
        "book/reader_chapter.c"
        "book/reader_open.c"
        "book/reader_progress_queue.c"
        "book/reader_prefetch.c"
        "book/reader_present.c"
        "book/reader_turn.c"
        "book/reader_reflow.c"
        "book/reader_font_reflow.c"
        "book/reader_chrome.c"
        "book/book_progress.c"
        "book/book_progress_store.c"
        "book/book_path_state.c"
        ${read_sync_sources}
        "book/book_bookmark_store.c"
        "book/book_bookmark_compat.c"
        "book/book_highlight_store.c"
        "book/book_category_ops.c"
        "book/book_folder_plan.c"
        "apps/book_category_ui.c"
        "book/book_history_backup.c"
        "book/book_title.c"
        "book/book_ticket.c"
        "book/book_lock_cover.c"
        "book/book_excerpt.c"
        "book/book_lock_collage.c"
        "book/book_lock_bookmark.c"
        "book/book_source.c"
        "book/re_fmt_epub.c"
        "book/re_fmt_kf8.c"
        "book/re_fmt_mobi.c"
        "book/re_fmt_txt.c"
        "book/book_index_cache.c"
        "book/book_txt.c"
        "book/book_txt_codec.c"
        "book/book_epub.c"
        "book/book_mobi.c"
        "book/book_mobi_markup.c"
        "book/book_kf8.c"
        "book/book_kf8_indx.c"
        "book/book_palm_ncx.c"
        "book/book_palm_toc.c"
        "book/book_kf8_markup.c"
        "book/book_metadata.c"
        "book/book_cover.c"
        "image/image_decode.c"
        "image/image_png_encode.c"
        "image/image_webp.c"
        "image/book_jpeg_hw.c"
        "book/book_cover_jobs.c"
        "book/book_shelf_covers.c"
        "image/book_image_header.c"
        "book/book_cover_auto.c"
        "reader_engine/re_zip_archive.c"
        "reader_engine/re_arena.c"
        "reader_engine/re_doc.c"
        "reader_engine/re_chapter.c"
        "reader_engine/re_css.c"
        "reader_engine/re_css_lex.c"
        "reader_engine/re_css_match.c"
        "reader_engine/re_css_selector.c"
        "reader_engine/re_css_values.c"
        "reader_engine/re_dom.c"
        "reader_engine/re_footnote.c"
        "reader_engine/re_html.c"
        "reader_engine/re_html_entity.c"
        "reader_engine/re_legacy_text.c"
        "reader_engine/re_utf8_scalar.c"
        "reader_engine/re_img_cache.c"
        "reader_engine/re_layout_h.c"
        "reader_engine/re_line_edge.c"
        "reader_engine/re_layout_v.c"
        "reader_engine/re_xpointer.c"
        "reader_engine/re_xpointer_wire.c"
        "reader_engine/re_woff1.c"
        "reader_engine/re_zip.c"
        "reader_engine/re_nav_stack.c"
        "reader_engine/re_paint.c"
        "reader_engine/re_position_map.c"
        "reader_engine/re_toc.c"
        "reader_engine/re_font_obfuscation.c"
        "book/html_text.c"
        "book/reader_selection.c"
        "book/reader_sweep.c"
        "book/book_dictionary.c"
        "book/book_dictionary_catalog.c"
        "book/book_dictionary_stardict.c"
        "book/book_layout_profile.c"
        "book/reader_dictionary.c"
        "ui/ui_reader_dictionary.c"
        "ui/ui_reader_highlight.c"
        "book/book_layout.c"
        "book/reader_native_draw.c"
        "book/book_hyphen_en.c"
        "book/gbk.c"
        "font/builtin_font_pack.c"
        "font/ttf_font.c"
        "font/ttf_font_preview.c"
        "font/ttf_font_source.c"
        "font/ttf_font_chunks.c"
        "font/ttf_block_cache.c"
        "font/ttf_glyph_cache.c"
        "services/app_font_context.c"
        "font/ui_font.c"
        "font/ui_hanzi.c"
        "factory/pmu_selftest.c"
        "factory/vcom_setup.c"
    REQUIRES ${main_requires}
    LDFRAGMENTS "platform/s31_cache_safe.lf"
    PRIV_INCLUDE_DIRS
        "." "app" "apps" "book" "image" "font" "ui" "services" "services/cellular" "platform" "factory"
        "boot" "display" "lock" "power" "ota" "settings" "time" "diagnostics"
    EMBED_FILES
        "${builtin_image_dir}/lock_4bpp.kbz"
        "assets/avatar_4bpp.bin"
        "${builtin_font_pack}"
        "${builtin_image_dir}/weather_backgrounds.wbr"
        "assets/ui-hanzi.bin"
        "assets/display-test.png"
)

include("${CMAKE_CURRENT_LIST_DIR}/services/cloudzao_build_config.cmake")
mogo_cloudzao_integration_id(cloudzao_integration_id)
if(CONFIG_MOGO_CLOUDZAO_TRANSFER)
    target_add_binary_data(${COMPONENT_LIB} "services/cloudzao_oss_root_r3.pem" TEXT)

    # 不写入 Kconfig、CMake 缓存或编译命令；此生成目录也不在发布产物白名单内。
    # Keep the ID out of Kconfig, CMake cache and command lines; this directory is not a release artifact.
    set(cloudzao_private_dir "${CMAKE_CURRENT_BINARY_DIR}/cloudzao_private")
    file(CONFIGURE OUTPUT "${cloudzao_private_dir}/cloudzao_integration.h"
        CONTENT "#define MOGO_CLOUDZAO_BUILD_ID \"@cloudzao_integration_id@\"\n" @ONLY)
    file(CHMOD "${cloudzao_private_dir}/cloudzao_integration.h" PERMISSIONS OWNER_READ OWNER_WRITE)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${cloudzao_private_dir}")
endif()
unset(cloudzao_integration_id)

# 连接失败后 IDF 会关闭 socket；按需保留解析地址和连接阶段，正式默认关闭。
# Failed sockets are closed inside IDF; opt in to address/progress logs locally.
if(CONFIG_APP_NETWORK_CONNECT_TRACE)
    idf_component_get_property(network_tls_lib esp-tls COMPONENT_LIB)
    target_compile_definitions(${network_tls_lib} PRIVATE LOG_LOCAL_LEVEL=ESP_LOG_DEBUG)
endif()

# 包住 IDF 的 panic 处理器：崩溃现场在重启前落进 RTC，没有串口时那是唯一的现场。
# 链接选项挂在 main 上，INTERFACE 会带到最终链接；写在 project() 之后的全局属性则太晚。
# Wrap the IDF panic handler so the crash scene reaches RTC before a restart; without a console
# that is the only place it survives. The option hangs off main, whose INTERFACE carries it into
# the final link; a global property set after project() is too late for the linker to see it.
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
if(IDF_TARGET STREQUAL "esp32s31")
    target_link_options(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=esp_intr_noniram_disable"
        "-Wl,--wrap=esp_intr_noniram_enable")
endif()

# S31 浅睡时钟交接与唤醒校准。/ S31 sleep clock handoff and wake calibration.
include("${CMAKE_CURRENT_LIST_DIR}/power/s31_sleep_compat.cmake")

# 本地 A/B：强制软件封面解码，用来对比同一构建的硬件路径。
# Local A/B: force software cover decode to compare against the hardware path in the same build.
if("$ENV{KIIKO_DISABLE_HW_JPEG}" STREQUAL "1")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BOOK_JPEG_HW_FORCE_SOFTWARE=1)
endif()

# 全局使用 -Os 控制应用分区体积；核心绘制、排版、字形光栅化与图像解码保留 -O2。
# Global builds use -Os to preserve OTA headroom; keep -O2 on hot render, layout, font and decode paths.
set_source_files_properties(
    "display/display.c"
    "display/display_normalize.c"
    "display/display_static_black.c"
    "ui/ui_image_dither.c"
    "ui/ui_header_bg.c"
    "font/ttf_font.c"
    "font/ttf_font_preview.c"
    "font/ttf_glyph_cache.c"
    "font/ui_font.c"
    "book/book_layout.c"
    "image/image_decode.c"
    "image/image_png_encode.c"
    "image/image_webp.c"
    PROPERTIES COMPILE_OPTIONS "-O2"
)

# 书源冷读和进度存储共享 RISC-V 寄存器保存/恢复序言，保留固件空间；不改全局优化或绘制热路径。
# Share RISC-V register save/restore prologues in cold book adapters and checkpoint storage; leave global optimization and render hot paths unchanged.
set_source_files_properties(
    "book/book_epub.c"
    "book/book_mobi.c"
    "book/book_kf8.c"
    "book/book_progress.c"
    "book/book_progress_store.c"
    "book/reader_progress_queue.c"
    PROPERTIES COMPILE_OPTIONS "-msave-restore"
)

# 所有固件均编入夜间模式；仅宿主夹具可省略此宏来对照日间路径。
# Include Night mode in every firmware build; host fixtures may omit this define for daytime comparisons.
target_compile_definitions(${COMPONENT_LIB} PRIVATE MOGO_READER_NIGHT_27=1 MOGO_PACKED_BUILTIN_TTF=1)
