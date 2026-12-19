# ---------------------------------------------------------------------
# Ports
#
# The headless port is always present: it is the reference implementation and
# the one the test suite drives.  Everything else is conditional on the SDK
# being available, and every port source compiles everywhere - outside its own
# platform it provides stubs that report NJ_ERR_UNSUPPORTED, so one library can
# contain all of them.
# ---------------------------------------------------------------------
if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  # No headless port in the wasm module: its code-commit path calls
  # __builtin___clear_cache, which Emscripten rejects ("llvm.clear_cache is
  # not supported on wasm").  The web port in src/port/web/nj_web.c is the
  # only port this build needs, and it lives in the web executable below.
else()
  target_sources(nj2me PRIVATE src/port/posix/nj_port_headless.c)
endif()

# Separate opt-in adapter: the core archive has no GLES/EGL dependency.
# A platform creates/owns its dedicated context and attaches this backend.
if(NJ_BUILD_GLES2_ACCEL)
  if(NOT NJ_ENABLE_GFX_ACCEL STREQUAL "1")
    message(FATAL_ERROR "NJ_BUILD_GLES2_ACCEL requires NJ_ENABLE_GFX_ACCEL=1")
  endif()
  option(NJ_GLES2_DYNAMIC_ONLY "Use only per-instance proc-loaded GL entry points" ${WIN32})
  find_path(NJ_GLES2_INCLUDE_DIR GLES2/gl2.h)
  if(NOT NJ_GLES2_INCLUDE_DIR)
    find_path(NJ_GL_SDL_INCLUDE_DIR SDL_opengles2_gl2.h
      HINTS ${SDL2_INCLUDE_DIRS} PATH_SUFFIXES SDL2)
    if(NOT NJ_GL_SDL_INCLUDE_DIR)
      message(FATAL_ERROR "Khronos GLES2 declarations or SDL2 GLES2 headers required")
    endif()
  endif()
  if(NOT NJ_GLES2_DYNAMIC_ONLY)
    find_library(NJ_GLES2_LIBRARY NAMES GLESv2)
    if(NOT NJ_GLES2_LIBRARY)
      message(FATAL_ERROR "GLESv2 required, or select NJ_GLES2_DYNAMIC_ONLY=ON")
    endif()
  endif()
  add_library(nj2me_gles2 STATIC src/port/gles2/nj_gfx_gles2.c
    src/port/gles2/nj_gl_api.c)
  if(NJ_GLES2_INCLUDE_DIR)
    target_include_directories(nj2me_gles2 PRIVATE ${NJ_GLES2_INCLUDE_DIR})
  else()
    target_include_directories(nj2me_gles2 PUBLIC ${NJ_GL_SDL_INCLUDE_DIR})
    target_compile_definitions(nj2me_gles2 PUBLIC NJ_GL_USE_SDL_HEADERS=1)
  endif()
  target_compile_definitions(nj2me_gles2 PRIVATE
    NJ_GLES2_DYNAMIC_ONLY=$<BOOL:${NJ_GLES2_DYNAMIC_ONLY}>)
  target_link_libraries(nj2me_gles2 PUBLIC nj2me)
  if(NOT NJ_GLES2_DYNAMIC_ONLY)
    target_link_libraries(nj2me_gles2 PUBLIC ${NJ_GLES2_LIBRARY})
  endif()
  target_compile_options(nj2me_gles2 PRIVATE -Wall -Wextra -Werror)
endif()

if(NJ_BUILD_EMBEDDED_PORTS)
  target_sources(nj2me PRIVATE
    src/port/android/nj_port_android.c
    src/port/esp32/nj_port_esp32.c)
endif()

