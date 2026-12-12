# Z-machine interpreter: Frotz core (GPL-2+, see COPYING) plus a small port layer.
file(GLOB FROTZ_SRCS "frotz/*.c" "port/*.c")
idf_component_register(SRCS ${FROTZ_SRCS}
                       INCLUDE_DIRS "include")
# Vendored C that predates -Wall hygiene; keep upstream sources untouched.
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu11 -w)
