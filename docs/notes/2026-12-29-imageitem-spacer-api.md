# 2026-12-29 ImageItem appearance mode and Spacer restrictions

## Specification

- `ImageItem(String label, Image img, int layout, String altText)` is
  specified as equivalent to calling
  `ImageItem(label, image, layout, altText, PLAIN)`. `getAppearanceMode()`
  must therefore return `Item.PLAIN` for objects built with the
  four-argument constructor.
- `Spacer` has no commands and its label is always null. Its `addCommand`,
  `setDefaultCommand`, and `setLabel` methods must always throw
  `IllegalStateException`. Negative minimum sizes throw
  `IllegalArgumentException`.

Sources:

- <https://docs.oracle.com/javame/config/cldc/ref-impl/midp2.0/jsr118/javax/microedition/lcdui/ImageItem.html>
- <https://docs.oracle.com/javame/config/cldc/ref-impl/midp2.0/jsr118/javax/microedition/lcdui/Spacer.html>

## Defects

- Four-argument `ImageItem` set an internal marker and `getAppearanceMode()`
  guessed the mode from the layout value. Because `LAYOUT_LEFT` is 1 and
  `LAYOUT_RIGHT` is 2, these layouts were reported as `HYPERLINK` and
  `BUTTON` instead of `PLAIN`.
- `Spacer` inherited `Item`'s command and label methods, so
  `addCommand`, `setDefaultCommand`, and `setLabel` succeeded rather than
  throwing `IllegalStateException`.

## Fix

- Set `iiAppearance` to `PLAIN` in the four-argument `ImageItem`
  constructor and return the stored appearance mode directly.
- Register Spacer-specific overrides for `addCommand`,
  `setDefaultCommand`, and `setLabel` that raise
  `IllegalStateException`; declare the overrides in the builtin Spacer
  method table.

## Verification

`test_imageitem_spacer` checks that four-argument `ImageItem` with
`LAYOUT_LEFT` and `LAYOUT_RIGHT` still reports `PLAIN`, that a five-argument
`ImageItem` keeps its explicit `HYPERLINK` mode, that `Spacer.getLabel()` is
null, that all three restricted Spacer methods throw
`IllegalStateException` (including `addCommand(null)`), and that a negative
`Spacer.setMinimumSize` throws `IllegalArgumentException`.

`test_lcdui` reports **13,188 assertions per round, 0 failures** in all three
create/run/destroy rounds, including under ASan. The full build succeeds;
`ctest` reports **235/238** (the three known unprovisioned reference-frame
tests). The 119.jar headless 5-frame smoke run completes with 1,156 host
blocks released.
