# ---- the formats ----
nj_add_test(test_zip       tests/test_zip.c ${NJ_FIXTURES})
# MIDlet.getAppProperty() values must be trimmed like a real AMS: one corpus
# manifest ships "FeeMode: 0 " and parses the value without a try/catch.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_manifest_props.c)
  nj_add_test(test_manifest_props tests/test_manifest_props.c)
endif()
nj_add_test(test_codec     tests/test_codec.c)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gif.c)
  nj_add_test(test_gif tests/test_gif.c)
endif()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bmp.c)
  nj_add_test(test_bmp tests/test_bmp.c)
endif()

# Malformed class files must produce a clean error, not a crash and not a
# hang.  Small case count so it stays a smoke test; run the tool directly with
# a larger number to fuzz properly.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_classfile.py)
  add_test(NAME fuzz_classfile
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_classfile.py
                   $<TARGET_FILE:nj2me-cli> 24)
  set_tests_properties(fuzz_classfile PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300)
endif()

# Same gate with two mutations per class: multi-locus corruption is what a
# damaged JAR actually looks like.  Small count on purpose; run the tool
# directly (third argument = mutations per case) for a real fuzz session.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_classfile.py)
  add_test(NAME fuzz_classfile_multi
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_classfile.py
                   $<TARGET_FILE:nj2me-cli> 60 2)
  set_tests_properties(fuzz_classfile_multi PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300)
endif()

# ...and with the mutation aimed at any class in the JAR (`all`), because a
# damaged inner class or canvas is as realistic as a damaged MIDlet.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_classfile.py)
  add_test(NAME fuzz_classfile_allclass
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_classfile.py
                   $<TARGET_FILE:nj2me-cli> 60 2 all)
  set_tests_properties(fuzz_classfile_allclass PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300)
endif()

# The container itself must be fuzzed too: a damaged JAR must be rejected by
# the loader, not crash and not hang.  Small count so it stays a smoke test;
# run the tool directly for a real session (see the malformed-JAR note).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_jar.py)
  add_test(NAME fuzz_jar
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_jar.py
                   $<TARGET_FILE:nj2me-cli> 60 2)
  set_tests_properties(fuzz_jar PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300)
endif()

# Media decoders parse untrusted bytes too: a damaged AMR/WAV/MIDI resource
# must come back as an exception or silence, not a crash or a hang.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_media.py)
  add_test(NAME fuzz_media
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_media.py
                   $<TARGET_FILE:nj2me-cli> 60 2)
  set_tests_properties(fuzz_media PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300)
  # Damaging several media entries in one archive must also be handled: a
  # single damaged resource is the easy case.
  add_test(NAME fuzz_media_multi
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/fuzz_media.py
                   $<TARGET_FILE:nj2me-cli> 60 2 7 multi)
  set_tests_properties(fuzz_media_multi PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300)
endif()

# Every nj_field_lookup() must name a field its class declares.  A lookup
# that asks for the wrong descriptor answers NULL, and the native built on
# it then silently does nothing - which is how a Light came to be
# unconstructable and Node.setAlphaFactor() came to set nothing.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_field_descs.py)
  add_test(NAME check_field_descs
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_field_descs.py)
  set_tests_properties(check_field_descs PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 120)
endif()

# The JSR 184 API surface is enumerated in tools/data/m3g-api-1.1.txt and
# compared with what src/midp/nj_lib_m3g.c declares; the audit exits non-zero
# for the first member that is missing, so this test is what keeps "the whole
# package is implemented" true.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/m3g_api_audit.py)
  add_test(NAME check_m3g_api
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/m3g_api_audit.py)
  set_tests_properties(check_m3g_api PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 120)
