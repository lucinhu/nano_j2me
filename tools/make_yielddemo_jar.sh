#!/usr/bin/env bash
#
# Build the Thread.yield()-spin fixture.
#
# YieldDemo polls the clock with `while (deadline > now) Thread.yield();` from
# its game thread - the shape 傲世三国志－群雄争霸_5633 ships.  tools/check_yield_pace.sh
# holds the expectations; this only builds the JAR.
#
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/tests/fixtures/yielddemo.jar}"
case "$OUT" in /*) ;; *) OUT="$ROOT/$OUT" ;; esac

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/classes/META-INF"

STUBS="$(python3 "$ROOT/tools/midp_stubs.py" --quiet)"
javac --release 8 -nowarn -classpath "$STUBS" -d "$WORK/classes" \
    "$ROOT/tests/yielddemo/YieldDemo.java"

printf 'Manifest-Version: 1.0\r\nMIDlet-Name: YieldDemo\r\nMIDlet-1: YieldDemo, , YieldDemo\r\n\r\n' \
    > "$WORK/classes/META-INF/MANIFEST.MF"
mkdir -p "$(dirname "$OUT")"
( cd "$WORK/classes" && jar cfm "$OUT" META-INF/MANIFEST.MF *.class )
echo "wrote $OUT"
