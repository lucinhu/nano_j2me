#!/bin/bash
# A paint() that takes many scheduler quanta must finish inside a few
# retro_run() calls.  The libretro port advances the VM clock once per frame;
# the pump used to call port_idle() after every quantum, so a loader inside
# paint() advanced one quantum per displayed frame.  SlowPaintDemo paints
# green only after its loop, and frame 60 must already be green.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HARNESS="${1:-$ROOT/build/test_libretro_frontend}"
CORE="${2:-$ROOT/build/libretro/nano_j2me_libretro.so}"
JAR="${3:-$ROOT/tests/fixtures/slowpaintdemo.jar}"
[ -f "$JAR" ] || { echo "SKIP: no fixture at $JAR"; exit 0; }
[ -x "$HARNESS" ] || { echo "SKIP: no harness at $HARNESS"; exit 0; }
[ -f "$CORE" ] || { echo "SKIP: no core at $CORE"; exit 0; }

fail=0
DUMP="$(mktemp -d)"
trap 'rm -rf "$DUMP"' EXIT

out="$(timeout 60 "$HARNESS" --core "$CORE" --jar "$JAR" \
        --frames 60 --pace-us 16667 --dump-dir "$DUMP/" --dump-every 1 \
        --timeout 40 2>&1)"
rc=$?

say() {
    if [ "$1" = 1 ]; then
        echo "FAIL $2"
        fail=1
    else
        echo "ok   $2"
    fi
}

say $([ "$rc" = 0 ] && echo 0 || echo 1) "the run exits cleanly (exit $rc)"
if printf '%s\n' "$out" | grep -qE 'uncaught exception|thrown:'; then
    say 1 "nothing was thrown"
else
    say 0 "nothing was thrown"
fi

frame="$DUMP/frame-00060.ppm"
if [ ! -f "$frame" ]; then
    say 1 "frame 60 was presented"
else
    say 0 "frame 60 was presented"
    green="$(python3 - "$frame" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read()
i = data.index(b'255\n') + 4
px = data[i:]
n = 0
for k in range(0, len(px) - 2, 3):
    if px[k] < 60 and px[k + 1] > 200 and px[k + 2] < 60:
        n += 1
print(n)
PY
)"
    say $([ "${green:-0}" -ge 1000 ] && echo 0 || echo 1) \
        "frame 60 shows the finished paint (${green:-0} green pixels)"
fi

if [ "$fail" = 0 ]; then
    echo "PASS check_libretro_slowpaint"
else
    echo "FAILED check_libretro_slowpaint"
fi
exit "$fail"
