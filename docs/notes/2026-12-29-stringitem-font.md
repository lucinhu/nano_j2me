# 2026-12-29 StringItem preferred font

## Specification

MIDP `StringItem.setFont(Font font)` documents that `font` "must be a valid
Font object or null". A null font means the implementation uses its default
font. `StringItem.getFont()` "returns the font that had been set by the
application, even if that value had been disregarded by the implementation.
If no font had been set by the application, or if the application explicitly
set the font to null, the value is the default font chosen by the
implementation."

Contract source:
<https://docs.oracle.com/javame/config/cldc/ref-impl/midp2.0/jsr118/javax/microedition/lcdui/StringItem.html>

## Defect

`src/midp/lcdui/items.inc`:

- `si_setFont` threw `NullPointerException` when passed null, although the
  API requires null to reset to the default font.
- `si_getFont` returned the raw `siFont` field, so an unset or null font
  produced Java `null` instead of `Font.getDefaultFont()`.

## Fix

- `si_setFont` stores null directly.
- `si_getFont` falls back to `Font.sDefault`, creating it with the same
  `font_intern(0, 0, 0)` cache used by the other LCDUI defaults when it is
  not yet initialized.

## Verification

`tests/test_lcdui.c` adds `test_stringitem_font`: a fresh `StringItem`'s
`getFont()` equals `Font.getDefaultFont()`, a custom font is returned after
`setFont(custom)`, and `setFont(null)` restores the default font.

`test_lcdui` reports **13,116 assertions in each of three create/run/destroy
rounds, 0 failures**. The ASan build reports the same. Full build succeeds;
`ctest --test-dir build` reports **235/238**, with the three failures being
the pre-existing unprovisioned `check_reference_frame*` tests. The 119.jar
headless 5-frame smoke run completes (Doom.Doom, 1,156 host blocks
released).
