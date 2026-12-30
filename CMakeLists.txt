cmake_minimum_required(VERSION 3.22)
project(noza VERSION 1.1.1 LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)
endif()
if(UNIX AND NOT APPLE)
    set(ZALOS_LINUX ON)
else()
    set(ZALOS_LINUX OFF)
endif()
option(BUILD_TESTING "Build unit tests" ON)
option(ZALOS_USE_MIMALLOC "Embed static mimalloc allocator in the app" ${ZALOS_LINUX})
option(ZALOS_WITH_CALLS "Build the call engine and Wayland screen sharing" ${ZALOS_LINUX})
set(ZALOS_SANITIZE "" CACHE STRING "Sanitizers for every target (for example address;undefined or thread)")
option(ZALOS_COVERAGE "Instrument every target for gcov coverage" OFF)
set(ZALOS_PGO_MODE "OFF" CACHE STRING "Profile-Guided Optimization mode: OFF, GENERATE, or USE")
set(ZALOS_PGO_DIR "${CMAKE_BINARY_DIR}/pgo-data" CACHE PATH "Directory for PGO profile data")
if(ZALOS_SANITIZE)
    string(REPLACE ";" "," ZALOS_SANITIZE_FLAG "${ZALOS_SANITIZE}")
    add_compile_options(-fsanitize=${ZALOS_SANITIZE_FLAG} -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=${ZALOS_SANITIZE_FLAG})
elseif(ZALOS_PGO_MODE STREQUAL "GENERATE")
    add_compile_options(-fprofile-generate=${ZALOS_PGO_DIR})
    add_link_options(-fprofile-generate=${ZALOS_PGO_DIR})
elseif(ZALOS_PGO_MODE STREQUAL "USE")
    add_compile_options(-fprofile-use=${ZALOS_PGO_DIR} -fprofile-correction)
    add_link_options(-fprofile-use=${ZALOS_PGO_DIR} -fprofile-correction)
endif()
if(ZALOS_COVERAGE)
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(APP_NAME "Noza")
set(APP_ASCII_NAME "Noza")
set(APP_SLUG "noza")
set(APP_ID "dev.trantoan.noza")
configure_file(src/core/app_identity.h.in generated/app_identity.h @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/generated)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-ffunction-sections -fdata-sections -fstack-protector-strong)
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-declone-ctor-dtor>)
    endif()
    if(CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo)$")
        add_compile_options(-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2)
    endif()
    if(NOT APPLE)
        add_link_options(-Wl,--gc-sections)
    endif()
    if(ZALOS_LINUX)
        find_program(ZALOS_MOLD_LINKER mold)
    endif()
    if(ZALOS_MOLD_LINKER)
        include(CheckLinkerFlag)
        check_linker_flag(CXX "-fuse-ld=mold" zalos_mold_ok)
        if(zalos_mold_ok)
            add_link_options(-fuse-ld=mold)
        endif()
    endif()
    if(BUILD_TESTING AND CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT APPLE)
        foreach(lang C CXX)
            set(CMAKE_${lang}_ARCHIVE_CREATE "<CMAKE_AR> qc --thin <TARGET> <LINK_FLAGS> <OBJECTS>")
            set(CMAKE_${lang}_ARCHIVE_APPEND "<CMAKE_AR> q --thin <TARGET> <LINK_FLAGS> <OBJECTS>")
        endforeach()
    endif()
endif()

if(NOT "$ENV{ZALOS_EMULATED}" STREQUAL "1"
   AND NOT WIN32
   AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$"
   AND CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo)$")
    include(CheckIPOSupported)
    check_ipo_supported(RESULT zalos_ipo_ok)
    if(zalos_ipo_ok)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
    endif()
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    QuickTemplates2
    Network
    Svg
    Multimedia
)
if(ZALOS_LINUX)
    find_package(Qt6 6.8 REQUIRED COMPONENTS DBus)
endif()
qt_standard_project_setup()

find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LZMA REQUIRED liblzma)
pkg_check_modules(ZSTD REQUIRED IMPORTED_TARGET libzstd)
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
pkg_check_modules(TURBOJPEG IMPORTED_TARGET libturbojpeg>=3.0)

include(CheckIncludeFileCXX)
check_include_file_cxx(wels/codec_api.h ZALOS_HAVE_OPENH264)
if(ZALOS_HAVE_OPENH264)
    add_compile_definitions(ZALOS_HAVE_OPENH264)
else()
    message(WARNING "OpenH264 headers (wels/codec_api.h) not found: call video will be unavailable")
endif()

include(GNUInstallDirs)

