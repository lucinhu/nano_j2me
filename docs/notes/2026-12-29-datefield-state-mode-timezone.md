# 2026-12-29 DateField uninitialized state, input mode and time zone

## Specification

- `DateField` starts in the uninitialized state and `getDate()` returns null
  until a value is set. `setDate(null)` returns the field to that state.
- `getInputMode()`/`setInputMode(int)` use DATE (1), TIME (2) and DATE_TIME
  (3). Any other input mode throws `IllegalArgumentException`.
- Values have minute precision. DATE strips the time of day; TIME requires the
  date part to be 1970-01-01 in the field's zone (otherwise the field becomes
  uninitialized); DATE_TIME keeps both.
- Calendar calculations use the field's `TimeZone`, or the system default when
  no zone was supplied. Calculation is done in that zone; `getDate()` returns
  the corresponding UTC instant.
- From the MIDP 2.0 `DateField` Javadoc.

## Defects and fixes

- The constructors initialized `dfTime` with the current time, and
  `setDate(null)` stored epoch 0, so a new or cleared field returned a Date
  instead of null. Added the `dfValid` field and the uninitialized state.
- `getInputMode()` read a separate `dfInputMode` field initialized to -1, and
  `setInputMode` accepted 0..10 without changing the actual mode. The getter
  and setter now use `dfMode`, require 1..3, and update the displayed field.
- `setDate`/`getDate` did not truncate seconds, did not handle the DATE or
  TIME rules, and `df_format` ignored the field's zone (always UTC). Reworked
  the conversion with civil-date helpers, local-zone minute truncation, TIME
  zero-epoch validation, DATE time clearing, and value-aware text formatting.
- DateField up/down handling on an uninitialized field now starts from the
  current time instead of epoch 0.
- `TimeZone.getRawOffset()` already returns milliseconds; conversion now
  uses it directly.

## Verification

Updated `test_widgets` covers uninitialized construction, `setDate(null)`,
minute truncation, DATE clearing, TIME rejection of non-zero-epoch dates,
minute truncation in TIME mode, invalid `setInputMode` throwing and keeping
the previous mode, and a GMT+02:00 DATE truncation. `test_lcdui` reports
**13,947 assertions per round, 0 failures** in three create/run/destroy
rounds. The full build, ASan `test_lcdui`, `ctest` (235/238, with the three
known unprovisioned reference-frame tests), and the 119.jar headless 5-frame
smoke run pass.
