#!/bin/bash
# Thread.yield() as a clock wait.
#
# YieldDemo runs the shape 傲世三国志－群雄争霸_5633 ships: the game thread calls
# repaint(), then polls the clock with `while (deadline > now) Thread.yield();`
# for a 70 ms deadline.  A handset scheduler keeps such a poll cheap because the
# paint thread gets its share; a cooperative VM that returns immediately from
# yield() instead keeps the poller runnable for the whole wait, splits the
# frame's bytecode quanta with it, and pays a million native calls and a million
# clock reads per frame for nothing.  At 8x that title cost 24.3 ms/frame of
# which the drawing was 6.1 ms.
#
# The runtime paces the spin after NJ_YIELD_SPIN_LIMIT yields inside one display
# frame (thread_yield() in src/core/nj_lib_thread.c).  This checker holds both
# halves of that deal:
#
#   YIELD frame=<n> spins=<m>   one line per presented frame, from paint()
#
#   - the screen is still painted, and the last presented frame is the red block
#     paint() draws: a pace that stranded the spin would stop the loop, and one
#     that strangled the paint thread would leave a frame nobody drew;
#   - spins per presented frame stay small.  Unpaced, this loop runs millions of
#     iterations between two frames (the run does not even finish in a minute);
#     paced, it burns the threshold and then waits for the next frame.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${NJ_BIN:-$ROOT/build/nj2me}"
JAR="${1:-$ROOT/tests/fixtures/yielddemo.jar}"
[ -f "$JAR" ] || { echo "SKIP: no fixture at $JAR"; exit 0; }
[ -x "$BIN" ] || { echo "SKIP: no emulator at $BIN"; exit 0; }

fail=0
DUMP="$(mktemp -d)"
trap 'rm -rf "$DUMP"' EXIT

out="$(timeout 120 "$BIN" --port headless --heap 8 --size 176x208 --fps 30 \
        --deterministic --run-frames 40 --dump-frames "$DUMP/" --dump-every 1 \
        --stats "$JAR" 2>&1)"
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

line="$(printf '%s\n' "$out" | grep '^YIELD frame=' | tail -1 || true)"
say $([ -n "$line" ] && echo 0 || echo 1) "the game thread kept a frame loop running"
frame="$(printf '%s\n' "$line" | sed -n 's/.*frame=\([0-9]*\).*/\1/p')"
spins="$(printf '%s\n' "$line" | sed -n 's/.*spins=\([0-9]*\).*/\1/p')"
say $([ -n "${frame:-}" ] && [ "${frame:-0}" -ge 20 ] && echo 0 || echo 1) \
    "the loop presented frames for the whole run (frame=${frame:-none})"

if [ -n "${frame:-}" ] && [ "${frame:-0}" -gt 0 ]; then
    per=$(( ${spins:-0} / frame ))
    say $([ "$per" -lt 5000 ] && echo 0 || echo 1) \
        "the yield spin is paced, not run flat out (${per} spins/frame)"
else
    say 1 "the yield spin is paced, not run flat out (no frame line)"
fi

# The frame budget bounds the whole run, so a spin that consumed the frame's
# bytecodes shows up here even if the per-frame counter were game-reported.
bc="$(printf '%s\n' "$out" | sed -n 's/.*bytecodes=\([0-9]*\).*/\1/p' | tail -1)"
say $([ -n "${bc:-}" ] && [ "${bc:-0}" -lt 2000000 ] && echo 0 || echo 1) \
    "the run stayed inside a sane bytecode budget (bytecodes=${bc:-none})"

last="$(ls "$DUMP"/*.ppm 2>/dev/null | sort | tail -1)"
if [ -z "$last" ]; then
    say 1 "the run presented a frame at all"
else
    red="$(python3 - "$last" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read()
i = data.index(b'255\n') + 4
px = data[i:]
n = 0
for k in range(0, len(px) - 2, 3):
    if px[k] > 200 and px[k + 1] < 60 and px[k + 2] < 60:
        n += 1
print(n)
PY
)"
    say $([ "${red:-0}" -ge 100 ] && echo 0 || echo 1) \
        "the last presented frame holds what paint() drew (${red:-0} red pixels)"
fi

if [ "$fail" = 0 ]; then
    echo "PASS check_yield_pace"
else
    echo "FAILED check_yield_pace"
fi
exit "$fail"