set(ZALOS_COMMON_SOURCES
    src/core/crypto/db_cross.h
    src/core/crypto/db_cross.cpp
    src/core/db/sqlite_db.h
    src/core/db/sqlite_db.cpp
    src/core/network/realtime_socket.h
    src/core/network/realtime_socket.cpp
    src/core/network/ws_frame_codec.h
    src/core/network/ws_frame_codec.cpp
    src/core/network/ws_handshake.h
    src/core/network/ws_handshake.cpp
    src/core/fs/file_utils.h
    src/core/fs/file_utils.cpp
    src/core/media/media_utils.h
    src/core/media/media_utils.cpp
    src/core/call/camera_sender.h
    src/core/call/camera_sender.cpp
    src/core/call/h264_codec.h
    src/core/call/h264_codec.cpp
    src/core/call/peer_video.h
    src/core/call/peer_video.cpp
    src/core/platform/single_instance.h
    src/core/platform/single_instance.cpp
    src/core/platform/account_profiles.h
    src/core/platform/account_profiles.cpp
    src/core/platform/account_desktop.h
    src/core/platform/account_desktop.cpp
    src/core/platform/helper_process.h
    src/core/platform/helper_process.cpp
    src/core/helper_main.h
    src/core/helper_main.cpp
    src/core/pdf/pdf_text.h
    src/core/pdf/pdf_helper.h
    src/core/pdf/pdf_helper.cpp
    src/core/ocr/ocr_page.h
    src/core/ocr/ocr_page.cpp
    src/core/ocr/ocr_postprocess.h
    src/core/ocr/ocr_postprocess.cpp
    src/core/ocr/ocr_runtime.h
    src/core/ocr/ocr_runtime.cpp
    src/core/ocr/ocr_engine.h
    src/core/ocr/ocr_engine.cpp
    src/core/ocr/ocr_helper.h
    src/core/ocr/ocr_helper.cpp
    src/core/ocr/ocr_reader.h
    src/core/ocr/ocr_reader.cpp
    src/core/ocr/table_detect.h
    src/core/ocr/table_detect.cpp
    src/core/ocr/table_export.h
    src/core/ocr/table_export.cpp
    src/core/platform/memory_tuning.h
    src/core/platform/memory_tuning.cpp
    src/core/network/message_scheduler.h
    src/core/network/message_scheduler.cpp
    src/core/network/send_delay.h
    src/core/network/send_delay.cpp
    src/core/media/voice_recorder.h
    src/core/media/voice_recorder.cpp
    src/core/media/voice_playback.h
    src/core/media/voice_playback.cpp
    src/core/platform/shortcut_map.h
    src/core/platform/shortcut_map.cpp
    src/core/platform/wheel_boost.h
    src/core/platform/wheel_boost.cpp
    src/core/platform/wheel_scroll.h
    src/core/platform/wheel_scroll.cpp
    src/core/platform/swipe_back.h
    src/core/platform/swipe_back.cpp
    src/core/platform/wheel_zoom.h
    src/core/platform/wheel_zoom.cpp
    src/core/platform/middle_autoscroll.h
    src/core/platform/middle_autoscroll.cpp
    src/core/platform/input_activity.h
    src/core/platform/input_activity.cpp
    src/core/platform/input_method_control.h
    src/core/platform/input_method_control.cpp
    src/core/platform/risk_notice.h
    src/core/platform/risk_notice.cpp
    src/core/platform/app_lock.h
    src/core/platform/app_lock.cpp
    src/core/platform/portal_request.h
    src/core/platform/background_portal.h
    src/core/platform/print_portal.h
    src/core/platform/media_controls.h
    src/core/platform/storage_manager.h
    src/core/platform/storage_manager.cpp
    src/core/platform/app_settings.h
    src/core/platform/app_settings.cpp
    src/core/platform/policy.h
    src/core/platform/policy.cpp
    src/core/platform/notification_rules.h
    src/core/platform/notification_rules.cpp
    src/core/platform/popup_notifications.h
    src/core/platform/popup_notifications.cpp
    src/core/platform/diagnostics.h
    src/core/platform/diagnostics.cpp
    src/core/platform/window_frame.h
    src/core/platform/window_frame.cpp
    src/core/network/error_catalog.h
    src/core/network/error_catalog.cpp
    src/core/network/protocol_drift.h
    src/core/network/protocol_drift.cpp
    src/core/network/endpoint_switch.h
    src/core/network/endpoint_switch.cpp
    src/core/network/url_policy.h
    src/core/network/url_policy.cpp
    src/core/network/guarded_network_access_manager.h
    src/core/network/guarded_network_access_manager.cpp
    src/core/network/safe_network_access_manager.h
    src/core/network/safe_network_access_manager.cpp
    src/core/network/curl_reply.h
    src/core/network/curl_reply.cpp
    src/core/network/curl_runtime.h
    src/core/network/curl_runtime.cpp
    src/core/network/proxy_resolver.h
    src/core/network/proxy_resolver.cpp
    src/core/network/epoch_time.h
    src/core/network/timeouts.h
    src/core/network/vietqr.h
    src/core/network/vietqr.cpp
    src/core/network/bank_catalog.h
    src/core/network/bank_catalog.cpp
    src/core/network/bank_directory.h
    src/core/network/bank_directory.cpp
    src/core/network/message_translator.h
    src/core/network/message_translator.cpp
    src/core/network/bounded_hash.h
    src/core/network/hidden_chats.h
    src/core/network/hidden_chats.cpp
    src/core/network/deep_link.h
    src/core/network/deep_link.cpp
    src/core/models/message_search_model.h
    src/core/models/message_search_model.cpp
    src/core/models/cloud_items_model.h
    src/core/models/cloud_items_model.cpp
    src/core/models/variant_row_model.h
    src/core/models/variant_row_model.cpp
    src/core/models/selection_set.h
    src/core/models/selection_set.cpp
    src/core/models/conversation_shared_model.h
    src/core/models/conversation_shared_model.cpp
    src/core/models/emoji_catalog.h
    src/core/models/emoji_catalog.cpp
    src/core/models/rich_composer.h
    src/core/models/rich_composer.cpp
    src/core/models/mention_tracker.h
    src/core/models/mention_tracker.cpp
    src/core/models/message_splitter.h
    src/core/models/message_splitter.cpp
    src/core/sync/v2/sync_v2_crypto.cpp
    src/core/sync/v2/sync_v2_frames.cpp
    src/core/network/zalo_crypto.h
    src/core/network/zalo_crypto.cpp
    src/core/network/user_agent.h
    src/core/network/user_agent.cpp
    src/core/network/qr_encoder.h
    src/core/network/qr_encoder.cpp
    src/core/backup/blob_store.h
    src/core/backup/s3_store.h
    src/core/backup/s3_store.cpp
    src/core/backup/store_http.h
    src/core/backup/store_http.cpp
    src/core/backup/folder_store.h
    src/core/backup/folder_store.cpp
    src/core/backup/oauth_loopback.h
    src/core/backup/oauth_loopback.cpp
    src/core/backup/cloud_store.h
    src/core/backup/cloud_store.cpp
    src/core/backup/drive_store.h
    src/core/backup/drive_store.cpp
    src/core/backup/onedrive_store.h
    src/core/backup/onedrive_store.cpp
    src/core/ai/ai_assistant.h
    src/core/ai/ai_assistant.cpp
    src/core/search/semantic_search.h
    src/core/search/semantic_search.cpp
    src/core/mcp/mcp_server.h
    src/core/mcp/mcp_server.cpp
    src/core/mcp/mcp_stdio_bridge.h
    src/core/mcp/mcp_stdio_bridge.cpp
    src/core/platforms/messenger_adapter.h
    src/core/platforms/messenger_adapter.cpp
    src/core/platforms/sidecar_protocol.h
    src/core/platforms/sidecar_protocol.cpp
    src/core/platforms/telegram_adapter.h
    src/core/platforms/telegram_adapter.cpp
    src/core/platforms/sidecar_adapter.h
    src/core/platforms/sidecar_adapter.cpp
    src/core/platforms/teams_adapter.h
    src/core/platforms/teams_adapter.cpp
    src/core/platforms/platform_manager.h
    src/core/platforms/platform_manager.cpp
    src/core/models/list_diff.h
    src/core/models/conversation_model.h
    src/core/models/conversation_model.cpp
    src/core/models/message_model.h
    src/core/models/message_model.cpp
    src/core/models/contact_model.h
    src/core/models/contact_model.cpp
    src/core/models/poll_view.cpp
    src/core/views/label_views.h
    src/core/views/label_views.cpp
    src/core/views/notification_center_views.h
    src/core/views/notification_center_views.cpp
    src/core/views/bank_views.h
    src/core/views/bank_views.cpp
    src/core/views/business_views.h
    src/core/views/business_views.cpp
    src/core/views/settings_views.h
    src/core/views/settings_views.cpp
    src/core/views/social_views.h
    src/core/views/social_views.cpp
    src/core/views/media_views.h
    src/core/views/media_views.cpp
    src/core/views/avatar_views.cpp
    src/core/views/message_extra_views.h
    src/core/views/map_views.h
    src/core/views/message_extra_views.cpp
    src/core/views/chat_pin_views.h
    src/core/views/chat_pin_views.cpp
    src/core/views/chat_reaction_views.h
    src/core/views/chat_reaction_views.cpp
    src/core/views/chat_suggest_views.h
    src/core/views/chat_suggest_views.cpp
    src/core/views/file_state_views.h
    src/core/views/file_state_views.cpp
    src/core/views/chat_composer_views.h
    src/core/views/chat_composer_views.cpp
    src/core/views/chat_scroll_views.h
    src/core/views/chat_scroll_views.cpp
    src/core/views/chat_controller_views.h
    src/core/views/chat_controller_views.cpp
    src/core/platform/browser_session_reader.h
    src/core/platform/system_tray.h
    src/core/platform/sound_engine.h
    src/core/platform/sound_engine.cpp
    src/core/platform/render_profile.cpp
    src/core/platform/vulkan_probe.h
    src/core/platform/multimedia_support.cpp
    src/core/platform/app_updater.cpp
    src/core/platform/desktop_entry.cpp
    src/core/platform/desktop_entry.h
    src/core/platform/avatar_image_provider.h
    src/core/platform/avatar_image_provider.cpp
    src/core/platform/notification_icon.h
    src/core/platform/notification_icon.cpp
    src/core/offline/pc_backup.h
    src/core/offline/pc_backup.cpp
    src/core/backup/seal.h
    src/core/backup/seal.cpp
    src/core/backup/backup_plan.h
    src/core/backup/backup_plan.cpp
    src/core/backup/backup_state.h
    src/core/backup/backup_state.cpp
    src/core/backup/backup_objects.h
    src/core/backup/backup_objects.cpp
)

if(ZALOS_LINUX)
    list(APPEND ZALOS_COMMON_SOURCES
        src/core/platform/portal_request.cpp
        src/core/platform/background_portal.cpp
        src/core/platform/print_portal.cpp
        src/core/platform/media_controls_dbus_p.h
        src/core/platform/media_controls.cpp
        src/core/platform/system_tray_dbus_p.h
        src/core/platform/system_tray.cpp
        src/core/platform/browser_session_reader.cpp
        src/core/platform/vulkan_probe.cpp
        src/core/network/secret_store.h
        src/core/network/secret_store.cpp
    )
    set(ZALOS_PLATFORM_APP_SOURCES
        src/core/platform/theme_system.cpp
        src/core/platform/native_webview_stub.cpp
    )
elseif(WIN32)
    list(APPEND ZALOS_COMMON_SOURCES
        src/core/platform/win/background_portal.cpp
        src/core/platform/win/print_portal.cpp
        src/core/platform/win/media_controls.cpp
        src/core/platform/system_tray.cpp
        src/core/platform/win/shell_icon.h
        src/core/platform/win/system_tray.cpp
        src/core/platform/window_geometry_manager.h
        src/core/platform/win/window_geometry_manager.cpp
        src/core/platform/win/window_frame.cpp
        src/core/platform/win/browser_session_reader.cpp
        src/core/platform/win/vulkan_probe.cpp
        src/core/network/secret_store.h
        src/core/platform/win/secret_store.cpp
        src/core/platform/win/record_media.h
        src/core/platform/win/record_media.cpp
        src/core/platform/win/record_scaler.h
        src/core/platform/win/record_scaler.cpp
        src/core/platform/win/record_trim.cpp
        src/core/platform/win/record_sound.h
        src/core/platform/win/record_sound.cpp
        src/core/platform/win/record_capture.h
        src/core/platform/win/record_capture.cpp
        src/core/platform/win/record_helper.h
        src/core/platform/win/record_helper.cpp
    )
    set(ZALOS_PLATFORM_APP_SOURCES
        src/core/platform/win/theme_system.cpp
        src/core/platform/win/file_picker.cpp
        src/core/platform/win/native_webview.cpp
        src/core/platform/win/region_selector.h
        src/core/platform/win/region_selector.cpp
        src/core/platform/win/record_desktop.h
        src/core/platform/win/record_desktop.cpp
    )
elseif(APPLE)
    list(APPEND ZALOS_COMMON_SOURCES
        src/core/platform/mac/background_portal.cpp
        src/core/platform/mac/print_portal.cpp
        src/core/platform/mac/media_controls.cpp
        src/core/platform/system_tray.cpp
        src/core/platform/mac/system_tray.mm
        src/core/platform/mac/browser_session_reader.cpp
        src/core/platform/mac/vulkan_probe.cpp
        src/core/network/secret_store.h
        src/core/platform/mac/secret_store.cpp
    )
    set(ZALOS_PLATFORM_APP_SOURCES
        src/core/platform/mac/theme_system.cpp
        src/core/platform/mac/file_picker.mm
        src/core/platform/mac/native_webview_mac.mm
    )
    set_source_files_properties(
        src/core/platform/mac/system_tray.mm
        src/core/platform/mac/file_picker.mm
        src/core/platform/mac/native_webview_mac.mm
        PROPERTIES
            COMPILE_OPTIONS "-fobjc-arc"
            SKIP_PRECOMPILE_HEADERS ON
    )
