# Vodafone V10 J3D on top of Micro3D (2026-12-25)

The Extra2 linkage scan left one runtime class gap in the collected corpus:
`3DBoxing.jar` references nine `com.vodafone.v10.graphics.j3d` classes (plus
the `Graphics3D` interface it reaches through a cast from
`javax.microedition.lcdui.Graphics`). The title's own classes did not bundle
them, so the scan recorded it as a linkage failure.

## What was added

The classes live in `src/midp/nj_j3d.inc`, compiled into
`src/midp/nj_lib_mascot.c` behind `NJ_ENABLE_MASCOT` (enabled by default).
They subclass the existing Mascot Micro3D classes, so there is no second
rasterizer or loader:

| J3D class | Reuses | J3D-specific work |
|---|---|---|
| `Vector3D` | Micro3D `V3` fields | zero/`(III)` constructors, getters/setters, unit, instance/static inner and outer products, static outer returns a J3D object |
| `AffineTrans` | Micro3D `XF` maths | zero `()` constructor, public `([[I)` constructor, `set(int[])`, matrix multiply/rotations/view transform; `transPoint` reproduces J2ME's truncating arithmetic (no `+2048` rounding) |
| `Figure` | `FIG` loading and rendering fields | constructors, `setPosture` validation, `setTexture` plus the JBlend-compatible pattern/texture helpers |
| `ActionTable` | `AT` loaders | constructors and counts |
| `Texture` | `TEX` loaders | constructors taking `isForModel`; the flag is stored in `_blend` so Figure's model-texture rule shares the Micro3D check |
| `FigureLayout` | `FL` projection/scale fields | eager identity `AffineTrans` object (Micro3D's lazy null slot cannot be exposed to Java), default scale 512/512, getters/setters |
| `Light` | `LIG` direction/intensity fields | default direction `(0,0,4096)`, dir intensity 4096, ambient 0, plus null/direction validation |
| `Effect3D` | `FX` fields | shading constants and constructors; validates shading and threshold values; packs toon params into Micro3D's 32-bit `_sh` form (bit 0 shading, bits 8-15 threshold, 16-23 high, 24-31 low); sphere-map setter rejects model textures |
| `Util3D` | Micro3D fixed-point maths | `sqrt`, `sin`, `cos`; negative sqrt raises `IllegalArgumentException` |
| `Graphics3D` | — | interface with the 47 FreeJ2ME/JBlend constants and six methods, plus a `Graphics` implementation |

`Graphics` gains the six interface methods and takes `Graphics3D` as its
superclass, so `g instanceof Graphics3D` is true. It does not gain any
fields. Each call creates a rooted, temporary Micro3D `Graphics3D`, binds the
same `Graphics`, runs the corresponding Micro3D scene operation and releases
it. `flush()` is a no-op because every entry point already flushes; unlike
J2ME-Loader, `renderFigure`/`renderPrimitives`/`drawCommandList` render
immediately per call instead of queuing until `flush()`. `3DBoxing` only calls
`drawFigure`, and single-call immediate drawing is equivalent there. Titles
that rely on deferring several queued commands and flushing them together
would need a real queue; the command-list and primitive coverage otherwise
matches the documented Micro3D subset.

The `Graphics` method table grew from 64 to 70 entries. Old saved snapshots
with the 64-entry layout are accepted through `legacy_method_prefix()` in
`src/core/nj_save.c`. Building with `NJ_ENABLE_MASCOT=0` leaves Graphics on
`java/lang/Object` with 64 methods and compiles the J3D entry points as an
empty table and a no-op late initializer; the J3D classes are absent, as they
are for all other Micro3D classes in that configuration.

## Verification

- `tests/test_mascot.c` adds `test_j3d()`: all 10 classes register,
  `Graphics` is assignable to `Graphics3D`, all six methods and all 47
  constants are present, and Vector3D/AffineTrans/FigureLayout/Light/
  Effect3D/Util3D and resource loading are exercised. Result:
  **333 checks, 0 failures**.
- `3DBoxing.jar` (from `.local-tools/debug-runs/corpus-20261225-extra2/`)
  passes the corpus gate:

  ```text
  NJ_FRAMES=600 NJ_TIMEOUT=20 tools/run_game_corpus.sh --dir /tmp/j3dtest/games
  3DBoxing 176x208 15 frames 14 colours CHANGED=1 THR=2 IO=0 GFX=3600 PASS (static picture)
  passed: 1 failed: 0
  ```

  A 120-frame headless run exits 0. The title catches
  `MediaException: unsupported protocol: resource` for its WAV/MIDI resource
  names; that resource-protocol gap was unrelated to J3D and was closed by
  [the media resource locator note](2026-12-26-media-resource-locator.md).
- Full `ctest --test-dir build --output-on-failure -j4`: **235/235 passed**.
- A separate `NJ_ENABLE_MASCOT=0` build compiles; `test_mascot` skips,
  `test_lcdui` passes 11862 assertions and `test_save` passes 2669 checks.

The three `javax.microedition.m2g.SVG*` classes in `119.jar` remain the other
known class gap from the Extra2 scan; they are not part of this work.
