# nano_j2me as an ESP-IDF component.
#
# Usage, from an idf project:
#   idf.py add-dependency "nano_j2me"      # or drop this tree into components/
#   idf.py menuconfig                      # "nano_j2me" menu: heap size, screen
#   idf.py build flash monitor
#
# The runtime is plain C with no external requirements; the only thing the
# component needs from IDF is the driver stack the port uses.

set(NJ_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")
include("${NJ_ROOT}/cmake/NjEspSources.cmake")

idf_component_register(
    SRCS
        ${NJ_EMBEDDED_SOURCES}
        # The runner owns the archive/frame loop that example_main.c calls.
        # The QEMU test image drives the VM API directly, so it stays out of
        # the shared manifest.
        "${NJ_ROOT}/src/runner/nj_run.c"
        "nj_port_esp32.c"
    INCLUDE_DIRS
        ${NJ_EMBEDDED_INCLUDE_DIRS}
    REQUIRES
        driver esp_timer esp_partition spi_flash
    PRIV_REQUIRES
        freertos
)

# The runtime is C99 and warning-clean; keep it that way on the target too.
target_compile_options(${COMPONENT_LIB} PRIVATE -std=c99 -Wall -Wextra)

# Heap profile from Kconfig.  The runtime always allocates the arena through
# the port's alloc hook (which prefers PSRAM); this only fixes the default used
# when the embedder passes heap_bytes == 0.
if(CONFIG_NJ2ME_HEAP_TINY)
    set(NJ2ME_DEFAULT_HEAP 262144)
elseif(CONFIG_NJ2ME_HEAP_SMALL)
    set(NJ2ME_DEFAULT_HEAP 524288)
else()
    set(NJ2ME_DEFAULT_HEAP 6291456)
endif()

if(CONFIG_NJ2ME_HEAP_BYTES GREATER 0)
    set(NJ2ME_DEFAULT_HEAP ${CONFIG_NJ2ME_HEAP_BYTES})
endif()

target_compile_definitions(${COMPONENT_LIB} PUBLIC
    ${NJ_EMBEDDED_COMPILE_DEFINITIONS}
    NJ_MAX_HEAP=${NJ2ME_DEFAULT_HEAP}
    NJ_SCREEN_WIDTH=${CONFIG_NJ2ME_SCREEN_WIDTH}
    NJ_SCREEN_HEIGHT=${CONFIG_NJ2ME_SCREEN_HEIGHT}
)

if(CONFIG_NJ2ME_TRACE)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC NJ_ENABLE_DEBUG=1)
endif()
