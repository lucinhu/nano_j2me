#!/usr/bin/env bash
#
# Build libnj2me.so with the Android NDK, for every ABI the SDK ships.
#
#     tools/build_android.sh [--abi arm64-v8a] [--api 21] [--out DIR] [--no-midi]
#                              [--opt 0|1|2|3|s|g|z] [--no-png] [--no-jpeg]
#                              [--no-gif] [--no-bmp] [--no-inflate]
#                              [--no-wav] [--no-amr]
#                              [--gles2] [--vulkan] [--fsr2-sdk PREFIX]
#
# --fsr2-sdk enables AMD FSR2 for --abi arm64-v8a --api 28 (or later).
# Supply a prefix cross-compiled with the same NDK and target. Package both
# libnj2me.so and the accompanying libc++_shared.so from the ABI directory.
#
# --gles2 builds the optional 2D backend. At runtime set the Android property
# debug.nj2me.gles2=1 before launching a game; default remains software.
#
# --opt selects the native optimisation level; the default is -Os, the level the
# APK has always shipped with.  -O2 and -O3 were measured for speed and neither
# bought a reliable speed-up on this workload
# (docs/notes/2026-10-30-android-optimisation-level.md), so the knob exists for
# experiments and for size-limited targets rather than to be turned up.
#
# This is a REAL cross-build with the real NDK toolchain, not a stub-header
# compile: nj_port_android.c includes <jni.h>, exports the JNI entry points
# Java_com_lucinhu_nj2me_GameActivity_native*, and links against liblog,
# libandroid and libOpenSLES.  What it does not do is run on a device or an
# emulator - see docs/PORTING.md for how to do that end to end.
#
# API 21 is the floor: it is the oldest level the NDK still ships a compiler
# for.  AAudio is NOT linked - it is dlopen()ed at runtime and used when the
# phone has it (API 26+), with OpenSL ES driving the same mixer on anything
# older, so one APK covers both.
#
# The NDK is found under ~/Android/Sdk/ndk; set ANDROID_NDK_HOME to override.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
API=21
OUT="${NJ_ANDROID_OUT:-$ROOT/build/android}"
ABIS="arm64-v8a armeabi-v7a x86 x86_64"
SCREEN=""     # e.g. 176x208; empty leaves the runtime's default (240x320)
NO_MIDI=0     # 1 drops the built-in MIDI renderer (see --no-midi below)
NO_CODECS=""  # space-separated codec names to cut (see --no-<codec> below)
OPT="s"       # -O<n> for the native compile; see --opt below
VULKAN=0
GLES2=0       # optional private EGL context for synchronous 2D acceleration
FSR2_SDK=""   # optional prefix compiled for the requested Android target

while [ $# -gt 0 ]; do
    case "$1" in
        --abi)  ABIS="$2"; shift 2 ;;
        --api)  API="$2"; shift 2 ;;
        --out)  OUT="$2"; shift 2 ;;
        --screen) SCREEN="$2"; shift 2 ;;
        --opt)  OPT="${2#-O}"; shift 2 ;;
        --no-midi) NO_MIDI=1; shift ;;
        --vulkan) VULKAN=1; shift ;;
        --gles2) GLES2=1; shift ;;
        --fsr2-sdk)
            if [ -z "${2:-}" ]; then echo "--fsr2-sdk needs an SDK prefix" >&2; exit 2; fi
            FSR2_SDK="$2"; shift 2 ;;
        --no-png|--no-jpeg|--no-gif|--no-bmp|--no-inflate|--no-wav|--no-amr)
            NO_CODECS="$NO_CODECS ${1#--no-}"; shift ;;
        -h|--help) sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

# One direction only: a level the compiler does not take would surface as a
# confusing compile error halfway through the first ABI.
case "$OPT" in
    0|1|2|3|s|z|g) OPT_FLAG="-O$OPT" ;;
    *)
        echo "--opt takes 0, 1, 2, 3, s, g or z (the -O level for the native" >&2
        echo "build); got '$OPT'" >&2
        exit 2
        ;;
esac

