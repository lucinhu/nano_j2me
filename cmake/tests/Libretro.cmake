# ---------------------------------------------------------------------
# The libretro core is exercised through its real ABI: the mock frontend in
# tests/test_libretro_frontend.c dlopen()s the shared object, plays the part of
# RetroArch, and asserts on what the core reported, drew and played.
# tools/check_libretro_frontend.sh compiles it (with the same CFLAGS a frontend
# would use) and runs the matrix; the target below only exists so a compile
# error is a build error, not a mysterious test failure.
# ---------------------------------------------------------------------
if(NJ_BUILD_TESTS AND NJ_BUILD_LIBRETRO AND UNIX
   AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_libretro_frontend.c)
  add_executable(test_libretro_frontend tests/test_libretro_frontend.c)
  target_include_directories(test_libretro_frontend PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/port/libretro)
  target_link_libraries(test_libretro_frontend PRIVATE ${CMAKE_DL_LIBS})
  if(NJ_SANITIZE)
    # The core .so is instrumented; the executable that dlopen()s it must link
    # the same sanitizer runtime or ASan refuses to start.
    target_compile_options(test_libretro_frontend PRIVATE
      -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_libretro_frontend PRIVATE
      -fsanitize=address,undefined)
  endif()

  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_frontend.sh)
    # The harness executable dlopen()s the core.  When the core is built with
    # -DNJ_SANITIZE=ON the harness must be built with the same flags: an
    # ASan-instrumented .so can only be loaded by a process whose ASan runtime
    # came first, and a plain executable would fail with "ASan runtime does not
    # come first in initial library list".
    if(NJ_SANITIZE)
      set(NJ_HARNESS_CFLAGS "-fsanitize=address,undefined -fno-omit-frame-pointer")
    else()
      set(NJ_HARNESS_CFLAGS "")
    endif()
    add_test(NAME test_libretro_frontend
             COMMAND ${CMAKE_COMMAND} -E env
                     CORE=$<TARGET_FILE:nano_j2me_libretro>
                     "HARNESS_CFLAGS=${NJ_HARNESS_CFLAGS}"
                     ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_frontend.sh)
    set_tests_properties(test_libretro_frontend PROPERTIES
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
      TIMEOUT 300)
  endif()

  if(NJ_PYTHON)
    add_test(NAME check_libretro_devices
      COMMAND ${NJ_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_devices.py
              $<TARGET_FILE:test_libretro_frontend> $<TARGET_FILE:nano_j2me_libretro>)
    set_tests_properties(check_libretro_devices PROPERTIES
      SKIP_RETURN_CODE 77 TIMEOUT 180 ENVIRONMENT "NJ_REQUIRE_NETWORK=$<BOOL:${NJ_POSIX_NETWORK_ENABLED}>")
  endif()
  if(NJ_LIBRETRO_BLUEZ AND TARGET PkgConfig::NJ_BLUEZ)
    add_executable(test_libretro_bluez tests/test_libretro_bluez.c)
    target_link_libraries(test_libretro_bluez PRIVATE nj2me PkgConfig::NJ_BLUEZ)
    add_test(NAME test_libretro_bluez COMMAND test_libretro_bluez)
  endif()

  # Two-finger conformance through the real core ABI: the harness reports
  # RETRO_DEVICE_ID_POINTER_COUNT=2 with independent per-index coordinates, and
  # the fixture (tests/multitouchdemo) must see both ids reach the Java
  # listener while the MIDP Canvas pointer stays with the first finger.
  add_test(NAME check_libretro_multitouch
           COMMAND $<TARGET_FILE:test_libretro_frontend>
                   --core $<TARGET_FILE:nano_j2me_libretro>
                   --jar ${NJ_FIXTURES}/multitouchdemo.jar
                   --frames 90
                   --multitouch-check)
  set_tests_properties(check_libretro_multitouch PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    TIMEOUT 120)

  # Deterministic timing (replay/netplay baseline): the fixed 60 Hz virtual
  # clock plus counter-seeded default Random instances must make two identical
  # runs present byte-identical frames.
  add_test(NAME check_libretro_determinism
           COMMAND ${CMAKE_COMMAND} -E env
                   CORE=$<TARGET_FILE:nano_j2me_libretro>
                   HARNESS=$<TARGET_FILE:test_libretro_frontend>
                   JAR=${NJ_FIXTURES}/alphademo.jar
                   FRAMES=60
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_determinism.sh)
  set_tests_properties(check_libretro_determinism PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    TIMEOUT 180)

  # retro_cheat_set() patches the SYSTEM_RAM arena window and re-applies the
  # bytes every frame; disabled/malformed codes must not touch memory.
  add_test(NAME check_libretro_cheat
           COMMAND $<TARGET_FILE:test_libretro_frontend>
                   --core $<TARGET_FILE:nano_j2me_libretro>
                   --jar ${NJ_FIXTURES}/loopdemo.jar
                   --frames 20
                   --pace-us 16667
                   --cheat-check)
  set_tests_properties(check_libretro_cheat PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    TIMEOUT 120)

  # A paint() that spans many scheduler quanta must finish inside the first
  # few retro_run() calls instead of advancing one quantum per frame.
  add_test(NAME check_libretro_slowpaint
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_slowpaint.sh
                   $<TARGET_FILE:test_libretro_frontend>
                   $<TARGET_FILE:nano_j2me_libretro>
                   ${NJ_FIXTURES}/slowpaintdemo.jar)
  set_tests_properties(check_libretro_slowpaint PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    TIMEOUT 120)

  # A real 3D title driven past its menu by the corpus key script: the core
  # must present an animated, non-black M3G scene.  Skips (77) when the
  # gitignored tests/games corpus is absent.
  add_test(NAME check_libretro_3d_keys
           COMMAND ${CMAKE_COMMAND} -E env
                   HARNESS=$<TARGET_FILE:test_libretro_frontend>
                   CORE=$<TARGET_FILE:nano_j2me_libretro>
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_3d_keys.sh)
  set_tests_properties(check_libretro_3d_keys PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    TIMEOUT 240
    SKIP_RETURN_CODE 77)
endif()

# The prepared upstream submission bundle is checked without network access:
# the .info copies must be byte-identical, the recorded upstream base plus the
# libretro-super and libretro/docs update patches must reproduce both submitted
# files, and the clone check accepts either base or merged upstream files.
# Validate release artifacts with --dist DIR when packaging them. Local
# artifacts from older builds are independent of this source checkout.
if(UNIX AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_submission_bundle.sh)
  add_test(NAME check_libretro_submission_bundle
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_submission_bundle.sh --source-only)
  set_tests_properties(check_libretro_submission_bundle PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    TIMEOUT 120)
  add_test(NAME check_libretro_bundle_clones
           COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/check_libretro_bundle_clones.sh)
  set_tests_properties(check_libretro_bundle_clones PROPERTIES
    SKIP_RETURN_CODE 77 TIMEOUT 30)
endif()

# The upstream library page is the user manual for the core options.  A key
# registered in lr_options[] but missing from docs/libretro/upstream/
# nano_j2me.md is an undocumented option in the submitted material.
if(NJ_PYTHON AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_option_docs.py)
  add_test(NAME check_libretro_option_docs
           COMMAND ${NJ_PYTHON}
                   ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_libretro_option_docs.py)
  set_tests_properties(check_libretro_option_docs PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    TIMEOUT 60)
endif()
