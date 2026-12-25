# FullCanvas override for JARs carrying FullCn (2026-12-26)

## The gap

`3D FerrariExperience.jar` (from the 1279-title corpus) exits with
`ClassCastException: ... cannot be cast to com/hellomoto/fullscreen/FullCn`
before its first frame. The JAR bundles both
`com/nokia/mid/ui/FullCanvas` and `com/hellomoto/fullscreen/FullCn`; its
`FullCanvas` extends `FullCn`, and a game subclass extends that `FullCanvas`
before being checked as `FullCn`. The runtime's built-in `FullCanvas` is a
direct `Canvas` subclass, and built-ins normally shadow classes with the same
name in a JAR, so the bundled `FullCanvas` was never loaded.

## The fix

`nj_class_apply_app_override()` in `src/core/nj_class.c` runs at the end of
`nj_app_open_with_jad()` in `src/core/nj_app.c`, after the JAR is installed as
the class source but before any MIDlet class is resolved. It applies one
deliberately narrow rule:

1. The JAR must contain both `com/nokia/mid/ui/FullCanvas` and
   `com/hellomoto/fullscreen/FullCn`.
2. The JAR's `FullCanvas` class file must name
   `com/hellomoto/fullscreen/FullCn` as its superclass.
3. The candidate is parsed into a new class record; the old built-in record is
   removed from its hash chain and its `vm->classes[]` slot is replaced in
   place. It is not appended as a second class with the same name, because
   snapshot loading requires unique class names.

After replacement the CP cache, class/field lookup memos and bridge cache are
cleared, and the resolver state is reset. Any JAR that lacks both classes, or
whose `FullCanvas` does not extend `FullCn`, keeps the built-in Nokia class.
All other built-in classes still shadow same-named JAR classes as before.

## Verification

- `tests/fullcn/` builds two fixtures through `tools/make_fullcn_jar.sh`.
  `test_fullcanvas_override` runs `fullcndemo.jar` (both classes present) and
  asserts the game subclass is an instance of `FullCn` with its 176x220
  dimensions and that `FullCanvas`'s superclass is
  `com.hellomoto.fullscreen.FullCn`.
  `test_fullcanvas_builtin` runs `fullcanvas_only.jar` (no `FullCn` entry) and
  asserts the built-in `FullCanvas` remains a direct `Canvas` subclass.
- Full `ctest --test-dir build --output-on-failure -j4`: **237/237 passed**,
  including the two new tests. Evidence:
  `.local-tools/debug-runs/fullcn-override-20261226/ctest.log`.
- `3D FerrariExperience.jar` now passes the corpus gate:

  ```text
  NJ_FRAMES=600 NJ_TIMEOUT=30 tools/run_game_corpus.sh --dir /tmp/fullcn-check
  3D FerrariExperience 176x208 15 frames 246 colours CHANGED=2 THR=2 IO=8 GFX=4973 PASS
  passed: 1 failed: 0
  ```

  A 120-frame headless run exits 0 with no `ClassCastException`. Evidence:
  `.local-tools/debug-runs/fullcn-override-20261226/ferrari-120.log` and
  `.local-tools/debug-runs/fullcn-override-20261226/ferrari-gate.log`.
- A fatal-only sweep over 53 distinct collected JARs that bundle both
  `FullCanvas` and `FullCn`: **0 fatal / 53**, `known 0`. Evidence:
  `.local-tools/debug-runs/fullcn-override-20261226/fatal-sweep.log`.
