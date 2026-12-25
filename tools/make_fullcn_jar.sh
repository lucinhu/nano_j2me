#!/bin/sh
# Build two fixtures for the app-level FullCanvas override:
#   tests/fixtures/fullcndemo.jar     FullCn + FullCanvas(extends FullCn)
#   tests/fixtures/fullcanvas_only.jar FullCanvas(extends FullCn), no FullCn
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUTDIR="${1:-$ROOT/tests/fixtures}"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT INT TERM

STUBS="$WORK/stubs/classes"
python3 "$ROOT/tools/midp_stubs.py" --out "$WORK/stubs" --quiet >/dev/null
rm -f "$STUBS/com/nokia/mid/ui/FullCanvas.class"

javac --release 8 -nowarn -classpath "$STUBS" -d "$WORK/classes" \
    "$ROOT/tests/fullcn/com/hellomoto/fullscreen/FullCn.java" \
    "$ROOT/tests/fullcn/com/nokia/mid/ui/FullCanvas.java" \
    "$ROOT/tests/fullcn/FullCanvasDemo.java" \
    "$ROOT/tests/fullcn/BuiltinProbe.java"

mkdir -p "$WORK/classes/META-INF" "$OUTDIR"
cat > "$WORK/classes/META-INF/MANIFEST.MF" <<'MF'
Manifest-Version: 1.0
MIDlet-Name: FullCanvas override fixture
MIDlet-Vendor: nano_j2me
MIDlet-Version: 1.0
MF

( cd "$WORK/classes" && jar cfm "$OUTDIR/fullcndemo.jar" META-INF/MANIFEST.MF \
    FullCanvasDemo.class com/hellomoto/fullscreen/FullCn.class com/nokia/mid/ui/FullCanvas.class )
( cd "$WORK/classes" && jar cfm "$OUTDIR/fullcanvas_only.jar" META-INF/MANIFEST.MF \
    BuiltinProbe.class com/nokia/mid/ui/FullCanvas.class )

echo "wrote $OUTDIR/fullcndemo.jar and $OUTDIR/fullcanvas_only.jar"
