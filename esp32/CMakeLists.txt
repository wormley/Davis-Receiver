cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(heltec_davis_receiver)

# lwIP's MQTT client needs one additional timeout and room for observation
# payloads. These definitions apply to the ESP-IDF build as well as our code.
idf_build_set_property(COMPILE_OPTIONS "-DMQTT_OUTPUT_RINGBUF_SIZE=1024" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-DMEMP_NUM_SYS_TIMEOUT=32" APPEND)
