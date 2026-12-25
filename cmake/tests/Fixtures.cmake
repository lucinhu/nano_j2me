if(NJ_ENABLE_FSR2)
  add_executable(test_fsr2 tests/test_fsr2.c)
  target_link_libraries(test_fsr2 PRIVATE nj_fsr2_backend)
  add_test(NAME test_fsr2 COMMAND test_fsr2)
  set_tests_properties(test_fsr2 PROPERTIES SKIP_RETURN_CODE 77)
  # The shaders target Vulkan 1.1 and the backend keeps a 1.1 device path for
  # drivers that never report 1.2; run the same frames through it.
  add_test(NAME test_fsr2_vulkan11 COMMAND test_fsr2)
  set_tests_properties(test_fsr2_vulkan11 PROPERTIES
    SKIP_RETURN_CODE 77
    ENVIRONMENT "NJ_FSR2_FORCE_11=1")
endif()

# ---- fixtures the tests need, generated at build time ----
#
# PICK THE INTERPRETER THAT ACTUALLY HAS PILLOW, not merely the first one on
# PATH.  A pyenv/user python3 without Pillow is extremely common, and
# "pip install Pillow" is not something a build system gets to demand - while
# the system python usually already has it.  gen_fixtures.py needs nothing but
# the standard library, so it can always run; the PNG and JPEG fixture
# generators do need Pillow.
set(NJ_FIXTURES ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)

set(NJ_PYTHON_CANDIDATES "")
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  list(APPEND NJ_PYTHON_CANDIDATES ${Python3_EXECUTABLE})
endif()
list(APPEND NJ_PYTHON_CANDIDATES
     /usr/bin/python3 /usr/local/bin/python3 python3)

set(NJ_PYTHON "${Python3_EXECUTABLE}")
set(NJ_PYTHON_PIL "")
foreach(candidate IN LISTS NJ_PYTHON_CANDIDATES)
  if(NOT candidate)
    continue()
  endif()
  if(NOT NJ_PYTHON)
    set(NJ_PYTHON "${candidate}")
  endif()
  execute_process(
    COMMAND ${candidate} -c "import PIL"
    RESULT_VARIABLE _pil_rc OUTPUT_QUIET ERROR_QUIET)
  if(_pil_rc EQUAL 0)
    set(NJ_PYTHON_PIL "${candidate}")
    break()
  endif()
endforeach()

if(NJ_PYTHON_PIL)
  message(STATUS "fixture generator python: ${NJ_PYTHON_PIL} (Pillow found)")
else()
  message(WARNING
    "no python3 with Pillow was found; the PNG and JPEG fixture generators "
    "will be skipped and their tests will fail.  Install Pillow, or run "
    "those generators by hand into tests/fixtures/.")
endif()

add_custom_target(nj_fixtures
  COMMAND ${CMAKE_COMMAND} -E make_directory ${NJ_FIXTURES}
  COMMENT "Generating test fixtures")
if(NJ_PYTHON)
  add_custom_command(TARGET nj_fixtures POST_BUILD
    COMMAND ${NJ_PYTHON}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/gen_fixtures.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "zip/deflate fixtures")
endif()
# Every tests/gen_*.py is a fixture generator.  Globbing rather than listing
# them means a new test module that needs assets only has to add its
# generator, not edit the build.
# The JAR fixtures need a JDK; the C tests that use them are skipped
# without one, so this is only registered when javac is present.
find_program(NJ_JAVAC javac)
if(NJ_JAVAC)
  add_custom_command(TARGET nj_fixtures POST_BUILD
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_keys_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_blockdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_staticdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_loopdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_latedemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_fsorder_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_hangdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_sizedemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_utfdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_encdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_devicedemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_waitdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_lockdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_timerdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_fielddemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_cvdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_flatdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_excdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_paintthrow_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_clipdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_m3gdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_boxdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_repaintdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_slowpaint_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_yielddemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_flashdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_alphademo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_arrcls_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_keychardemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_savedgfx_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_flushdemo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_multitouch_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_nokiademo_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_location_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_nokiaext_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_canvasitem_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_siemens_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_sizeorder_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_classinit_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_sprint_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_texteditor_jar.sh
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_fullcn_jar.sh
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "keysdemo.jar, blockdemo.jar (input-effect fixtures)")
endif()
file(GLOB NJ_FIXTURE_GENERATORS
     ${CMAKE_CURRENT_SOURCE_DIR}/tests/gen_*.py)
