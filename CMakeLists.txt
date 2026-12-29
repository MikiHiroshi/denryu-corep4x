# DENRYU, based on the ShapoGFX starter for the M5Stack CoreP4X (ESP32-P4, 480x480 MIPI-DSI,
# touch). ESP-IDF 5.5. See README.md.
#
#   idf.py build
#   idf.py -p PORT flash monitor
#
# ShapoGFX is an ESP-IDF component itself (named shapo-gfx): the clone that
# SHAPOGFX_PATH points at is added to the component directories.

cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED ENV{SHAPOGFX_PATH})
    message(FATAL_ERROR
        "SHAPOGFX_PATH is not set: clone https://github.com/shapoco/shapo-gfx and point SHAPOGFX_PATH at it")
endif()
set(EXTRA_COMPONENT_DIRS $ENV{SHAPOGFX_PATH})

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(denryu)

# 描画時間のほとんどはレンダラーなので、ライブラリは -O3 にする
idf_component_get_property(shapogfx_lib shapo-gfx COMPONENT_LIB)
target_compile_options(${shapogfx_lib} PRIVATE -O3)
