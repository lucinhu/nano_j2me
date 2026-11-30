#!/usr/bin/env bash
#
# Build the frame-liveness fixture.
#
# FlashDemo repaints a full-screen opaque Canvas every 100 ms with a colour
# and a moving bar that both follow a counter, so two dumps taken a few frames
# apart have to differ whenever the presenter shows the frame paint() produced.
# tools/check_present_liveness.sh holds the expectations; this only builds the
# JAR.
#
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/tests/fixtures/flashdemo.jar}"
case "$OUT" in /*) ;; *) OUT="$ROOT/$OUT" ;; esac

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/classes/META-INF"

STUBS="$(python3 "$ROOT/tools/midp_stubs.py" --quiet)"
javac --release 8 -nowarn -classpath "$STUBS" -d "$WORK/classes" \
    "$ROOT/tests/flashdemo/FlashDemo.java"

printf 'Manifest-Version: 1.0\r\nMIDlet-Name: FlashDemo\r\nMIDlet-1: FlashDemo, , FlashDemo\r\n\r\n' \
    > "$WORK/classes/META-INF/MANIFEST.MF"
mkdir -p "$(dirname "$OUT")"
( cd "$WORK/classes" && jar cfm "$OUT" META-INF/MANIFEST.MF *.class )
echo "wrote $OUT"
