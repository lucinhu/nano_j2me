# 2026-12-29 Alert image snapshots and null title/type

## Specification

`Alert.setImage(Image img)` takes a snapshot of `img` immediately when it is
mutable; later changes to the source image must not change what the Alert
displays. The same rule applies to the image supplied to the four-argument
constructor, and calling `setImage(alert.getImage())` refreshes the snapshot.
`Alert.getImage()` continues to return the original image object.

`Alert.setType(AlertType type)` accepts `null` to remove the specific alert
type, and `Displayable.setTitle(String title)` accepts `null` to remove the
title.

## Defect and fix

The Alert implementation stored and painted the caller's image directly, so
mutating a mutable image changed the Alert contents. It now stores a distinct
snapshot in `alSnapshot` (using the same `img_createImage_copy` path as
ImageItem), paints that snapshot, and refreshes it from both constructors and
`setImage`. `setImage` also requests a repaint.

`alert_setType` and `d_setTitle` rejected null with a
`NullPointerException`; both now store null, matching the MIDP API.

## Verification

`test_alert_image_snapshot` checks that `getImage()` returns the original
object, that the Alert snapshot is distinct, that mutating the source from
red to blue leaves the snapshot red, that `setImage` creates a fresh
blue snapshot, that `setImage(null)` clears both, and that null type and
title are accepted and read back as null. `test_lcdui` reports **13,767
assertions per round, 0 failures** in three create/run/destroy rounds.
