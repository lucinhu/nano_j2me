# 2026-12-29 ChoiceGroup selection and fonts

## Specification

MIDP `ChoiceGroup` (`javax.microedition.lcdui.ChoiceGroup`) extends
`Choice`. From the JSR-118 Javadoc:

- `Choice.MULTIPLE` groups start with no element selected; `EXCLUSIVE` and
  `POPUP` groups select the first element when constructed or when elements
  are inserted into an empty group.
- `getSelectedIndex()` returns -1 for `MULTIPLE` groups and for empty or
  unselected single-choice groups, otherwise the selected element index.
- `isSelected(index)` and `setSelectedIndex(index, selected)` validate the
  index. For `MULTIPLE` each flag is independent; for single-choice types
  `selected == false` is ignored and `selected == true` clears every other
  selection.
- `getSelectedFlags(boolean[])` / `setSelectedFlags(boolean[])` require the
  array to be non-null and at least as long as the group (short arrays throw
  `IllegalArgumentException`). Slots beyond the element count are cleared.
  For `MULTIPLE` all flags are independent; for single-choice types
  `setSelectedFlags` selects the first true entry, or the first element when
  no entry is true.
- `setFitPolicy(int)` accepts only `TEXT_WRAP_DEFAULT`, `TEXT_WRAP_ON` and
  `TEXT_WRAP_OFF`; other values throw `IllegalArgumentException`.
- `setFont(index, font)` stores a font per element; null resets that element
  to the default. `getFont(index)` returns the per-element font or
  `Font.getDefaultFont()`; out-of-range indexes (including -1) throw
  `IndexOutOfBoundsException`.
- Constructors reject null string arrays, mismatched string/image arrays and
  unsupported choice types.

The contract was read from the official MIDP 2.0 Javadoc at
<https://docs.oracle.com/javame/config/cldc/ref-impl/midp2.0/jsr118/javax/microedition/lcdui/ChoiceGroup.html>
and its `Choice` superinterface.

## Defect

`src/midp/lcdui/editors.inc` had several deviations:

- A single shared `cgFont` was used for the whole group; `setFont` rejected
  null and accepted index -1, while `getFont` never fell back to the
  default font.
- Insert and delete shifted strings/images but not selection flags, fonts
  or the selection cursor consistently; append had a separate path that
  selected the first element even when other elements existed.
- `setSelectedIndex(index, false)` behaved differently for single-choice
  types (implicit groups threw instead of ignoring false), and
  `setSelectedFlags` did not validate short arrays or clear trailing
  returned slots.
- `getSelectedIndex()` could return a row index for MULTIPLE groups.
- `setFitPolicy` collapsed every nonzero value to `TEXT_WRAP_ON`.

## Fix

- `src/midp/nj_lib_lcdui.c` adds `cgFonts` (`Font[]`) to ChoiceGroup's
  fields.
- `editors.inc` adds per-element font storage and resizing, fixes
  `cg_ensure`/`cg_shift` to move all parallel arrays, unifies append with
  insert (shifting selection/fonts/cursor), rewrites delete/deleteAll
  selection handling, validates selection indexes before changing flags,
  implements MULTIPLE independent flags and single-choice exclusive
  selection for both overloads, validates flags array null/length and
  clears trailing slots, validates fit policy 0..2, and implements
  per-element `setFont`/`getFont` with null reset and default fallback.

## Verification

`tests/test_lcdui.c` adds a ChoiceGroup block covering construction
selection defaults and invalid constructors, MULTIPLE independent selection
and flags, single-choice false-ignore/exclusive behavior, invalid indexes,
short and null flags arrays, oversized `getSelectedFlags` clearing,
insert/delete/deleteAll selection and cursor shifts, per-element fonts,
null reset, default fallback, invalid font indexes and fit-policy range
validation.

`test_lcdui` reports **13,092 assertions in each of three create/run/destroy
rounds, 0 failures**. The ASan build reports the same. Full build succeeds;
`ctest --test-dir build` reports **235/238**, with the three failures being
the pre-existing unprovisioned `check_reference_frame*` tests. The 119.jar
headless 5-frame smoke run completes (Doom.Doom, 1,156 host blocks
released).
