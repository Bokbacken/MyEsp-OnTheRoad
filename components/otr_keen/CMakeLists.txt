file(GLOB OTR_KEEN_SRCS
    "${CMAKE_CURRENT_LIST_DIR}/keen/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/keen/ai/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/keen/cinematics/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/keen/editor/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/keen/sdl/*.c")
# scalerx.c/scalex.c need zlib. The level editor stays linked because the menus reference it.
set(OTR_KEEN_SCALE2X
    keen/scale2x/pixel.c keen/scale2x/scale2x.c keen/scale2x/scale3x.c keen/scale2x/scalebit.c)

idf_component_register(
    SRCS
        port/keen_sdl.c
        port/keen_port.cpp
        ${OTR_KEEN_SRCS}
        ${OTR_KEEN_SCALE2X}
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS port keen
    PRIV_REQUIRES esp_timer heap freertos
)

# CloneKeen is legacy C (implicit ints, K&R-style leftovers); warnings are not meaningful here.
target_compile_options(${COMPONENT_LIB} PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11>
    $<$<COMPILE_LANGUAGE:C>:-fcommon>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=int-conversion>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=incompatible-pointer-types>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=implicit-function-declaration>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=implicit-int>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=return-mismatch>
    $<$<COMPILE_LANGUAGE:C>:-Wno-error=int-to-pointer-cast>
    -Os -w)
target_compile_options(${COMPONENT_LIB} PRIVATE $<$<COMPILE_LANGUAGE:C>:-include${CMAKE_CURRENT_LIST_DIR}/port/keen_force.h>)
target_compile_definitions(${COMPONENT_LIB} PRIVATE sin_table=keen_sin_table cos_table=keen_cos_table)
