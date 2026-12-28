# 2026-12-29 ImageItem mutable-image snapshot

## Specification

`ImageItem` accepts mutable images. For a mutable image, MIDP specifies that
the effect is as if a snapshot of its contents is taken when the
`ImageItem` is constructed and again immediately before each call to
`setImage`. The snapshot is used whenever the `ImageItem` is displayed; later
drawing into the original mutable image does not change the displayed
contents until `setImage` is called again. `getImage()` continues to return
the image supplied by the application.

Source:
<https://docs.oracle.com/javame/config/cldc/ref-impl/midp2.0/jsr118/javax/microedition/lcdui/ImageItem.html>

## Defect

Both `ImageItem` constructors and `ii_setImage` stored the application's
`Image` reference directly in the field used for painting and sizing. A
subsequent draw into a mutable image therefore changed the displayed item
without a `setImage` call, violating the snapshot rule.

## Fix

- `ii_snapshot` uses `Image.createImage(Image)` semantics
  (`img_createImage_copy`) to build an immutable copy.
- Both constructors and `ii_setImage` store the original in `iiImage`
  (returned by `getImage()`) and the immutable snapshot in the `Item.itImage`
  field used by measurement, rendering, and List icon synchronization.
- `setImage(null)` clears both; a new `setImage` takes a fresh snapshot and
  repaints.

## Verification

`test_imageitem_snapshot` draws red into a mutable image, constructs an
`ImageItem`, checks that `getImage()` is the original object while the
stored snapshot is distinct and red, then paints the original blue. The
original reads blue while the snapshot stays red. Calling
`setImage(original)` refreshes the snapshot to blue, and `setImage(null)`
clears both `getImage()` and the snapshot.

`test_lcdui` reports **13,263 assertions per round, 0 failures** in three
create/run/destroy rounds, including under ASan. Full `ctest` is 235/238
(three known unprovisioned reference-frame tests); the 119.jar headless
5-frame smoke run completes.
