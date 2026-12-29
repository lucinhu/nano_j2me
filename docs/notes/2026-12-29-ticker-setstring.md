# 2026-12-29 Ticker.setString() restarts display

## Specification

`Ticker.setString(String)` sets the string shown by the ticker; if the ticker
is active and on the display, it immediately begins showing the new string.
The initial string starts from the beginning of its scroll.

## Defect and fix

`Ticker.setString()` stored the new string but left the previous marquee phase
in place and never requested a repaint. After replacing the text, the first
frame could start at an arbitrary scroll offset instead of the beginning, and
the display did not learn that it needed updating.

The setter now resets `tkPhase` to zero and calls `nj_midp_repaint()`. The
phase is reset even before the ticker is attached, so the next display of the
new string starts at the beginning.

## Verification

The Ticker round-trip case in `test_command()` now writes a non-zero phase,
calls `setString("later")`, and verifies the phase is back to zero while
`getString()` still returns the new text. `test_lcdui` reports **14,427
assertions per round, 0 failures** in three create/run/destroy rounds. The
full build, ASan `test_lcdui`, `ctest` (235/238 with the three known
unprovisioned reference-frame tests), and the 119.jar headless 5-frame smoke
run pass.
