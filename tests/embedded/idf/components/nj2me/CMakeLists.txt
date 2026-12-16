# The runtime, as an ESP-IDF component.
#
# The source list is written out rather than globbed so that adding a module to
# the runtime without adding it here is a build error rather than a silent
# omission - which is how a port ends up missing a class library and failing at
# run time instead of at compile time.
set(NJ_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../..")

# Sized for the part, not for a desktop.
#
# NJ_MAX_STACK_SLOTS is 8192 by default, i.e. 64 KiB of operand/local slots per
# Java thread (nj_value is 8 bytes).  That is a reasonable desktop number and an
# impossible embedded one: with 16 threads it is a megabyte of stacks, and the
# failure is "nj_vm_create: main thread failed" with nothing to suggest memory.
# 1024 slots is 8 KiB per thread, which is plenty for a MIDlet.
idf_component_register(
    SRCS
        "${NJ_ROOT}/src/core/nj_heap.c"
        "${NJ_ROOT}/src/core/nj_cheat.c"
        "${NJ_ROOT}/src/core/nj_string.c"
        "${NJ_ROOT}/src/core/nj_class.c"
        "${NJ_ROOT}/src/core/nj_native.c"
        "${NJ_ROOT}/src/core/nj_vm.c"
        "${NJ_ROOT}/src/core/nj_thread.c"
        "${NJ_ROOT}/src/core/nj_interp.c"
        "${NJ_ROOT}/src/core/nj_engine.c"
        "${NJ_ROOT}/src/core/nj_avcodec.c"
        "${NJ_ROOT}/src/core/nj_jit.c"
        "${NJ_ROOT}/src/core/nj_jit_rv32.c"
        "${NJ_ROOT}/src/core/nj_jit_arm64.c"
        "${NJ_ROOT}/src/core/nj_jit_mips32.c"
        "${NJ_ROOT}/src/core/nj_jit_x86_64.c"
        "${NJ_ROOT}/src/core/nj_app.c"
        "${NJ_ROOT}/src/core/nj_device.c"
        "${NJ_ROOT}/src/core/nj_builtins.c"
        "${NJ_ROOT}/src/core/nj_lib_object.c"
        "${NJ_ROOT}/src/core/nj_lib_string.c"
        "${NJ_ROOT}/src/core/nj_lib_system.c"
        "${NJ_ROOT}/src/core/nj_lib_math.c"
        "${NJ_ROOT}/src/core/nj_lib_thread.c"
        "${NJ_ROOT}/src/core/nj_lib_boxing.c"
        "${NJ_ROOT}/src/midp/nj_lib_util.c"
        "${NJ_ROOT}/src/midp/nj_lib_io.c"
        "${NJ_ROOT}/src/midp/nj_lib_lcdui.c"
        "${NJ_ROOT}/src/midp/nj_hd_surfaces.c"
        "${NJ_ROOT}/src/midp/nj_lib_game.c"
        "${NJ_ROOT}/src/midp/nj_lib_rms.c"
        "${NJ_ROOT}/src/midp/nj_lib_midlet.c"
        "${NJ_ROOT}/src/midp/nj_lib_media.c"
        "${NJ_ROOT}/src/midp/nj_mp3.c"
        "${NJ_ROOT}/src/midp/nj_h263.c"
        "${NJ_ROOT}/src/midp/nj_m4v.c"
        "${NJ_ROOT}/src/midp/nj_mp4.c"
        "${NJ_ROOT}/src/midp/nj_amr.c"
        "${NJ_ROOT}/src/midp/nj_amr_mp4.c"
        "${NJ_ROOT}/src/midp/nj_midi.c"
        "${NJ_ROOT}/src/midp/nj_lib_sax.c"
        "${NJ_ROOT}/src/midp/nj_lib_http.c"
        "${NJ_ROOT}/src/midp/nj_lib_pim.c"
        "${NJ_ROOT}/src/midp/nj_lib_samsung.c"
        "${NJ_ROOT}/src/midp/nj_lib_siemens.c"
        "${NJ_ROOT}/src/midp/nj_lib_sprint.c"
        "${NJ_ROOT}/src/midp/nj_lib_immersion.c"
        "${NJ_ROOT}/src/midp/nj_lib_pki.c"
        "${NJ_ROOT}/src/midp/nj_lib_socket.c"
        "${NJ_ROOT}/src/midp/nj_lib_datagram.c"
        "${NJ_ROOT}/src/midp/nj_lib_sensor.c"
        "${NJ_ROOT}/src/midp/nj_lib_bt.c"
        "${NJ_ROOT}/src/midp/nj_lib_wireless.c"
        "${NJ_ROOT}/src/midp/nj_lib_m3g.c"
        "${NJ_ROOT}/src/midp/nj_lib_mascot.c"
        "${NJ_ROOT}/src/midp/nj_lib_location.c"
        "${NJ_ROOT}/src/midp/nj_mascot_model.c"
        "${NJ_ROOT}/src/midp/nj_mascot_anim.c"
        "${NJ_ROOT}/src/midp/nj_mascot_raster.c"
        "${NJ_ROOT}/src/midp/nj_lib_content.c"
        "${NJ_ROOT}/src/midp/nj_lib_nokia.c"
        "${NJ_ROOT}/src/midp/nj_lib_fc.c"
        "${NJ_ROOT}/src/gfx/nj_gfx.c"
        "${NJ_ROOT}/src/gfx/nj_gfx_raster.c"
        "${NJ_ROOT}/src/gfx/nj_gfx_triangles.c"
        "${NJ_ROOT}/src/gfx/nj_text.c"
        "${NJ_ROOT}/src/gfx/nj_font.c"
        "${NJ_ROOT}/src/gfx/nj_png.c"
        "${NJ_ROOT}/src/gfx/nj_jpeg.c"
        "${NJ_ROOT}/src/gfx/nj_gif.c"
        "${NJ_ROOT}/src/gfx/nj_codec.c"
        "${NJ_ROOT}/src/zip/nj_inflate.c"
        "${NJ_ROOT}/src/zip/nj_zip.c"
        "${NJ_ROOT}/src/port/esp32/nj_port_esp32.c"
        # The bare port, for the QEMU image.  nj_port_esp32.c above is compiled
        # too, so it is checked against the real IDF headers either way.
        "${NJ_ROOT}/tests/embedded/nj_port_bare.c"
    INCLUDE_DIRS
        "${NJ_ROOT}/include"
        "${NJ_ROOT}/src/core"
        "${NJ_ROOT}/src/midp"
        "${NJ_ROOT}/src/gfx"
        "${NJ_ROOT}/src/zip"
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
    NJ_MAX_STACK_SLOTS=1024
    NJ_MAX_FRAMES=96
    NJ_MAX_INTERNED=128
    # The MP4/3GP demuxer is its own translation unit here as it is on the
    # desktop; without this nj_h263.c compiles a bridge copy of it and the
    # linker sees the same symbols twice.
    NJ_MP4_SEPARATE
    # A handheld image draws with the built-in bitmap faces; the TrueType
    # rasteriser is a desktop nicety (--font) and its sources are not in this
    # component's list.  Stating it here means a future reference to it is a
    # compile-time absence rather than an undefined symbol.
    NJ_ENABLE_TTF=0
)
