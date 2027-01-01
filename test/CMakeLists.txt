# This file works two ways: included from the root CMakeLists.txt (the Vita cross-compile run by
# ./tools/build.sh test) and configured on its own (the native run, ./tools/native_tests.sh).
# Repo-root paths therefore go through VITARPS5_ROOT, never CMAKE_SOURCE_DIR.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.13)
    project(vitarps5_native_tests C)
    enable_testing()
endif()
set(VITARPS5_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

# Test files (besides config_vita_tests.c) and the app/lib sources they exercise, shared by every
# target that runs config.c.
set(VITARPS5_CONFIG_SUPPORT_TESTS
    token_crypto_tests.c
    packet_path_tests.c
    json_escape_tests.c
)
set(VITARPS5_CONFIG_SOURCES
    ../vita/src/config.c
    ../vita/src/config_writer.c
    ../vita/src/wifi_bitrate.c
    ../vita/src/config_migration.c
    ../vita/src/config_values.c
    ../vita/src/latency_policy.c
    ../vita/src/console_book.c
    ../vita/src/route_plan.c
    ../vita/src/stream_profile.c
    ../vita/src/ip_address.c
    ../vita/src/config_hosts.c
    ../vita/src/room_icons.c
    ../vita/src/psn_account_id.c
    ../vita/src/json_string.c
    ../vita/src/token_crypto.c
    ../vita/src/legacy_import.c
    ../vita/third_party/tomlc99/toml.c
    ../lib/src/reorderqueue.c
    ../lib/src/videoreceiver_gap.c
    ../lib/src/base64.c
    ../lib/src/packetstats.c
    ../lib/src/thread.c
    ../lib/src/time.c
)

# forced_logging_tests.c is config_vita_tests.c's stubs plus one test, built with
# VITARPS5_FORCE_LOGGING=1 (the beta profile) so config.c's forced-logging path is exercised. It
# has its own main(); the rest of the config suite runs in vitarps5_tests.
add_executable(vitarps5_tests config_vita_tests.c ${VITARPS5_CONFIG_SUPPORT_TESTS} ${VITARPS5_CONFIG_SOURCES})
add_executable(forced_logging_tests forced_logging_tests.c ${VITARPS5_CONFIG_SUPPORT_TESTS} ${VITARPS5_CONFIG_SOURCES})
set(VITARPS5_CONFIG_TARGETS vitarps5_tests forced_logging_tests)

# token_crypto.c uses OpenSSL EVP (AES-256-GCM, SHA-256, RAND_bytes).
# On the host build OpenSSL is always available through chiaki-lib's dependency.
find_package(OpenSSL REQUIRED)

# packetstats.c needs chiaki_mutex_* from thread.c, whose non-Vita/Switch/Windows
# path uses pthread. Link Threads explicitly for portability, even though it's
# already available implicitly via libSystem on this Darwin host.
find_package(Threads REQUIRED)

foreach(config_target ${VITARPS5_CONFIG_TARGETS})
    target_include_directories(${config_target} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/stubs
        ${VITARPS5_ROOT}/vita/include
        ${VITARPS5_ROOT}/vita/third_party
        ${VITARPS5_ROOT}/lib/include
        ${VITARPS5_ROOT}/lib/src
    )

    # config_values.c includes the VitaSDK header <psp2/registrymgr.h>. A native build has no
    # VitaSDK, so it gets a stand-in. The Vita cross-compile must keep using the real header, so
    # the stand-in directory is added only when not cross-compiling.
    if(NOT CMAKE_CROSSCOMPILING)
        target_include_directories(${config_target} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/stubs/native
        )
    endif()

    # Each target writes its own config file so parallel ctest runs cannot clash.
    target_compile_definitions(${config_target} PRIVATE
        CFG_FILENAME="${CMAKE_CURRENT_BINARY_DIR}/${config_target}.toml"
        VITARPS5_TEST_BUILD=1
    )

    target_link_libraries(${config_target} OpenSSL::Crypto Threads::Threads)
endforeach()

target_compile_definitions(forced_logging_tests PRIVATE VITARPS5_FORCE_LOGGING=1)

add_test(NAME vitarps5_config_tests COMMAND vitarps5_tests)
add_test(NAME vitarps5_forced_logging_tests COMMAND forced_logging_tests)

# bitstream_sps_tests.c has its own main() and #includes lib/src/bitstream.c
# directly (with a local chiaki_log() stub), so it is a standalone binary
# rather than another source file folded into vitarps5_tests above.
#
# NOTE: this project's Vita test harness (./tools/build.sh test) configures
# with the arm-vita-eabi toolchain but only ever runs `make vitarps5_tests`,
# so it cross-compiles that target (verifying it stays buildable) without
# executing it -- arm-vita-eabi ELFs can't run on the host. Every test in this
# file is built and run natively by ./tools/native_tests.sh.
add_executable(bitstream_sps_tests bitstream_sps_tests.c)

target_include_directories(bitstream_sps_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
)

add_test(NAME vitarps5_bitstream_sps_tests COMMAND bitstream_sps_tests)

# ui_chrome_layout_tests.c checks the pure hint-row collapse and banner ellipsis rules.
# Standalone binary with its own main(); run natively (see the file header).
add_executable(ui_chrome_layout_tests
    ui_chrome_layout_tests.c
    ../vita/src/ui/ui_chrome_layout.c
)

target_include_directories(ui_chrome_layout_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_chrome_layout_tests COMMAND ui_chrome_layout_tests)

# ui_detail_tests.c has its own main() and tests the pure XMB helpers (status-message word wrap,
# ease-out curve). Like bitstream_sps_tests it is cross-compiled but never run by
# ./tools/build.sh test; the native command is at the top of the file.
add_executable(ui_detail_tests ui_detail_tests.c ../vita/src/ui/ui_text_wrap.c)

target_include_directories(ui_detail_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_detail_tests COMMAND ui_detail_tests)

# ui_zone_select_tests.c has its own main() and tests the pure ZoneGrid selection rules (cell from
# point, finger-paint backtrack). Cross-compiled but never run by ./tools/build.sh test; the native
# command is at the top of the file.
add_executable(ui_zone_select_tests ui_zone_select_tests.c ../vita/src/ui/ui_zone_select.c)

target_include_directories(ui_zone_select_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_zone_select_tests COMMAND ui_zone_select_tests)

# ui_connecting_flow_tests.c has its own main() and tests the pure Connecting screen rules (flow,
# steps, title). Cross-compiled but never run by ./tools/build.sh test; the native command is at
# the top of the file.
add_executable(ui_connecting_flow_tests
    ui_connecting_flow_tests.c
    ../vita/src/ui/ui_connecting_flow.c
    ../vita/src/route_plan.c
)

target_include_directories(ui_connecting_flow_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_connecting_flow_tests COMMAND ui_connecting_flow_tests)

# ui_console_status_tests.c checks the pure Error / Retrying message classification and the
# row status precedence. Standalone binary with its own main(); run natively (see the file header).
add_executable(ui_console_status_tests
    ui_console_status_tests.c
    ../vita/src/ui/ui_console_status.c
    ../vita/src/ip_address.c
)

target_include_directories(ui_console_status_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_console_status_tests COMMAND ui_console_status_tests)

# pairing_result_tests.c checks the pairing result decision and the result popup copy.
# Standalone binary with its own main(); run natively (see the file header).
add_executable(pairing_result_tests
    pairing_result_tests.c
    ../vita/src/host_registration_result.c
    ../vita/src/ui/ui_result_copy.c
    ../vita/src/psn_account_id.c
    ../lib/src/base64.c
)

target_include_directories(pairing_result_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
    ${VITARPS5_ROOT}/lib/include
)

add_test(NAME vitarps5_pairing_result_tests COMMAND pairing_result_tests)

# pin_digits_tests.c checks the pure PIN rules (digit stepping, full check, value with leading
# zeros). Standalone binary with its own main(); run natively (see the file header).
add_executable(pin_digits_tests
    pin_digits_tests.c
    ../vita/src/ui/ui_pin_digits.c
)

target_include_directories(pin_digits_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_pin_digits_tests COMMAND pin_digits_tests)

# ui_console_rows_tests.c checks the pure Consoles list rules (Filter row, row-to-console
# mapping, focus, filter match). Standalone binary with its own main(); run natively (see the
# file header).
add_executable(ui_console_rows_tests
    ui_console_rows_tests.c
    ../vita/src/ui/ui_console_rows.c
)

target_include_directories(ui_console_rows_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_console_rows_tests COMMAND ui_console_rows_tests)

# ip_address_tests.c checks the typed-IP check used by Pair new device > Enter IP address.
# Standalone binary with its own main(); run natively (see the file header).
add_executable(ip_address_tests
    ip_address_tests.c
    ../vita/src/ip_address.c
)

target_include_directories(ip_address_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ip_address_tests COMMAND ip_address_tests)

# ui_controller_rules_tests.c checks the pure Controller page rules (what touching a zone does,
# the whole-side value or Mixed, assignments) against the real first-run seeds of controller.c.
# Standalone binary with its own main(); run natively (see the file header).
add_executable(ui_controller_rules_tests
    ui_controller_rules_tests.c
    ../vita/src/ui/ui_controller_rules.c
    ../vita/src/controller.c
)

target_include_directories(ui_controller_rules_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${VITARPS5_ROOT}/vita/include
    ${VITARPS5_ROOT}/lib/include
)

add_test(NAME vitarps5_ui_controller_rules_tests COMMAND ui_controller_rules_tests)

# ui_downsample_tests.c checks the pure 2 x 2 pixel averaging behind the popup background freeze.
# Standalone binary with its own main(); run natively (see the file header).
add_executable(ui_downsample_tests
    ui_downsample_tests.c
    ../vita/src/ui/ui_downsample.c
)

target_include_directories(ui_downsample_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_downsample_tests COMMAND ui_downsample_tests)

# ui_stream_stats_tests.c checks the FPS value rule of the stream stats panel.
# Standalone binary with its own main(); run natively (see the file header).
add_executable(ui_stream_stats_tests
    ui_stream_stats_tests.c
    ../vita/src/ui/ui_stream_stats.c
)

target_include_directories(ui_stream_stats_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_stream_stats_tests COMMAND ui_stream_stats_tests)

# ui_wifi_level_tests.c checks the top bar Wi-Fi bar level rule (thresholds and hysteresis, GH #428).
# Standalone binary with its own main(); run natively (see the file header).
add_executable(ui_wifi_level_tests
    ui_wifi_level_tests.c
    ../vita/src/ui/ui_wifi_level.c
)

target_include_directories(ui_wifi_level_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_wifi_level_tests COMMAND ui_wifi_level_tests)

# ui_login_tests.c has its own main() and tests the phone login helpers (QR module size, keyboard
# text conversion). Cross-compiled but never run by ./tools/build.sh test; the native command is at
# the top of the file.
add_executable(ui_login_tests ui_login_tests.c ../vita/src/ui/ui_utf16.c)

target_include_directories(ui_login_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_login_tests COMMAND ui_login_tests)

# ui_gesture_tests.c has its own main() and tests the pure tap / long-press / swipe rules.
# Cross-compiled but never run by ./tools/build.sh test; the native command is at the top of the file.
add_executable(ui_gesture_tests ui_gesture_tests.c ../vita/src/ui/ui_gesture.c)

target_include_directories(ui_gesture_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_ui_gesture_tests COMMAND ui_gesture_tests)

# psn_auth_rules_tests.c has its own main() and tests the pure PSN auth decision rules (refresh
# refused during a phone login, errors keep a login pending, a rejected refresh token is not
# retried). Cross-compiled but never run by ./tools/build.sh test; the native command is at the
# top of the file.
add_executable(psn_auth_rules_tests psn_auth_rules_tests.c ../vita/src/psn_auth_rules.c)

target_include_directories(psn_auth_rules_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_psn_auth_rules_tests COMMAND psn_auth_rules_tests)

# latency_policy_tests.c has its own main() and tests the Latency Mode start-bitrate ladder, the PSN
# cap and the one-time Max migration (GH #420). Cross-compiled but never run by
# ./tools/build.sh test; the native command is at the top of the file.
add_executable(latency_policy_tests latency_policy_tests.c ../vita/src/latency_policy.c)

target_include_directories(latency_policy_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_latency_policy_tests COMMAND latency_policy_tests)

# redact_tests.c has its own main() and tests lib/src/redact.c and the redacted hexdump (credentials in log output keep
# only their first 4 characters, GH #361). ./tools/build.sh test neither builds nor runs it; the
# native cc command at the top of redact_tests.c is how it is run.
add_executable(redact_tests redact_tests.c ../lib/src/redact.c ../lib/src/log.c)

target_include_directories(redact_tests PRIVATE
    ${VITARPS5_ROOT}/lib/include
)

add_test(NAME vitarps5_redact_tests COMMAND redact_tests)

# ui_splash_timeline_tests.c checks the splash timeline maths: when the dissolve starts, when Home
# may take input, what a skip may do. Standalone binary with its own main(); run natively.
add_executable(ui_splash_timeline_tests
    ui_splash_timeline_tests.c
    ../vita/src/ui/ui_splash_timeline.c
)

target_include_directories(ui_splash_timeline_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

target_link_libraries(ui_splash_timeline_tests m)

add_test(NAME vitarps5_ui_splash_timeline_tests COMMAND ui_splash_timeline_tests)

# config_writer_tests.c checks the config writer's ordering and its failure reporting. Standalone
# binary with its own main(); run natively (see the file header).
add_executable(config_writer_tests
    config_writer_tests.c
    ../vita/src/config_writer.c
    ../lib/src/thread.c
    ../lib/src/time.c
)

target_include_directories(config_writer_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${VITARPS5_ROOT}/vita/include
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
)

target_compile_definitions(config_writer_tests PRIVATE
    CFG_FILENAME="${CMAKE_CURRENT_BINARY_DIR}/config_writer_test.toml"
)

target_link_libraries(config_writer_tests Threads::Threads)

add_test(NAME vitarps5_config_writer_tests COMMAND config_writer_tests)

# press_meter_tests.c checks the pure press-to-picture jump detector behind the PIPE/PRESS log line
# (#413). Standalone binary with its own main(); run natively (see the file header).
add_executable(press_meter_tests
    press_meter_tests.c
    ../vita/src/press_meter.c
)

target_include_directories(press_meter_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_press_meter_tests COMMAND press_meter_tests)

# audio_queue_tests.c checks the pure audio hand-off queue and its catch-up rule (#416).
# Standalone binary with its own main(); run natively (see the file header).
add_executable(audio_queue_tests
    audio_queue_tests.c
    ../vita/src/audio_queue.c
)

target_include_directories(audio_queue_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_audio_queue_tests COMMAND audio_queue_tests)

# takion_probe_tests.c checks the window arithmetic (signed unaccounted remainder, averages, time
# buckets) behind PIPE/RECVTIME and PIPE/SOCKQ (#413). Header-only helper, standalone binary with
# its own main(); run natively (see the file header).
add_executable(takion_probe_tests
    takion_probe_tests.c
)

target_include_directories(takion_probe_tests PRIVATE
    ${VITARPS5_ROOT}/lib/include
)

add_test(NAME vitarps5_takion_probe_tests COMMAND takion_probe_tests)

# sps_probe_tests.c checks the pure SPS detector and repeat counter behind the PIPE/SPS log lines
# (#413). Standalone binary with its own main(); run natively (see the file header).
add_executable(sps_probe_tests
    sps_probe_tests.c
    ../vita/src/sps_probe.c
)

target_include_directories(sps_probe_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_sps_probe_tests COMMAND sps_probe_tests)

# sps_rewrite_tests.c checks the SPS rewrite (#473) against real console SPS.
add_executable(sps_rewrite_tests
    sps_rewrite_tests.c
    ../vita/src/sps_rewrite.c
    ../vita/src/sps_probe.c
)

target_include_directories(sps_rewrite_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_sps_rewrite_tests COMMAND sps_rewrite_tests)

# psn_account_id_tests.c checks the typed-in account ID parser and the "which ID is in use" rule
# (issue #201). Standalone binary with its own main(); run natively (see the file header).
add_executable(psn_account_id_tests
    psn_account_id_tests.c
    ../vita/src/psn_account_id.c
    ../lib/src/base64.c
)

target_include_directories(psn_account_id_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
    ${VITARPS5_ROOT}/lib/include
)

add_test(NAME vitarps5_psn_account_id_tests COMMAND psn_account_id_tests)

# manual_host_discovery_tests.c checks that discovery never overwrites or wipes a manual host
# (issue #234). Standalone binary with its own main(); run natively (see the file header). It
# builds against test/stubs/manual_hosts, a trimmed context.h, not the Vita one.
add_executable(manual_host_discovery_tests
    manual_host_discovery_tests.c
    ../vita/src/discovery.c
    ../vita/src/discovery_host.c
    ../vita/src/host_storage.c
    ../vita/src/config_hosts.c
    ../vita/src/console_book.c
    ../vita/src/room_icons.c
    ../vita/src/route_plan.c
    ../vita/src/ip_address.c
    ../vita/third_party/tomlc99/toml.c
    ../lib/src/base64.c
)

target_include_directories(manual_host_discovery_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs/manual_hosts
    ${VITARPS5_ROOT}/vita/include
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
    ${VITARPS5_ROOT}/vita/third_party
)

add_test(NAME vitarps5_manual_host_discovery_tests COMMAND manual_host_discovery_tests)

# audio_receiver_tests.c drives the lib audio receiver with recording sinks and checks the lost-frame
# concealment (#440). Standalone binary with its own main(); run natively (see the file header).
add_executable(audio_receiver_tests
    audio_receiver_tests.c
    ../lib/src/audioreceiver.c
    ../lib/src/log.c
    ../lib/src/packetstats.c
    ../lib/src/redact.c
    ../lib/src/thread.c
    ../lib/src/time.c
)

target_include_directories(audio_receiver_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
)

add_test(NAME vitarps5_audio_receiver_tests COMMAND audio_receiver_tests)

# core_link_tests.c (VitaPlay 0.1.31) drives the real reliable send buffer and the HTTP answers.
# Standalone binary with its own main().
add_executable(core_link_tests
    core_link_tests.c
    ../lib/src/takionsendbuffer.c
    ../lib/src/http.c
    ../lib/src/log.c
    ../lib/src/redact.c
    ../lib/src/stoppipe.c
    ../lib/src/thread.c
    ../lib/src/time.c
)
target_include_directories(core_link_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
)
target_link_libraries(core_link_tests PRIVATE Threads::Threads)
add_test(NAME vitarps5_core_link_tests COMMAND core_link_tests)

# takion_link_tests.c (VitaPlay 0.1.31) runs the real Takion thread against a small console on the
# loopback: lost handshake requests, a control message that comes late. Standalone binary.
add_executable(takion_link_tests
    takion_link_tests.c
    ../lib/src/takion.c
    ../lib/src/takionsendbuffer.c
    ../lib/src/reorderqueue.c
    ../lib/src/gkcrypt.c
    ../lib/src/gkcrypt_neon.c
    ../lib/src/packetstats.c
    ../lib/src/log.c
    ../lib/src/redact.c
    ../lib/src/thread.c
    ../lib/src/time.c
    ../lib/src/stoppipe.c
    ../lib/src/random.c
)
target_include_directories(takion_link_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
)
target_link_libraries(takion_link_tests PRIVATE OpenSSL::Crypto Threads::Threads)
add_test(NAME vitarps5_takion_link_tests COMMAND takion_link_tests)

# takion_ack_tests.c (VitaPlay 0.1.38): the same thread against a console that loses messages and
# says so in its acks. Standalone binary.
add_executable(takion_ack_tests
    takion_ack_tests.c
    ../lib/src/takion.c
    ../lib/src/takionsendbuffer.c
    ../lib/src/reorderqueue.c
    ../lib/src/gkcrypt.c
    ../lib/src/gkcrypt_neon.c
    ../lib/src/packetstats.c
    ../lib/src/log.c
    ../lib/src/redact.c
    ../lib/src/thread.c
    ../lib/src/time.c
    ../lib/src/stoppipe.c
    ../lib/src/random.c
)
target_include_directories(takion_ack_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
)
target_link_libraries(takion_ack_tests PRIVATE OpenSSL::Crypto Threads::Threads)
add_test(NAME vitaplay_takion_ack_tests COMMAND takion_ack_tests)

# pcm_convert_tests.c (VitaPlay 0.1.32): the sound's conversion, here its plain C; its NEON code is
# run by tools/arm_tests.sh. Standalone binary with its own main().
add_executable(pcm_convert_tests pcm_convert_tests.c ../vita/src/pcm_convert.c)
target_include_directories(pcm_convert_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
target_link_libraries(pcm_convert_tests PRIVATE m)
add_test(NAME vitarps5_pcm_convert_tests COMMAND pcm_convert_tests)

# touchpad_gesture_tests.c has its own main() and tests the front-touch touchpad click timing
# (single tap, two-finger tap, drag). Cross-compiled but never run by ./tools/build.sh test; the
# native command is at the top of the file.
add_executable(touchpad_gesture_tests touchpad_gesture_tests.c ../vita/src/touchpad_gesture.c)

target_include_directories(touchpad_gesture_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_touchpad_gesture_tests COMMAND touchpad_gesture_tests)

# front_touch_zone_tests.c has its own main() and tests the front-touch start-zone rule (GH #460): a
# touch keeps the outcome of the zone it started in until it lifts. Cross-compiled but never run by
# ./tools/build.sh test; the native command is at the top of the file.
add_executable(front_touch_zone_tests front_touch_zone_tests.c ../vita/src/front_touch_zone.c)

target_include_directories(front_touch_zone_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
    ${VITARPS5_ROOT}/lib/include
)

add_test(NAME vitarps5_front_touch_zone_tests COMMAND front_touch_zone_tests)

# motion_frame_tests.c has its own main() and tests the Vita -> DualSense motion axis conversion
# (GH #455). Cross-compiled but never run by ./tools/build.sh test; the native command is at the
# top of the file.
add_executable(motion_frame_tests motion_frame_tests.c ../vita/src/motion_frame.c)

target_include_directories(motion_frame_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_motion_frame_tests COMMAND motion_frame_tests)

# input_test_tests.c has its own main() and tests the debug Input test panel (GH #458): the
# sent-click measurement and which touches the panel swallows. Cross-compiled but never run by
# ./tools/build.sh test; the native command is at the top of the file.
add_executable(input_test_tests input_test_tests.c ../vita/src/input_test_click.c)

target_compile_definitions(input_test_tests PRIVATE VITARPS5_DEBUG_TOOLS=1)
target_include_directories(input_test_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_input_test_tests COMMAND input_test_tests)

# mic_frame_tests.c has its own main() and tests the microphone grain -> 480-sample frame builder
# (GH #474). Cross-compiled but never run by ./tools/build.sh test; the native command is at the
# top of the file.
add_executable(mic_frame_tests mic_frame_tests.c ../vita/src/mic_frame.c)

target_include_directories(mic_frame_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitarps5_mic_frame_tests COMMAND mic_frame_tests)

# input_combos_tests.c and mic_touch_tests.c have their own main(): the hold-to-fire combos (mute,
# debug panel) and the touch area of the on-screen mic control (GH #474). Cross-compiled but never
# run by ./tools/build.sh test; the native commands are at the top of the files.
add_executable(input_combos_tests input_combos_tests.c ../vita/src/input_combos.c)
target_include_directories(input_combos_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)
add_test(NAME vitarps5_input_combos_tests COMMAND input_combos_tests)

add_executable(mic_touch_tests mic_touch_tests.c ../vita/src/mic_touch.c)
target_include_directories(mic_touch_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)
add_test(NAME vitarps5_mic_touch_tests COMMAND mic_touch_tests)

# mic_decide_tests.c has its own main() and tests the mic capture thread's decision (GH #474).
add_executable(mic_decide_tests mic_decide_tests.c ../vita/src/mic_decide.c)
target_include_directories(mic_decide_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)
add_test(NAME vitarps5_mic_decide_tests COMMAND mic_decide_tests)

# slog_tests.c checks the pure session-log helpers (VitaPlay): the byte ring, public-address
# masking, the file name and the new-part and free-space rules. Standalone binary.
add_executable(slog_tests
    slog_tests.c
    ../vita/src/slog.c
)

target_include_directories(slog_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_slog_tests COMMAND slog_tests)

# legacy_import_tests.c checks the first-launch copy of the VitaRPS5 settings file (VitaPlay).
add_executable(legacy_import_tests
    legacy_import_tests.c
    ../vita/src/legacy_import.c
)

target_include_directories(legacy_import_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_legacy_import_tests COMMAND legacy_import_tests)

# decode_ring_tests.c checks the VitaPlay beta 1 decode queue: the byte ring, the H.264 key frame
# test used to resynchronise after an overflow, and the T9 spacing rule. Standalone binary.
add_executable(decode_ring_tests
    decode_ring_tests.c
    ../vita/src/decode_ring.c
)

target_include_directories(decode_ring_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_decode_ring_tests COMMAND decode_ring_tests)

# quick_menu_tests.c checks the VitaPlay stream menu's state machine (vita/include/quick_menu.h):
# opening by L + R + Start or three fingers, rows, taps, the two-press quit, input blocking.
add_executable(quick_menu_tests
    quick_menu_tests.c
)

target_include_directories(quick_menu_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_quick_menu_tests COMMAND quick_menu_tests)

# auto_relaunch_tests.c checks the VitaPlay automatic relaunch decision (vita/include/auto_relaunch.h,
# patch 17): the collapsed-target run, the signal and loss conditions, the 5-minute gap.
add_executable(auto_relaunch_tests
    auto_relaunch_tests.c
)

target_include_directories(auto_relaunch_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_auto_relaunch_tests COMMAND auto_relaunch_tests)

# loss_filter_tests.c checks which losses the congestion reports pass on (lib/include/chiaki/
# lossfilter.h, streaming.md 14.1): All, Sustained only over a 10 s window, None.
add_executable(loss_filter_tests
    loss_filter_tests.c
    ../lib/src/lossfilter.c
)

target_include_directories(loss_filter_tests PRIVATE
    ${VITARPS5_ROOT}/lib/include
)

add_test(NAME vitaplay_loss_filter_tests COMMAND loss_filter_tests)

# net_rtt_tests.c checks the VitaPlay network round trip (vita/include/net_rtt.h): taking the
# core's new ack samples once a second, the recent median of the stats panel, the stream percentiles.
add_executable(net_rtt_tests
    net_rtt_tests.c
    ../vita/src/net_rtt.c
)

target_include_directories(net_rtt_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_net_rtt_tests COMMAND net_rtt_tests)

# press_measure_tests.c checks the stream menu's "Measure delay" test (vita/include/press_measure.h):
# which press samples count, the medians, the time-out and how long the result stays.
add_executable(press_measure_tests
    press_measure_tests.c
    ../vita/src/press_measure.c
)

target_include_directories(press_measure_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_press_measure_tests COMMAND press_measure_tests)

# ui_bg_scenes_tests.c checks the VitaPlay background scenes (vita/include/ui/ui_bg_scenes.h): they
# fit their mesh, stay on screen, cover it, and a still time gives a still picture.
add_executable(ui_bg_scenes_tests
    ui_bg_scenes_tests.c
    ../vita/src/ui/ui_bg_scenes.c
)

target_include_directories(ui_bg_scenes_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

target_link_libraries(ui_bg_scenes_tests PRIVATE m)

add_test(NAME vitaplay_ui_bg_scenes_tests COMMAND ui_bg_scenes_tests)

# home_nav_tests.c checks the VitaPlay Home focus model (vita/include/ui/home_nav.h): the side
# menu goes up and down, the content remembers its element, L/R change section from anywhere.
add_executable(home_nav_tests
    home_nav_tests.c
    ../vita/src/ui/home_nav.c
)

target_include_directories(home_nav_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_home_nav_tests COMMAND home_nav_tests)

# session_history_tests.c checks the Sessions history file (vita/include/session_history.h): the
# record round trip, the trim, bad lines, day counts and the 30-day summary.
add_executable(session_history_tests
    session_history_tests.c
    ../vita/src/session_history.c
)

target_include_directories(session_history_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

add_test(NAME vitaplay_session_history_tests COMMAND session_history_tests)

# ui_splash_anim_tests.c checks the VitaPlay start-up animation (vita/include/ui/ui_splash_anim.h):
# the order of its steps, a skip completing the intro, and the mark's outline.
add_executable(ui_splash_anim_tests
    ui_splash_anim_tests.c
    ../vita/src/ui/ui_splash_anim.c
)

target_include_directories(ui_splash_anim_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

target_link_libraries(ui_splash_anim_tests PRIVATE m)

add_test(NAME vitaplay_ui_splash_anim_tests COMMAND ui_splash_anim_tests)

# ui_sound_synth_tests.c checks the VitaPlay navigation sounds' waveforms (quiet, whole grains, no
# click at the end).
add_executable(ui_sound_synth_tests
    ui_sound_synth_tests.c
    ../vita/src/ui/ui_sound_synth.c
)

target_include_directories(ui_sound_synth_tests PRIVATE
    ${VITARPS5_ROOT}/vita/include
)

target_link_libraries(ui_sound_synth_tests PRIVATE m)

add_test(NAME vitaplay_ui_sound_synth_tests COMMAND ui_sound_synth_tests)

# VitaPlay 0.1.30: the pure parts of the connection, the profiles, the alerts, the log page and the
# update. One standalone binary each; run natively.
foreach(vitaplay_test route_plan stream_profile stream_alert repeat_detect log_page update_info console_book)
    add_executable(${vitaplay_test}_tests ${vitaplay_test}_tests.c ../vita/src/${vitaplay_test}.c)
    target_include_directories(${vitaplay_test}_tests PRIVATE
        ${VITARPS5_ROOT}/vita/include
        ${VITARPS5_ROOT}/lib/include
        ${VITARPS5_ROOT}/vita/third_party
    )
    add_test(NAME vitarps5_${vitaplay_test}_tests COMMAND ${vitaplay_test}_tests)
endforeach()
target_sources(update_info_tests PRIVATE ../vita/src/json_string.c)
target_sources(console_book_tests PRIVATE
    ../vita/src/ip_address.c
    ../vita/src/route_plan.c
    ../vita/third_party/tomlc99/toml.c
)

# auto_test_tests.c (VitaPlay 0.1.31): the parts and the verdict of the automatic test of an option.
add_executable(auto_test_tests auto_test_tests.c ../vita/src/auto_test.c)
target_include_directories(auto_test_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitarps5_auto_test_tests COMMAND auto_test_tests)

# VitaPlay 0.1.33: the timing of Smooth late draw (late_draw_tests.c) and the losses of the exact
# count (late_units_tests.c).
add_executable(late_draw_tests late_draw_tests.c ../vita/src/late_draw.c)
target_include_directories(late_draw_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitaplay_late_draw_tests COMMAND late_draw_tests)
add_executable(late_units_tests late_units_tests.c ../lib/src/lateunits.c)
target_include_directories(late_units_tests PRIVATE ${VITARPS5_ROOT}/lib/include)
add_test(NAME vitaplay_late_units_tests COMMAND late_units_tests)

# video_receiver_tests.c (VitaPlay 0.1.33) runs the real video receiver and frame processor against a
# made-up console: the losses reported, the damage reports and the requests of a whole picture.
add_executable(video_receiver_tests
    video_receiver_tests.c
    ../lib/src/videoreceiver.c
    ../lib/src/videoreceiver_gap.c
    ../lib/src/frameprocessor.c
    ../lib/src/packetstats.c
    ../lib/src/lateunits.c
    ../lib/src/thread.c
    ../lib/src/log.c
    ../lib/src/redact.c
)
target_include_directories(video_receiver_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs/video_receiver
    ${VITARPS5_ROOT}/lib/include
    ${VITARPS5_ROOT}/lib/src
)
target_link_libraries(video_receiver_tests PRIVATE Threads::Threads)
add_test(NAME vitaplay_video_receiver_tests COMMAND video_receiver_tests)

# VitaPlay 0.1.35 (docs/design/streaming.md 20): how late the stream arrives (late_link.h), what is
# kept of the network test (known_network.h) and the sound's reserve (sound_reserve.h).
add_executable(late_link_tests late_link_tests.c ../vita/src/late_link.c)
target_include_directories(late_link_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitaplay_late_link_tests COMMAND late_link_tests)

# VitaPlay 0.1.36 (docs/design/streaming.md 21): how long each thread ran, by what it does.
add_executable(thread_times_tests thread_times_tests.c ../vita/src/thread_times.c)
target_include_directories(thread_times_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
target_link_libraries(thread_times_tests PRIVATE Threads::Threads)
add_test(NAME vitaplay_thread_times_tests COMMAND thread_times_tests)

# VitaPlay 0.1.37 (docs/design/streaming.md 22).
add_executable(decode_foretell_tests decode_foretell_tests.c ../vita/src/decode_foretell.c)
target_include_directories(decode_foretell_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitaplay_decode_foretell_tests COMMAND decode_foretell_tests)

add_executable(wifi_bitrate_tests wifi_bitrate_tests.c ../vita/src/wifi_bitrate.c)
target_include_directories(wifi_bitrate_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitaplay_wifi_bitrate_tests COMMAND wifi_bitrate_tests)

add_executable(stream_watch_tests stream_watch_tests.c ../vita/src/stream_watch.c)
target_include_directories(stream_watch_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitaplay_stream_watch_tests COMMAND stream_watch_tests)

add_executable(picture_check_tests picture_check_tests.c ../vita/src/picture_check.c)
target_include_directories(picture_check_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitaplay_picture_check_tests COMMAND picture_check_tests)

add_executable(stick_zone_tests stick_zone_tests.c)
target_include_directories(stick_zone_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
target_link_libraries(stick_zone_tests PRIVATE m)
add_test(NAME vitaplay_stick_zone_tests COMMAND stick_zone_tests)

add_executable(launchspec_tests launchspec_tests.c ../lib/src/launchspec.c ../lib/src/base64.c)
target_include_directories(launchspec_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stubs ${VITARPS5_ROOT}/lib/include)
target_link_libraries(launchspec_tests PRIVATE OpenSSL::Crypto Threads::Threads)
add_test(NAME vitaplay_launchspec_tests COMMAND launchspec_tests)

add_executable(known_network_tests
    known_network_tests.c
    ../vita/src/known_network.c
    ../vita/src/session_history.c
)
target_include_directories(known_network_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
add_test(NAME vitaplay_known_network_tests COMMAND known_network_tests)

add_executable(sound_reserve_tests sound_reserve_tests.c ../vita/src/sound_reserve.c)
target_include_directories(sound_reserve_tests PRIVATE ${VITARPS5_ROOT}/vita/include)
target_link_libraries(sound_reserve_tests PRIVATE m)
add_test(NAME vitaplay_sound_reserve_tests COMMAND sound_reserve_tests)
