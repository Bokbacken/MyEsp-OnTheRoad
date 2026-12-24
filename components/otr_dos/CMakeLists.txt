idf_component_register(
    SRCS otr_x86.cpp otr_dos.cpp port/tim_port.cpp
    INCLUDE_DIRS include
    PRIV_REQUIRES esp_timer esp_hw_support heap freertos
)

# The interpreter loop is the hot path.
target_compile_options(${COMPONENT_LIB} PRIVATE -O2)
