# ---------------------------------------------------------------------
# Command-line runner
#
# NOTE the target name: the library already owns "nj2me", and CMake rejects a
# duplicate target, so the executable is nj2me-cli with an output name of
# nj2me.  Same binary, different target.
# ---------------------------------------------------------------------
if(NJ_BUILD_CLI)
  add_executable(nj2me-cli apps/nj2me_main.c)
  target_link_libraries(nj2me-cli PRIVATE nj2me)
  # CommandLineToArgvW: a Windows argv built from the wide command line, so a
  # UTF-8 path argument survives the ANSI code page (see apps/nj2me_main.c).
  if(WIN32)
    target_link_libraries(nj2me-cli PRIVATE shell32)
  endif()
  set_target_properties(nj2me-cli PROPERTIES OUTPUT_NAME nj2me)
  install(TARGETS nj2me-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  # A desktop entry, so the client can be started from a menu: bare `nj2me`
  # opens the games library.  The icon is the one Icon= names.
  install(FILES data/nj2me.desktop
          DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES data/nj2me.png
          DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
endif()

# ---------------------------------------------------------------------
# Web runner (Emscripten)
#
# The browser build is one executable target: the C runner becomes an ES
# module (nj2me.js) plus nj2me.wasm, linked by emcc.  src/port/web/nj_web.c
# holds the port callbacks, the pumped runner and the njw_* entry points
# declared in include/nj2me/nj_web.h; web/ holds the shell UI that
# tools/build_web.sh copies next to the module.
#
# -sMODULARIZE + -sEXPORT_ES6 make it importable from a plain <script
# type="module"> with no bundler.  The frame pump is driven by
# requestAnimationFrame, not by main(), so -sINVOKE_RUN=0 and
# -sNO_EXIT_RUNTIME=1 keep the module (and its Emscripten FS) alive after
# startup.  IDBFS is what makes RecordStore and JSR-75 files survive a
# reload.
# ---------------------------------------------------------------------
if(NJ_BUILD_WEB)
  add_executable(nj2me-web src/port/web/nj_web.c)
  target_link_libraries(nj2me-web PRIVATE nj2me)
  set(NJ_WEB_OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/web)
  set_target_properties(nj2me-web PROPERTIES
    OUTPUT_NAME nj2me
    SUFFIX ".js"
    RUNTIME_OUTPUT_DIRECTORY ${NJ_WEB_OUTPUT_DIR})

  # The public surface of the module: exactly the functions declared in
  # nj_web.h.  _malloc/_free stay exported for diagnostics; the shell uses
  # njw_alloc/njw_free.
  set(NJ_WEB_EXPORTS
    _njw_api_version _njw_runtime_version
    _njw_options_reset _njw_option_int _njw_option_string
    _njw_start _njw_frame _njw_running _njw_displayable_ready _njw_stop
    _njw_error _njw_stop_reason _njw_frames
    _njw_framebuffer _njw_width _njw_height _njw_frame_epoch
    _njw_stats
    _njw_key _njw_pointer _njw_pointer_multi
    _njw_text_input _njw_text_edit _njw_text_replace
    _njw_text_active _njw_text_current _njw_text_state
    _njw_audio_available _njw_audio_rate _njw_audio_channels _njw_audio_read
    _njw_audio_note_playing
    _njw_probe _njw_app_title _njw_app_vendor _njw_app_version
    _njw_midlet_count _njw_midlet_class_at _njw_app_icon
    _njw_can_save _njw_save_state _njw_load_state
    _njw_alloc _njw_free
    _njw_set_speed _njw_speed
    _malloc _free)
  string(JOIN "," NJ_WEB_EXPORTS_STR ${NJ_WEB_EXPORTS})

  target_link_options(nj2me-web PRIVATE
    "-sMODULARIZE=1"
    "-sEXPORT_ES6=1"
    "-sEXPORT_NAME=createNj2meModule"
    "-sENVIRONMENT=web,worker,node"
    "-sINVOKE_RUN=0"
    "-sNO_EXIT_RUNTIME=1"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sINITIAL_MEMORY=67108864"
    "-sMAXIMUM_MEMORY=1073741824"
    "-sSTACK_SIZE=1048576"
    "-sFORCE_FILESYSTEM=1"
    "-lidbfs.js"
    "-sEXPORTED_FUNCTIONS=${NJ_WEB_EXPORTS_STR}"
    "-sEXPORTED_RUNTIME_METHODS=FS,IDBFS,MEMFS,HEAPU8,HEAP16,HEAP32,HEAPU16,HEAPU32,UTF8ToString,stringToUTF8,lengthBytesUTF8,getValue")
  # Reproducible artifacts: some runtime diagnostics embed __FILE__ (e.g. the
  # save-state verification in src/core/nj_save.c), which would otherwise put
  # the checkout path into the wasm and make two builds of the same commit
  # differ.  Map the absolute source prefix to "." for the whole runtime, not
  # just for the web target, so the artifact does not depend on where the tree
  # happens to live.
  foreach(nj_web_target nj2me nj2me-web)
    target_compile_options(${nj_web_target} PRIVATE
      "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=."
      "-fmacro-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=.")
  endforeach()
  message(STATUS "Web port: enabled (Emscripten; output ${NJ_WEB_OUTPUT_DIR}/nj2me.js)")
endif()

install(TARGETS nj2me ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
if(NJ_BUILD_GLES2_ACCEL)
  install(TARGETS nj2me_gles2 ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()
install(DIRECTORY include/nj2me DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

# ---------------------------------------------------------------------
# libretro core
#
# A shared object any libretro frontend can load: RetroArch, Lakka,
# RetroDECK, or the test harness in tests/test_libretro_frontend.c.  It links
# runtime, so the archive has to be position independent.  The libretro ABI
# reaches its entry points without a userdata pointer, which is why the single
# process-wide core instance lives in src/port/libretro/ - see the documented
# exemption in tools/check_no_statics.sh.
# ---------------------------------------------------------------------
if(NJ_BUILD_LIBRETRO)
  set_target_properties(nj2me PROPERTIES POSITION_INDEPENDENT_CODE ON)

  add_library(nano_j2me_libretro SHARED
    src/port/libretro/nj_port_libretro.c)
  target_include_directories(nano_j2me_libretro PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/port/libretro)
  target_link_libraries(nano_j2me_libretro PRIVATE nj2me)
  option(NJ_LIBRETRO_BLUEZ "Enable Bluetooth on native Linux builds with BlueZ" ON)
  if(NJ_LIBRETRO_BLUEZ AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
      pkg_check_modules(NJ_BLUEZ QUIET IMPORTED_TARGET bluez)
      if(NJ_BLUEZ_FOUND)
        target_compile_definitions(nano_j2me_libretro PRIVATE NJ_HAVE_BLUEZ=1)
        target_link_libraries(nano_j2me_libretro PRIVATE PkgConfig::NJ_BLUEZ)
      endif()
    endif()
  endif()
  if(NJ_BUILD_LIBRETRO_HW)
    set_target_properties(nj2me_gles2 PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_sources(nano_j2me_libretro PRIVATE src/port/gles2/nj_libretro_hw_gl.c)
    target_compile_definitions(nano_j2me_libretro PRIVATE NJ_LIBRETRO_HW=1)
    target_link_libraries(nano_j2me_libretro PRIVATE nj2me_gles2)
  endif()
  # The adapter owns a worker thread. Older glibc releases keep pthread in a
  # separate library; relying on the frontend to have linked it breaks dlopen.
  if(NOT WIN32)
    find_package(Threads REQUIRED)
    target_link_libraries(nano_j2me_libretro PRIVATE Threads::Threads)
  endif()
  target_compile_options(nano_j2me_libretro PRIVATE -Wall -Wextra -Werror=format)
  if(NOT MSVC)
    target_compile_options(nano_j2me_libretro PRIVATE -fvisibility=hidden)
  endif()
  # The archive carries the optional SDL2 and curl ports; a frontend must not
  # inherit their shared libraries, so let the linker drop what no symbol uses.
  if(UNIX AND NOT APPLE)
    target_link_options(nano_j2me_libretro PRIVATE -Wl,--as-needed -Wl,--no-undefined)
  endif()

  # RetroArch loads cores by bare name (<core>_libretro.so), so no "lib"
  # prefix; the .info beside it is what makes the core appear in its menu.
  set_target_properties(nano_j2me_libretro PROPERTIES
    OUTPUT_NAME nano_j2me_libretro
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/libretro
    # A Windows core is a .dll (RUNTIME), and a macOS core a .dylib
    # (LIBRARY); keep whichever artifact the host produces in one place.
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/libretro
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/libretro)

  install(TARGETS nano_j2me_libretro
          LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/libretro
          RUNTIME DESTINATION ${CMAKE_INSTALL_LIBDIR}/libretro)
  install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/port/libretro/nano_j2me_libretro.info
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/libretro)
endif()
