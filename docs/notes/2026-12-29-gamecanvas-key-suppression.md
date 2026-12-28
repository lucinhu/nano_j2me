# GameCanvas suppressKeyEvents only suppresses game keys

`GameCanvas(suppressKeyEvents=true)` used to skip every Canvas key callback
(`keyPressed`, `keyReleased` and `keyRepeated`). MIDP requires only the defined
game keys to be suppressed; all other keys must still be delivered to the
Canvas.

The check cannot use the translated MIDP key code. This runtime's soft keys
share codes with the game actions (`KEY_SOFTKEY1`/`GAME_A` = -6,
`KEY_SOFTKEY2`/`GAME_B` = -7, `KEY_CLEAR`/`GAME_C` = -8), so classifying by
`midp_game_action(code)` also suppressed soft keys and CLEAR. The fix adds
`canvas_key_is_game()` in `src/midp/lcdui/input.inc`, which classifies the port
key before translation: arrows, FIRE, GAME_A..D and numeric keys 2/4/5/6/8 are
the game keys. Both the press/release path and the repeat path use the helper.

Regression coverage extends `tests/test_lcdui.c`'s `test_platform_power_key`
fixture:

- a plain Canvas and GameCanvas with suppression off/on, observing actual
  callbacks through fixture methods;
- game keys (`UP`, `FIRE`, `GAME_A..D`, numeric 2/4/5/6/8) are muted only in
  the suppressed GameCanvas;
- non-game keys (`0`, `9`, `*`, `#`, CLEAR, volume and both soft keys) are
  always delivered, including the shared-code collisions;
- `keyRepeated` follows the same rule.

Verification: `test_lcdui` 12,351 assertions x 3 rounds, 0 failures;
`test_game` 795 x 3, 0 failures; full build 135 targets; ctest 235/238 with
only the three known unprovisioned `check_reference_frame*` failures; ASan
builds of both affected tests pass.
