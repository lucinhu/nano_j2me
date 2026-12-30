# =====================================================================
#  nano_j2me - build
#
#  Build:
#
#      cmake -S . -B build -G Ninja
#      cmake --build build                    # compiles; nothing else
#
#  Test (the fixture step is separate on purpose - see NJ_GENERATE_FIXTURES):
#
#      cmake --build build --target nj_fixtures   # once, needs a JDK + Pillow
#      ctest --test-dir build --output-on-failure
#
#  Everything below is either that default or a documented opt-out.  The
#  runtime has no dependencies; SDL2 is the only thing even looked for, and
#  its absence only disables the desktop window (the headless port is always
#  built and is what the tests use).
# =====================================================================
cmake_minimum_required(VERSION 3.16)
project(nano_j2me VERSION 0.6.4 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
               Debug Release RelWithDebInfo MinSizeRel)
endif()

include(GNUInstallDirs)

# ---------------------------------------------------------------------
# Options.  All default to "the useful thing".
# ---------------------------------------------------------------------
option(NJ_BUILD_TESTS    "Build the test suite"             ON)
option(NJ_GENERATE_FIXTURES
       "Generate test fixtures as part of the build.  OFF by default: they are
test DATA, they need a JDK and Pillow, and generating them on every build turns
'cmake --build' into a multi-second job that has nothing to do with compiling.
Run it once with: cmake --build build --target fixtures" OFF)
option(NJ_FIXTURES_FETCH_GAMES
       "Let the fixture step download third-party games from the network.  OFF
by default because a build should not depend on GitHub being reachable; the
tests that need those titles skip themselves when they are absent." OFF)
option(NJ_BUILD_CLI      "Build the command-line runner"    ON)
option(NJ_BUILD_LIBRETRO "Build the libretro core for RetroArch" ON)
option(NJ_BUILD_SDL2     "Build the SDL2 desktop port"      ON)
option(NJ_BUILD_EMBEDDED_PORTS
       "Also compile the Android and ESP32 port sources (they stub themselves \
outside their own platform, so this costs a compile and nothing else)" ON)
option(NJ_BUILD_GLES2_ACCEL
       "Build the optional port-side GLES2 backend (requires NJ_ENABLE_GFX_ACCEL=1)" OFF)
option(NJ_BUILD_LIBRETRO_HW "Enable optional proc-loaded libretro hardware rendering" OFF)
if(NJ_BUILD_LIBRETRO_HW AND (NOT NJ_BUILD_LIBRETRO OR NOT NJ_BUILD_GLES2_ACCEL))
  message(FATAL_ERROR "NJ_BUILD_LIBRETRO_HW requires NJ_BUILD_LIBRETRO and NJ_BUILD_GLES2_ACCEL")
endif()
option(NJ_WERROR         "Treat warnings as errors"         OFF)
option(NJ_SANITIZE       "Build with ASan + UBSan"          OFF)

# ---------------------------------------------------------------------
# The Emscripten / WASM browser port.
#
# It is built by the Emscripten toolchain (see tools/build_web.sh) and only
# makes sense there: the browser module is an ES module plus a .wasm file,
# with a single-threaded runner pumped from requestAnimationFrame.  The
# toolchain cannot build the desktop shell, the libretro core, the tests or
# the reference headless port (that one commits JIT code through
# __builtin___clear_cache, which wasm does not have), so those targets are
# forced off on Emscripten instead of failing in the middle of a build.
# ---------------------------------------------------------------------
if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  set(_NJ_WEB_DEFAULT ON)
  set(_NJ_FORCED_OFF_MSG "forced off for the Emscripten/WASM build")
  set(NJ_BUILD_TESTS OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_GENERATE_FIXTURES OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_FIXTURES_FETCH_GAMES OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_BUILD_CLI OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_BUILD_LIBRETRO OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_BUILD_SDL2 OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_BUILD_EMBEDDED_PORTS OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_BUILD_POSIX_NETWORK OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_BUILD_LIBRETRO_HW OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_BUILD_GLES2_ACCEL OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
  set(NJ_SANITIZE OFF CACHE BOOL "${_NJ_FORCED_OFF_MSG}" FORCE)
else()
  set(_NJ_WEB_DEFAULT OFF)
endif()
option(NJ_BUILD_WEB "Build the Emscripten/WASM browser port (requires emcmake)" ${_NJ_WEB_DEFAULT})
if(NJ_BUILD_WEB AND NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  message(FATAL_ERROR
    "NJ_BUILD_WEB=ON requires the Emscripten toolchain: configure with\n"
    "  emcmake cmake -S . -B build-web -DNJ_BUILD_WEB=ON ...\n"
    "or just run tools/build_web.sh")
endif()

set(NJ_ENABLE_JPEG  1 CACHE STRING "Built-in baseline JPEG decoder")
set(NJ_ENABLE_TTF   1 CACHE STRING "TrueType text (0 = bitmap faces only)")
set(NJ_ENABLE_FONT_CJK 1 CACHE STRING "Built-in monochrome CJK faces (0 = MIDP cell font only)")
set(NJ_ENABLE_FONT_CJK_AA 1 CACHE STRING "Four-level built-in CJK and Latin coverage (0 = monochrome)")
set(NJ_ENABLE_PNG   1 CACHE STRING "Built-in PNG decoder")
# GIF is a MIDP 1.0 requirement and 34 corpus titles ship one, but a port whose
# platform decodes it (Android's BitmapFactory) can leave it out.
set(NJ_ENABLE_GIF   1 CACHE STRING "Built-in GIF decoder")
# BMP is not a MIDP format, but corpus games ship Windows BMP artwork with a
# .png/.bmp name; the built-in decoder is small and lets them draw it.
set(NJ_ENABLE_BMP   1 CACHE STRING "Built-in BMP decoder")
# DEFLATE: every compressed JAR entry and every PNG IDAT goes through it.  A
# port with zlib of its own implements nj_port.inflate_raw/nj_port.inflate and
# turns this off; a build with it off can still open a JAR of stored entries.
set(NJ_ENABLE_INFLATE 1 CACHE STRING "Built-in DEFLATE decompressor (0 = port hooks only)")
# The RIFF/WAVE reader.  With it off a WAV goes to nj_port.audio_decode (the
# same hook AMR and MP3 already use) and is refused by name otherwise.
set(NJ_ENABLE_WAV   1 CACHE STRING "Built-in PCM WAV reader (0 = platform codec)")
set(NJ_ENABLE_RMS   1 CACHE STRING "RecordStore persistence")
set(NJ_ENABLE_IO    1 CACHE STRING "java.io and javax.microedition.io")
set(NJ_ENABLE_STREAM_UTF8 1 CACHE STRING "UTF-8/ASCII character streams (one state int per reader/writer)")
set(NJ_ENABLE_SAX   1 CACHE STRING "Streaming non-validating SAX XML reader")
set(NJ_ENABLE_AMR   1 CACHE STRING "AMR narrowband speech support and built-in fallback")
set(NJ_ENABLE_SYSTEM_AMR AUTO CACHE STRING "Native AMR backend: AUTO, 0, or 1")
set_property(CACHE NJ_ENABLE_SYSTEM_AMR PROPERTY STRINGS AUTO 0 1)
if(NOT NJ_ENABLE_SYSTEM_AMR MATCHES "^(AUTO|0|1)$")
  message(FATAL_ERROR "NJ_ENABLE_SYSTEM_AMR must be AUTO, 0, or 1")
endif()
# The built-in MIDI renderer.  A port whose platform plays MIDI itself (Android
# hands the file to the system synthesizer) can drop it: what is lost is the
# fallback for a device without that synthesizer, and MIDIControl's single note
# events, which a platform player cannot be sent.
set(NJ_ENABLE_MIDI  1 CACHE STRING "Built-in MIDI renderer (0 = platform only)")
set(NJ_ENABLE_MP3  1 CACHE STRING "Built-in MP3 (MPEG Layer III) decoder")
set(NJ_ENABLE_VIDEO 1 CACHE STRING "Built-in video (H.263/MPEG-4) decoder")
# The two video codecs can also be cut one at a time; both follow NJ_ENABLE_VIDEO
# unless named here, so -DNJ_ENABLE_VIDEO=0 still means "no video at all".
set(NJ_ENABLE_H263 ${NJ_ENABLE_VIDEO} CACHE STRING "Built-in H.263 decoder")
set(NJ_ENABLE_M4V ${NJ_ENABLE_VIDEO} CACHE STRING "Built-in MPEG-4 Part 2 decoder")
# Floating point.  This switch was documented in nj_config.h from the start and
# broken in TWO independent ways: nothing in src/ read it, and CMake never
# passed it to the compiler at all - so -DNJ_ENABLE_FLOAT=0 built a runtime that
# still linked every libm transcendental.  A configuration option that lies is
# worse than one that is missing.
set(NJ_ENABLE_GFX_ACCEL 0 CACHE STRING "Optional synchronous 2D port accelerator (software fallback always retained)")
if(NOT NJ_ENABLE_GFX_ACCEL MATCHES "^[01]$")
  message(FATAL_ERROR "NJ_ENABLE_GFX_ACCEL must be 0 or 1")
endif()
set(NJ_ENABLE_M3G 1 CACHE STRING "Build JSR 184 (Mobile 3D Graphics)")
set(NJ_M3G_FAST_PATHS 1 CACHE STRING "Specialize common M3G raster/clip paths (no persistent RAM)")
set(NJ_M3G_FAST_DEPTH 0 CACHE STRING "Use single-precision setup and integer stepping for sloped software depth planes")
if(NOT NJ_M3G_FAST_DEPTH MATCHES "^[01]$")
  message(FATAL_ERROR "NJ_M3G_FAST_DEPTH must be 0 or 1")
endif()
set(NJ_M3G_FAST_TEXTURES 0 CACHE STRING "Approximate eligible M3G texture spans with blockwise nearest sampling")
if(NOT NJ_M3G_FAST_TEXTURES MATCHES "^[01]$")
  message(FATAL_ERROR "NJ_M3G_FAST_TEXTURES must be 0 or 1")
endif()
set(NJ_M3G_FIXED_SPANS "AUTO" CACHE STRING "Use fixed-point M3G spans on soft-float targets (AUTO, 0 or 1)")
set_property(CACHE NJ_M3G_FIXED_SPANS PROPERTY STRINGS AUTO 0 1)
if(NOT NJ_M3G_FIXED_SPANS MATCHES "^(AUTO|0|1)$")
  message(FATAL_ERROR "NJ_M3G_FIXED_SPANS must be AUTO, 0 or 1")
endif()
set(NJ_ENABLE_MASCOT 1 CACHE STRING "Build Mascot Capsule Micro3D v3")
set(NJ_ENABLE_FLOAT 1 CACHE STRING "libm transcendentals for java.lang.Math")
# The rest of the switches nj_config.h documents.  These used to be reachable
# only by putting -D on CMAKE_C_FLAGS, which then collides with the definitions
# below under -Werror ("macro redefined") - so a trimmed build was a patch
# rather than a configuration.  Defaults match the header.
set(NJ_ENABLE_LONG 1 CACHE STRING "java.lang.Long arithmetic (CLDC 1.1)")
set(NJ_ENABLE_EXCEPTION_MESSAGES 1 CACHE STRING "Exception messages and stack traces")
set(NJ_ENABLE_LC_DUPLI 1 CACHE STRING "The duplicated lcdui classes")
set(NJ_ENABLE_GAME_PACKAGE 1 CACHE STRING "javax.microedition.lcdui.game")
set(NJ_ENABLE_MEDIA 0 CACHE STRING "javax.microedition.media tone player")
set(NJ_PIXFMT       "NJ_PIXFMT_RGB565" CACHE STRING
    "Framebuffer pixel format: NJ_PIXFMT_RGB565, NJ_PIXFMT_RGB888 or NJ_PIXFMT_ARGB8888")
# Interpreter fast paths.  These trade code size for dispatch work, not RAM;
# see the long comment in include/nj2me/nj_config.h.  The threaded-dispatch
# switch selects the replicated (computed-goto) interpreter body, which is the
# same 256 opcodes implemented a second time and must match the switch
# interpreter bytecode for bytecode (tools/check_threaded_dispatch.sh).
#
# DEFAULT: the replicated body on a native build of a compiler that has label
# addresses (GCC, Clang), the portable switch everywhere else.  On the
# fresh-world Minecraft replay the replicated body is ~6% faster in terrain
# generation, ~20% on the 22 MB initial save and ~6% from the menu click to
# the first in-world frame (three adjacent A/B pairs; docs/PERFORMANCE.md).
# Cross builds keep the portable switch: ESP32 and Cortex-M were not measured
# here, and their compilers only might honour label addresses.  The Android
# APK build is the exception: tools/build_android.sh compiles by hand and now
# passes -DNJ_THREADED_DISPATCH=1 by default because it was measured on the
# Android emulator (terrain generation 69051 -> 45204/42556 ms on a fresh
# Minecraft world; docs/notes/2026-11-01-minecraft-android-costs.md).
# -DNJ_THREADED_DISPATCH=0/1 still overrides the default for any build.
if(NOT CMAKE_CROSSCOMPILING AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  set(NJ_THREADED_DISPATCH_DEFAULT 1)
else()
  set(NJ_THREADED_DISPATCH_DEFAULT 0)
endif()
set(NJ_THREADED_DISPATCH ${NJ_THREADED_DISPATCH_DEFAULT} CACHE STRING "Use the computed-goto interpreter body (0 = portable switch)")
set(NJ_ENABLE_SUPERINSTR 1 CACHE STRING "Run fused bytecode pairs in one dispatch (no RAM cost)")
set(NJ_ENABLE_JUMP_THREADING 1 CACHE STRING "Follow goto chains without re-dispatching")
set(NJ_ENABLE_ENGINE 0 CACHE STRING "Pluggable execution engine interface")
set(NJ_ENABLE_JIT 0 CACHE STRING "Enable the RV32/ARM64/x86-64/MIPS32 baseline JIT (implies engine interface)")
if(NOT NJ_ENABLE_JIT MATCHES "^[01]$")
  message(FATAL_ERROR "NJ_ENABLE_JIT must be 0 or 1")
endif()
if(NJ_ENABLE_JIT)
  set(NJ_ENABLE_ENGINE 1)
endif()
foreach(ext M A F D C)
  set(NJ_JIT_RV32_${ext} "AUTO" CACHE STRING "Generated RV32 ${ext} instructions: AUTO, 0, or 1")
  set_property(CACHE NJ_JIT_RV32_${ext} PROPERTY STRINGS AUTO 0 1)
  if(NOT NJ_JIT_RV32_${ext} MATCHES "^(AUTO|0|1)$")
    message(FATAL_ERROR "NJ_JIT_RV32_${ext} must be AUTO, 0, or 1")
  endif()
endforeach()
foreach(ext FP SIMD LSE)
  set(NJ_JIT_ARM64_${ext} "AUTO" CACHE STRING "Generated ARM64 ${ext} instructions: AUTO, 0, or 1")
  set_property(CACHE NJ_JIT_ARM64_${ext} PROPERTY STRINGS AUTO 0 1)
  if(NOT NJ_JIT_ARM64_${ext} MATCHES "^(AUTO|0|1)$")
    message(FATAL_ERROR "NJ_JIT_ARM64_${ext} must be AUTO, 0, or 1")
  endif()
endforeach()
set(NJ_JIT_CACHE_ENTRIES 64 CACHE STRING "Per-VM JIT code cache slots")
set(NJ_JIT_CACHE_WAYS 2 CACHE STRING "JIT code cache associativity: 1, 2, 4, or 8")
set(NJ_JIT_METHOD_ENTRIES 32 CACHE STRING "Per-VM JIT probe maps; LRU recycled")
set(NJ_JIT_METHOD_ARENA_BYTES 4096 CACHE STRING "Fixed JIT probe-map arena in bytes")
set(NJ_JIT_MAX_FAULTS 12 CACHE STRING "Guarded instructions recorded per native block")
set(NJ_JIT_MAX_EXITS 4 CACHE STRING "Native block exits (window end, branches, loop budget)")
set(NJ_JIT_MIN_BLOCK_INSNS 4 CACHE STRING "Minimum bytecodes worth compiling")
set(NJ_JIT_MIN_METHOD_BYTECODES 10 CACHE STRING "Skip JIT probing for methods shorter than this")
set(NJ_JIT_STATS 1 CACHE STRING "Collect batched JIT execution counters")
set(NJ_JIT_DETAILED_STATS 0 CACHE STRING "Collect probe reasons and execution-weighted block lengths")
set(NJ_JIT_RV32_REG_CACHE 1 CACHE STRING "Reuse RV32 temporary register values within leaf blocks")
set(NJ_JIT_RV32_CHAIN 1 CACHE STRING "Tail-link RV32 blocks across split bytecode loops")
set(NJ_JIT_RV32_LOOP_REGS "AUTO" CACHE STRING "RV32 loop register mapping: AUTO follows REG_CACHE, or 0/1")
set_property(CACHE NJ_JIT_RV32_LOOP_REGS PROPERTY STRINGS AUTO 0 1)
if(NOT NJ_JIT_RV32_LOOP_REGS MATCHES "^(AUTO|0|1)$")
  message(FATAL_ERROR "NJ_JIT_RV32_LOOP_REGS must be AUTO, 0, or 1")
endif()
set(NJ_JIT_HOT_THRESHOLD 8 CACHE STRING "Hits before compiling a bytecode block")
set(NJ_JIT_MAX_BLOCK_INSNS 64 CACHE STRING "Maximum bytecodes per native block")
set(NJ_JIT_MAX_CODE_BYTES 2048 CACHE STRING "Maximum native bytes per block")
set(NJ_ENABLE_HOT_FIELDS 1 CACHE STRING "Cache frequently used MIDP and M3G field descriptors per VM")
set(NJ_MASCOT_RASTER_SPANS 1 CACHE STRING "Specialised Mascot rasteriser span loops (+10 KB code)")
set(NJ_MASCOT_FAST_FIELDS 1 CACHE STRING "Use Micro3D receiver classes directly for field access (no cache)")
set(NJ_MASCOT_MAX_QUEUED_TRIANGLES 16384 CACHE STRING "Maximum deferred Micro3D primitives per Graphics3D")
# Class and field entries hold one pointer each. A C-to-Java method entry
# holds two. At the defaults these tables use 5 KiB per VM on 32-bit hosts
# and 10 KiB on 64-bit hosts. See docs/MAINTENANCE.md for the lookup rules.
set(NJ_FIELD_CACHE_SLOTS 1024 CACHE STRING "Entries in the nj_field_lookup() memo (power of two)")
set(NJ_CLASS_CACHE_SLOTS 128 CACHE STRING "Entries in the nj_class_lookup() memo (power of two)")
set(NJ_BRIDGE_CACHE_SLOTS 64 CACHE STRING "Entries in the C-to-Java method cache (power of two)")

# ---------------------------------------------------------------------
# The runtime
# ---------------------------------------------------------------------
set(NJ_SOURCES
  # ---- virtual machine ----
  src/core/nj_heap.c
  src/core/nj_cheat.c
  src/core/nj_string.c
  src/core/nj_class.c
  src/core/nj_native.c
  src/core/nj_vm.c
  src/core/nj_thread.c
  src/core/nj_interp.c
  src/core/nj_engine.c
  src/core/nj_avcodec.c
  src/port/common/nj_system_amr.c
  src/core/nj_jit.c
  src/core/nj_jit_rv32.c
  src/core/nj_jit_arm64.c
  src/core/nj_jit_mips32.c
  src/core/nj_jit_x86_64.c
  src/core/nj_app.c
  src/core/nj_builtins.c
  src/core/nj_device.c
  src/core/nj_detect.c
  src/core/nj_save.c
  # ---- java.lang, in C ----
  src/core/nj_lib_object.c
  src/core/nj_lib_string.c
  src/core/nj_lib_system.c
  src/core/nj_lib_math.c
  src/core/nj_lib_thread.c
  src/core/nj_lib_boxing.c
  # ---- the MIDP class library, in C ----
  src/midp/nj_lib_util.c
  src/midp/nj_lib_io.c
  src/midp/nj_lib_http.c
  src/midp/nj_lib_pim.c
  src/midp/nj_lib_samsung.c
  src/midp/nj_lib_siemens.c
  src/midp/nj_lib_rim.c
  src/midp/nj_lib_sprint.c
  src/midp/nj_lib_immersion.c
  src/midp/nj_lib_pki.c
  src/midp/nj_lib_m2g.c
  src/midp/nj_m2g_svg.c
  src/midp/nj_m2g_render.c
  src/midp/nj_m2g_anim.c
  src/midp/nj_lib_socket.c
  src/midp/nj_lib_datagram.c
  src/midp/nj_lib_sensor.c
  src/midp/nj_lib_bt.c
  src/midp/nj_lib_lcdui.c
  src/midp/nj_hd_surfaces.c
  src/midp/nj_lib_game.c
  src/midp/nj_lib_rms.c
  src/midp/nj_lib_midlet.c
  src/midp/nj_lib_media.c
  src/midp/nj_midi.c
  src/midp/nj_mp3.c
  src/midp/nj_mp4.c
  src/midp/nj_h263.c
  src/midp/nj_m4v.c
  src/midp/nj_amr.c
  src/midp/nj_amr_mp4.c
  src/midp/nj_lib_content.c
  src/midp/nj_lib_sax.c
  src/midp/nj_lib_nokia.c
  src/midp/nj_lib_fc.c
  src/midp/nj_lib_wireless.c
  src/midp/nj_lib_m3g.c
  src/midp/nj_lib_mascot.c
  src/midp/nj_lib_location.c
  src/midp/nj_mascot_model.c
  src/midp/nj_mascot_anim.c
  src/midp/nj_mascot_raster.c
  # ---- graphics ----
  src/gfx/nj_gfx.c
  src/gfx/nj_gfx_raster.c
  src/gfx/nj_gfx_triangles.c
  src/gfx/nj_text.c
  src/gfx/nj_font.c
  src/gfx/nj_font_ttf.c
  src/gfx/nj_ttf.c
  src/gfx/nj_png.c
  src/gfx/nj_jpeg.c
  src/gfx/nj_codec.c
  src/gfx/nj_gif.c
  src/gfx/nj_bmp.c
  # ---- compression ----
  src/zip/nj_inflate.c
  src/zip/nj_zip.c
  # ---- the runner ----
  src/runner/nj_run.c
  # ---- the desktop client's portable half ----
  # nj_library and nj_client_ui read a JAR and draw text; neither knows about a
  # window, so they are built into the library and tested headlessly.  The SDL
  # window half lives in src/port/posix/nj_sdl2_client.c (below, when SDL2 is
  # found).
  src/client/nj_library.c
  src/client/nj_client_config.c
  src/client/nj_client_ui.c
)

add_library(nj2me STATIC ${NJ_SOURCES})
add_library(nj2me::nj2me ALIAS nj2me)

# Native builds can generate the optional original instrument bank without
# a JDK. A constrained cross build must explicitly opt into the flash cost.
set(_nj_gm_default OFF)
if(NJ_ENABLE_MIDI AND NOT CMAKE_CROSSCOMPILING)
  find_package(Python3 3.8 QUIET COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    set(_nj_gm_default ON)
  endif()
endif()
option(NJ_MIDI_GM "Synthesize the original GM bank with Python at build time" ${_nj_gm_default})
if(NJ_ENABLE_MIDI AND NJ_MIDI_GM)
  include(cmake/NjGm.cmake)
  nj_add_gm_bank(nj2me)
endif()
include(cmake/NjFsr2.cmake)
nj_enable_fsr2(nj2me)
include(cmake/NjVulkan.cmake)
nj_enable_vulkan(nj2me)
if(NJ_ENABLE_VULKAN)
  set(NJ_ENABLE_GFX_ACCEL 1)
endif()

target_include_directories(nj2me
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/core
          # nj_posix_win32.h: the mingw-w64 shims shared by the POSIX-shaped
          # port sources and the hosted client library.
          ${CMAKE_CURRENT_SOURCE_DIR}/src/port/posix)

# The headless port inflates .m3g sections through the nj_port.inflate hook,
# so the library needs zlib when it is there.  A build without zlib still
# compiles: the hook is then simply not filled in.
find_package(ZLIB)

# The headless port also *includes* <zlib.h> for its inflate hooks, so a
# cross-build needs the header for the target, not the host's.  Ask the
# target compiler instead of guessing from ZLIB_FOUND: `zig cc -target ...`
# has no zlib headers in its sysroot and must simply build the hooks out.
include(CheckIncludeFile)
check_include_file(zlib.h NJ_HAVE_ZLIB_H)
if(ZLIB_FOUND AND NJ_HAVE_ZLIB_H)
  target_compile_definitions(nj2me PRIVATE NJ_HAVE_ZLIB_H=1)
  target_link_libraries(nj2me PUBLIC ZLIB::ZLIB)
endif()

target_compile_options(nj2me PRIVATE -Wall -Wextra)
# A printf whose conversions and arguments disagree is undefined behaviour, and
# it cost this project a day: an eleven-argument stats line printed the bit
# pattern of a double as `m3g=516708`, which read as a measurement and sent me
# looking for a regression that did not exist.  -Wall already warns about it;
# this makes the warning stop the build.
target_compile_options(nj2me PRIVATE -Werror=format)
if(NJ_WERROR)
  target_compile_options(nj2me PRIVATE -Werror)
endif()

target_compile_definitions(nj2me PUBLIC
  NJ_PIXFMT=${NJ_PIXFMT}
  NJ_THREADED_DISPATCH=${NJ_THREADED_DISPATCH}
  NJ_ENABLE_SUPERINSTR=${NJ_ENABLE_SUPERINSTR}
  NJ_ENABLE_JUMP_THREADING=${NJ_ENABLE_JUMP_THREADING}
  NJ_ENABLE_ENGINE=${NJ_ENABLE_ENGINE}
  NJ_ENABLE_JIT=${NJ_ENABLE_JIT}
  NJ_JIT_CACHE_ENTRIES=${NJ_JIT_CACHE_ENTRIES}
  NJ_JIT_CACHE_WAYS=${NJ_JIT_CACHE_WAYS}
  NJ_JIT_METHOD_ENTRIES=${NJ_JIT_METHOD_ENTRIES}
  NJ_JIT_METHOD_ARENA_BYTES=${NJ_JIT_METHOD_ARENA_BYTES}
  NJ_JIT_MAX_FAULTS=${NJ_JIT_MAX_FAULTS}
  NJ_JIT_MAX_EXITS=${NJ_JIT_MAX_EXITS}
  NJ_JIT_MIN_BLOCK_INSNS=${NJ_JIT_MIN_BLOCK_INSNS}
  NJ_JIT_MIN_METHOD_BYTECODES=${NJ_JIT_MIN_METHOD_BYTECODES}
  NJ_JIT_STATS=${NJ_JIT_STATS}
  NJ_JIT_DETAILED_STATS=${NJ_JIT_DETAILED_STATS}
  NJ_JIT_RV32_REG_CACHE=${NJ_JIT_RV32_REG_CACHE}
  NJ_JIT_RV32_CHAIN=${NJ_JIT_RV32_CHAIN}
  NJ_JIT_HOT_THRESHOLD=${NJ_JIT_HOT_THRESHOLD}
  NJ_JIT_MAX_BLOCK_INSNS=${NJ_JIT_MAX_BLOCK_INSNS}
  NJ_JIT_MAX_CODE_BYTES=${NJ_JIT_MAX_CODE_BYTES}
  NJ_ENABLE_GFX_ACCEL=${NJ_ENABLE_GFX_ACCEL}
  NJ_M3G_FAST_PATHS=${NJ_M3G_FAST_PATHS}
  NJ_M3G_FAST_DEPTH=${NJ_M3G_FAST_DEPTH}
  NJ_M3G_FAST_TEXTURES=${NJ_M3G_FAST_TEXTURES}
  NJ_ENABLE_HOT_FIELDS=${NJ_ENABLE_HOT_FIELDS}
  NJ_FIELD_CACHE_SLOTS=${NJ_FIELD_CACHE_SLOTS}
  NJ_CLASS_CACHE_SLOTS=${NJ_CLASS_CACHE_SLOTS}
  NJ_BRIDGE_CACHE_SLOTS=${NJ_BRIDGE_CACHE_SLOTS}
  NJ_MASCOT_RASTER_SPANS=${NJ_MASCOT_RASTER_SPANS}
    NJ_MASCOT_FAST_FIELDS=${NJ_MASCOT_FAST_FIELDS}
  NJ_MASCOT_MAX_QUEUED_TRIANGLES=${NJ_MASCOT_MAX_QUEUED_TRIANGLES}
  NJ_ENABLE_FONT_CJK=${NJ_ENABLE_FONT_CJK}
  NJ_ENABLE_FONT_CJK_AA=${NJ_ENABLE_FONT_CJK_AA}
  NJ_ENABLE_PNG=${NJ_ENABLE_PNG}
  NJ_ENABLE_GIF=${NJ_ENABLE_GIF}
  NJ_ENABLE_BMP=${NJ_ENABLE_BMP}
  NJ_ENABLE_INFLATE=${NJ_ENABLE_INFLATE}
  NJ_ENABLE_WAV=${NJ_ENABLE_WAV}
  NJ_ENABLE_JPEG=${NJ_ENABLE_JPEG}
  NJ_ENABLE_RMS=${NJ_ENABLE_RMS}
  NJ_ENABLE_IO=${NJ_ENABLE_IO}
  NJ_ENABLE_STREAM_UTF8=${NJ_ENABLE_STREAM_UTF8}
  NJ_ENABLE_SAX=${NJ_ENABLE_SAX}
  NJ_ENABLE_AMR=${NJ_ENABLE_AMR}
  NJ_ENABLE_MIDI=${NJ_ENABLE_MIDI}
  NJ_ENABLE_MP3=${NJ_ENABLE_MP3}
  NJ_ENABLE_VIDEO=${NJ_ENABLE_VIDEO}
  NJ_ENABLE_H263=${NJ_ENABLE_H263}
  NJ_ENABLE_M4V=${NJ_ENABLE_M4V}
  NJ_MP4_SEPARATE
  NJ_ENABLE_FLOAT=${NJ_ENABLE_FLOAT}
  NJ_ENABLE_LONG=${NJ_ENABLE_LONG}
  NJ_ENABLE_EXCEPTION_MESSAGES=${NJ_ENABLE_EXCEPTION_MESSAGES}
  NJ_ENABLE_LC_DUPLI=${NJ_ENABLE_LC_DUPLI}
  NJ_ENABLE_GAME_PACKAGE=${NJ_ENABLE_GAME_PACKAGE}
  NJ_ENABLE_MEDIA=${NJ_ENABLE_MEDIA}
  NJ_ENABLE_M3G=${NJ_ENABLE_M3G}
  NJ_ENABLE_MASCOT=${NJ_ENABLE_MASCOT}
  NJ_ENABLE_TTF=${NJ_ENABLE_TTF})

if(NOT NJ_ENABLE_SYSTEM_AMR STREQUAL "AUTO")
  target_compile_definitions(nj2me PUBLIC NJ_ENABLE_SYSTEM_AMR=${NJ_ENABLE_SYSTEM_AMR})
endif()

foreach(ext M A F D C LOOP_REGS)
  if(NOT NJ_JIT_RV32_${ext} STREQUAL "AUTO")
    target_compile_definitions(nj2me PUBLIC NJ_JIT_RV32_${ext}=${NJ_JIT_RV32_${ext}})
  endif()
endforeach()

if(NOT NJ_M3G_FIXED_SPANS STREQUAL "AUTO")
  target_compile_definitions(nj2me PUBLIC NJ_M3G_FIXED_SPANS=${NJ_M3G_FIXED_SPANS})
endif()

foreach(ext FP SIMD LSE)
  if(NOT NJ_JIT_ARM64_${ext} STREQUAL "AUTO")
    target_compile_definitions(nj2me PUBLIC NJ_JIT_ARM64_${ext}=${NJ_JIT_ARM64_${ext}})
  endif()
endforeach()

if(NJ_SANITIZE)
  target_compile_options(nj2me PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(nj2me PUBLIC -fsanitize=address,undefined)
endif()

# Follow the selected build type and toolchain flags by default.  Leaving
# Release at -O3 cut Minecraft generation time ~19% on GCC 16.2.1; the forced
# -O2 also overrode Debug/MinSizeRel/user flags.  Older GCC 16 builds have hit an
# internal compiler error at -O3 under parallel memory pressure; retain an
# explicit per-file workaround rather than slowing every Release build.
set(NJ_INTERP_OPT_LEVEL "" CACHE STRING
  "Override interpreter optimization (empty = build flags; 0, 1, 2, 3, s, g)")
set_property(CACHE NJ_INTERP_OPT_LEVEL PROPERTY STRINGS "" 0 1 2 3 s g)
if(NOT NJ_INTERP_OPT_LEVEL STREQUAL "")
  if(NOT NJ_INTERP_OPT_LEVEL MATCHES "^[0123sg]$")
    message(FATAL_ERROR "NJ_INTERP_OPT_LEVEL must be empty, 0, 1, 2, 3, s, or g")
  endif()
  if(NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" OR MSVC)
    message(FATAL_ERROR "NJ_INTERP_OPT_LEVEL requires a GCC-compatible compiler")
  endif()
  set_source_files_properties(src/core/nj_interp.c PROPERTIES
    COMPILE_OPTIONS "-O${NJ_INTERP_OPT_LEVEL}")
endif()

if(UNIX)
  target_link_libraries(nj2me PUBLIC m)
endif()
if(ANDROID)
  # The system AMR provider discovers MediaCodec at runtime on API 21+.
  target_link_libraries(nj2me PUBLIC ${CMAKE_DL_LIBS})
endif()

include(cmake/NjPorts.cmake)
include(cmake/NjRunners.cmake)

# ---------------------------------------------------------------------
# Tests
#
# Each test is a self-contained program with its own assertion count; ctest
# just runs them.  They are added only when the file exists, so the tree stays
# buildable while a module is being written.
# ---------------------------------------------------------------------
if(NJ_BUILD_TESTS)
  enable_testing()
  include(cmake/tests/Fixtures.cmake)
  include(cmake/tests/Runtime.cmake)
  include(cmake/tests/Integration.cmake)
  include(cmake/tests/Formats.cmake)
  include(cmake/tests/Media.cmake)
  include(cmake/tests/Midlets.cmake)
endif()

# ---------------------------------------------------------------------
# The no-mutable-state gate, as a build target and a test.
# ---------------------------------------------------------------------
find_program(NJ_BASH bash)
if(NJ_BASH)
  add_custom_target(no-statics
    COMMAND ${NJ_BASH} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_no_statics.sh
    COMMENT "Verifying the runtime keeps no mutable global state"
    VERBATIM)
  if(NJ_BUILD_TESTS)
    add_test(NAME no_statics
             COMMAND ${NJ_BASH}
                     ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_no_statics.sh)
  endif()
endif()

if(NJ_BUILD_TESTS)
  include(cmake/tests/Libretro.cmake)
  include(cmake/tests/NativeChecks.cmake)
endif()

message(STATUS "nano_j2me ${PROJECT_VERSION}: "
               "JPEG=${NJ_ENABLE_JPEG} PNG=${NJ_ENABLE_PNG} "
               "GIF=${NJ_ENABLE_GIF} BMP=${NJ_ENABLE_BMP} "
               "pixfmt=${NJ_PIXFMT} tests=${NJ_BUILD_TESTS}")
