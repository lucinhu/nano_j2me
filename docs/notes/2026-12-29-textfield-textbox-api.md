# 2026-12-29 TextField / TextBox API semantics

## Specification

- Constraint values are a bitwise combination of a kind (ANY=0, EMAILADDR=1,
  NUMERIC=2, PHONENUMBER=3, URL=4, DECIMAL=5) and flags. An unknown kind or
  unknown high bit throws `IllegalArgumentException` from the constructor and
  `setConstraints`.
- NUMERIC accepts an empty string or `-?digits+`; DECIMAL accepts an empty
  string or `-?(digits+(.digits*)?|.digits+)`. Other kinds keep their existing
  character rules (`email`, printable ASCII, phone characters, URL).
- `setString(null)` clears the field. `setChars(null, off, len)` also clears
  the field after ignoring the range arguments; a non-null source validates
  `off`/`len` (AIOOBE), max size and the constraints (IAE). `getChars` throws
  `ArrayIndexOutOfBoundsException` when the destination is too short.
- `insert` clamps the position into `0..size`, then validates the resulting
  text against `maxSize` and the constraints. `delete` validates its range
  (SIOOBE) and the resulting text against the constraints (IAE).
- `setMaxSize` must be positive, truncates to the new limit, and rejects a
  truncated prefix that violates the constraints without changing state.
  `setConstraints` rejects unknown bits and clears text that violates the new
  constraints. `setInitialInputMode(null)` is accepted.
- From the MIDP 2.0 `TextField` and `TextBox` Javadocs.

## Defects and fixes

- Both editors stored constraints without rejecting unknown high bits, accepted
  NUMERIC values with malformed minus signs, and DECIMAL strings with more than
  one dot or a dot without digits. Added a shared full constraint check and
  strict NUMERIC/DECIMAL validators.
- `setConstraints` left incompatible text in place (or threw) instead of
  clearing it; wrong-bit masks could hide an invalid kind. It now validates the
  whole word, stores the constraints, and clears incompatible text.
- `setString(null)` and `setChars(null, ...)` threw NPE and left text intact.
  Both now clear the editor; non-null range checks avoid signed overflow.
- `getChars` silently truncated to the destination length instead of throwing
  `ArrayIndexOutOfBoundsException`.
- `setMaxSize` rejected any size below the current text length without
  truncating, and did not update `tfText`/`tbText` or the caret. It now builds
  the truncated prefix, validates it against the constraints first, updates the
  backing text/caret, and only then commits the new limit.
- `insert` threw on out-of-range positions instead of clamping them, validated
  only the inserted slice rather than the complete resulting string, and could
  overflow `cur + len`. It now clamps, allocates safely, and validates the full
  result. `delete` now validates the full result and adjusts the caret instead
  of moving it to `off`.
- TextField's non-standard initial-input-mode accessors now round-trip null;
  TextBox's setter now accepts null.

## Verification

`test_text_input_api` in `tests/test_lcdui.c` covers constructor and
`setConstraints` bit validation, all NUMERIC/DECIMAL edge cases, null clearing,
`getChars` destination checks, `setChars` range and overflow checks, insert
position clamping and result validation, delete bounds, max-size truncation
with state preservation, caret adjustment, and initial-input-mode null handling
for both TextField and TextBox. `test_lcdui` reports **14,343 assertions per
round, 0 failures** in three create/run/destroy rounds. The full build, ASan
`test_lcdui`, `ctest` (235/238, with the three known unprovisioned
reference-frame tests), and the 119.jar headless 5-frame smoke run pass.
