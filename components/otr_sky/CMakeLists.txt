file(GLOB_RECURSE OTR_SKY_SCUMMVM_SRCS "${CMAKE_CURRENT_LIST_DIR}/scummvm/*.cpp")

idf_component_register(
    SRCS
        port/sky_shared.cpp
        port/sky_osystem.cpp
        port/sky_runner.cpp
        port/sky_save.cpp
        port/sky_audio.cpp
        port/sky_music.cpp
        port/sky_stubs.cpp
        ${OTR_SKY_SCUMMVM_SRCS}
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS port scummvm scummvm/engines
    PRIV_REQUIRES esp_timer heap freertos
)

# ScummVM engine code is C++11 and needs no exceptions. RTTI stays on because common/stream.cpp and
# common/macresman.cpp use dynamic_cast. The include dirs above stay private
# so that ScummVM's "common/..." and "graphics/..." headers do not leak into other components.
target_compile_options(${COMPONENT_LIB} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++11>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:CXX>:-frtti>
    -Os -w)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    HAVE_CONFIG_H
    SCUMM_LITTLE_ENDIAN
    SCUMM_NEED_ALIGNMENT=0
    NO_TRANSLATION
    FORBIDDEN_SYMBOL_ALLOW_ALL)