endif()
if(ZALOS_WITH_CALLS)
    list(APPEND ZALOS_COMMON_SOURCES
        src/core/call/portal_screen_cast.h
        src/core/call/portal_screen_cast.cpp
    )
endif()

option(ZALOS_SYSTEM_YYJSON "Link against the system yyjson (0.8.0 or newer) instead of the bundled 0.13.0" OFF)
if(WIN32)
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS zalos_link=2)
    set(CMAKE_JOB_POOL_LINK zalos_link)
endif()

if(ZALOS_SYSTEM_YYJSON)
    pkg_check_modules(ZALOS_YYJSON QUIET IMPORTED_TARGET yyjson>=0.8.0)
    if(ZALOS_YYJSON_FOUND)
        set(ZALOS_YYJSON_TARGET PkgConfig::ZALOS_YYJSON)
        message(STATUS "yyjson: system ${ZALOS_YYJSON_VERSION} (pkg-config)")
    else()
        find_package(yyjson CONFIG REQUIRED)
        set(ZALOS_YYJSON_TARGET yyjson::yyjson)
        message(STATUS "yyjson: system (CMake package, version not checked)")
    endif()
    add_library(zalos_core_common STATIC ${ZALOS_COMMON_SOURCES})
    set(ZALOS_YYJSON_INCLUDE_DIR)
else()
    add_library(zalos_yyjson OBJECT third_party/yyjson/yyjson.c)
    set_target_properties(zalos_yyjson PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        INTERPROCEDURAL_OPTIMIZATION OFF
    )
    target_include_directories(zalos_yyjson PRIVATE third_party/yyjson)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(zalos_yyjson PRIVATE -O2 -Wno-unused-function -Wno-unused-parameter)
    endif()
    add_library(zalos_core_common STATIC ${ZALOS_COMMON_SOURCES} $<TARGET_OBJECTS:zalos_yyjson>)
    set(ZALOS_YYJSON_TARGET)
    set(ZALOS_YYJSON_INCLUDE_DIR third_party/yyjson)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zalos_core_common PRIVATE $<$<CONFIG:Release>:-Os>)
endif()
option(ZALOS_SYSTEM_SQLITE "Link against the system SQLite (3.45.0 or newer, built with FTS5) instead of the bundled 3.55.0" OFF)
if(ZALOS_SYSTEM_SQLITE)
    pkg_check_modules(ZALOS_SQLITE3 REQUIRED IMPORTED_TARGET sqlite3>=3.45.0)
    target_link_libraries(zalos_core_common PUBLIC PkgConfig::ZALOS_SQLITE3)
    set(ZALOS_SQLITE_INCLUDE_DIR)
    message(STATUS "SQLite: system ${ZALOS_SQLITE3_VERSION} (pkg-config)")
else()
    add_library(zalos_sqlite OBJECT third_party/sqlite/sqlite3.c)
    set_target_properties(zalos_sqlite PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        INTERPROCEDURAL_OPTIMIZATION OFF
    )
    target_compile_definitions(zalos_sqlite PRIVATE
        SQLITE_THREADSAFE=2
        SQLITE_ENABLE_FTS5
        SQLITE_OMIT_LOAD_EXTENSION
        SQLITE_OMIT_SHARED_CACHE
        SQLITE_OMIT_DEPRECATED
        SQLITE_OMIT_COMPLETE
        SQLITE_DEFAULT_MEMSTATUS=0
        SQLITE_DEFAULT_WAL_SYNCHRONOUS=1
        SQLITE_DEFAULT_FOREIGN_KEYS=0
        SQLITE_LIKE_DOESNT_MATCH_BLOBS
        SQLITE_MAX_EXPR_DEPTH=0
        SQLITE_USE_URI=0)
    target_compile_options(zalos_sqlite PRIVATE -O2 -fvisibility=hidden -ffunction-sections -fdata-sections -Wno-unused-parameter)
    target_sources(zalos_core_common PRIVATE $<TARGET_OBJECTS:zalos_sqlite>)
    target_include_directories(zalos_core_common PRIVATE third_party/sqlite)
    set(ZALOS_SQLITE_INCLUDE_DIR third_party/sqlite)
    message(STATUS "SQLite: bundled 3.55.0")
