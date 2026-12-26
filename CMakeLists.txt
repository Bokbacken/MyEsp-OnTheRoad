# MyEsp-OnTheRoad - ESP-IDF project. Board: Waveshare ESP32-P4 4.3" (esp32p4).
cmake_minimum_required(VERSION 3.22)
set(PROJECT_VER "0.30.122")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# One lock file per target.
if(NOT IDF_TARGET)
  message(FATAL_ERROR "IDF_TARGET is not set - run `idf.py set-target esp32p4` first")
endif()
idf_build_set_property(DEPENDENCIES_LOCK "${CMAKE_CURRENT_LIST_DIR}/dependencies.lock.${IDF_TARGET}")
message(STATUS "Dependencies lock: dependencies.lock.${IDF_TARGET}")
project(MyEsp_OnTheRoad)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB web_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/main/web/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  ${web_sources} "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_web.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_web.py"
  RESULT_VARIABLE web_result)
if(NOT web_result EQUAL 0)
  message(FATAL_ERROR "Could not embed web assets")
endif()

# LVGL builtin heap (CONFIG_LV_MEM_SIZE) -> PSRAM .bss (needs CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY).
idf_component_get_property(lvgl_lib lvgl__lvgl COMPONENT_LIB)
target_compile_definitions(${lvgl_lib} PRIVATE "LV_ATTRIBUTE_LARGE_RAM_ARRAY=__attribute__((section(\".ext_ram.bss\")))")