# Refused rather than built: the NDK has no compiler for a level below 21, and
# the failure it produces reads like a broken toolchain instead of a floor.
if [ "$API" -lt 21 ]; then
    echo "API $API is below this port's floor (21): the NDK ships no compiler" >&2
    echo "for an older level, and nothing in this port needs one." >&2
    exit 2
fi

NDK="${ANDROID_NDK_HOME:-}"
if [ -z "$NDK" ]; then
    NDK="$(ls -d "$HOME"/Android/Sdk/ndk/*/ 2>/dev/null | sort -V | tail -1)"
fi
if [ -z "$NDK" ] || [ ! -d "$NDK" ]; then
    echo "no Android NDK found (set ANDROID_NDK_HOME)" >&2
    exit 2
fi
NDK="${NDK%/}"
BIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"

# The Android port is a port like any other: it fills in a caller-owned nj_port
# struct and adds no globals, so the same zero-static-state gate applies.
SOURCES="$(cd "$ROOT" && ls src/core/*.c src/midp/*.c src/gfx/*.c src/zip/*.c)"
# The runner too: the JNI entry points call nj_run(), and leaving it out links
# happily - a shared library may have undefined symbols by default - and then
# fails to dlopen on the device with UnsatisfiedLinkError.  --no-undefined below
# is what turns that runtime crash into a link error.
SOURCES="$SOURCES src/runner/nj_run.c src/port/android/nj_port_android.c src/port/common/nj_system_amr.c"

if [ -n "$FSR2_SDK" ]; then
    # The prefix's archive is compiled for one architecture; the caller pairs it
    # with the matching --abi. Releases pair it with arm64-v8a, the emulator and
    # x86 devices with an x86_64 prefix.
    if [ "$API" -lt 28 ]; then
        echo "--fsr2-sdk requires --api 28 or later" >&2
        exit 2
    fi
    if [ ! -f "$FSR2_SDK/include/ffx_fsr2.h" ] || [ ! -f "$FSR2_SDK/lib/libffx_fsr2_vk.a" ]; then
        echo "Missing FSR2 headers or library under $FSR2_SDK" >&2
        exit 2
    fi
else
    SOURCES="$SOURCES src/port/fsr2/nj_fsr2_stub.c"
fi

VULKAN_LIBS=""
if [ "$VULKAN" -eq 1 ]; then
    [ "$API" -ge 24 ] || { echo "--vulkan requires API 24+" >&2; exit 2; }
    SOURCES="$SOURCES src/port/vulkan/nj_gfx_vulkan.c src/port/vulkan/nj_vk_ahb_probe.c"
    VULKAN_LIBS="-lvulkan"
    # vulkan_android.h (AHB interop probe) is only included when the build
    # asks for the Android platform surface.
    VULKAN_DEFS="-DVK_USE_PLATFORM_ANDROID_KHR=1"
fi
GLES2_LIBS=""
if [ "$GLES2" -eq 1 ]; then
    SOURCES="$SOURCES src/port/gles2/nj_gfx_gles2.c src/port/gles2/nj_gl_api.c src/port/android/nj_android_gles2.c"
    GLES2_LIBS="-lEGL -lGLESv2"
fi

echo "NDK  $NDK"
echo "API  $API"
echo "OPT  $OPT_FLAG"
[ -n "$SCREEN" ] && echo "MIDlet screen $SCREEN"

# The MIDlet's logical screen.  A title that gates on the screen size - "Screen
# too large" - needs one it will accept, and the Surface is scaled to fit, so
# this is a build-time choice rather than a hardware constraint.
SCREEN_DEFS=""
if [ -n "$SCREEN" ]; then
    SCREEN_DEFS="-DNJ_SCREEN_WIDTH=${SCREEN%x*} -DNJ_SCREEN_HEIGHT=${SCREEN#*x}"
fi

