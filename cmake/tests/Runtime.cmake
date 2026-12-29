# ---- helper: one test executable, linked against the runtime ----
function(nj_add_test name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE nj2me)
  # Tests are deliberately white-box: several of them drive the builtin
  # class tables and the MIDP-internal contract directly, which is the only
  # way to assert on things the public API does not expose.
  target_include_directories(${name} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/midp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gfx)
  # NOT a dependency of the default build.  Fixtures are data: they are
  # generated once, explicitly, with `--target fixtures`, and a plain build
  # stays a compile.  Set NJ_GENERATE_FIXTURES=ON to go back to the old
  # behaviour where every build regenerated them.
  if(NJ_GENERATE_FIXTURES)
    add_dependencies(${name} nj_fixtures)
  endif()
  if(ARGC GREATER 2)
    add_test(NAME ${name} COMMAND ${name} ${ARGN})
  else()
    add_test(NAME ${name} COMMAND ${name})
  endif()
  # Tests reference tests/fixtures/... relatively, and ctest runs from the
  # build directory by default.
  set_tests_properties(${name} PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

# Encoders run on every host; native calls require a matching architecture.
nj_add_test(test_jit tests/test_jit.c)
nj_add_test(test_interp_leaf tests/test_interp_leaf.c)
if(NJ_ENABLE_JIT)
  # Respect the deployment ISA here. Separate matrix scripts enable other
  # extensions only inside a suitable native execution harness.
  nj_add_test(test_jit_rv32 tests/test_jit_rv32.c)
  target_compile_features(test_jit_rv32 PRIVATE c_std_11)
  nj_add_test(test_jit_arm64 tests/test_jit_arm64.c)
  target_compile_features(test_jit_arm64 PRIVATE c_std_11)
  nj_add_test(test_jit_x86_64 tests/test_jit_x86_64.c)
  target_compile_features(test_jit_x86_64 PRIVATE c_std_11)
  nj_add_test(test_jit_mips32 tests/test_jit_mips32.c)
  target_compile_features(test_jit_mips32 PRIVATE c_std_11)
  add_executable(test_jit_perf tests/test_jit_perf.c)
  target_link_libraries(test_jit_perf PRIVATE nj2me)
  target_compile_features(test_jit_perf PRIVATE c_std_11)
  target_compile_definitions(test_jit_perf PRIVATE
    NJ_TEST_JIT_PERF_JAR="${NJ_FIXTURES}/jitperf.jar")
  # Generate explicitly with tools/check_jit_perf.sh --build-fixture-only.
  # A missing fixture must not turn an ordinary source build into a JDK job.
  if(EXISTS "${NJ_FIXTURES}/jitperf.jar")
    add_test(NAME test_jit_perf COMMAND test_jit_perf)
    set_tests_properties(test_jit_perf PROPERTIES SKIP_RETURN_CODE 77)
  endif()
endif()

# ---- the memory contract and the class library ----
nj_add_test(test_lifecycle tests/test_lifecycle.c)
nj_add_test(test_heap_bounds tests/test_heap_bounds.c)
nj_add_test(test_cheat tests/test_cheat.c)
nj_add_test(test_heap_growth tests/test_heap_growth.c)
nj_add_test(test_string_intern tests/test_string_intern.c)
nj_add_test(test_util tests/test_util.c)
nj_add_test(test_math_edges tests/test_math_edges.c)
nj_add_test(test_arraycopy tests/test_arraycopy.c)
nj_add_test(test_image_loop tests/test_image_loop.c)
nj_add_test(test_reflect tests/test_reflect.c)
nj_add_test(test_random_bounds tests/test_random_bounds.c)
nj_add_test(test_random_dispatch tests/test_random_dispatch.c)
nj_add_test(test_text_input tests/test_text_input.c)
if(SDL2_FOUND)
  target_include_directories(test_text_input PRIVATE ${SDL2_INCLUDE_DIRS})
endif()
# Every method a C-implemented class declares must have a native behind it.
# Three such bindings were missing and each one only surfaced when a real
# game called it; this walks the whole class library instead of waiting.
nj_add_test(test_natives   tests/test_natives.c)
nj_add_test(test_m3g       tests/test_m3g.c)
nj_add_test(test_m3g_targets tests/test_m3g_targets.c)
if(NJ_ENABLE_M3G)
  nj_add_test(test_m3g_hd tests/test_m3g_hd.c)
  if(NJ_ENABLE_VULKAN)
    add_test(NAME test_m3g_hd_vulkan COMMAND test_m3g_hd vulkan)
    set_tests_properties(test_m3g_hd_vulkan PROPERTIES SKIP_RETURN_CODE 77)
  endif()
  if(NJ_BUILD_GLES2_ACCEL AND NJ_BUILD_SDL2 AND SDL2_FOUND)
    target_compile_definitions(test_m3g_hd PRIVATE NJ_TEST_HD_GLES2=1)
    add_test(NAME test_m3g_hd_gles2 COMMAND test_m3g_hd gles2)
    set_tests_properties(test_m3g_hd_gles2 PROPERTIES SKIP_RETURN_CODE 77
      ENVIRONMENT "SDL_VIDEODRIVER=offscreen;SDL_AUDIODRIVER=dummy")
  endif()
endif()
if(NJ_ENABLE_M3G AND NJ_ENABLE_FSR2 AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  nj_add_test(test_m3g_temporal tests/test_m3g_temporal.c)
  target_link_options(test_m3g_temporal PRIVATE -Wl,--wrap=nj_fsr2_dispatch)
  set_tests_properties(test_m3g_temporal PROPERTIES SKIP_RETURN_CODE 77)
endif()
if(NJ_ENABLE_VULKAN)
  nj_add_test(test_gfx_vulkan tests/test_gfx_vulkan.c)
  set_tests_properties(test_gfx_vulkan PROPERTIES SKIP_RETURN_CODE 77)
endif()
nj_add_test(test_m3g_accel tests/test_m3g_accel.c)
nj_add_test(test_m3g_triangles tests/test_m3g_triangles.c)
add_executable(test_gfx_triangles tests/test_gfx_triangles.c src/gfx/nj_gfx_triangles.c)
target_include_directories(test_gfx_triangles PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(test_gfx_triangles PRIVATE -UNDEBUG -Wall -Wextra -Werror)
target_link_libraries(test_gfx_triangles PRIVATE m)
add_test(NAME test_gfx_triangles COMMAND test_gfx_triangles)
if(UNIX)
  find_package(Threads REQUIRED)
  nj_add_test(test_m3g_parallel tests/test_m3g_parallel.c)
  target_link_libraries(test_m3g_parallel PRIVATE Threads::Threads)
endif()
nj_add_test(test_m3g_depth tests/test_m3g_depth.c)
nj_add_test(test_m3g_depth_iterator tests/test_m3g_depth_iterator.c)
nj_add_test(test_m3g_pixels tests/test_m3g_pixels.c)
nj_add_test(test_m3g_fixed tests/test_m3g_fixed.c)
nj_add_test(test_m3g_depth_compare tests/test_m3g_depth_compare.c)
nj_add_test(test_m3g_projection_depth tests/test_m3g_projection_depth.c)
nj_add_test(test_m3g_alpha tests/test_m3g_alpha.c)
nj_add_test(test_m3g_references tests/test_m3g_references.c)
nj_add_test(test_mascot    tests/test_mascot.c)
nj_add_test(test_mascot_scene tests/test_mascot_scene.c)
nj_add_test(test_mascot_model tests/test_mascot_model.c)
nj_add_test(test_mascot_anim  tests/test_mascot_anim.c)
nj_add_test(test_mascot_raster tests/test_mascot_raster.c)
nj_add_test(test_mascot_accel tests/test_mascot_accel.c)
nj_add_test(test_png tests/test_png.c)
nj_add_test(test_png_memory tests/test_png_memory.c)
nj_add_test(test_mascot_commands tests/test_mascot_commands.c)
nj_add_test(test_string    tests/test_string.c)
nj_add_test(test_m3g_file tests/test_m3g_file.c)

# The container probe as a command line tool, so tools/check_m3g_reals.sh can
# run it over the .m3g files the collected games ship.  A unit test encodes the
# format and therefore cannot catch the format being written down wrongly.
add_executable(nj_m3g_probe tests/probe_m3g.c)
target_link_libraries(nj_m3g_probe PRIVATE nj2me)
# The probe inflates real sections, so it needs zlib.  The runtime does not:
# decompression belongs behind a port hook there, and this is a host tool.
find_package(ZLIB)
if(ZLIB_FOUND)
target_link_libraries(nj_m3g_probe PRIVATE ZLIB::ZLIB)
else()
message(WARNING "no zlib: nj_m3g_probe cannot inflate compressed .m3g sections")
endif()
nj_add_test(test_wireless tests/test_wireless.c)
# JSR 75 security types: HttpsConnection / SecurityInfo / SecureConnection /
# pki.Certificate, and the http-vs-https instanceof answer.
nj_add_test(test_https tests/test_https.c)
nj_add_test(test_socket_api tests/test_socket_api.c)