endif()
target_include_directories(zalos_core_common PUBLIC
    src/core/models src/core/call src/core/offline src/core/network src/core/platform src/core/media
    src
    src/core
    ${ZALOS_YYJSON_INCLUDE_DIR}
    third_party/unordered_dense
    ${LZMA_INCLUDE_DIRS}
)
target_include_directories(zalos_core_common PRIVATE third_party/mimalloc/include third_party/onnxruntime third_party/pdfium)
if(BUILD_TESTING)
    set_source_files_properties(src/core/ocr/ocr_runtime.cpp PROPERTIES COMPILE_DEFINITIONS ZALOS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
endif()
target_compile_definitions(zalos_core_common PRIVATE ZALOS_APP_VERSION="${PROJECT_VERSION}")
target_precompile_headers(zalos_core_common PRIVATE src/core/pch.h)
qt_extract_metatypes(zalos_core_common)
target_link_libraries(zalos_core_common PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickTemplates2
    Qt6::Network
    Qt6::Svg
    Qt6::Multimedia
    OpenSSL::Crypto
    ZLIB::ZLIB
    ${LZMA_LIBRARIES}
    PkgConfig::ZSTD
    PkgConfig::SODIUM
    ${ZALOS_YYJSON_TARGET}
    ${CMAKE_DL_LIBS}
)
if(TURBOJPEG_FOUND)
    target_link_libraries(zalos_core_common PUBLIC PkgConfig::TURBOJPEG)
    set_source_files_properties(src/core/offline/media_slim.cpp PROPERTIES COMPILE_DEFINITIONS ZALOS_HAS_TURBOJPEG)
endif()
if(ZALOS_LINUX)
    target_link_libraries(zalos_core_common PUBLIC Qt6::DBus)
elseif(APPLE)
    target_link_libraries(zalos_core_common PUBLIC
        "-framework AppKit"
        "-framework CoreFoundation"
        "-framework Security"
        "-framework UniformTypeIdentifiers"
        "-framework WebKit"
    )
elseif(WIN32)
    target_compile_definitions(zalos_core_common PUBLIC WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_link_libraries(zalos_core_common PUBLIC advapi32 crypt32 user32 shell32 ole32 uuid dwmapi gdi32 comdlg32 winspool mfuuid d3d11 dxgi runtimeobject strmiids)
    target_include_directories(zalos_core_common BEFORE PRIVATE src/core/platform/win/include)
    get_filename_component(ZALOS_TOOLCHAIN_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    add_custom_command(OUTPUT libcurl-4.dll
        COMMAND ${CMAKE_COMMAND} "-DTOOLCHAIN_BIN=${ZALOS_TOOLCHAIN_BIN}" "-DTARGET_DIR=${CMAKE_CURRENT_BINARY_DIR}"
            "-DCMAKE_OBJDUMP=${CMAKE_OBJDUMP}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/win_curl.cmake"
        DEPENDS cmake/win_curl.cmake "${ZALOS_TOOLCHAIN_BIN}/libcurl-4.dll"
        VERBATIM)
    add_custom_target(zalos_curl_runtime ALL DEPENDS libcurl-4.dll)
    add_dependencies(zalos_core_common zalos_curl_runtime)
    foreach(library onnxruntime.dll pdfium.dll)
        if(EXISTS "${ZALOS_TOOLCHAIN_BIN}/${library}")
            file(COPY "${ZALOS_TOOLCHAIN_BIN}/${library}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
        endif()
    endforeach()
endif()
if(ZALOS_WITH_CALLS)
    target_compile_definitions(zalos_core_common PUBLIC ZALOS_WITH_CALLS)
endif()

set(ZALOS_APP_SOURCES
    src/core/call/call_bridge.h
    src/core/call/call_bridge.cpp
    src/core/call/call_views.h
    src/core/call/call_views.cpp
    src/core/platform/desktop_notifications.h
    src/core/platform/desktop_notifications.cpp
    src/core/media/software_video_item.h
    src/core/media/software_video_item.cpp
    src/core/network/service_hooks.h
    src/core/network/group_admin.h
    src/core/network/group_admin.cpp
    src/core/network/broadcast.h
    src/core/network/broadcast.cpp
    src/core/network/label_manager.h
    src/core/network/label_manager.cpp
    src/core/network/business_tools.h
    src/core/network/business_tools.cpp
    src/core/platform/ui_state.h
    src/core/platform/ui_state.cpp
    src/core/platform/screenshot_service.h
    src/core/platform/screenshot_service.cpp
    src/core/platform/screen_recorder.h
    src/core/platform/screen_recorder.cpp
    src/core/platform/screenshot_annotations.h
    src/core/platform/screenshot_annotations.cpp
    src/core/network/sticker_store.h
    src/core/network/sticker_store.cpp
    src/core/network/pin_board.h
    src/core/network/pin_board.cpp
    src/core/sync/mobile_history_sync.cpp
    src/core/offline/offline_store.h
    src/core/offline/offline_store.cpp
    src/core/offline/offline_backfill.h
    src/core/offline/offline_backfill.cpp
    src/core/offline/media_archive.h
    src/core/offline/media_archive.cpp
    src/core/offline/media_archive_slim.cpp
    src/core/offline/media_slim.h
    src/core/offline/media_slim.cpp
    src/core/offline/data_transfer.h
    src/core/offline/data_transfer.cpp
    src/core/offline/pc_backup_store.cpp
    src/core/backup/segment.h
    src/core/backup/segment.cpp
    src/core/backup/backup_index.h
    src/core/backup/backup_index.cpp
    src/core/backup/backup_run.h
    src/core/backup/backup_run.cpp
    src/core/backup/backup_media.h
    src/core/backup/backup_media.cpp
    src/core/backup/backup_restore.h
    src/core/backup/backup_restore.cpp
    src/core/backup/backup_engine.h
    src/core/backup/backup_engine.cpp
    src/core/network/zalo_api_client.h
    src/core/network/zalo_api_client.cpp
    src/core/network/zalo_session.h
    src/core/network/zalo_session.cpp
    src/core/network/zalo_session_api.cpp
    src/core/network/zalo_session_realtime.cpp
    src/core/network/session_vault.h
    src/core/network/session_vault.cpp
    src/core/network/protocol_health_check.h
    src/core/network/protocol_health_check.cpp
    src/core/network/zalo_client.h
    src/core/network/zalo_client.cpp
    src/core/network/zalo_client_messages.cpp
    src/core/network/message_decoder.h
    src/core/network/message_decoder.cpp
    src/core/network/zalo_client_files.cpp
    src/core/network/zalo_client_threads.cpp
    src/core/network/zalo_client_sync.cpp
    src/core/network/zalo_client_cache.cpp
    src/core/network/zalo_client_conversations.cpp
    src/core/network/zalo_client_profile.cpp
    src/core/network/zalo_client_settings.cpp
    src/core/network/update_controller.h
    src/core/network/update_controller.cpp
    src/core/network/update_manifest.h
    src/core/network/update_manifest.cpp
    src/core/network/zalo_client_social.cpp
    src/core/network/zalo_client_polls.cpp
    src/core/platform/theme_manager.h
    src/core/platform/theme_manager.cpp
    src/core/platform/theme_manager_p.h
    src/core/platform/theme_palette.cpp
    src/core/platform/theme_fonts.cpp
    src/core/platform/text_utils.cpp
    src/core/platform/popup_placement.cpp
    src/core/platform/variant_roles.cpp
    src/core/platform/icon_image_provider.h
    src/core/platform/qr_image_provider.h
    src/core/platform/qr_image_provider.cpp
    src/core/platform/icon_image_provider.cpp
    src/core/platform/dependency_report.cpp
    src/core/platform/file_picker.h
    src/core/platform/file_picker.cpp
    src/core/platform/native_webview.h
    src/core/platform/native_webview.cpp
    src/core/platform/busy_arc_item.h
    src/core/platform/busy_arc_item.cpp
    src/core/platform/annotation_canvas_item.h
    src/core/platform/annotation_canvas_item.cpp
    src/core/pdf/pdf_document.h
    src/core/pdf/pdf_document.cpp
    src/core/pdf/pdf_view.h
    src/core/pdf/pdf_view.cpp
    src/core/pdf/pdf_opener.h
    src/core/pdf/pdf_opener.cpp
    src/core/ocr/picture_text.h
    src/core/ocr/picture_text.cpp
    src/core/platform/qml_singletons.h
)

qt_add_library(zalos_app STATIC ${ZALOS_APP_SOURCES} ${ZALOS_PLATFORM_APP_SOURCES})
if(WIN32)
    include(cmake/win_webview2.cmake)
    target_include_directories(zalos_app SYSTEM PRIVATE "${CMAKE_BINARY_DIR}/webview2/build/native/include" "${CMAKE_BINARY_DIR}/webview2")
endif()
set_target_properties(zalos_app PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zalos_app PRIVATE $<$<CONFIG:Release>:-Os>)
endif()

set_source_files_properties(src/qml/common/Theme.qml src/qml/common/I18n.qml src/qml/common/ImageViewerState.qml src/qml/common/UiWindow.qml src/qml/common/MediaSource.qml src/qml/settings/SettingsCloudBackupUi.qml
    PROPERTIES
        QT_QML_SINGLETON_TYPE TRUE
)

set(ZALOS_QML_MODULE_OPTIONS)
if(NOT BUILD_TESTING AND Qt6_VERSION VERSION_GREATER_EQUAL 6.10)
    list(APPEND ZALOS_QML_MODULE_OPTIONS DISCARD_QML_CONTENTS)
endif()

file(GLOB ZALOS_BANK_LOGOS CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/assets/banks/*.png")
qt_add_qml_module(zalos_app
    URI Zalos
    VERSION 1.0
    CLASS_NAME ZalosPlugin
    DEPENDENCIES QtQuick
    ${ZALOS_QML_MODULE_OPTIONS}
    QML_FILES
        src/qml/Main.qml
        src/qml/sidebar/NavigationRail.qml
        src/qml/sidebar/AccountSwitcher.qml
        src/qml/accounts/AccountPicture.qml
        src/qml/accounts/AccountCard.qml
        src/qml/accounts/AccountPicker.qml
        src/qml/accounts/AccountManager.qml
        src/qml/sidebar/Sidebar.qml
        src/qml/sidebar/ConversationContextMenus.qml
        src/qml/sidebar/ConversationSelection.qml
        src/qml/sidebar/BackgroundTaskBanner.qml
        src/qml/sidebar/SidebarFilterMenus.qml
        src/qml/sidebar/SidebarFilterStrip.qml
        src/qml/sidebar/SidebarSearchHitDelegate.qml
        src/qml/sidebar/SidebarSearchResults.qml
        src/qml/sidebar/ConversationRow.qml
        src/qml/auth/WelcomeArea.qml
        src/qml/chat/ChatArea.qml
        src/qml/chat/ChatBackgroundLayers.qml
        src/qml/chat/ChatDropArea.qml
        src/qml/chat/ChatJumpButtons.qml
        src/qml/chat/ChatAntiPeekingBar.qml
        src/qml/chat/ChatPhoneCardSuggest.qml
        src/qml/chat/ChatComposerFooter.qml
        src/qml/chat/ChatDraftAttachments.qml
        src/qml/chat/ChatMessageSelection.qml
        src/qml/chat/ChatSuggestController.qml
        src/qml/chat/ChatSuggestPopup.qml
        src/qml/chat/ChatStickerSuggestStrip.qml
        src/qml/chat/ChatComposerToolbar.qml
        src/qml/chat/ComposerSendButtons.qml
        src/qml/chat/ChatHeaderBar.qml
        src/qml/chat/ChatPinOverlay.qml
        src/qml/chat/ChatSearchBar.qml
        src/qml/chat/ChatSenderName.qml
        src/qml/chat/ChatMessageRow.qml
        src/qml/chat/ChatQuickMessagePopup.qml
        src/qml/chat/ChatAiSuggestPopup.qml
        src/qml/chat/DrawingBackgroundPopup.qml
        src/qml/chat/ChatReminderPopup.qml
        src/qml/chat/ChatMessageMenu.qml
        src/qml/chat/ChatTranslationBlock.qml
        src/qml/chat/ChatContactCard.qml
        src/qml/chat/ChatLinkCard.qml
        src/qml/chat/ChatBankCard.qml
        src/qml/chat/ChatBlockedBanner.qml
        src/qml/chat/ChatPendingJoinBanner.qml
        src/qml/chat/ChatComposerLockBar.qml
        src/qml/chat/ChatDraftAttachmentsBar.qml
        src/qml/chat/ChatEcardCard.qml
        src/qml/chat/ChatEmptyState.qml
        src/qml/chat/ChatFileCard.qml
        src/qml/chat/ChatGifSuggestPopup.qml
        src/qml/chat/ChatHeaderMoreMenu.qml
        src/qml/chat/ChatMapPickerMenu.qml
        src/qml/chat/ChatMediaRunGrid.qml
        src/qml/chat/ChatMessageStatusRow.qml
        src/qml/chat/ChatMessageTime.qml
        src/qml/chat/ChatPhotoBubble.qml
        src/qml/chat/ChatInlineVideoPlayer.qml
        src/qml/chat/ChatPinBar.qml
        src/qml/chat/ChatQuickReactButton.qml
        src/qml/chat/ChatReactionStrip.qml
        src/qml/chat/ChatReplyBar.qml
        src/qml/chat/ChatScheduledStrip.qml
        src/qml/chat/ChatPendingSends.qml
        src/qml/chat/ChatScheduleMenu.qml
        src/qml/chat/ScheduledListDialog.qml
        src/qml/chat/ChatSelectionBar.qml
        src/qml/chat/ChatTypingPill.qml
        src/qml/chat/ComposerBankChips.qml
        src/qml/chat/ComposerFontSizePopup.qml
        src/qml/chat/ComposerFormatToolbar.qml
        src/qml/chat/ComposerRecordingBar.qml
        src/qml/chat/ComposerTextColorPopup.qml
        src/qml/chat/ComposerUrgencyChip.qml
        src/qml/chat/ConversationInfoEditDialog.qml
        src/qml/chat/InfoMembersSection.qml
        src/qml/chat/InfoSectionBand.qml
        src/qml/chat/InfoSectionHeader.qml
        src/qml/chat/InfoSharedPreviews.qml
        src/qml/chat/ReactionDetailsPopup.qml
        src/qml/chat/SeenByPopup.qml
        src/qml/chat/ChatLocationCard.qml
        src/qml/chat/ChatVoiceCard.qml
        src/qml/chat/ChatCallCard.qml
        src/qml/common/Theme.qml
        src/qml/common/UiWindow.qml
        src/qml/auth/LoginView.qml
        src/qml/auth/RiskNoticeView.qml
        src/qml/auth/RiskNoticeText.qml
        src/qml/settings/SettingsModal.qml
        src/qml/settings/SettingsDataTab.qml
        src/qml/settings/SettingsBackupDialog.qml
        src/qml/settings/SettingsPhoneSyncCard.qml
        src/qml/settings/SettingsPcBackupConsent.qml
        src/qml/settings/SettingsTransferStatus.qml
        src/qml/settings/SettingsCloudBackupUi.qml
        src/qml/settings/SettingsCloudBackupNotice.qml
        src/qml/settings/SettingsCloudBackupDialog.qml
        src/qml/settings/SettingsCloudBackupPassphraseFields.qml
        src/qml/settings/SettingsCloudBackupDeleteNote.qml
        src/qml/settings/SettingsCloudBackupCard.qml
        src/qml/settings/SettingsCloudBackupSetupDialog.qml
        src/qml/settings/SettingsCloudBackupRestoreDialog.qml
        src/qml/settings/SettingsCloudBackupPassphraseDialog.qml
        src/qml/settings/SettingsCloudBackupHost.qml
        src/qml/settings/ConversationStorageDialog.qml
        src/qml/settings/SettingsAboutTab.qml
        src/qml/settings/SettingsGeneralTab.qml
        src/qml/settings/SettingsAppearanceTab.qml
        src/qml/settings/SettingsNavigationTab.qml
        src/qml/settings/SettingsConversationTab.qml
        src/qml/settings/SettingsCacheTab.qml
        src/qml/settings/SettingsCacheUsageCard.qml
        src/qml/settings/SettingsChatTab.qml
        src/qml/settings/SettingsNotificationsTab.qml
        src/qml/settings/SettingsPrivacyTab.qml
        src/qml/settings/SettingsSecurityTab.qml
        src/qml/settings/PasscodePopup.qml
        src/qml/settings/SettingsSectionTitle.qml
        src/qml/settings/SettingsSectionHint.qml
        src/qml/settings/SettingsMediaTile.qml
        src/qml/settings/SettingsPlainRow.qml
        src/qml/settings/SettingsTileFlow.qml
        src/qml/settings/SettingsRow.qml
        src/qml/settings/SettingsToggleRow.qml
        src/qml/settings/SettingsPolicyNote.qml
        src/qml/settings/SettingsQuietSection.qml
        src/qml/settings/SettingsQuietChatsDialog.qml
        src/qml/settings/SettingsDiagnosticsDialog.qml
        src/qml/settings/SettingsCustomizeSection.qml
        src/qml/settings/SettingsGroupCard.qml
        src/qml/settings/SettingsSegmentedOption.qml
        src/qml/settings/SettingsBackgroundTile.qml
        src/qml/settings/SettingsPreviewOption.qml
        src/qml/settings/SettingsSoundPicker.qml
        src/qml/modals/UserProfileModal.qml
        src/qml/modals/UserProfileInfoRows.qml
        src/qml/modals/UserProfileAvatarHistory.qml
        src/qml/modals/UserProfileMutualGroups.qml
        src/qml/modals/UserProfileFooter.qml
        src/qml/modals/LabelMembersModal.qml
        src/qml/modals/BroadcastModal.qml
        src/qml/modals/RecipientChips.qml
        src/qml/modals/AddToGroupsPopup.qml
        src/qml/modals/MyDocsProfileModal.qml
        src/qml/common/ZConfirmDialog.qml
        src/qml/modals/AddFriendModal.qml
        src/qml/modals/CreateGroupModal.qml
        src/qml/modals/GroupCallPickerModal.qml
        src/qml/modals/ScreenshotPreviewModal.qml
        src/qml/modals/ScreenRecordChooser.qml
        src/qml/modals/ScreenRecordBar.qml
        src/qml/modals/ScreenRecordReview.qml
        src/qml/chat/ConversationInfoPanel.qml
        src/qml/chat/ConversationInfoDetailView.qml
        src/qml/chat/EmojiPickerPopup.qml
        src/qml/sidebar/ContactActionButton.qml
        src/qml/sidebar/ContactsView.qml
        src/qml/common/ZIcon.qml
        src/qml/common/BankLogo.qml
        src/qml/common/BankLogoImage.qml
        src/qml/common/ZQrCode.qml
        src/qml/common/ZAvatar.qml
        src/qml/call/CallOverlay.qml
        src/qml/call/CallControlBar.qml
        src/qml/call/CallDeviceMenu.qml
        src/qml/call/CallGroupGrid.qml
        src/qml/call/CallParticipantStrip.qml
        src/qml/call/CallScreenPicker.qml
        src/qml/chat/ChatJumpDownButton.qml
        src/qml/chat/ChatReactionJumpButton.qml
        src/qml/chat/ChatUnreadBar.qml
        src/qml/chat/ChatPollBlock.qml
        src/qml/chat/ComposerMoreMenu.qml
        src/qml/auth/LockScreen.qml
        src/qml/common/ZButton.qml
        src/qml/common/ZIconButton.qml
        src/qml/common/ZLazyTip.qml
        src/qml/sidebar/SearchHitRow.qml
        src/qml/common/ZModalScrim.qml
        src/qml/common/ZModalCard.qml
        src/qml/common/ZSearchField.qml
        src/qml/common/ZPickRow.qml
        src/qml/common/ZEmptyState.qml
        src/qml/settings/ShortcutsDialog.qml
        src/qml/common/ZTextField.qml
        src/qml/common/ZText.qml
        src/qml/common/ZEditMenu.qml
        src/qml/common/ZComboBox.qml
        src/qml/modals/SyncPromptDialog.qml
        src/qml/modals/ForwardMessageModal.qml
        src/qml/modals/CreatePollModal.qml
        src/qml/modals/PollVoteDialog.qml
        src/qml/common/ZVideoView.qml
        src/qml/modals/GroupManageModal.qml
        src/qml/modals/GroupJoinModal.qml
        src/qml/modals/LabelManageModal.qml
        src/qml/common/UpdateBanner.qml
        src/qml/common/WindowTitleBar.qml
        src/qml/common/WindowResizeFrame.qml
        src/qml/common/I18n.qml
        src/qml/common/ZMenuRow.qml
        src/qml/common/ZMenuDivider.qml
        src/qml/common/ZMenuHeader.qml
        src/qml/common/ZPopupMenu.qml
        src/qml/common/ZHoverCloseTimer.qml
        src/qml/common/ZPopup.qml
        src/qml/common/ZDialog.qml
        src/qml/common/ZScrollBar.qml
        src/qml/common/ZScrollView.qml
        src/qml/common/ZBusyIndicator.qml
        src/qml/common/ZSkeletonRows.qml
        src/qml/common/ZSlider.qml
        src/qml/common/ZSurface.qml
        src/qml/common/ZProgressBar.qml
        src/qml/common/ZTextArea.qml
        src/qml/common/ZTip.qml
        src/qml/common/ZWordmark.qml
        src/qml/common/ZKeyList.qml
        src/qml/common/ZMultiPickList.qml
        src/qml/chat/ImageViewer.qml
        src/qml/chat/PdfViewer.qml
        src/qml/chat/ImageTextLayer.qml
        src/qml/chat/ImageTableSheet.qml
        src/qml/common/ImageViewerState.qml
        src/qml/common/ZSwitch.qml
        src/qml/common/ZCheckBox.qml
        src/qml/common/ZRadio.qml
        src/qml/common/ZRoundedImage.qml
        src/qml/common/MediaSource.qml
        src/qml/common/ZSticker.qml
        src/qml/common/PopupHost.qml
        src/qml/common/NotificationPopupHost.qml
        src/qml/chat/PinDetailHost.qml
        src/qml/modals/AppLinkPopup.qml
        src/qml/chat/HiddenPinPopup.qml
        src/qml/chat/PinMenuHost.qml
        src/qml/chat/PinTopicRow.qml
        src/qml/chat/PinDetailPopup.qml
        src/qml/chat/PinMoreButton.qml
        src/qml/sidebar/CloudView.qml
        src/qml/sidebar/NotificationCenterPane.qml
        src/qml/sidebar/LayerTab.qml
        src/qml/modals/KikiView.qml
        src/qml/modals/BankAccountsModal.qml
        src/qml/modals/BusinessToolsModal.qml
        src/qml/modals/BusinessToolsProfileTab.qml
        src/qml/modals/BusinessToolsCatalogTab.qml
        src/qml/modals/BusinessToolsAutoReplyTab.qml
        src/qml/modals/BusinessToolsPackageTab.qml
        src/qml/modals/CommandPalette.qml
        src/qml/modals/McpApprovalDialog.qml
        src/qml/settings/SettingsAiMcpTab.qml
        src/qml/settings/SettingsConnectionsTab.qml
        src/qml/platforms/PlatformWorkspace.qml
        src/qml/platforms/TeamsWebWorkspace.qml
    RESOURCES
        assets/icons/noza.svg
        assets/icons/noza-symbolic.svg
        assets/brand/cat-asleep.svg
        assets/brand/cat-hello.svg
        assets/brand/wordmark-dark.svg
        assets/brand/wordmark.svg
        assets/emoticons/annoyed.svg
        assets/emoticons/bandit.svg
        assets/emoticons/bye.svg
        assets/emoticons/cat-smile.svg
        assets/emoticons/charred.svg
        assets/emoticons/clapping.svg
        assets/emoticons/cool-laugh.svg
        assets/emoticons/embarrassed.svg
        assets/emoticons/evil-grin.svg
        assets/emoticons/glare.svg
        assets/emoticons/hammered.svg
        assets/emoticons/headband.svg
        assets/emoticons/horror.svg
        assets/emoticons/nose-pick.svg
        assets/emoticons/nosebleed.svg
        assets/emoticons/pacman.svg
        assets/emoticons/panic.svg
        assets/emoticons/question.svg
        assets/emoticons/shout.svg
        assets/emoticons/shy.svg
        assets/emoticons/slapped.svg
        assets/emoticons/smoking.svg
        assets/emoticons/sulk.svg
        assets/emoticons/wipe.svg
        assets/emoticons/wobbly.svg
        assets/banks/banks.json
        ${ZALOS_BANK_LOGOS}
)

target_include_directories(zalos_app PUBLIC
    src/core/models src/core/call src/core/offline src/core/network src/core/platform src/core/media
    src
    src/core
    ${LZMA_INCLUDE_DIRS}
)
target_compile_definitions(zalos_app PUBLIC ZALOS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    ZALOS_APP_VERSION="${PROJECT_VERSION}")
set(ZALOS_UPDATE_PUBLIC_KEY "$ENV{ZALOS_UPDATE_PUBLIC_KEY}" CACHE STRING
    "Base64 Ed25519 public key that update manifests are signed with (empty: no update checks)")
set(ZALOS_UPDATE_MANIFEST_URL "$ENV{ZALOS_UPDATE_MANIFEST_URL}" CACHE STRING
    "https address of the signed update manifest (empty: no update checks)")
if(NOT "${ZALOS_UPDATE_PUBLIC_KEY}${ZALOS_UPDATE_MANIFEST_URL}" STREQUAL "")
    if("${ZALOS_UPDATE_PUBLIC_KEY}" STREQUAL "" OR "${ZALOS_UPDATE_MANIFEST_URL}" STREQUAL "")
        message(FATAL_ERROR "Set both ZALOS_UPDATE_PUBLIC_KEY and ZALOS_UPDATE_MANIFEST_URL, or neither")
    endif()
    string(LENGTH "${ZALOS_UPDATE_PUBLIC_KEY}" zalos_update_key_length)
    if(NOT zalos_update_key_length EQUAL 44 OR NOT "${ZALOS_UPDATE_PUBLIC_KEY}" MATCHES "^[A-Za-z0-9+/]+=$")
        message(FATAL_ERROR "ZALOS_UPDATE_PUBLIC_KEY must be 32 bytes in base64, as scripts/update_manifest.py prints it")
    endif()
endif()
target_compile_definitions(zalos_app PRIVATE ZALOS_UPDATE_PUBLIC_KEY="${ZALOS_UPDATE_PUBLIC_KEY}"
    ZALOS_UPDATE_MANIFEST_URL="${ZALOS_UPDATE_MANIFEST_URL}")
set(ZALOS_GOOGLE_CLIENT_ID "$ENV{ZALOS_GOOGLE_CLIENT_ID}" CACHE STRING
    "Google desktop client id for signing in to Drive backups (empty: Drive through its synced folder only)")
set(ZALOS_GOOGLE_CLIENT_SECRET "$ENV{ZALOS_GOOGLE_CLIENT_SECRET}" CACHE STRING
    "Secret of that Google desktop client, which Google does not treat as confidential")
set(ZALOS_MICROSOFT_CLIENT_ID "$ENV{ZALOS_MICROSOFT_CLIENT_ID}" CACHE STRING
    "Microsoft application id for signing in to OneDrive backups (empty: OneDrive through its synced folder only)")
target_compile_definitions(zalos_app PRIVATE ZALOS_GOOGLE_CLIENT_ID="${ZALOS_GOOGLE_CLIENT_ID}"
    ZALOS_GOOGLE_CLIENT_SECRET="${ZALOS_GOOGLE_CLIENT_SECRET}"
    ZALOS_MICROSOFT_CLIENT_ID="${ZALOS_MICROSOFT_CLIENT_ID}")
if(BUILD_TESTING AND ZALOS_WITH_CALLS)
    target_compile_definitions(zalos_app PUBLIC ZALOS_CALL_BUILD_PATH="$<TARGET_FILE:zalos-call>")
endif()
target_precompile_headers(zalos_app PRIVATE src/core/pch.h)

option(ZALOS_QML_AOT "Compile QML bindings to C++ (ties the binary to the build's Qt minor version)" ON)
if(ZALOS_QML_AOT)
    set_property(TARGET zalos_app PROPERTY QT_QMLCACHEGEN_ARGUMENTS)
else()
    set_target_properties(zalos_app PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")
endif()

target_link_libraries(zalos_app PUBLIC
    zalos_core_common
)
if(WIN32)
    target_link_libraries(zalos_core_common INTERFACE $<LINK_ONLY:zalos_app>)
endif()

qt_add_executable(zalos src/main.cpp)
set_target_properties(zalos PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF OUTPUT_NAME ${APP_SLUG} WIN32_EXECUTABLE ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zalos PRIVATE $<$<CONFIG:Release>:-Os>)
endif()
target_link_libraries(zalos PRIVATE zalos_app zalos_appplugin)

qt_add_executable(noza_shots EXCLUDE_FROM_ALL tools/capture_shots.cpp)
target_link_libraries(noza_shots PRIVATE zalos_app zalos_appplugin)
if(WIN32)
    enable_language(RC)
    configure_file(cmake/win_version.rc.in generated/win_version.rc @ONLY)
    target_sources(zalos PRIVATE cmake/win_app.rc ${CMAKE_CURRENT_BINARY_DIR}/generated/win_version.rc)
endif()
if(ZALOS_USE_MIMALLOC AND NOT ZALOS_SANITIZE)
    find_package(Threads REQUIRED)
    add_library(zalos_mimalloc OBJECT third_party/mimalloc/src/static.c)
    set_target_properties(zalos_mimalloc PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        INTERPROCEDURAL_OPTIMIZATION OFF
    )
    target_include_directories(zalos_mimalloc PRIVATE third_party/mimalloc/include)
    target_compile_definitions(zalos_mimalloc PRIVATE MI_MALLOC_OVERRIDE=1 MI_STATIC_LIB=1 MI_DEBUG=0 NDEBUG
        MI_DEFAULT_ARENA_EAGER_COMMIT=0
        MI_DEFAULT_ARENA_RESERVE=32768L
        MI_DEFAULT_PAGE_FULL_RETAIN=0
        MI_DEFAULT_ALLOW_THP=0)
    target_compile_options(zalos_mimalloc PRIVATE -O2 -fno-builtin-malloc -Wno-unused-function -Wno-unused-parameter)
    target_sources(zalos PRIVATE $<TARGET_OBJECTS:zalos_mimalloc>)
    target_compile_definitions(zalos PRIVATE ZALOS_HAS_MIMALLOC=1)
    target_link_libraries(zalos PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
    message(STATUS "Allocator: embedded mimalloc (static override)")
endif()
if(DISCARD_QML_CONTENTS IN_LIST ZALOS_QML_MODULE_OPTIONS)
    target_compile_definitions(zalos PRIVATE ZALOS_QML_SOURCES_DISCARDED)
endif()

if(UNIX AND NOT APPLE)
    target_link_options(zalos PRIVATE -Wl,--as-needed -Wl,-z,relro,-z,now)
endif()

install(TARGETS zalos
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(ZALOS_WITH_CALLS)
    set(ZCALL_BUILD_TESTS ${BUILD_TESTING} CACHE BOOL "" FORCE)
    add_subdirectory(engines/zcall-cpp)
    add_custom_target(zalos_call_audio_beside_engine ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:zalos-call-audio> $<TARGET_FILE_DIR:zalos-call>
        DEPENDS zalos-call zalos-call-audio
        VERBATIM)
endif()

install(FILES assets/${APP_SLUG}.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES assets/metainfo/${APP_ID}.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
)

install(FILES assets/icons/${APP_SLUG}.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

install(FILES assets/fonts/TwemojiMozilla.ttf assets/fonts/TwemojiMozilla-CC-BY-4.0.txt
    assets/fonts/Inter-Variable.ttf assets/fonts/Inter-OFL.txt
    assets/fonts/JetBrainsMono-Variable.ttf assets/fonts/JetBrainsMono-OFL.txt
    assets/fonts/BeVietnamPro-Regular.ttf assets/fonts/BeVietnamPro-Italic.ttf assets/fonts/BeVietnamPro-Medium.ttf
    assets/fonts/BeVietnamPro-SemiBold.ttf assets/fonts/BeVietnamPro-Bold.ttf assets/fonts/BeVietnamPro-OFL.txt
    DESTINATION ${CMAKE_INSTALL_DATADIR}/${APP_SLUG}/fonts
)

install(FILES assets/ocr/ppocrv5_det.onnx assets/ocr/ppocrv5_vi_rec.onnx assets/ocr/vi_dict.txt assets/ocr/LICENSE.txt
    DESTINATION ${CMAKE_INSTALL_DATADIR}/${APP_SLUG}/ocr
)

install(FILES LICENSE THIRD_PARTY_NOTICES.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${APP_SLUG}
)

install(DIRECTORY licenses/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/${APP_SLUG}/licenses
)

if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test QuickTest CorePrivate GuiPrivate QmlPrivate)

    add_library(zalos_test_pch OBJECT tests/test_pch.cpp)
    target_compile_definitions(zalos_test_pch PUBLIC ZALOS_BUILD_DIR="${CMAKE_CURRENT_BINARY_DIR}")
    target_include_directories(zalos_test_pch PUBLIC .)
    target_link_libraries(zalos_test_pch PUBLIC zalos_app Qt6::Test)
    target_precompile_headers(zalos_test_pch PRIVATE src/core/pch.h)

    function(zalos_add_unit_test name)
        cmake_parse_arguments(PARSE_ARGV 1 ARG "NO_PCH;APP_DEFINES" "" "INCLUDE_DIRS;LIBS")
        if(ARG_UNPARSED_ARGUMENTS)
            message(FATAL_ERROR "zalos_add_unit_test(${name}): unexpected arguments: ${ARG_UNPARSED_ARGUMENTS}")
        endif()
        add_executable(${name} tests/${name}.cpp)
        target_include_directories(${name} PRIVATE src src/core ${ARG_INCLUDE_DIRS})
        target_link_libraries(${name} PRIVATE zalos_core_common Qt6::Core Qt6::Test ${ARG_LIBS})
        if(NOT ARG_NO_PCH)
            target_precompile_headers(${name} REUSE_FROM zalos_test_pch)
        endif()
        if(ARG_APP_DEFINES)
            target_compile_definitions(${name} PRIVATE
                ZALOS_BUILD_DIR="${CMAKE_CURRENT_BINARY_DIR}"
                ZALOS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
                ZALOS_APP_VERSION="${PROJECT_VERSION}")
            if(ZALOS_WITH_CALLS)
                target_compile_definitions(${name} PRIVATE ZALOS_CALL_BUILD_PATH="$<TARGET_FILE:zalos-call>")
            endif()
        endif()
        add_test(NAME ${name} COMMAND ${name})
    endfunction()

    zalos_add_unit_test(test_pc_backup APP_DEFINES LIBS OpenSSL::Crypto)
    zalos_add_unit_test(test_crypto APP_DEFINES
        INCLUDE_DIRS ${LZMA_INCLUDE_DIRS}
        LIBS OpenSSL::Crypto ${LZMA_LIBRARIES} PkgConfig::ZSTD ${CMAKE_DL_LIBS})

    zalos_add_unit_test(test_qr_encoder APP_DEFINES)
    add_executable(test_seal tests/test_seal.cpp)
    target_include_directories(test_seal PRIVATE src)
    target_link_libraries(test_seal PRIVATE zalos_app Qt6::Test)
    if(ZALOS_LINUX)
        add_test(NAME test_seal COMMAND dbus-run-session -- $<TARGET_FILE:test_seal>)
    else()
        add_test(NAME test_seal COMMAND test_seal)
    endif()
    zalos_add_unit_test(test_models APP_DEFINES LIBS Qt6::Qml)
    zalos_add_unit_test(test_chat_scroll_policy)

    zalos_add_unit_test(test_protocol APP_DEFINES LIBS OpenSSL::Crypto ZLIB::ZLIB)
    zalos_add_unit_test(test_errors APP_DEFINES)
    zalos_add_unit_test(test_media_slim APP_DEFINES LIBS zalos_app)
    zalos_add_unit_test(test_helper_process LIBS zalos_app)
    zalos_add_unit_test(test_pdf APP_DEFINES LIBS zalos_app)
    zalos_add_unit_test(test_office APP_DEFINES LIBS zalos_app)
    zalos_add_unit_test(test_account_profiles)
    zalos_add_unit_test(test_ocr APP_DEFINES LIBS zalos_app)
    if(WIN32)
        zalos_add_unit_test(test_screen_recorder LIBS zalos_app mfplat mfreadwrite)
    endif()
    if(NOT APPLE)
        zalos_add_unit_test(test_update APP_DEFINES INCLUDE_DIRS tests LIBS zalos_app)
    endif()
    zalos_add_unit_test(test_wire APP_DEFINES INCLUDE_DIRS tests LIBS zalos_app)
    zalos_add_unit_test(test_message_translator NO_PCH INCLUDE_DIRS tests LIBS Qt6::Network Qt6::Qml)
    zalos_add_unit_test(test_sync_v2 APP_DEFINES LIBS OpenSSL::Crypto PkgConfig::ZSTD)

    set(zalos_app_tests test_pc_transfer test_e2e test_qr_login test_fuzz test_spec)
    if(ZALOS_LINUX)
        list(APPEND zalos_app_tests test_mpris_bus)
    endif()
    if(NOT APPLE)
        list(APPEND zalos_app_tests test_identity)
    endif()
    foreach(zalos_test IN LISTS zalos_app_tests)
        add_executable(${zalos_test} tests/${zalos_test}.cpp)
        target_link_libraries(${zalos_test} PRIVATE zalos_test_pch)
        target_precompile_headers(${zalos_test} REUSE_FROM zalos_test_pch)
    endforeach()
    add_executable(test_backup_segment tests/test_backup_segment.cpp)
    target_link_libraries(test_backup_segment PRIVATE zalos_test_pch)
    target_precompile_headers(test_backup_segment REUSE_FROM zalos_test_pch)
    if(ZALOS_SQLITE_INCLUDE_DIR)
        target_include_directories(test_backup_segment PRIVATE ${ZALOS_SQLITE_INCLUDE_DIR})
    endif()
    add_test(NAME test_backup_segment COMMAND test_backup_segment)
    add_executable(test_backup_run tests/test_backup_run.cpp)
    target_link_libraries(test_backup_run PRIVATE zalos_test_pch)
    target_precompile_headers(test_backup_run REUSE_FROM zalos_test_pch)
    add_test(NAME test_backup_run COMMAND test_backup_run)
    add_executable(test_backup_engine tests/test_backup_engine.cpp)
    target_link_libraries(test_backup_engine PRIVATE zalos_test_pch)
    target_precompile_headers(test_backup_engine REUSE_FROM zalos_test_pch)
    add_test(NAME test_backup_engine COMMAND test_backup_engine)
    add_executable(test_backup_media tests/test_backup_media.cpp)
    target_link_libraries(test_backup_media PRIVATE zalos_test_pch)
    target_precompile_headers(test_backup_media REUSE_FROM zalos_test_pch)
    add_test(NAME test_backup_media COMMAND test_backup_media)
    add_executable(test_backup_exchange tests/test_backup_exchange.cpp)
    target_link_libraries(test_backup_exchange PRIVATE zalos_test_pch)
    target_precompile_headers(test_backup_exchange REUSE_FROM zalos_test_pch)
    add_test(NAME test_backup_exchange COMMAND test_backup_exchange)
    add_executable(test_window_geometry tests/test_window_geometry.cpp)
    target_include_directories(test_window_geometry PRIVATE src)
    target_link_libraries(test_window_geometry PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME test_window_geometry COMMAND test_window_geometry)
    if(WIN32)
        add_executable(test_windows_paths tests/test_windows_paths.cpp)
        target_link_libraries(test_windows_paths PRIVATE zalos_test_pch)
        target_precompile_headers(test_windows_paths REUSE_FROM zalos_test_pch)
        target_sources(test_windows_paths PRIVATE cmake/win_app.rc)
        add_test(NAME test_windows_paths COMMAND test_windows_paths)
        add_executable(test_windows_desktop tests/test_windows_desktop.cpp)
        target_link_libraries(test_windows_desktop PRIVATE zalos_test_pch)
        target_precompile_headers(test_windows_desktop REUSE_FROM zalos_test_pch)
        add_test(NAME test_windows_desktop COMMAND test_windows_desktop)
        add_test(NAME test_windows_frame COMMAND test_windows_desktop -platform windows nativeFrame visibleWindowGeometry)
    endif()
    add_test(NAME test_pc_transfer COMMAND test_pc_transfer)
    add_test(NAME test_e2e COMMAND test_e2e)
    add_test(NAME test_qr_login COMMAND test_qr_login)
    if(ZALOS_LINUX)
        add_test(NAME test_mpris_bus COMMAND dbus-run-session -- $<TARGET_FILE:test_mpris_bus>)
    endif()
    if(NOT APPLE)
        add_test(NAME test_identity COMMAND test_identity)
    endif()
    add_test(NAME test_fuzz COMMAND test_fuzz)
    add_test(NAME test_spec COMMAND test_spec)
    zalos_add_unit_test(test_ws_codec NO_PCH INCLUDE_DIRS tests LIBS Qt6::Network OpenSSL::Crypto)
    zalos_add_unit_test(test_realtime_socket NO_PCH INCLUDE_DIRS tests LIBS Qt6::Network OpenSSL::Crypto)
    zalos_add_unit_test(test_s3_store NO_PCH INCLUDE_DIRS tests LIBS Qt6::Network)
    zalos_add_unit_test(test_cloud_store NO_PCH INCLUDE_DIRS tests LIBS Qt6::Network)
    zalos_add_unit_test(test_s3_minio NO_PCH INCLUDE_DIRS tests LIBS Qt6::Network)
    add_executable(test_sqlite_db tests/test_sqlite_db.cpp)
    target_link_libraries(test_sqlite_db PRIVATE zalos_core_common Qt6::Core Qt6::Test)
    if(ZALOS_SQLITE_INCLUDE_DIR)
        target_include_directories(test_sqlite_db PRIVATE ${ZALOS_SQLITE_INCLUDE_DIR})
    else()
        target_compile_definitions(test_sqlite_db PRIVATE ZALOS_SYSTEM_SQLITE=1)
    endif()
    target_compile_definitions(test_sqlite_db PRIVATE ZALOS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME test_sqlite_db COMMAND test_sqlite_db)
    if(TARGET zalos_mimalloc)
        add_executable(test_allocator tests/test_allocator.cpp $<TARGET_OBJECTS:zalos_mimalloc>)
        target_link_libraries(test_allocator PRIVATE zalos_core_common Qt6::Core Qt6::Test Threads::Threads ${CMAKE_DL_LIBS})
        add_test(NAME test_allocator COMMAND test_allocator)
    endif()

    add_executable(test_system
        tests/test_system.cpp
        tests/test_system_ui.cpp
        tests/test_system_chat.cpp
        tests/test_system_chat_store.cpp
        tests/test_system_chat_search.cpp
        tests/test_system_chat_shell.cpp
        tests/test_system_chat_render.cpp
        tests/test_system_chat_sidebar.cpp
        tests/test_system_chat_unread.cpp
        tests/test_system_chat_messages.cpp
        tests/test_system_chat_network.cpp
        tests/test_system_chat_composer.cpp
        tests/test_system_chat_controller.cpp
        tests/test_system_chat_reactions.cpp
        tests/test_system_social.cpp
        tests/test_system_data.cpp
        tests/test_system_call.cpp
        tests/test_system_platform.cpp
        tests/test_system_cloud_backup.cpp
    )
    if(NOT DEFINED ZALOS_HEAVY_TEST_JOBS)
        cmake_host_system_information(RESULT zalos_host_mem_mib QUERY TOTAL_PHYSICAL_MEMORY)
        math(EXPR ZALOS_HEAVY_TEST_JOBS "${zalos_host_mem_mib} / 2048")
        if(ZALOS_HEAVY_TEST_JOBS LESS 1)
            set(ZALOS_HEAVY_TEST_JOBS 1)
        endif()
    endif()
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS zalos_heavy_tests=${ZALOS_HEAVY_TEST_JOBS})
    set_target_properties(test_system PROPERTIES JOB_POOL_COMPILE zalos_heavy_tests)
    add_dependencies(test_system zalos)
    target_precompile_headers(test_system REUSE_FROM zalos_test_pch)
    target_link_libraries(test_system PRIVATE zalos_test_pch zalos_appplugin Qt6::QuickTest Qt6::CorePrivate Qt6::QmlPrivate)
    add_test(NAME test_system_ui_0 COMMAND test_system --suite=ui --shard=0/4)
    add_test(NAME test_system_ui_1 COMMAND test_system --suite=ui --shard=1/4)
    add_test(NAME test_system_ui_2 COMMAND test_system --suite=ui --shard=2/4)
    add_test(NAME test_system_ui_3 COMMAND test_system --suite=ui --shard=3/4)
    add_test(NAME test_system_chat COMMAND test_system --suite=chat)
    add_test(NAME test_system_social COMMAND test_system --suite=social)
    add_test(NAME test_system_data_0 COMMAND test_system --suite=data --shard=0/2)
    add_test(NAME test_system_data_1 COMMAND test_system --suite=data --shard=1/2)
    add_test(NAME test_system_call COMMAND test_system --suite=call)
    add_test(NAME test_system_platform COMMAND test_system --suite=platform)
    add_test(NAME test_system_cloud_backup COMMAND test_system --suite=cloud)
    add_executable(test_ime tests/test_ime.cpp)
    set_target_properties(test_ime PROPERTIES JOB_POOL_COMPILE zalos_heavy_tests)
    add_dependencies(test_ime zalos)
    target_precompile_headers(test_ime REUSE_FROM zalos_test_pch)
    target_link_libraries(test_ime PRIVATE zalos_test_pch zalos_appplugin Qt6::QuickTest Qt6::CorePrivate Qt6::GuiPrivate Qt6::QmlPrivate)
    add_test(NAME test_ime COMMAND test_ime)
    add_executable(ram_probe EXCLUDE_FROM_ALL tests/ram_probe.cpp)
    target_precompile_headers(ram_probe REUSE_FROM zalos_test_pch)
    target_link_libraries(ram_probe PRIVATE zalos_test_pch zalos_appplugin Qt6::QuickTest Qt6::CorePrivate Qt6::QmlPrivate)
    add_executable(test_qml_gates "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qml_gates.cpp")
    set_target_properties(test_qml_gates PROPERTIES AUTOMOC ON)
    target_link_libraries(test_qml_gates PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
    target_compile_definitions(test_qml_gates PRIVATE
        ZALOS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        ZALOS_BUILD_DIR="${CMAKE_CURRENT_BINARY_DIR}"
        ZALOS_AOT_MIN=100.0)
    add_dependencies(test_qml_gates zalos)
    add_test(NAME qml_style_lint COMMAND test_qml_gates qmlStyle)
    add_test(NAME qml_aot_coverage COMMAND test_qml_gates qmlAotCoverage)
    add_test(NAME cpp_invariants COMMAND test_qml_gates cppInvariants)
    add_test(NAME text_invariants COMMAND test_qml_gates textInvariants)
    find_program(ZALOS_CPPCHECK cppcheck)
    if(ZALOS_CPPCHECK AND NOT WIN32)
        set(ZALOS_CPPCHECK_CACHE "${CMAKE_CURRENT_BINARY_DIR}/cppcheck-cache")
        file(MAKE_DIRECTORY "${ZALOS_CPPCHECK_CACHE}")
        add_test(NAME cppcheck_core COMMAND ${ZALOS_CPPCHECK} -j4 --cppcheck-build-dir=${ZALOS_CPPCHECK_CACHE}
            --std=c++20 --library=qt --library=posix
            --enable=warning,portability --inline-suppr --suppress=missingIncludeSystem --suppress=unmatchedSuppression
            --suppressions-list=${CMAKE_CURRENT_SOURCE_DIR}/tests/cppcheck.suppressions
            --error-exitcode=1 --max-configs=1 -I ${CMAKE_CURRENT_SOURCE_DIR}/src -I ${CMAKE_CURRENT_SOURCE_DIR}/src/core -I ${CMAKE_CURRENT_BINARY_DIR}/generated
            "-DZALOS_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"" "-DZALOS_APP_VERSION=\"${PROJECT_VERSION}\"" "-DZALOS_CALL_BUILD_PATH=\"zalos-call\""
            ${CMAKE_CURRENT_SOURCE_DIR}/src/core)
        set_tests_properties(cppcheck_core PROPERTIES PROCESSORS 4)
    endif()
    add_test(NAME ui_visual_diff COMMAND test_qml_gates uiVisualDiff)

    add_test(NAME cli_accepts_force_sync_v2 COMMAND zalos --force-sync-v2 --version)
    set_tests_properties(cli_accepts_force_sync_v2 PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(WIN32)
        set_property(TEST cli_accepts_force_sync_v2 APPEND PROPERTY ENVIRONMENT
            QT_COMMAND_LINE_PARSER_NO_GUI_MESSAGE_BOXES=1 "USERPROFILE=${CMAKE_CURRENT_BINARY_DIR}/testhome")
        add_library(zalos_test_isolation OBJECT tests/test_isolation_win.cpp)
        target_link_libraries(zalos_test_isolation PUBLIC Qt6::Core)
        get_property(zalos_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
        foreach(zalos_target IN LISTS zalos_all_targets)
            get_target_property(zalos_target_type ${zalos_target} TYPE)
            if(zalos_target MATCHES "^test_" AND zalos_target_type STREQUAL "EXECUTABLE")
                target_link_libraries(${zalos_target} PRIVATE zalos_test_isolation)
            endif()
        endforeach()
        target_link_libraries(ram_probe PRIVATE zalos_test_isolation)
    endif()
endif()