# The feature switches, spelled out exactly as CMakeLists.txt passes them.
#
# NJ_PIXFMT is spelled out here so the .so is the same runtime configuration
# that CMake, ctest, tools/run_game_corpus.sh and docs/PERFORMANCE.md were
# measured on.  A build that leaves the pixel format to nj_config.h's default is
# supported (the default is unconditional), but naming every switch keeps the
# comparison honest.
#
# NJ_THREADED_DISPATCH is no longer selected by accident.  Its default used to
# be nested inside the `#ifndef NJ_PIXFMT` guard, so a hand build like this one
# silently got the computed-goto interpreter while every CMake build got the
# switch - and the threaded interpreter was broken (a double fetch:
# docs/notes/OPEN-issue-threaded-dispatch.md).  The block is now independent,
# the default is an explicit choice, and tools/check_threaded_dispatch.sh
# compiles both bodies under `ctest`.
#
# Since 2026-11-01 this script builds the replicated body by default, because it
# is measured on Android: a fresh Minecraft PE world on the x86_64 API-21
# emulator, same APK script, same emulator, alternating runs, gives terrain
# generation 69051 -> 45204/42556 ms and the initial 22 MB save 15571 ->
# 11322/10577 ms against the portable switch (about 1.6x on generation, 1.4x on
# the save; docs/notes/2026-11-01-minecraft-android-costs.md).  The switch is
# kept for A/B by building with `NJ_ANDROID_THREADED=0`; CMake cross builds
# (ESP32, Cortex-M) still default to the switch because they were not measured.
#
# The define itself is appended below with a comment naming the same note.
#
# NJ_ENABLE_FONT_CJK=0 is the other deliberate departure from a desktop build.
# The built-in wide-glyph table is 7445 GB2312 characters at 12x12 and 16x16 -
# about 480 KB of rodata per ABI, more than half of libnj2me.so and 1.4 MB
# across the three ABIs in the APK.  Android has those glyphs already, so
# src/port/android/nj_port_android.c installs a fallback face per slot and
# Java (GlyphSource) rasterises each character on demand from the system font.
# Building with the table still in place would ship both copies and never use
# the provider: a fallback is only consulted for what the built-in face cannot
# draw.
FEATURE_DEFS="-DNJ_PIXFMT=NJ_PIXFMT_RGB565 \
-DNJ_ENABLE_PNG=1 -DNJ_ENABLE_JPEG=1 -DNJ_ENABLE_GIF=1 -DNJ_ENABLE_INFLATE=1 \
-DNJ_ENABLE_WAV=1 -DNJ_ENABLE_MEDIA=1 -DNJ_ENABLE_AMR=1 -DNJ_ENABLE_RMS=1 -DNJ_ENABLE_IO=1 \
-DNJ_ENABLE_FLOAT=1 -DNJ_ENABLE_M3G=1 -DNJ_ENABLE_MASCOT=1 -DNJ_ENABLE_TTF=1 \
-DNJ_ENABLE_FONT_CJK=0"
if [ -n "$FSR2_SDK" ]; then
    FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_FSR2=1"
fi
if [ "$VULKAN" -eq 1 ]; then
    FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_VULKAN=1 -DNJ_ENABLE_GFX_ACCEL=1 $VULKAN_DEFS"
fi
if [ "$GLES2" -eq 1 ]; then
    FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_GFX_ACCEL=1 -DNJ_ANDROID_GLES2=1"
fi

# Extra -D switches for on-device A/B experiments, passed through verbatim:
#
#     NJ_EXTRA_DEFS="-DNJ_PRESENT_CANVAS_DIRECT=0" tools/build_android_apk.sh \
#         --abi x86_64 --vulkan
#
# The list is empty by default; a release build never sets it, so the .so is
# the configuration CMake and ctest measured unless a caller asks otherwise.
FEATURE_DEFS="$FEATURE_DEFS ${NJ_EXTRA_DEFS:-}"

# The replicated interpreter body is this port's default (see the comment
# above and docs/notes/2026-11-01-minecraft-android-costs.md); setting
# NJ_ANDROID_THREADED=0 builds the portable switch instead, for A/B only.
if [ "${NJ_ANDROID_THREADED:-1}" = "0" ]; then
    FEATURE_DEFS="$FEATURE_DEFS -DNJ_THREADED_DISPATCH=0"
else
    FEATURE_DEFS="$FEATURE_DEFS -DNJ_THREADED_DISPATCH=1"
