# The MIDI test drives the built-in renderer directly, so it needs that
# renderer to be part of the library it links against.
if(NJ_ENABLE_MIDI AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_midi.c)
  nj_add_test(test_midi tests/test_midi.c)
  if(NJ_MIDI_GM)
    nj_add_test(test_gm tests/test_gm.c)
  endif()
  nj_add_test(test_media_backpressure tests/test_media_backpressure.c)
  nj_add_test(test_media_replay tests/test_media_replay.c)
  if(NJ_ENABLE_H263)
      nj_add_test(test_h263 tests/test_h263.c)
  endif()
  if(NJ_ENABLE_MP3)
      nj_add_test(test_mp3 tests/test_mp3.c)
  endif()
  nj_add_test(test_avcodec tests/test_avcodec.c)
  if(NJ_ENABLE_M4V)
      nj_add_test(test_m4v tests/test_m4v.c)
      nj_add_test(test_m4v_equations tests/private/test_m4v_equations.c)
  endif()
endif()

if(NJ_ENABLE_MEDIA AND NJ_ENABLE_WAV)
  nj_add_test(test_wav_stereo tests/test_wav_stereo.c)
endif()
if(NJ_ENABLE_VIDEO)
  nj_add_test(test_mp4_timing tests/test_mp4_timing.c)
  nj_add_test(test_media_timing tests/test_media_timing.c)
endif()
# Independent ELST mapping for the movie AMR audio track.  The fixture only
# synthesises grouping/timing metadata; every sample payload is real.
if(NJ_ENABLE_MEDIA AND NJ_ENABLE_VIDEO AND NJ_ENABLE_M4V AND NJ_ENABLE_AMR)
  nj_add_test(test_movie_amr_timing tests/test_movie_amr_timing.c)
endif()

