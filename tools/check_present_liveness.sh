#!/bin/bash
# A presented frame is the frame the title painted, not a stale one.
#
# The HD present path can skip work when a frame has not changed, and the
# direct Canvas present hands the presenter a companion other than the screen
# mirror.  Both are only safe if what reaches the screen follows paint(): a
# presenter that keeps showing an old companion, or a companion that stops
# being updated, looks perfectly healthy in fps and in the logical framebuffer
# while the picture is frozen.
#
# FlashDemo makes that observable: it paints a full-screen opaque Canvas every
# 100 ms with a grey level and a white bar that both follow a counter.  Three
# dumps 10 frames apart therefore have to differ, and the bar has to move.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${NJ_BIN:-$ROOT/build/nj2me}"
JAR="${1:-$ROOT/tests/fixtures/flashdemo.jar}"
[ -f "$JAR" ] || { echo "SKIP: no fixture at $JAR"; exit 0; }
[ -x "$BIN" ] || { echo "SKIP: no emulator at $BIN"; exit 0; }

fail=0
DUMP="$(mktemp -d)"
trap 'rm -rf "$DUMP"' EXIT

out="$(timeout 120 "$BIN" --port headless --size 176x208 --render-scale 8 \
        --deterministic --run-frames 40 --fps 30 --dump-every 10 \
        --dump-frames "$DUMP/" --stats "$JAR" 2>&1)"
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

n="$(ls "$DUMP"/*.ppm 2>/dev/null | wc -l)"
say $([ "${n:-0}" -ge 3 ] && echo 0 || echo 1) \
    "the run dumped at least three frames (${n:-0})"

if [ "${n:-0}" -ge 3 ]; then
    python3 - "$DUMP" <<'PY'
import glob, sys

def read_ppm(path):
    data = open(path, 'rb').read()
    end = 0
    fields = []
    while len(fields) < 4:
        while data[end:end + 1].isspace():
            end += 1
        if data[end:end + 1] == b'#':
            while data[end:end + 1] != b'\n':
                end += 1
            continue
        start = end
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[start:end])
    end += 1
    w, h = int(fields[1]), int(fields[2])
    return w, h, data[end:end + w * h * 3]

frames = sorted(glob.glob(sys.argv[1] + '/*.ppm'))
w, h, first = read_ppm(frames[0])
bad = 0
bars = []
for path in frames:
    fw, fh, px = read_ppm(path)
    if (fw, fh) != (w, h):
        print("FAIL frame sizes differ: %s" % path)
        bad = 1
        continue
    white = [x for x in range(0, w, 4)
             if all(px[(y * w + x) * 3] > 200 for y in range(0, h, 16))]
    bars.append(white[0] if white else -1)
    if not white:
        print("FAIL %s has no bar column" % path)
        bad = 1
for a, b in zip(frames, frames[1:]):
    _, _, pa = read_ppm(a)
    _, _, pb = read_ppm(b)
    diff = sum(1 for i in range(0, len(pa), 3) if pa[i:i + 3] != pb[i:i + 3])
    share = diff / (w * h)
    if share < 0.005:
        print("FAIL %s and %s are the same picture (%.4f differ)" % (a, b, share))
        bad = 1
if len(set(bars)) < 2:
    print("FAIL the bar never moved (columns %s)" % bars)
    bad = 1
if bad == 0:
    print("ok   the presented pictures follow paint() (%d frames, bar columns %s)"
          % (len(frames), bars))
sys.exit(1 if bad else 0)
PY
    say $? "the presented pictures follow paint()"
fi

if [ "$fail" = 0 ]; then
    echo "PASS check_present_liveness"
else
    echo "FAILED check_present_liveness"
fi
exit "$fail"