fi

# Optional baseline JIT (default off).  NJ_ENABLE_JIT also needs the engine
# interface and the port's executable-memory callbacks, which
# src/port/android/nj_port_android.c provides.  ARM64 is the backend a phone
# uses; x86_64 covers the emulator.  It stays opt-in because the interpreter is
# the shipped configuration and the JIT's bounded code cache is a measured
# trade, not an unconditional win.
if [ "${NJ_ANDROID_JIT:-0}" = "1" ]; then
    FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_JIT=1 -DNJ_ENABLE_ENGINE=1 \
-DNJ_JIT_STATS=1 -DNJ_JIT_DETAILED_STATS=1"
    # Optional tuning for A/B experiments; the defaults are the shipped sizes.
    [ -n "${NJ_ANDROID_JIT_CACHE:-}" ] &&
        FEATURE_DEFS="$FEATURE_DEFS -DNJ_JIT_CACHE_ENTRIES=${NJ_ANDROID_JIT_CACHE}"
    [ -n "${NJ_ANDROID_JIT_METHODS:-}" ] &&
        FEATURE_DEFS="$FEATURE_DEFS -DNJ_JIT_METHOD_ENTRIES=${NJ_ANDROID_JIT_METHODS}"
    [ -n "${NJ_ANDROID_JIT_ARENA:-}" ] &&
        FEATURE_DEFS="$FEATURE_DEFS -DNJ_JIT_METHOD_ARENA_BYTES=${NJ_ANDROID_JIT_ARENA}"
fi

# --no-png / --no-jpeg / --no-gif / --no-bmp / --no-inflate / --no-wav / --no-amr:
# cut one
# built-in decoder out of the library.  On Android that is a real choice rather
# than a loss, because the port installs the platform's own decoders behind the
# built-ins (BitmapFactory for images, zlib for DEFLATE, MediaCodec for audio),
# and the registry falls through to them the moment the built-in one is gone.
# The switch is what makes the two mechanisms compose: a smaller library with
# no behaviour change on a device that has the codec, and an honest refusal on
# one that does not.
for _c in $NO_CODECS; do
    case "$_c" in
        png)     FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_PNG=0" ;;
        jpeg)    FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_JPEG=0" ;;
        gif)     FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_GIF=0" ;;
        bmp)     FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_BMP=0" ;;
        inflate) FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_INFLATE=0" ;;
        wav)     FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_WAV=0" ;;
        amr)     FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_AMR=0" ;;
        *) echo "unknown codec: $_c" >&2; exit 2 ;;
    esac
done

# --no-midi: drop the built-in MIDI renderer (src/midp/nj_midi.c, ~11 KB of
# text per ABI).  Android plays .mid through the platform's own Sonivox synth
# via MediaPlayer, so the renderer is not what makes music audible here - it is
# kept by default for two reasons: it is the fallback for a file the platform
# refuses, and it is the only synthesizer MIDIControl can drive (MediaPlayer
# cannot be sent single note events).  A build for a platform whose synth does
# accept them, or one that wants the last few kilobytes, turns it off.
if [ "$NO_MIDI" = "1" ]; then
    FEATURE_DEFS="$FEATURE_DEFS -DNJ_ENABLE_MIDI=0"
fi