endif()
# The core API audit: every CLDC 1.1 / MIDP 2.0 member the reference declares
# has to resolve in this runtime's own tables, or be listed as an accepted
# gap in tools/data/api-allow.txt.  A missing member is not a link error at
# run time - it is a NoSuchMethodError the title hits later.
add_test(NAME check_api_audit
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/api_audit.py)
# Every shared runtime source in the desktop build must also be in the
# hand-written ESP-IDF source list.  That list went stale when the avcodec
# split, the datagram connection and the PIM/Samsung modules landed: the
# ESP32-S3 image stopped linking and nobody noticed until it was rebuilt.
add_test(NAME check_port_sources
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_port_sources.py)
# The runtime version is repeated in CMake, the public header, libretro
# metadata and every Android manifest.  Android also compares versionCode as
# an integer, where deleting dots would make 0.6.0 (60) older than 0.5.68.
add_test(NAME check_release_version
         COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_release_version.py)
# The audit is a text pass over every source unit and takes ~50 s on an idle
# machine; under a loaded one it crossed the old 120 s ceiling and failed a
# whole suite run as a timeout.  300 s leaves room to spare without hiding a
# hang.
set_tests_properties(check_api_audit PROPERTIES
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 300)

# The static member-level audit: every Methodref in the corpus has to resolve
# against the runtime's own builtin tables (dumped by the CLI), except the
# title-side patched-ABI cases listed in tools/api_member_allowlist.txt.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_vendor_members.py)
  add_test(NAME check_vendor_members
           COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_vendor_members.py
                   --bin $<TARGET_FILE:nj2me-cli>
                   --allow ${CMAKE_CURRENT_SOURCE_DIR}/tools/api_member_allowlist.txt)
  set_tests_properties(check_vendor_members PROPERTIES
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} TIMEOUT 900)
endif()

# ... and the surface has to behave, not merely exist.  M3GDemo calls every
# API area and prints one summary line; check_m3gdemo.sh asserts it.
add_test(NAME check_m3gdemo
         COMMAND ${CMAKE_COMMAND} -E env
                 NJ_BIN=$<TARGET_FILE:nj2me-cli>
                 ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_m3gdemo.sh
                 ${NJ_FIXTURES}/m3gdemo.jar)

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_consts.c)
  nj_add_test(test_consts tests/test_consts.c
              ${NJ_FIXTURES}/constdemo.expected)
endif()

# The class/field memo is an optimisation with a correctness shadow: a hit
# is only taken when the names still match.  test_lookup_cache pins that,
# the per-VM reset and the counters a benchmark reads.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lookup_cache.c)
  nj_add_test(test_lookup_cache tests/test_lookup_cache.c)
endif()

# Only when the two downloaded titles are actually there: NJ_FIXTURES_FETCH_GAMES
# is off by default, and a test whose fixture is missing fails for a reason
# that has nothing to do with the emulator.  A gate that is red on a plain
# build is worse than no gate - it teaches people to ignore it.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_poke.c AND
   EXISTS ${NJ_FIXTURES}/slimevolley.jar AND EXISTS ${NJ_FIXTURES}/game15.jar)
  nj_add_test(test_poke tests/test_poke.c
              ${NJ_FIXTURES}/slimevolley.jar ${NJ_FIXTURES}/game15.jar)
endif()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fs.c)
  nj_add_test(test_fs tests/test_fs.c ${NJ_FIXTURES}/fsdemo.jar)
endif()

# The other half of the filesystem story: test_fs brings its own port and
# proves the runtime's path rules, this one uses the headless port and proves
# that a MIDlet's saves are observable from outside it.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_headless_fs.c)
  nj_add_test(test_headless_fs tests/test_headless_fs.c
              ${NJ_FIXTURES}/gamedemo.jar)
endif()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_port_code.c)
  nj_add_test(test_port_code tests/test_port_code.c)
endif()

# The rule that decides whether the box a port detected is a canvas at all.
# It needs no fixture and no port: it is a table and a distance, which is why
# it lives in core rather than inside the Android blit that uses it.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_detect.c)
  nj_add_test(test_detect tests/test_detect.c)
  nj_add_test(test_speed tests/test_speed.c)
  nj_add_test(test_timer tests/test_timer.c)
  nj_add_test(test_timer_fairness tests/test_timer_fairness.c)
  nj_add_test(test_thread_lifecycle tests/test_thread_lifecycle.c)
  nj_add_test(test_monitor_compat tests/test_monitor_compat.c)
