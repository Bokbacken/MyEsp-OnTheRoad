file(GLOB_RECURSE OTR_SCUMM_SCUMMVM_SRCS "${CMAKE_CURRENT_LIST_DIR}/scummvm/*.cpp")

idf_component_register(
    SRCS
        port/scumm_runner.cpp
        port/otr_opl.cpp
        port/agi_glue.cpp
        port/sci_stubs.cpp
        port/scumm_stubs.cpp
        port/scumm_saves.cpp
        port/scumm_cd.cpp
        port/stb_vorbis.c
        port/scumm_flac.cpp
        port/scumm_mp3.cpp
        port/scumm_traps.S
        ${OTR_SCUMM_SCUMMVM_SRCS}
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS port scummvm scummvm/engines ../otr_sky/port ../otr_sky/include ../otr_sky/scummvm ../otr_sky/scummvm/engines
    PRIV_REQUIRES otr_sky esp_timer heap freertos
)

# Only the SCUMM speech loader (monster.so3) takes the MP3 path; other engine files keep USE_MAD undefined.
set_source_files_properties(scummvm/engines/scumm/sound.cpp PROPERTIES COMPILE_DEFINITIONS USE_MAD)
set_source_files_properties(port/stb_vorbis.c PROPERTIES COMPILE_FLAGS "-w -Os -DSTB_VORBIS_NO_PUSHDATA_API")

# Same flags as otr_sky: ScummVM is C++11 without exceptions, RTTI stays on. The SCUMM engine headers come first
# so that its own copies win over the shared tree in otr_sky/scummvm.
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
    ENABLE_SCUMM
    ENABLE_AGI
    ENABLE_SCI
    USE_FLAC
    FORBIDDEN_SYMBOL_ALLOW_ALL)