foreach(gen IN LISTS NJ_FIXTURE_GENERATORS)
  get_filename_component(gen_name ${gen} NAME_WE)
  if(gen_name STREQUAL "gen_fixtures")
    continue()   # already run above; needs no Pillow
  endif()
  if(NJ_PYTHON_PIL)
    add_custom_command(TARGET nj_fixtures POST_BUILD
      COMMAND ${NJ_PYTHON_PIL} ${gen}
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
      COMMENT "${gen_name}")
  endif()
endforeach()

# Generators that need no third-party module can always run.
if(NJ_PYTHON)
  foreach(gen IN LISTS NJ_FIXTURE_GENERATORS)
    get_filename_component(gen_name ${gen} NAME_WE)
    if(gen_name STREQUAL "gen_lcdui_fixture" AND NOT NJ_PYTHON_PIL)
      add_custom_command(TARGET nj_fixtures POST_BUILD
        COMMAND ${NJ_PYTHON} ${gen}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        COMMENT "${gen_name}")
    endif()
  endforeach()
endif()
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_hello_jar.sh
  COMMENT "VM-core MIDlet fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_game_jar.sh
  COMMENT "full-game MIDlet fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_audio_jar.sh
  COMMENT "audio MIDlet fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_images_jar.sh
  COMMENT "JPEG/GIF decoder MIDlet fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_movie_jar.sh
  COMMENT "MPEG-4 video Player MIDlet fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_fs_jar.sh
  COMMENT "JSR 75 MIDlet fixture")
# Two real third-party titles, built into the FIXTURE directory as well as the
# corpus one, because test_poke drives them and a test cannot depend on a
# gitignored directory that may not exist.
# These two FETCH FROM THE NETWORK, which is why they are behind their own
# switch: a build that silently needs GitHub is a build that fails on a plane.
if(NJ_FIXTURES_FETCH_GAMES)
  add_custom_command(TARGET nj_fixtures POST_BUILD
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_slimevolley_jar.sh
            ${NJ_FIXTURES}/slimevolley.jar
    COMMENT "Slime Volleyball fixture (downloaded)")
  add_custom_command(TARGET nj_fixtures POST_BUILD
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_game15_jar.sh
            ${NJ_FIXTURES}/game15.jar
    COMMENT "15-puzzle fixture (downloaded)")
endif()
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_const_jar.sh
  COMMENT "stub constant fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_sensor_jar.sh
  COMMENT "JSR 256 sensor fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_socket_jar.sh
  COMMENT "SocketConnection fixture")
add_custom_command(TARGET nj_fixtures POST_BUILD
  COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/make_bt_jar.sh
  COMMENT "javax.bluetooth fixture")
# The TrueType fixtures are hand-built by a script (there is no system font
# we could legally check in): deterministic, so re-running is a no-op.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_ttf_fixture.py)
  add_custom_command(TARGET nj_fixtures POST_BUILD
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_ttf_fixture.py
    COMMENT "TrueType rasteriser fixtures")
endif()

# A test that fails with the command to fix it, rather than 25 tests failing
# one at a time with "cannot open tests/fixtures/...".  The fixtures are
# gitignored build inputs, so a fresh clone has none.
add_test(NAME fixtures_present
         COMMAND ${CMAKE_COMMAND}
                 -DFIX=${NJ_FIXTURES}
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_fixtures.cmake)
set_tests_properties(fixtures_present PROPERTIES
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# The Android port's plain-Java decisions on a desktop JVM: the keypad's
# press semantics (a keycap presses with the touch that lands on it, releases
# when the finger slides off) and the name a game is shown under (the
# MIDlet's own name, not the file's).  A JDK is the whole requirement - no
# SDK, no device - so this runs wherever the tests do.
if(NJ_JAVAC)
  add_test(NAME check_android_java
           COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_android_java.sh)
  set_tests_properties(check_android_java PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 180)
endif()

if(NJ_POSIX_NETWORK_ENABLED AND NJ_BUILD_SDL2 AND SDL2_FOUND AND NJ_PYTHON)
  add_executable(test_posix_network tests/test_posix_network.c)
  target_link_libraries(test_posix_network PRIVATE nj2me)
  add_test(NAME test_posix_network
    COMMAND ${NJ_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_posix_network.py
            $<TARGET_FILE:test_posix_network>)
  set_tests_properties(test_posix_network PROPERTIES TIMEOUT 25 SKIP_RETURN_CODE 77)
endif()