# The rasterizer test is deliberately standalone: it compiles nj_gfx.c with
# tests/stub_font.c rather than linking the library, so its text assertions
# are measured against a fixed, deterministic glyph set instead of the real
# bitmap font.  Linking the library instead would substitute the real
# renderer and make those assertions meaningless - which is exactly what
# happened before this rule existed.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gfx.c)
  add_executable(test_gfx tests/test_gfx.c
                 src/gfx/nj_gfx.c tests/stub_font.c)
  target_include_directories(test_gfx PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx)
  target_link_libraries(test_gfx PRIVATE m)
  add_test(NAME test_gfx COMMAND test_gfx)
  set_tests_properties(test_gfx PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  foreach(raster_test IN ITEMS test_gfx_fill test_gfx_hd)
    add_executable(${raster_test} tests/${raster_test}.c src/gfx/nj_gfx.c tests/stub_font.c)
    target_include_directories(${raster_test} PRIVATE include src/core src/gfx)
    target_link_libraries(${raster_test} PRIVATE m)
    target_compile_options(${raster_test} PRIVATE -UNDEBUG)
    add_test(NAME ${raster_test} COMMAND ${raster_test})
  endforeach()
  nj_add_test(test_hd_surfaces tests/test_hd_surfaces.c)
  # Compile both ABI layouts independently, regardless of the library option.
  foreach(accel IN ITEMS 0 1)
    add_executable(test_gfx_accel_${accel} tests/test_gfx_accel.c
                   src/gfx/nj_gfx.c tests/stub_font.c)
    target_include_directories(test_gfx_accel_${accel} PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_definitions(test_gfx_accel_${accel} PRIVATE NJ_ENABLE_GFX_ACCEL=${accel})
    target_compile_options(test_gfx_accel_${accel} PRIVATE -UNDEBUG)
    target_link_libraries(test_gfx_accel_${accel} PRIVATE m)
    add_test(NAME test_gfx_accel_${accel} COMMAND test_gfx_accel_${accel})
  endforeach()
  add_executable(test_gfx_accel_vm tests/test_gfx_accel_vm.c)
  target_include_directories(test_gfx_accel_vm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core ${CMAKE_CURRENT_SOURCE_DIR}/src/midp)
  target_compile_options(test_gfx_accel_vm PRIVATE -UNDEBUG)
  target_link_libraries(test_gfx_accel_vm PRIVATE nj2me)
  add_test(NAME test_gfx_accel_vm COMMAND test_gfx_accel_vm)
  if(NJ_BUILD_GLES2_ACCEL)
    if(SDL2_FOUND AND NJ_BUILD_SDL2)
      add_executable(test_sdl2_gles2 tests/test_sdl2_gles2.c)
      target_compile_definitions(test_sdl2_gles2 PRIVATE NJ_SDL2_GLES2=1)
      target_include_directories(test_sdl2_gles2 PRIVATE
        ${SDL2_INCLUDE_DIRS} ${NJ_GLES2_INCLUDE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core ${CMAKE_CURRENT_SOURCE_DIR}/src/midp)
      target_compile_options(test_sdl2_gles2 PRIVATE -UNDEBUG -Wall -Wextra -Werror)
      target_link_libraries(test_sdl2_gles2 PRIVATE nj2me)
      add_test(NAME test_sdl2_gles2 COMMAND test_sdl2_gles2)
      set_tests_properties(test_sdl2_gles2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120
        ENVIRONMENT "SDL_VIDEODRIVER=offscreen;SDL_AUDIODRIVER=dummy;NJ_SDL2_GLES2_2D=1")
    endif()
    find_path(NJ_EGL_INCLUDE_DIR EGL/egl.h)
    find_library(NJ_EGL_LIBRARY NAMES EGL)
    if(NJ_EGL_INCLUDE_DIR AND NJ_EGL_LIBRARY)
      add_executable(test_gfx_gles2 tests/test_gfx_gles2.c)
      target_include_directories(test_gfx_gles2 PRIVATE
        ${NJ_EGL_INCLUDE_DIR} ${NJ_GLES2_INCLUDE_DIR})
      target_link_libraries(test_gfx_gles2 PRIVATE nj2me_gles2 ${NJ_EGL_LIBRARY})
      target_compile_options(test_gfx_gles2 PRIVATE -UNDEBUG -Wall -Wextra -Werror)
      add_test(NAME test_gfx_gles2 COMMAND test_gfx_gles2)
      set_tests_properties(test_gfx_gles2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
      add_executable(test_gfx_raster_gles2 tests/test_gfx_raster_gles2.c)
      target_include_directories(test_gfx_raster_gles2 PRIVATE
        ${NJ_EGL_INCLUDE_DIR} ${NJ_GLES2_INCLUDE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core ${CMAKE_CURRENT_SOURCE_DIR}/src/midp)
      target_link_libraries(test_gfx_raster_gles2 PRIVATE nj2me_gles2 ${NJ_EGL_LIBRARY})
      target_link_options(test_gfx_raster_gles2 PRIVATE
        -Wl,--wrap=realloc -Wl,--wrap=glReadPixels -Wl,--wrap=glCreateShader)
      target_compile_options(test_gfx_raster_gles2 PRIVATE -UNDEBUG -Wall -Wextra -Werror)
      add_test(NAME test_gfx_raster_gles2 COMMAND test_gfx_raster_gles2)
      set_tests_properties(test_gfx_raster_gles2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)
      if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gfx_triangles_gles2.c)
        add_executable(test_gfx_triangles_gles2 tests/test_gfx_triangles_gles2.c)
        target_include_directories(test_gfx_triangles_gles2 PRIVATE
          ${NJ_EGL_INCLUDE_DIR} ${NJ_GLES2_INCLUDE_DIR})
        target_compile_options(test_gfx_triangles_gles2 PRIVATE -UNDEBUG -Wall -Wextra -Werror)
        target_link_libraries(test_gfx_triangles_gles2 PRIVATE nj2me_gles2 ${NJ_EGL_LIBRARY})
        add_test(NAME test_gfx_triangles_gles2 COMMAND test_gfx_triangles_gles2)
        set_tests_properties(test_gfx_triangles_gles2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)
      endif()
      # Exercise Android's actual wrapper on host EGL, with private property/log
      # shims. No Android application, device, or system property is involved.
      if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_package(Threads REQUIRED)
        add_executable(test_android_gles2 tests/test_android_gles2.c
          src/port/android/nj_android_gles2.c src/port/gles2/nj_gfx_gles2.c
          src/port/gles2/nj_gl_api.c src/gfx/nj_gfx_triangles.c
          src/gfx/nj_gfx.c src/gfx/nj_gfx_raster.c tests/stub_font.c)
        target_include_directories(test_android_gles2 PRIVATE
          ${CMAKE_CURRENT_SOURCE_DIR}/include
          ${CMAKE_CURRENT_SOURCE_DIR}/src/port/android
          ${CMAKE_CURRENT_SOURCE_DIR}/tests/android_gles2_stubs
          ${NJ_EGL_INCLUDE_DIR} ${NJ_GLES2_INCLUDE_DIR})
        target_compile_definitions(test_android_gles2 PRIVATE
          __ANDROID__=1 NJ_ANDROID_GLES2=1 NJ_ENABLE_GFX_ACCEL=1
          NJ_ANDROID_GLES2_2D_ACCEL=1
          _POSIX_C_SOURCE=200809L
          __system_property_get=nj_android_gles2_test_property_get
          __android_log_print=nj_android_gles2_test_log_print
          __android_log_write=nj_android_gles2_test_log_write)
        target_compile_options(test_android_gles2 PRIVATE -UNDEBUG -Wall -Wextra -Werror)
        foreach(call eglMakeCurrent eglDestroyContext eglGetDisplay eglInitialize
            eglBindAPI eglChooseConfig eglCreatePbufferSurface eglCreateContext
            eglGetCurrentDisplay eglGetCurrentContext eglGetCurrentSurface
            eglGetError eglDestroySurface eglTerminate eglGetProcAddress
            glGetString glGetError)
          target_link_options(test_android_gles2 PRIVATE "-Wl,--wrap=${call}")
        endforeach()
        target_link_libraries(test_android_gles2 PRIVATE
          ${NJ_EGL_LIBRARY} ${NJ_GLES2_LIBRARY} m Threads::Threads)
        add_test(NAME test_android_gles2 COMMAND test_android_gles2)
        set_tests_properties(test_android_gles2 PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
      endif()
    else()
      message(STATUS "EGL development files absent: GLES2 adapter built without EGL test")
    endif()
  endif()
endif()

# Antialiased text, with the rasteriser taken out of the picture.  test_gfx
# above pins the renderer against a stub font; test_ttf later pins the
# TrueType rasteriser.  This one is the third piece - the coverage path those
# two meet in - and it hands the renderer coverage values it chose itself, so
# a wrong pixel here means the renderer is wrong and not the rasteriser.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_font_coverage.c)
  nj_add_test(test_font_coverage tests/test_font_coverage.c)
endif()

# A port can hand the font set its own glyphs instead of shipping a table,
# which is how the Android port drops the built-in CJK face.  This one is
# standalone on purpose: the library is built with NJ_ENABLE_FONT_CJK=1, and
# with the built-in table present a provider is never consulted for a wide
# character - which is precisely the behaviour the test has to observe.  It
# compiles nj_font.c by itself with the table off, so the assertion does not
# depend on how the rest of the build was configured.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fallback_font.c)
  add_executable(test_fallback_font
                 tests/test_fallback_font.c src/gfx/nj_font.c)
  target_compile_definitions(test_fallback_font PRIVATE NJ_ENABLE_FONT_CJK=0)
  target_include_directories(test_fallback_font PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx)
  add_test(NAME test_fallback_font COMMAND test_fallback_font)
  set_tests_properties(test_fallback_font PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# The third piece, and the one that makes the other two mean something: the
# TrueType rasteriser on its own, compared glyph by glyph against FreeType
# through Pillow.  Three things have to hold, and each is a real skip rather
# than a failure: the rasteriser must be compiled in (NJ_ENABLE_TTF), the
# test must exist, and the hand-built fixture faces in tests/fixtures/ttf
# must be on disk (make them with `--target nj_fixtures`, or
# tools/gen_ttf_fixture.py).  The FreeType comparison reports SKIP by itself
# when Pillow is missing; a missing fixture directory is a hard error in the
# test, which would read as a rasteriser defect when nothing was run.
if(NJ_ENABLE_TTF
   AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ttf.c
   AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/ttf)
  nj_add_test(test_hd_font tests/test_hd_font.c)
  nj_add_test(test_ttf tests/test_ttf.c)
  nj_add_test(test_vm_font_data tests/test_vm_font_data.c)
endif()

# ---- audio: what the MIDlet asked for AND what the port received ----
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_audio.c)
  nj_add_test(test_audio tests/test_audio.c ${NJ_FIXTURES}/audiodemo.jar)
endif()

# The AMR decoder under test_audio's feet: frame walking and every speech
# mode, against samples another implementation of the same standard produced.
if(NJ_ENABLE_AMR AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_amr.c)
  nj_add_test(test_amr tests/test_amr.c)
  nj_add_test(test_amr_fallback tests/test_amr_fallback.c)
  if(MSVC)
    set(_amr_assert_flag /UNDEBUG)
  else()
    set(_amr_assert_flag -UNDEBUG)
  endif()
  # Private equations use independent libm oracles and include the decoder
  # directly; do not link another copy through nj2me. Assertions must remain
  # enabled in Release because these tests also execute API calls in them.
  add_executable(test_amr_equations tests/private/test_amr_equations.c
    src/midp/nj_amr_mp4.c)
  target_include_directories(test_amr_equations PRIVATE include src/midp)
  target_compile_features(test_amr_equations PRIVATE c_std_99)
  target_compile_options(test_amr_equations PRIVATE ${_amr_assert_flag})
  if(NOT WIN32)
    target_link_libraries(test_amr_equations PRIVATE m)
  endif()
  if(NJ_SANITIZE)
    target_compile_options(test_amr_equations PRIVATE
      -fsanitize=address,undefined,float-cast-overflow -fno-omit-frame-pointer)
    target_link_options(test_amr_equations PRIVATE
      -fsanitize=address,undefined,float-cast-overflow)
  endif()
  add_test(NAME test_amr_equations COMMAND test_amr_equations)
  if(WIN32)
    add_executable(test_system_amr_windows_mock tests/test_system_amr_windows.c)
    target_include_directories(test_system_amr_windows_mock PRIVATE include tests)
    target_compile_options(test_system_amr_windows_mock PRIVATE ${_amr_assert_flag})
    add_test(NAME test_system_amr_windows_mock COMMAND test_system_amr_windows_mock)
  endif()
  # Exercise native-service ownership, errors and packet boundaries without
  # depending on an installed system codec. These targets supply mock APIs
  # and compile the provider directly, so do not link the runtime provider.
  if(UNIX AND NOT ANDROID)
    foreach(_backend IN ITEMS android apple)
      if(_backend STREQUAL "android")
        set(_test_source tests/test_system_amr.c)
        set(_test_define NJ_SYSTEM_AMR_ANDROID_TEST=1)
      else()
        set(_test_source tests/test_system_amr_apple.c)
        set(_test_define NJ_SYSTEM_AMR_APPLE_TEST=1)
      endif()
      set(_test_target test_system_amr_${_backend}_mock)
      add_executable(${_test_target} ${_test_source}
        src/port/common/nj_system_amr.c)
      target_include_directories(${_test_target} PRIVATE include tests/private)
      target_compile_definitions(${_test_target} PRIVATE
        NJ_ENABLE_SYSTEM_AMR=1 ${_test_define})
      target_compile_features(${_test_target} PRIVATE c_std_11)
      target_compile_options(${_test_target} PRIVATE ${_amr_assert_flag})
      target_link_libraries(${_test_target} PRIVATE ${CMAKE_DL_LIBS})
      if(NJ_SANITIZE)
        target_compile_options(${_test_target} PRIVATE
          -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${_test_target} PRIVATE -fsanitize=address,undefined)
      endif()
      add_test(NAME ${_test_target} COMMAND ${_test_target})
    endforeach()
  endif()
endif()

# The same decoder reached through an MP4/3GP 'samr' track instead of the
# "#!AMR\n" layout: synthetic containers only, including the refusals that
# keep a hand-edited sample table from walking past its mdat.
if(NJ_ENABLE_AMR AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_amr_mp4.c)
  nj_add_test(test_amr_mp4 tests/test_amr_mp4.c)
endif()
