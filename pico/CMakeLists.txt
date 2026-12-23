cmake_minimum_required(VERSION 3.13)

# The supplied rp2350-build container sets PICO_SDK_PATH. For a local SDK
# checkout, set PICO_SDK_PATH before running cmake as usual.
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

if(NOT DEFINED PICO_BOARD)
    set(PICO_BOARD pico2_w)
endif()

project(feather_davis_pico2w C CXX ASM)
pico_sdk_init()

set(DAVIS_DEBUG "0" CACHE STRING "DavisRFM69 diagnostic level (0, 1, or 2)")
set(DAVIS_SERIAL_RAW "0" CACHE STRING "Also print raw packets on USB (0 or 1)")

add_executable(feather_davis_pico2w
    pico2w/main.cpp
    pico2w/pico_compat.cpp
    pico2w/bme280.cpp
    pico2w/bootsel.cpp
    pico2w/mqtt_sender.cpp
    pico2w/portal.cpp
    pico2w/portal_dhcp/dhcpserver.c
    pico2w/portal_dns/dnsserver.c
    pico2w/settings.cpp
    pico2w/udp_sender.cpp
    pico2w/web_server.cpp
    src/DavisRFM69.cpp
)

target_include_directories(feather_davis_pico2w PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/src
    ${CMAKE_CURRENT_LIST_DIR}/pico2w
    ${CMAKE_CURRENT_LIST_DIR}/pico2w/portal_dhcp
    ${CMAKE_CURRENT_LIST_DIR}/pico2w/portal_dns
)
target_compile_definitions(feather_davis_pico2w PRIVATE
    DAVIS_RP2350=1
    DAVIS_DEBUG=${DAVIS_DEBUG}
    DAVIS_SERIAL_RAW=${DAVIS_SERIAL_RAW}
)
target_compile_features(feather_davis_pico2w PRIVATE cxx_std_17)

target_link_libraries(feather_davis_pico2w PRIVATE
    pico_stdlib
    pico_multicore
    pico_stdio_usb
    pico_cyw43_arch_lwip_poll
    pico_lwip_mqtt
    hardware_spi
    hardware_i2c
    hardware_gpio
)

pico_add_extra_outputs(feather_davis_pico2w)
