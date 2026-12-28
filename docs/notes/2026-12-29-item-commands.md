# 2026-12-29 Item command storage semantics

## Specification

MIDP 2.0 `Item` Javadoc:

- `addCommand(Command)` throws `NullPointerException` for null and
  `IllegalStateException` inside an Alert. A command already present (tested
  by object reference) is a no-op.
- A command is present if it was added by `addCommand` or
  `setDefaultCommand`, until `removeCommand` removes it.
- `setDefaultCommand(Command)` makes a command that is not yet present behave
  as if `addCommand` had been called for it first. Passing null clears the
  default without removing the previous default command.
- `removeCommand(Command)` removes the command; if it is the default command,
  the default is also cleared. Removing a missing or null command is a no-op.

## Defects and fixes

- `Item` previously stored only `itCmdType` (overwritten by each
  `addCommand`); `itCmds` did not exist and `removeCommand` was a no-op.
- Added a command-reference array `itCmds` (`Command[]`) on `Item`. Commands
  are compared by object identity, inserted without duplicates, compacted on
  removal, and the default is cleared when its command is removed.
- `setDefaultCommand(non-null)` now inserts the command into the list when
  it is not yet present. Passing null leaves existing commands in place.
- `Alert.setIndicator` now rejects a Gauge with any present command using the
  actual list rather than `itCmdType`.

## Verification

`test_item_commands` checks:

- duplicate `addCommand` followed by a single removal makes the Gauge
  command-free (accepted as an Alert indicator);
- `setDefaultCommand` adds the command and `removeCommand` clears both the
  list entry and default;
- `setDefaultCommand(null)` clears only the default while the command still
  blocks indicator acceptance until removed;
- removing one of two commands leaves the other present; null and missing
  removals are no-ops.

`test_lcdui` reports **13,527 assertions per round, 0 failures** in three
create/run/destroy rounds. Full build, ASan, ctest (235/238, three known
unprovisioned reference-frame tests), and 119.jar headless smoke pass.
