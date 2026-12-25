idf_component_register(
    SRCS tiny386_bench.c
    INCLUDE_DIRS include
    PRIV_INCLUDE_DIRS .
)

# tiny386 (BSD-3-Clause, see third_party/tiny386/LICENSE), used only for the start-up CPU comparison bench.
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -w)