endif()

# Save state / restore state: runs the fielddemo fixture in one VM, saves it
# mid-run and resumes it in a second VM in the same process.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_save.c)
  nj_add_test(test_save tests/test_save.c)
  nj_add_test(test_save_m3g_depth tests/test_save_m3g_depth.c)
  nj_add_test(test_save_rms_enumeration tests/test_save_rms_enumeration.c)
  nj_add_test(test_save_form_scroll tests/test_save_form_scroll.c)
endif()

# The desktop client, headlessly: a JAR's name and icon, the settings file,
# and the library model's keys and hit-testing are all plain C, so they are
# tested without a window or a display.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_client_config.c)
  nj_add_test(test_client_config tests/test_client_config.c)
endif()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_library.c)
  nj_add_test(test_library tests/test_library.c)
endif()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_client_ui.c)
  nj_add_test(test_client_ui tests/test_client_ui.c)
  # The launcher model checks use a corpus CJK row; tests/games is not part
  # of the repository, so return 77 (skip) in a clean checkout.
  set_tests_properties(test_client_ui PROPERTIES SKIP_RETURN_CODE 77)
endif()
# A drop is only accepted when the file is a JAR with a MIDlet in it; the
# port validates it so a stray file can never end a running game.
if(SDL2_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_port_drop.c)
  nj_add_test(test_port_drop tests/test_port_drop.c)
  # The port is SDL2's window: the drop test pushes an SDL_DROPFILE through
  # the real event queue, so it needs the same headers and library the port
  # itself was built against (nj2me's copy is PRIVATE).
  target_include_directories(test_port_drop PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(test_port_drop PRIVATE ${SDL2_LIBRARIES})
endif()

# Remappable game keys and the display knobs the desktop settings reach: the
# lookup is exercised without video events, then once through a real
# SDL_KEYDOWN so the event path is not a second, untested mapping.
if(SDL2_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_port_binds.c)
  nj_add_test(test_port_binds tests/test_port_binds.c)
  target_include_directories(test_port_binds PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(test_port_binds PRIVATE ${SDL2_LIBRARIES})
endif()

if(UNIX AND SDL2_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sdl2_dpi.c)
  nj_add_test(test_sdl2_dpi tests/test_sdl2_dpi.c)
  target_include_directories(test_sdl2_dpi PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(test_sdl2_dpi PRIVATE ${SDL2_LIBRARIES})
endif()

if(SDL2_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_port_gamepad.c)
  nj_add_test(test_port_gamepad tests/test_port_gamepad.c)
  target_include_directories(test_port_gamepad PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(test_port_gamepad PRIVATE ${SDL2_LIBRARIES})
endif()

# Multidimensional arrays through real bytecode: tests/arrays/ArrayDims.java
# builds int[3][7], int[2][4][5] and a ragged table, and the C side only reads
# the static method's result.  The class bytes are checked in, so no Java
# toolchain is needed here.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_arrays.c)
  nj_add_test(test_arrays tests/test_arrays.c)
  target_include_directories(test_arrays PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/tests)
endif()

foreach(extra_test test_font_png test_jpeg test_lcdui test_form_scroll test_imageitem_alttext test_display_serially test_gamecanvas_flush test_canvas_direct test_game test_lib
                    test_ioapi test_resolution test_sax test_rms test_rms_enumeration
                    test_rms_lookup test_run_archive
                    test_nokia_sound test_nokia_touch test_datagram test_bluetooth_property
                    test_pki test_m2g)
  if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/${extra_test}.c)
    nj_add_test(${extra_test} tests/${extra_test}.c)
  endif()
endforeach()

if(NJ_ENABLE_M3G)
  nj_add_test(test_m3g_load_memory tests/test_m3g_load_memory.c)
  nj_add_test(test_m3g_skin_refs tests/test_m3g_skin_refs.c)
endif()