set(NJ_POSIX_NETWORK_ENABLED OFF)
option(NJ_BUILD_POSIX_NETWORK "Enable desktop HTTP/HTTPS/TCP with libcurl" ON)
if(NJ_BUILD_POSIX_NETWORK AND UNIX AND NOT ANDROID)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(NJ_CURL QUIET IMPORTED_TARGET libcurl>=7.85)
  endif()
  if(NJ_CURL_FOUND)
    set(NJ_POSIX_NETWORK_ENABLED ON)
    target_sources(nj2me PRIVATE src/port/posix/nj_posix_network.c)
    target_link_libraries(nj2me PUBLIC PkgConfig::NJ_CURL)
    target_compile_definitions(nj2me PUBLIC NJ_HAVE_POSIX_NETWORK=1)
    message(STATUS "POSIX network: enabled (${NJ_CURL_VERSION})")
  else()
    message(STATUS "POSIX network: disabled - libcurl >= 7.85 development files unavailable")
  endif()
endif()

if(NJ_BUILD_SDL2)
  # Save values the caller may have set on the command line.  A cross build has
  # no pkg-config file for the *target* SDL2 (and the host's libsdl2-dev, when
  # installed, is the wrong architecture), so accept the include/lib paths
  # explicitly:
  #
  #   -DSDL2_INCLUDE_DIRS=<sdl2>/x86_64-w64-mingw32/include
  #   -DSDL2_LIBRARIES=<sdl2>/x86_64-w64-mingw32/lib/libSDL2.dll.a
  #
  # Native builds prefer pkg-config; explicit cross-target paths take priority
  # over a host pkg-config installation.
  set(NJ_SDL2_CACHE_INCLUDE_DIRS "${SDL2_INCLUDE_DIRS}")
  set(NJ_SDL2_CACHE_LIBRARIES "${SDL2_LIBRARIES}")
  find_package(PkgConfig QUIET)
  if(CMAKE_CROSSCOMPILING AND NJ_SDL2_CACHE_INCLUDE_DIRS AND NJ_SDL2_CACHE_LIBRARIES)
    set(SDL2_FOUND TRUE)
    set(SDL2_INCLUDE_DIRS "${NJ_SDL2_CACHE_INCLUDE_DIRS}")
    set(SDL2_LIBRARIES "${NJ_SDL2_CACHE_LIBRARIES}")
    set(SDL2_VERSION "cross cache")
  elseif(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET sdl2)
  endif()
  if(NOT SDL2_FOUND AND NJ_SDL2_CACHE_INCLUDE_DIRS AND NJ_SDL2_CACHE_LIBRARIES)
    set(SDL2_FOUND TRUE)
    set(SDL2_INCLUDE_DIRS "${NJ_SDL2_CACHE_INCLUDE_DIRS}")
    set(SDL2_LIBRARIES "${NJ_SDL2_CACHE_LIBRARIES}")
    set(SDL2_VERSION "cross cache")
  endif()
  if(SDL2_FOUND)
    target_sources(nj2me PRIVATE
      src/port/posix/nj_port_sdl2.c
      src/port/posix/nj_sdl2_client.c)
    target_include_directories(nj2me PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(nj2me PUBLIC ${SDL2_LIBRARIES})
    target_compile_definitions(nj2me PUBLIC NJ_HAVE_SDL2=1)
    if(NJ_BUILD_GLES2_ACCEL)
      target_compile_definitions(nj2me PRIVATE NJ_SDL2_GLES2=1)
      if(NJ_GLES2_INCLUDE_DIR)
        target_include_directories(nj2me PRIVATE ${NJ_GLES2_INCLUDE_DIR})
      endif()
      # The SDL adapter lives in the port object, while GPU implementation stays
      # in its separate archive. CMake repeats the static-library group as needed.
      target_link_libraries(nj2me PUBLIC nj2me_gles2)
    endif()
    message(STATUS "SDL2 port: enabled (${SDL2_VERSION})")
  else()
    message(STATUS "SDL2 port: disabled - install libsdl2-dev for a window; "
                   "the headless port still works")
  endif()
endif()
