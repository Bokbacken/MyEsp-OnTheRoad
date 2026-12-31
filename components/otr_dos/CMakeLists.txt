idf_component_register(
    SRCS otr_x86.cpp otr_dos.cpp otr_opt.cpp port/tim_port.cpp
    INCLUDE_DIRS include
    PRIV_REQUIRES esp_timer esp_hw_support heap freertos otr_scumm esp_app_format
)

# The interpreter loop is the hot path.
target_compile_options(${COMPONENT_LIB} PRIVATE -O2)
# ESP-IDF builds with -fno-jump-tables, which turns the opcode switch into compare chains; the tables live in cache-mapped
# rodata like the rest of the code, so allow them for the interpreter.
set_source_files_properties(otr_x86.cpp PROPERTIES COMPILE_OPTIONS "-fjump-tables;-ftree-switch-conversion;-fno-gcse")
