#!/usr/bin/env bash
#
# Enforce the runtime's "no mutable global state" rule.
#
# Every byte of runtime state must live in an nj_vm instance so that
# nj_vm_destroy() is a complete teardown and several VMs can coexist.  That
# means src/ may contain:
#
#   - `const` file-scope data (native tables, font bitmaps)  -> .rodata, no RAM
#   - stack and heap objects
#
# and nothing else.
#
# WHY THIS RESOLVES SECTION NAMES INSTEAD OF TRUSTING nm LETTERS
# A `const` array of structs that contain pointers (the native registration
# tables, for instance) cannot go in .rodata on a hosted ELF: it needs dynamic
# relocation.  The linker puts it in .data.rel.ro, which the loader maps
# read-only once relocation is done (it lives in the RELRO segment).  nm
# reports those symbols with the same letters as genuine .data, so a
# letter-based check produces false positives.  This script resolves each
# symbol's section index instead. Include data subsections, common symbols,
# and thread-local storage in the writable-state check.
#
# Usage:
#   tools/check_no_statics.sh            # builds the objects itself
#   tools/check_no_statics.sh a.o b.o …  # checks the given objects
#
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CC="${CC:-cc}"

for tool in readelf awk; do
    command -v "$tool" >/dev/null 2>&1 || {
        echo "SKIP: $tool not available" >&2
        exit 0
    }
done

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

SKIPPED=()

# Extra include flags for ports whose SDK is present.  Without these the SDL2
# port would be skipped and its statics never checked, which is exactly the gap
# this gate exists to close.
EXTRA_CFLAGS=()
if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists sdl2 2>/dev/null; then
    while IFS= read -r flag; do
        [ -n "$flag" ] && EXTRA_CFLAGS+=("$flag")
    done < <(pkg-config --cflags sdl2 | tr ' ' '\n')
fi

if [ "$#" -gt 0 ]; then
    OBJS=("$@")
else
    SRCS=()
    while IFS= read -r f; do SRCS+=("$f"); done < <(
        find "$ROOT/src" -name '*.c' 2>/dev/null | sort)
    OBJS=()
    # Independent compiles dominate this check. Use bounded batches and
    # collect results in source order, including any missing platform SDKs.
    jobs=${NJ_STATICS_JOBS:-4}
    if ! [[ $jobs =~ ^[1-9][0-9]*$ ]]; then
        echo "NJ_STATICS_JOBS must be a positive integer" >&2
        exit 2
    fi
    compile_source() {
        local s="$1" rel="$2" o="$3"
        # Compile optional backends with the feature their public API requires.
        # This only selects the object inspected here; it does not change builds.
        local SOURCE_CFLAGS=()
        case "$rel" in
        src/port/gles2/nj_gfx_gles2.c) SOURCE_CFLAGS+=(-DNJ_ENABLE_GFX_ACCEL=1) ;;
        esac
        # LC_ALL=C so the diagnostic we match on below is not localised.
        if ! LC_ALL=C "$CC" -std=c99 -O2 -I"$ROOT/include" -I"$ROOT/src/core" \
                   "${EXTRA_CFLAGS[@]}" "${SOURCE_CFLAGS[@]}" \
                   -c "$s" -o "$o" 2>"$o.err"; then
            # A port's own source legitimately needs its platform SDK
            # (SDL.h, esp_log.h, jni.h).  The gate is about the runtime, so
            # skip those rather than failing on a header this machine does not
            # have - but say so, so a genuine compile error cannot hide here.
            if grep -qE "No such file or directory|fatal error: .*\.h:" "$o.err"; then
                return 77
            fi
            echo "FAIL: cannot compile $rel" >&2
            cat "$o.err" >&2
            return 2
        fi
        return 0
    }

    pids=()
    files=()
    objects=()
    collect_batch() {
        local i rc
        for i in "${!pids[@]}"; do
            wait "${pids[i]}"
            rc=$?
            case "$rc" in
                0) OBJS+=("${objects[i]}") ;;
                77) SKIPPED+=("${files[i]} (needs its platform SDK)") ;;
                *) exit 2 ;;
            esac
        done
        pids=()
        files=()
        objects=()
    }

    for s in "${SRCS[@]}"; do
        rel="${s#"$ROOT"/}"
        # THE ONE EXEMPTION, and it is the ABI's, not the runtime's: libretro
        # entry points are process-wide functions with no userdata pointer, so
        # the core must reach exactly one instance from file scope.  Every
        # byte of MIDlet state still belongs to that one nj_vm, and the core
        # destroys it on retro_unload_game(); see src/port/libretro/.
        case "$rel" in
        src/port/libretro/nj_port_libretro.c)
            SKIPPED+=("$rel (libretro ABI: process-global entry points)")
            continue ;;
        src/port/web/nj_web.c)
            # Same ABI reason as libretro: the njw_* functions are Emscripten
            # exports with no userdata pointer, so the one runner instance is
            # reached from file scope.  The comment at the top of nj_web.c says
            # why that is the ABI and not a shortcut; every byte of MIDlet
            # state still lives in the nj_vm and njw_stop() releases it.
            SKIPPED+=("$rel (Emscripten export ABI: process-global runner)")
            continue ;;
        esac
        o="$TMP/${rel//\//_}.o"
        compile_source "$s" "$rel" "$o" &
        pids+=("$!")
        files+=("$rel")
        objects+=("$o")
        if (( ${#pids[@]} >= jobs )); then collect_batch; fi
    done
    collect_batch
fi

# Join section indices to symbols in a single readelf pass per object. A
# separate shell pipeline per symbol can take minutes on large font objects.
BAD=""
RELRO=0
TOTAL=0
for o in "${OBJS[@]}"; do
    if ! LC_ALL=C readelf -SWs "$o" | awk '
        /^ *\[ *[0-9]+\]/ {
            sub(/^ *\[ */, "")
            sub(/\]/, "")
            sections[$1] = $2
            next
        }
        $4 == "OBJECT" || $4 == "FUNC" || $4 == "TLS" {
            sec = sections[$7]
            if (sec ~ /^\.data\.rel\.ro(\.|$)/) relro++
            else if (sec ~ /^\.(data|bss|sbss|sdata|tbss|tdata)(\.|$)/ || $7 == "COM")
                print $8, "is in", ($7 == "COM" ? "COMMON" : sec)
        }
        END { print relro + 0 }
    ' > "$TMP/symbols"; then
        echo "FAIL: cannot inspect $o" >&2
        exit 2
    fi
    while IFS= read -r line; do
        if [[ $line =~ ^[0-9]+$ ]]; then
            RELRO=$((RELRO + line))
        else
            BAD+="${o##*/}: $line"$'\n'
        fi
    done < "$TMP/symbols"
    TOTAL=$((TOTAL + 1))
done

if [ -n "$BAD" ]; then
    echo "FAIL: the runtime defines writable global state:" >&2
    printf '%s' "$BAD" >&2
    echo >&2
    echo "Every piece of mutable state must belong to an nj_vm instance." >&2
    echo "Read-only tables must be declared 'const' so they land in .rodata" >&2
    echo "(or .data.rel.ro, which is read-only after relocation)." >&2
    exit 1
fi

if [ "${#SKIPPED[@]}" -gt 0 ]; then
    echo "note: skipped ${#SKIPPED[@]} port source(s) that need a platform SDK:"
    for s in "${SKIPPED[@]}"; do
        echo "  $s"
    done
fi

echo "OK: no writable statics across $TOTAL object files" \
     "($RELRO const-pointer tables in .data.rel.ro, read-only at runtime)"
exit 0
