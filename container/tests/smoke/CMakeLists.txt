cmake_minimum_required(VERSION 3.13)

# Smoke test for the rp2350-build container: builds an RP2350 (Pico 2) binary,
# a PIO program (pioasm), a C++/LVGL binary and UF2 outputs (picotool).

set(PICO_BOARD pico2 CACHE STRING "Board type")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(rp2350_smoke C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

# ---------------------------------------------------------------- LVGL -------
if(NOT DEFINED LVGL_DIR)
    if(DEFINED ENV{LVGL_PATH})
        set(LVGL_DIR "$ENV{LVGL_PATH}")
    else()
        set(LVGL_DIR /opt/lvgl)
    endif()
endif()

set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "Disable LVGL examples" FORCE)
set(CONFIG_LV_BUILD_DEMOS    OFF CACHE BOOL "Disable LVGL demos"    FORCE)

get_filename_component(LV_CONF_PATH_ABS "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" ABSOLUTE)
set(LV_BUILD_CONF_PATH "${LV_CONF_PATH_ABS}" CACHE PATH "LVGL config path" FORCE)

add_subdirectory(${LVGL_DIR} lvgl-build)

# ------------------------------------------------ plain C + PIO + UF2 --------
add_executable(smoke_blink blink.c)
target_link_libraries(smoke_blink
    pico_stdlib
    hardware_pio
)
# exercises pioasm from the container
pico_generate_pio_header(smoke_blink ${CMAKE_CURRENT_LIST_DIR}/blink.pio)
pico_add_extra_outputs(smoke_blink)

# -------------------------------------------- C++ + LVGL + libstdc++ --------
add_executable(smoke_ui ui.cpp)
target_compile_options(smoke_ui PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(smoke_ui
    pico_stdlib
    lvgl
)
pico_add_extra_outputs(smoke_ui)
