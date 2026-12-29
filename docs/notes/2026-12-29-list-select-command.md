# 2026-12-29 List select command semantics

## Specification

- Only an `IMPLICIT` `List` has a select action. `setSelectCommand(null)`
  disables it; it must neither throw nor change non-IMPLICIT lists.
- Passing a command other than `List.SELECT_COMMAND` adds it to the List as if
  `addCommand()` had been called first. `List.SELECT_COMMAND` is not added as
  an ordinary command. `getSelectCommand()` reports the configured command
  (or `null` after it is disabled).
- Removing the select command with `removeCommand()` clears the select action
  as if `setSelectCommand(null)` had been called.
- An empty `IMPLICIT` List has no selection and must not invoke the select
  command. The configured command (including the default
  `List.SELECT_COMMAND`) is invoked with the List as the current displayable.

## Defects and fixes

- `list_setSelectCommand` threw `NullPointerException` for `null` and
  `IllegalStateException` on `EXCLUSIVE`/`MULTIPLE` Lists. It now treats
  non-IMPLICIT Lists as a no-op and accepts `null` to clear the action.
- Custom select commands were not added to the List. Non-default commands are
  now added once by identity through the normal `addCommand` path.
- `List` inherited `Displayable.removeCommand` and never cleared the select
  action when its command was removed. Added the `list_removeCommand` override
  and registered it in the List method/native tables.
- `screen_activate` always dispatched the static `List.SELECT_COMMAND` and did
  so even for empty Lists and non-IMPLICIT Lists. It now uses the List's
  configured `lsSelect`, checks that the List is IMPLICIT, non-empty, has a
  selected index, and has a command listener.

## Verification

`test_list_select_command` in `tests/test_lcdui.c` covers the default select
command, empty-List no-invocation, custom command addition and dispatch,
`null` disabling, restoration with `List.SELECT_COMMAND`, removing the select
command, and the non-IMPLICIT no-op. `test_lcdui` reports **14,421 assertions
per round, 0 failures** in three create/run/destroy rounds. The full build,
ASan `test_lcdui`, `ctest` (235/238 with the three known unprovisioned
reference-frame tests), and the 119.jar headless 5-frame smoke run pass.
