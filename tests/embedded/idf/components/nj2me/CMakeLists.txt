# The runtime, as an ESP-IDF component.
#
# The shared runtime list comes from cmake/NjEspSources.cmake, the same manifest
# the shipped src/port/esp32 component consumes.  It is written out rather than
# globbed so that adding a module without adding it to the manifest is caught
# by tools/check_port_sources.py instead of silently shrinking the device image.
set(NJ_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../..")
include("${NJ_ROOT}/cmake/NjEspSources.cmake")

# Sized for the part, not for a desktop.
#
# NJ_MAX_STACK_SLOTS is 8192 by default, i.e. 64 KiB of operand/local slots per
# Java thread (nj_value is 8 bytes).  That is a reasonable desktop number and an
# impossible embedded one: with 16 threads it is a megabyte of stacks, and the
# failure is "nj_vm_create: main thread failed" with nothing to suggest memory.
# 1024 slots is 8 KiB per thread, which is plenty for a MIDlet.
idf_component_register(
    SRCS
        ${NJ_EMBEDDED_SOURCES}
        # The ESP port itself, plus the bare port for the QEMU image.  The
        # former is compiled against the real IDF headers too, so interface
        # drift fails here before it reaches the shipped component.
        "${NJ_ROOT}/src/port/esp32/nj_port_esp32.c"
        "${NJ_ROOT}/tests/embedded/nj_port_bare.c"
    INCLUDE_DIRS
        ${NJ_EMBEDDED_INCLUDE_DIRS}
    PRIV_INCLUDE_DIRS
        "${NJ_ROOT}/src/core"
    REQUIRES
        esp_driver_gpio esp_driver_spi esp_driver_i2s esp_timer esp_partition
        driver esp_common
)

# The runtime's embedded sizing.  Anything a port must override to fit the part
# belongs here rather than in a header edit, so the change is visible in one
# place next to the reason for it.
target_compile_definitions(${COMPONENT_LIB} PUBLIC
    ${NJ_EMBEDDED_COMPILE_DEFINITIONS}
)
