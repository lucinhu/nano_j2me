# 2026-12-29 Command command-type validation

## Specification

All three MIDP 2.0 `Command` constructors require `commandType` to be one of
the defined command type constants (SCREEN=1 through ITEM=8), and throw
`IllegalArgumentException` otherwise:

- `Command(String label, int commandType, int priority)`
- `Command(String longLabel, int commandType, int priority, int mnemonic)`
- `Command(String shortLabel, String longLabel, int commandType, int priority)`

## Defect and fix

The constructors accepted any integer command type. Each now validates the
type after the required-label null check and throws
`IllegalArgumentException("invalid command type")` for values outside 1..8.

## Verification

`test_command` now verifies that type 0 is rejected by the 3-argument form,
type 9 by the mnemonic form, and type 0 by the short/long label form, and
that ITEM (8) remains accepted. `test_lcdui` reports **13,542 assertions per
round, 0 failures** in three create/run/destroy rounds.
