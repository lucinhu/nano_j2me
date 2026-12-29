# 2026-12-29 Display constants, image queries, setCurrentItem and backlight/vibration

## Specification

- `Display.LIST_ELEMENT`, `CHOICE_GROUP_ELEMENT`, and `ALERT` are 1, 2, and 3.
  There are no `TEXT_ELEMENT` or `IMAGE_ELEMENT` constants.
- `Display.getBestImageWidth/Height(int imageType)` accepts only those three
  image types and throws `IllegalArgumentException` for anything else.
- `Display.setCurrentItem(Item)` rejects null with `NullPointerException`; an
  Item without a container, or owned by an Alert, is an
  `IllegalStateException`.
- `Display.numAlphaLevels()` never returns less than 2.
- `Display.flashBacklight(int)` and `Display.vibrate(int)` throw
  `IllegalArgumentException` for negative durations and return a boolean
  indicating whether the feature can be controlled in the foreground.

Sources: MIDP 2.0 `Display` Javadoc.

## Defects and fixes

- The runtime declared `LIST_ELEMENT = 0`, `TEXT_ELEMENT = 1`, and
  `IMAGE_ELEMENT = 2`. The field table and late initialization now expose
  `LIST_ELEMENT = 1`, `CHOICE_GROUP_ELEMENT = 2`, and `ALERT = 3`.
- `getBestImageWidth/Height` ignored the image type; they now validate 1..3.
- `setCurrentItem` silently ignored unowned Items and did not reject an
  Alert-owned Item. Both cases now throw `IllegalStateException`.
- `numAlphaLevels` returned 1 without alpha support (below the required
  minimum); it now returns 2 for the non-alpha display.
- The instance method and generated stubs declared
  `void flashBacklight(int)` (descriptor `(I)V`). MIDP's method is
  `boolean flashBacklight(int)`; the method table, native dispatch table,
  and `tools/midp_stubs.py` now use `(I)Z`. Negative durations throw
  `IllegalArgumentException`, and the method reports false on current ports
  without a backlight hook. `vibrate` likewise reports true only when a port
  vibrate hook exists.

## Verification

`test_constants` checks the three official values, and `test_display_api`
covers valid and invalid image-query types, null/unowned/Alert-owned
`setCurrentItem` failures, switching to an owned Form, the alpha-level
minimum, the backlight/vibration negative-duration exceptions, and the
boolean return values. `test_lcdui` reports **13,881 assertions per round,
0 failures** in three create/run/destroy rounds. The full build, ASan
`test_lcdui`, `ctest` (235/238, with the three known unprovisioned
reference-frame tests), and the 119.jar headless 5-frame smoke run pass.
