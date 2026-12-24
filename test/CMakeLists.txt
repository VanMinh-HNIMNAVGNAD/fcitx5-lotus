# Wraps the core objects compiled once in src/lotus_core_objects for the headless tests.
add_library(lotus_test_core SHARED
    $<TARGET_OBJECTS:lotus_core_objects>
)
target_include_directories(lotus_test_core PUBLIC
    ${PROJECT_BINARY_DIR}
    ${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(lotus_test_core PUBLIC
    lotus_common_executable_path
    Fcitx5::Core
    Fcitx5::Config
    Fcitx5::Module::Emoji
    Lotus::Engine
    PkgConfig::LIBNOTIFY
    PkgConfig::DBUS
    PkgConfig::XCB
    PkgConfig::XCB_XINPUT
    PkgConfig::XCB_XTEST
    PkgConfig::WAYLAND_CLIENT
    Threads::Threads
    lotus_i18n
)

# The headless tests compile without PIC while lotus_core_objects builds with
# -fPIC for the module, and clang rejects a reused PCH whose PIC setting
# differs from the current file. Host the tests' PCH in an object library
# whose flags match plain executables instead.
add_library(lotus_test_pch OBJECT EXCLUDE_FROM_ALL lotus-test-pch.cpp)
target_include_directories(lotus_test_pch PRIVATE
    ${PROJECT_BINARY_DIR}
    ${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(lotus_test_pch PRIVATE
    lotus_test_core
    Fcitx5::Core
    Fcitx5::Config
    Fcitx5::Module::Emoji
    Threads::Threads
)
target_compile_definitions(lotus_test_pch PRIVATE
    FCITX5_LOTUS_SETTINGS_PATH="${CMAKE_INSTALL_FULL_BINDIR}/fcitx5-lotus-settings"
    LOTUS_SERVER_EXECUTABLE="${LOTUS_SERVER_EXECUTABLE}"
    LOTUS_ALT_EXECUTABLE_PREFIX="${LOTUS_ALT_EXECUTABLE_PREFIX}"
)
target_precompile_headers(lotus_test_pch PRIVATE ${LOTUS_PCH_HEADERS})

string(MD5 LOTUS_CTEST_SOCKET_NAMESPACE "${PROJECT_BINARY_DIR}")

# Helper to compile a standalone headless integration test linked with the
# Lotus engine core.
#
# Usage:
#   add_lotus_headless_test(TARGET <target_name> SOURCES <source_files...> LABELS "<labels>" [INCLUDE_DIRECTORIES <dirs...>] [LINK_LIBRARIES <libs...>] [USES_KB_SOCKET])
# Example:
#   add_lotus_headless_test(TARGET my_test SOURCES my-test.cpp LABELS "integration;myfeature")
function(add_lotus_headless_test)
    set(options USES_KB_SOCKET)
    set(oneValueArgs TARGET)
    set(multiValueArgs SOURCES INCLUDE_DIRECTORIES LINK_LIBRARIES LABELS)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "add_lotus_headless_test: Unrecognized arguments: '${ARG_UNPARSED_ARGUMENTS}'")
    endif()

    if(NOT ARG_TARGET)
        message(FATAL_ERROR "add_lotus_headless_test: Missing TARGET!")
    endif()
    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "add_lotus_headless_test: Target '${ARG_TARGET}' is missing SOURCES!")
    endif()

    add_executable(${ARG_TARGET} ${ARG_SOURCES})
    # lotus_test_pch mirrors the executables' flags, so its prebuilt PCH is
    # reused, not rejected.
    target_compile_definitions(${ARG_TARGET} PRIVATE
        FCITX5_LOTUS_SETTINGS_PATH="${CMAKE_INSTALL_FULL_BINDIR}/fcitx5-lotus-settings"
        LOTUS_SERVER_EXECUTABLE="${LOTUS_SERVER_EXECUTABLE}"
        LOTUS_ALT_EXECUTABLE_PREFIX="${LOTUS_ALT_EXECUTABLE_PREFIX}"
    )
    target_precompile_headers(${ARG_TARGET} REUSE_FROM lotus_test_pch)
    target_link_libraries(${ARG_TARGET} PRIVATE
        lotus_test_core
        Fcitx5::Core
        Fcitx5::Config
        Fcitx5::Module::Emoji
        Threads::Threads
        ${ARG_LINK_LIBRARIES}
    )
    if(ARG_INCLUDE_DIRECTORIES)
        target_include_directories(${ARG_TARGET} PRIVATE
            ${ARG_INCLUDE_DIRECTORIES}
        )
    endif()
    add_test(NAME ${ARG_TARGET} COMMAND ${ARG_TARGET})
    set_tests_properties(${ARG_TARGET} PROPERTIES LABELS "${ARG_LABELS}" TIMEOUT 20)
    if(ARG_USES_KB_SOCKET)
        set_tests_properties(${ARG_TARGET} PROPERTIES
            RESOURCE_LOCK lotus_kb_socket
            ENVIRONMENT "LOTUS_SOCKET_NAMESPACE=ctest-${LOTUS_CTEST_SOCKET_NAMESPACE}")
    endif()
endfunction()

# One binary runs every engine unit test group via "--run <fn>"; ctest keeps
# one entry per group (own process), so labels, timeouts and isolation hold.
#
# Usage:
#   add_lotus_unit_test(<ctest_name> <run_function> <source_file> "<labels>")
function(add_lotus_unit_test name fn source labels)
    target_sources(lotus_unit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/${source})
    add_test(NAME ${name} COMMAND lotus_unit_tests --run ${fn})
    set_tests_properties(${name} PROPERTIES LABELS "${labels}" TIMEOUT 60)
endfunction()

add_executable(lotus_unit_tests lotus-unit-test-main.cpp)
target_link_libraries(lotus_unit_tests PRIVATE Lotus::Engine lotus_i18n)
target_compile_definitions(lotus_unit_tests PRIVATE LOTUS_TEST_GOLDEN_DIR="${PROJECT_SOURCE_DIR}/test/golden")

set_target_properties(lotus_unit_tests PROPERTIES UNITY_BUILD OFF)

add_lotus_unit_test(lotus_utf8 utf8 lotus-utf8-test.cpp "unit;lotus")
add_lotus_unit_test(lotus_data data lotus-data-test.cpp "unit;lotus")
add_lotus_unit_test(lotus_utils utils lotus-utils-test.cpp "unit;lotus")
add_lotus_unit_test(lotus_encoder encoder lotus-encoder-test.cpp "unit;lotus;charset")
add_lotus_unit_test(lotus_rules_parser rules_parser lotus-rules-parser-test.cpp "unit;lotus;rules")
add_lotus_unit_test(lotus_flattener flattener lotus-flattener-test.cpp "unit;lotus;flattener")
add_lotus_unit_test(lotus_spelling spelling lotus-spelling-test.cpp "unit;lotus;spelling")
add_lotus_unit_test(lotus_engine_utils engine_utils lotus-engine-utils-test.cpp "unit;lotus;engine-utils")
add_lotus_unit_test(lotus_engine_smoke engine_smoke lotus-engine-smoke.cpp "unit;lotus;engine")
add_lotus_unit_test(lotus_engine_test engine lotus-engine-test.cpp "unit;lotus;engine")
add_lotus_unit_test(lotus_rebuild rebuild lotus-rebuild-test.cpp "unit;lotus;rebuild")
add_lotus_unit_test(lotus_macro_dictionary macro_dictionary lotus-macro-dictionary-test.cpp "unit;lotus;macro")
add_lotus_unit_test(lotus_key_processor key_processor lotus-key-processor-test.cpp "unit;lotus;key-processor")
add_lotus_unit_test(lotus_golden_smoke golden_smoke lotus-golden-smoke.cpp "unit;lotus;golden")
add_lotus_unit_test(numeric_macro_case_preservation numeric_macro_case numeric-macro-case-preservation.cpp "unit;macro")

target_sources(lotus_unit_tests PRIVATE ${PROJECT_SOURCE_DIR}/settings-gui/cpp/macro-file.cpp)
add_lotus_unit_test(developer_mode developer_mode developer-mode.cpp "unit;lotus;bilingual")
add_lotus_unit_test(restore_word restore_word restore-word.cpp "unit;lotus;bilingual")
add_lotus_unit_test(macro_file macro_file macro-file.cpp "unit;lotus;macro")
add_lotus_unit_test(prefix_macros prefix_macros prefix-macros.cpp "unit;lotus;macro")
add_lotus_unit_test(scoped_macros scoped_macros scoped-macros.cpp "unit;lotus;macro")

add_executable(bilingual bilingual.cpp)
target_link_libraries(bilingual PRIVATE Lotus::Engine)
target_compile_definitions(bilingual PRIVATE LOTUS_TEST_GOLDEN_DIR="${PROJECT_SOURCE_DIR}/test/golden")
foreach(split development evaluation)
    foreach(method Telex VNI)
        add_test(NAME bilingual_${split}_${method} COMMAND bilingual
            ${CMAKE_CURRENT_SOURCE_DIR}/bilingual/${split}.tsv ${method} ${PROJECT_SOURCE_DIR}/data/dictionaries/vietnamese.cm.dict)
        set_tests_properties(bilingual_${split}_${method} PROPERTIES LABELS "unit;lotus;bilingual" TIMEOUT 20)
        add_test(NAME bilingual_developer_${split}_${method} COMMAND bilingual
            ${CMAKE_CURRENT_SOURCE_DIR}/bilingual/${split}.tsv ${method} ${PROJECT_SOURCE_DIR}/data/dictionaries/vietnamese.cm.dict --developer)
        set_tests_properties(bilingual_developer_${split}_${method} PROPERTIES LABELS "unit;lotus;bilingual" TIMEOUT 20)
    endforeach()
endforeach()

add_lotus_headless_test(TARGET preedit_lifecycle SOURCES preedit-lifecycle.cpp LABELS "integration;preedit")
add_lotus_headless_test(TARGET preedit_smoke_server SOURCES preedit-smoke-server.cpp LABELS "integration;preedit")
add_lotus_headless_test(TARGET app_rule_reset SOURCES app-rule-reset.cpp LABELS "integration;apprule")
add_lotus_headless_test(TARGET app_rule_delays SOURCES app-rule-delays.cpp LABELS "integration;apprule")
add_lotus_headless_test(TARGET app_rule_delay_wire SOURCES app-rule-delay-wire.cpp LABELS "integration;apprule" USES_KB_SOCKET)
add_lotus_headless_test(TARGET smooth_buffered_key_replay SOURCES smooth-buffered-key-replay.cpp LABELS "integration;smooth" USES_KB_SOCKET)
add_lotus_headless_test(TARGET focus_bounce_word_survival SOURCES focus-bounce-word-survival.cpp LABELS "integration;smooth" USES_KB_SOCKET)
add_lotus_headless_test(
    TARGET focus_out_no_uinput_clears
    SOURCES focus-out-no-uinput-clears.cpp
    LABELS "integration;focus;uinput"
    USES_KB_SOCKET
)
add_lotus_headless_test(TARGET focus_out_mid_replacement SOURCES focus-out-mid-replacement.cpp LABELS "integration;smooth" USES_KB_SOCKET)
add_lotus_headless_test(TARGET uinput_auto_restore SOURCES uinput-auto-restore.cpp LABELS "integration;uinput" USES_KB_SOCKET)
add_lotus_headless_test(TARGET uinput_server_probe SOURCES uinput-server-probe.cpp LABELS "unit;server" USES_KB_SOCKET)
add_lotus_headless_test(TARGET preedit_backspace SOURCES preedit-backspace.cpp LABELS "integration;preedit")
add_lotus_headless_test(TARGET mode_dot_anchor SOURCES mode-dot-anchor.cpp LABELS "integration;uinput" USES_KB_SOCKET)
add_lotus_headless_test(TARGET replacement_delays SOURCES replacement-delays.cpp LABELS "integration;smooth" USES_KB_SOCKET)
add_lotus_headless_test(TARGET merged_replacement_commit SOURCES merged-replacement-commit.cpp LABELS "integration;smooth" USES_KB_SOCKET)
add_lotus_headless_test(
    TARGET smooth_ibus_anchor_batch
    SOURCES smooth-ibus-anchor-batch.cpp
    LABELS "integration;smooth;ibus"
    USES_KB_SOCKET
)
add_lotus_headless_test(TARGET log_privacy SOURCES log-privacy.cpp LABELS "integration;logging")
add_lotus_headless_test(TARGET dict_reload SOURCES dict-reload.cpp LABELS "integration;dictionary")
add_lotus_headless_test(TARGET config_enum_names SOURCES config-enum-names.cpp LABELS "unit;config")
if(BUILD_UINPUT)
    add_executable(server_key_schedule server-key-schedule.cpp)
    target_include_directories(server_key_schedule PRIVATE ${PROJECT_SOURCE_DIR}/server ${PROJECT_SOURCE_DIR}/common)
    add_test(NAME server_key_schedule COMMAND server_key_schedule)
    set_tests_properties(server_key_schedule PROPERTIES LABELS "unit;server" TIMEOUT 20)

    pkg_check_modules(LIBEVDEV REQUIRED IMPORTED_TARGET libevdev)
    add_lotus_headless_test(
        TARGET uinput_device
        SOURCES
            uinput-device.cpp
            ${PROJECT_SOURCE_DIR}/server/lotus-uinput-device.cpp
        LABELS "unit;server"
        INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/server
        LINK_LIBRARIES PkgConfig::LIBEVDEV
    )
    add_lotus_headless_test(
        TARGET server_socket_init
        SOURCES
            server-socket-init.cpp
            ${PROJECT_SOURCE_DIR}/server/lotus-server-socket.cpp
            ${PROJECT_SOURCE_DIR}/server/lotus-logger.cpp
            ${PROJECT_SOURCE_DIR}/server/lotus-abstract-socket.cpp
        LABELS "unit;server"
        INCLUDE_DIRECTORIES ${PROJECT_SOURCE_DIR}/server ${PROJECT_SOURCE_DIR}/common
    )
endif()
add_lotus_headless_test(TARGET status_icon SOURCES status-icon.cpp LABELS "integration;icons")
add_test(NAME status_icon_gnome COMMAND status_icon gnome)
set_tests_properties(status_icon_gnome PROPERTIES LABELS "integration;icons" TIMEOUT 20)
add_lotus_headless_test(TARGET key_buffer SOURCES key-buffer.cpp LABELS "unit;buffer")
add_lotus_headless_test(TARGET auto_capitalize_reset SOURCES auto-capitalize-reset.cpp LABELS "integration;capitalize")
add_lotus_headless_test(TARGET auto_capitalize_shortcut SOURCES auto-capitalize-shortcut.cpp LABELS "integration;capitalize")
add_lotus_headless_test(TARGET dbus_deferred_commit SOURCES dbus-deferred-commit.cpp LABELS "integration;dbus" USES_KB_SOCKET)
add_lotus_headless_test(TARGET modifier_key_bypasses_surrounding_text SOURCES modifier-key-bypasses-surrounding-text.cpp LABELS "integration;surrounding")
add_lotus_headless_test(TARGET developer_addon SOURCES developer-addon.cpp LABELS "integration;bilingual")
add_lotus_headless_test(TARGET surrounding_text_typing SOURCES surrounding-text-typing.cpp LABELS "integration;surrounding")
add_lotus_headless_test(TARGET runtime_safety SOURCES runtime-safety.cpp LABELS "integration;raii" USES_KB_SOCKET)
add_lotus_headless_test(TARGET emoji_history_page_navigation SOURCES emoji-history-page-navigation.cpp LABELS "integration;emoji")
add_lotus_headless_test(TARGET emoji_search_history SOURCES emoji-search-history.cpp LABELS "unit;emoji")
add_lotus_headless_test(TARGET emoji_history_unit SOURCES emoji-history-unit.cpp LABELS "unit;emoji")
add_lotus_headless_test(TARGET kb_sender SOURCES kb-sender.cpp LABELS "unit;socket" USES_KB_SOCKET)
add_lotus_headless_test(TARGET auto_mode SOURCES auto-mode.cpp LABELS "unit;auto")
add_lotus_headless_test(TARGET auto_session SOURCES auto-session.cpp LABELS "unit;auto")
add_lotus_headless_test(TARGET auto_context SOURCES auto-context.cpp LABELS "integration;auto;focus" USES_KB_SOCKET)
add_lotus_headless_test(TARGET delivery_benchmark SOURCES delivery-benchmark.cpp LABELS "integration;benchmark" USES_KB_SOCKET)
set_tests_properties(delivery_benchmark PROPERTIES TIMEOUT 120)
add_lotus_headless_test(TARGET delay_study SOURCES delay-study.cpp LABELS "unit;diagnostics;auto")
add_lotus_headless_test(TARGET delivery_diagnostics SOURCES delivery-diagnostics.cpp LABELS "unit;diagnostics")
add_lotus_headless_test(TARGET diagnostics_addon SOURCES diagnostics-addon.cpp LABELS "integration;diagnostics" USES_KB_SOCKET)
add_lotus_headless_test(TARGET runtime_status SOURCES runtime-status.cpp LABELS "unit;dbus")
add_lotus_headless_test(TARGET replacement_recovery SOURCES replacement-recovery.cpp LABELS "unit;smooth")
add_lotus_headless_test(TARGET replacement_disconnect SOURCES replacement-disconnect.cpp LABELS "integration;smooth;focus" USES_KB_SOCKET)
set_tests_properties(replacement_disconnect PROPERTIES TIMEOUT 60)
add_lotus_headless_test(TARGET delivery_matrix SOURCES delivery-matrix.cpp LABELS "unit;smooth")
add_lotus_headless_test(TARGET delivery_scheduled SOURCES delivery-scheduled.cpp LABELS "unit;smooth")
# The private compositor needs the server half of libwayland, which ships with the client headers.
pkg_check_modules(WAYLAND_SERVER IMPORTED_TARGET wayland-server)
if(WAYLAND_SERVER_FOUND)
    set(LOTUS_VK_SERVER_HEADER "${CMAKE_CURRENT_BINARY_DIR}/virtual-keyboard-unstable-v1-server-protocol.h")
    set(LOTUS_VK_SERVER_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/virtual-keyboard-unstable-v1-server-protocol.c")
    add_custom_command(
        OUTPUT "${LOTUS_VK_SERVER_HEADER}"
        COMMAND "${WAYLAND_SCANNER}" server-header "${LOTUS_VK_XML}" "${LOTUS_VK_SERVER_HEADER}"
        DEPENDS "${LOTUS_VK_XML}"
        VERBATIM
    )
    add_custom_command(
        OUTPUT "${LOTUS_VK_SERVER_SOURCE}"
        COMMAND "${WAYLAND_SCANNER}" private-code "${LOTUS_VK_XML}" "${LOTUS_VK_SERVER_SOURCE}"
        DEPENDS "${LOTUS_VK_XML}"
        VERBATIM
    )
    set_source_files_properties("${LOTUS_VK_SERVER_SOURCE}" PROPERTIES LANGUAGE C SKIP_PRECOMPILE_HEADERS ON)
    add_lotus_headless_test(
        TARGET wayland_delivery
        SOURCES wayland-delivery.cpp "${PROJECT_SOURCE_DIR}/src/apphook/lotus-apphook-protocol.cpp" "${LOTUS_VK_SERVER_SOURCE}" "${LOTUS_VK_SERVER_HEADER}"
        LABELS "integration;smooth"
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}"
        LINK_LIBRARIES PkgConfig::WAYLAND_SERVER
        USES_KB_SOCKET
    )
endif()
add_lotus_headless_test(TARGET program_name SOURCES program-name.cpp LABELS "unit;apprule")
add_lotus_headless_test(TARGET mouse_click_plan SOURCES mouse-click-plan.cpp LABELS "unit;preedit")
add_lotus_headless_test(TARGET unicode_cluster SOURCES unicode-cluster-test.cpp LABELS "unit;unicode")
add_lotus_headless_test(TARGET nfd_terminal_commit SOURCES nfd-terminal-commit.cpp LABELS "integration;unicode" USES_KB_SOCKET)
add_lotus_headless_test(TARGET x11_keyboard_inject SOURCES x11-keyboard-inject.cpp LABELS "integration;x11" LINK_LIBRARIES PkgConfig::XCB_XTEST PkgConfig::XCB)
add_lotus_headless_test(TARGET x11_mouse_watcher SOURCES x11-mouse-watcher.cpp LABELS "unit;x11" LINK_LIBRARIES PkgConfig::XCB_XINPUT PkgConfig::XCB_XTEST PkgConfig::XCB)
add_lotus_headless_test(
    TARGET focus_click_no_uinput
    SOURCES focus-click-no-uinput.cpp
    LABELS "integration;focus;x11"
    LINK_LIBRARIES PkgConfig::XCB_XINPUT PkgConfig::XCB_XTEST PkgConfig::XCB
)
# The real check needs an X server with Xtest: run it again under a throwaway Xvfb.
find_program(XVFB_RUN xvfb-run)
if(XVFB_RUN)
    add_test(NAME x11_keyboard_inject_xvfb COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_keyboard_inject>)
    set_tests_properties(x11_keyboard_inject_xvfb PROPERTIES LABELS "integration;x11" TIMEOUT 60 ENVIRONMENT "LOTUS_X11_KEYBOARD_TEST=1" RESOURCE_LOCK xvfb)
    add_test(NAME x11_mouse_watcher_xvfb COMMAND ${XVFB_RUN} -a $<TARGET_FILE:x11_mouse_watcher>)
    set_tests_properties(x11_mouse_watcher_xvfb PROPERTIES LABELS "unit;x11" TIMEOUT 20 RESOURCE_LOCK xvfb ENVIRONMENT "LOTUS_X11_MOUSE_TEST=1")
    add_test(NAME focus_click_no_uinput_xvfb COMMAND ${XVFB_RUN} -a $<TARGET_FILE:focus_click_no_uinput>)
    set_tests_properties(focus_click_no_uinput_xvfb PROPERTIES LABELS "integration;focus;x11" TIMEOUT 20 RESOURCE_LOCK xvfb ENVIRONMENT "LOTUS_X11_MOUSE_TEST=1")
endif()
# The check re-execs itself under dbus-run-session, so it needs the binary.
find_program(DBUS_RUN_SESSION dbus-run-session)
if(DBUS_RUN_SESSION)
    add_lotus_headless_test(TARGET window_focus_tracker SOURCES window-focus-tracker.cpp LABELS "integration;apprule;dbus")
    target_compile_definitions(window_focus_tracker PRIVATE LOTUS_TEST_DBUS_CONFIG="${CMAKE_CURRENT_SOURCE_DIR}/dbus-session.conf")
endif()

add_executable(executable_path_match
    executable-path-match.cpp
)
target_link_libraries(executable_path_match PRIVATE lotus_common_executable_path)
add_test(NAME executable_path_match COMMAND executable_path_match)
set_tests_properties(executable_path_match PROPERTIES
    LABELS "unit;packaging"
    TIMEOUT 20
)

if(BUILD_QML_SETTING)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Quick QuickControls2 DBus Widgets)

    add_executable(qml_settings_test
        qml-settings-test.cpp
        upgrade-711.cpp
        settings-status.cpp
        macro-transfer.cpp
        profiles.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/profiles.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/macro-file.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/macro-transfer.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/lotus_settings.qrc
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/settings_backend.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/settings-macros.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/settings-app-rules.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/settings-backup.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/settings-dictionary.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/typing_preview.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/dbus_client.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/theme_bridge.cpp
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp/i18n_bridge.cpp
    )
    set_target_properties(qml_settings_test PROPERTIES AUTOMOC ON AUTORCC ON)
    target_compile_features(qml_settings_test PRIVATE cxx_std_20)
    target_include_directories(qml_settings_test PRIVATE
        ${PROJECT_SOURCE_DIR}/settings-gui/cpp
        ${PROJECT_SOURCE_DIR}/src
        ${PROJECT_SOURCE_DIR}/common
    )
    target_compile_definitions(qml_settings_test PRIVATE
        LOTUS_UPGRADE_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/upgrade-711.json"
        LOTUS_VERSION="${PROJECT_VERSION}"
        DICTIONARY_PATH="${PROJECT_SOURCE_DIR}/data/dictionaries/vietnamese.cm.dict"
        LOTUS_TEST_DBUS_CONFIG="${CMAKE_CURRENT_SOURCE_DIR}/dbus-session.conf"
    )
    target_link_libraries(qml_settings_test PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::DBus
        Qt6::Widgets
        Fcitx5::Core
        Fcitx5::Config
        Lotus::Engine
        Threads::Threads
        lotus_i18n
    )
    add_test(NAME qml_settings_test COMMAND qml_settings_test)
    set_tests_properties(qml_settings_test PROPERTIES
        LABELS "unit;settings-gui"
        TIMEOUT 60
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_IM_MODULE="
    )
endif()