fail=0
for abi in $ABIS; do
    case "$abi" in
        arm64-v8a)   triple=aarch64-linux-android ;;
        armeabi-v7a) triple=armv7a-linux-androideabi ;;
        x86)         triple=i686-linux-android ;;
        x86_64)      triple=x86_64-linux-android ;;
        *) echo "unknown ABI: $abi" >&2; fail=1; continue ;;
    esac
    cc="$BIN/${triple}${API}-clang"
    if [ ! -x "$cc" ]; then
        echo "  $abi: no compiler at $cc"
        fail=1
        continue
    fi

    dir="$OUT/$abi"
    mkdir -p "$dir"
    objs=""
    built=1
    for f in $SOURCES; do
        o="$dir/$(echo "$f" | tr / _).o"
        if ! "$cc" -std=c99 "$OPT_FLAG" -fPIC -ffunction-sections -fdata-sections \
                -Wall $SCREEN_DEFS $FEATURE_DEFS -I"$ROOT/include" -I"$ROOT/src/core" -I"$ROOT/src/midp" \
                -I"$ROOT/src/gfx" -I"$ROOT/src/zip" \
                -c "$ROOT/$f" -o "$o" 2>"$dir/err"; then
            echo "  $abi: compile failed in $f"
            head -3 "$dir/err"
            built=0
            fail=1
            break
        fi
        objs="$objs $o"
    done
    [ "$built" -eq 1 ] || continue

    link_cc="$cc"
    fsr_link=()
    if [ -n "$FSR2_SDK" ]; then
        link_cc="$cc++"
        o="$dir/nj_fsr2_vk.o"
        if ! "$link_cc" -std=c++17 -fno-exceptions "$OPT_FLAG" -fPIC -ffunction-sections -fdata-sections \
                -DFFX_GCC=1 -isystem "$FSR2_SDK/include" \
                -c "$ROOT/src/port/fsr2/nj_fsr2_vk.cpp" -o "$o"; then
            fail=1
            continue
        fi
        objs="$objs $o"
        fsr_link=("$FSR2_SDK/lib/libffx_fsr2_vk.a" -lvulkan -lc++_shared)
    fi

    # -shared, and the three system libraries the port actually calls: log for
    # __android_log_write, android for ANativeWindow, and OpenSLES for the
    # mixer on phones that predate AAudio (libaaudio.so is dlopen()ed, not
    # linked: a hard link would make the loader refuse this library entirely on
    # a device that does not have it).
    # --no-undefined is not optional here.  A shared library is allowed to have
    # unresolved symbols, so a missing source file produces a .so that builds,
    # signs, installs and then fails at dlopen with UnsatisfiedLinkError on the
    # device - which is exactly what happened with src/runner/nj_run.c.
    if ! "$link_cc" -shared -Wl,--gc-sections -Wl,--no-undefined \
            -Wl,-soname,libnj2me.so \
            -o "$dir/libnj2me.so" $objs "${fsr_link[@]}" -llog -landroid -lOpenSLES -lz -ldl -lm $GLES2_LIBS $VULKAN_LIBS 2>"$dir/err"; then
        echo "  $abi: link failed"
        head -5 "$dir/err"
        fail=1
        continue
    fi

    # The gate that matters, applied the same way tools/check_no_statics.sh
    # applies it on the desktop: BY SECTION NAME, not by nm's letter.
    #
    # A const array that contains pointers needs a relocation, and in a shared
    # library it lands in .data.rel.ro - which nm reports as 'd' and which is
    # read-only after the dynamic linker has finished, RELRO being the norm on
    # Android.  Judging by the letter flags every builtin class table in the
    # runtime as mutable state, which is the false positive the desktop gate was
    # written to avoid.
    RE="${BIN}/llvm-readelf"
    [ -x "$RE" ] || RE=readelf
    sz=$("$RE" -S "$dir/libnj2me.so" 2>/dev/null | awk '
            $2 == ".data" || $2 == ".bss" { n += strtonum("0x" $6) }
            $2 == ".data.rel.ro"           { r += strtonum("0x" $6) }
            END { printf "%d %d", n, r }')
    n=${sz% *}; relro=${sz#* }
    if [ "${n:-0}" -ne 0 ]; then
        echo "  $abi: WRITABLE STATIC STATE: $n bytes in .data/.bss"
        fail=1
        continue
    fi
    if [ -n "$FSR2_SDK" ]; then
        runtime="$BIN/../sysroot/usr/lib/$triple/libc++_shared.so"
        cp "$runtime" "$dir/libc++_shared.so" || { fail=1; continue; }
    fi

    printf '  %-12s %9s bytes .so   data+bss=0   .data.rel.ro=%s (read-only after relocation)\n' \
           "$abi" "$(stat -c%s "$dir/libnj2me.so")" "${relro:-0}"
    rm -f "$dir"/*.o "$dir/err"
done

exit $fail
