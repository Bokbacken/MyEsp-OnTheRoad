# x86 PC track: tiny386 (BSD-3-Clause) with its pre-decoding fast path and SLJIT native code for hot blocks.
# Separate from the Tim emulator in otr_dos. USE_FAST: "jit" (default) or "pd" (same without native code).
if(NOT DEFINED USE_FAST)
    set(USE_FAST "jit")
endif()

set(T "tiny386")
set(JIT_SRC "")
if(USE_FAST STREQUAL "jit")
    set(CPU_SRC "${T}/fast/fast.c")
    set(JIT_SRC "${T}/sljit/sljitLir.c" "jit_mem.c")
else()
    set(CPU_SRC "${T}/fast/fast.c")
endif()

idf_component_register(
    SRCS
        otr_pc386.c
        ${CPU_SRC}
        ${JIT_SRC}
        ${T}/adlib.c ${T}/fmopl.c ${T}/fpu.c ${T}/i8042.c ${T}/i8254.c ${T}/i8259.c ${T}/i8257.c
        ${T}/ide.c ${T}/ini.c ${T}/pc.c ${T}/misc.c ${T}/pci.c ${T}/vga.c ${T}/vgafont.c
        ${T}/ne2000.c ${T}/sb16.c ${T}/pcspk.c
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS ${T}
    PRIV_REQUIRES esp_timer esp_hw_support esp_rom esp_mm heap freertos sdmmc esp_driver_uart
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    BUILD_ESP32 BPP=16 PC_STEP_COUNT=4096 I386_ENABLE_FPU USE_FMOPL USE_FAST FAST_PD "IRAM_ATTR_CPU_EXEC1=" PC386_PROF VGA_GRAPHIC_FPS_CAP=15 VGA_RETRACE_HZ=60 PIT_CATCHUP_MAX=8 VGA_HALF_RES VGA_PICTURE_HOOK=otr_pc386_picture
    VGA_STORE_CHANGED VGA_LINE_TRACK)
if(USE_FAST STREQUAL "jit")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE FAST_JIT JIT_MON SLJIT_HAVE_CONFIG_PRE=1)
endif()

# Third-party sources: keep their own warning level; the CPU core and VGA are the hot paths.
set_source_files_properties(${T}/adlib.c ${T}/fpu.c ${T}/i8042.c ${T}/ne2000.c ${T}/sb16.c ${T}/i8257.c PROPERTIES COMPILE_FLAGS "-Wno-all")
set_source_files_properties(${T}/fmopl.c PROPERTIES COMPILE_FLAGS "-Wno-all -fsingle-precision-constant")
set_source_files_properties(${CPU_SRC} PROPERTIES COMPILE_FLAGS "-Wno-all -O3")
set_source_files_properties(${T}/vga.c ${T}/pc.c PROPERTIES COMPILE_FLAGS "-Wno-all -O3")
set_source_files_properties(${T}/ide.c PROPERTIES COMPILE_FLAGS "-O3")
if(USE_FAST STREQUAL "jit")
    set_source_files_properties(${T}/sljit/sljitLir.c PROPERTIES COMPILE_FLAGS "-Wno-all -O2")
endif()
