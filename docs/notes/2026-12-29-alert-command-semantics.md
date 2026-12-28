# 2026-12-29 Alert command and default-listener semantics

## Specification

`Alert` always has at least one command. It starts with the implicit
`DISMISS_COMMAND`; adding another command removes it, and removing the last
application command restores it. Explicitly adding or removing
`DISMISS_COMMAND` is a no-op. With two or more commands the Alert is modal:
`getTimeout()` reports `FOREVER` (-2), its timer is cancelled, and
`setTimeout()` has no effect. When the count drops back to one command the
stored timeout applies again.

Passing `null` to `setCommandListener` restores the built-in listener. That
listener ignores the invoked command and performs the automatic advance
defined by `Display.setCurrent(Alert, Displayable)`; an application listener
disables the automatic advance. `Displayable.addCommand` compares by object
identity and ignores a command that is already present.

## Defect and fix

The Alert implementation previously constructed an empty command vector,
used the Displayable `addCommand`/`removeCommand` implementations, and
hard-coded `DISMISS_COMMAND` in `screen_activate`, so application commands
could not replace the dismiss command. A null listener was also not treated
as the default listener, and the modal timeout rules were missing.

The implementation now:

- initializes every Alert with `DISMISS_COMMAND`;
- implements Alert-specific `addCommand`/`removeCommand`, including duplicate
  suppression, implicit dismiss restoration, timer cancellation on modal
  entry, and re-arming the stored timeout when leaving modal state;
- reports `FOREVER` from `getTimeout` when two or more commands are present;
- implements the built-in listener and advances to the saved next screen
  when the listener is null; and
- routes FIRE through the Alert's current commands instead of a hard-coded
  dismiss command.

`Displayable.addCommand` and `Alert.addCommand` share an identity-based
duplicate check.

## Verification

`test_alert_timeout` now covers the implicit DISMISS command, explicit
add/remove no-ops, replacing and restoring DISMISS via a game command,
duplicate add suppression, modal timeout cancellation, restoring the stored
timeout after returning to one command, and default-listener advance after
`setCommandListener(null)`. `test_lcdui` reports **13,677 assertions per
round, 0 failures** in three create/run/destroy rounds.
