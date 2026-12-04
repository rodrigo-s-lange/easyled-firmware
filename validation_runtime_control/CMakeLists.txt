cmake_minimum_required(VERSION 3.22)
# Focused target: pixels_runtime_control's set_runtime slice against a real
# esp_pixels_composer::Composer + FakeSink pair (same proof shape validation/
# already uses for apply_config -- "a fixture's own bytes reach rendered
# pixels"). Does not pull in pixels_network/pixels_durable_storage/
# pixels_control_runtime: this slice is deliberately not wired through the
# full product main.cpp in this round -- see the delivery report.
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/dependencies.cmake")
list(APPEND EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/pixels_firmware_contract"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/pixels_payload_adapter"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/pixels_command_executor"
    "${CMAKE_CURRENT_SOURCE_DIR}/../components/pixels_runtime_control"
)
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(easyled_runtime_control_validation)
