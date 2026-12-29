# Verification ledger

One authoritative list of what has already been verified, with the evidence and
the commit that carries it, so the same ground is not walked twice. The
detailed reasoning stays where it was written: `docs/notes/*.md` for
investigations, `docs/COMPATIBILITY.md` for behaviour and known gaps,
`docs/PERFORMANCE.md` for measurements, and each entry below for the verdict
plus where to look.

Read this file before starting a verification pass on a title or a subsystem.
The corpus gate itself (`tools/run_game_corpus.sh`) is re-run whenever its
answer is needed, but a title listed as verified here does not need that pass
repeated unless the code changed the path the verification used.

## How a row is written

* **VERIFIED** means the behaviour was observed on the real JAR, or by an
  assertion test, with the command or evidence path recorded here. A note that
  says "should work" is not verification; a screenshot plus a reproducible
  command is.
* **GAME-SIDE** means the title is the cause, and the row says how that was
  proved (usually: the reference emulator does the same, or its own bytecode
  contains the bug). A game-side row is not a reason to change the runtime.
* **OPEN** means nobody has finished the observation; the row says what is
  missing.
* **SUPERSEDED** rows stay, with a pointer to the newer row. Verification that
  quietly disappears is how a stale claim gets re-checked a month later.
* Evidence under `.local-tools/debug-runs/` is deliberately not committed
  (frames, logs and stitched screenshots are bulk); the row names the
  directory, and the commit carries the text that quotes it.

## 2026-12-29 Image.getRGB bounds and stride validation

- **VERIFIED** `test_lcdui` runs **14,631 assertions per round, 0 failures**
  in three create/run/destroy rounds. New `test_image_getrgb_rules` covers
  source-region bounds, non-positive sizes, invalid scan lengths of both
  signs, negative scan length layout, destination overflow atomicity, null
  arrays and offset sub-rectangles.
- `Image.getRGB` now throws `IllegalArgumentException` instead of clipping an
  out-of-image region, validates `|scanlength| >= width`, returns without
  copying for non-positive width/height, and validates the complete
  destination span before modifying the array.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (14,631 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Image.getRGB validation](notes/2026-12-29-image-getrgb-validation.md).

## 2026-12-29 Ticker.setString display restart

- **VERIFIED** `test_lcdui` runs **14,427 assertions per round, 0 failures**
  in three create/run/destroy rounds. The Ticker test sets a non-zero marquee
  phase, calls `setString("later")`, and checks that the phase resets to zero
  and `getString()` returns the new text.
- Implementation: `Ticker.setString()` resets `tkPhase` to zero and requests
  a repaint, so an active ticker immediately shows the new string from its
  beginning.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (14,427 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Ticker setString](notes/2026-12-29-ticker-setstring.md).

## 2026-12-29 List select command semantics

- **VERIFIED** `test_lcdui` runs **14,421 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_list_select_command` covers the
  default `List.SELECT_COMMAND`, no invocation on an empty IMPLICIT List,
  custom select command addition and dispatch, `null` disabling,
  restoration with `SELECT_COMMAND`, `removeCommand()` clearing the select
  action, and the non-IMPLICIT no-op.
- Implementation: `setSelectCommand()` accepts `null`, ignores non-IMPLICIT
  Lists, and adds non-default commands through `addCommand()`. A new
  `List.removeCommand()` override clears the select action when its command
  is removed. Selection dispatch now uses the configured command and only
  fires for a non-empty IMPLICIT List with a selection and listener.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (14,421 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [List select command](notes/2026-12-29-list-select-command.md).

## 2026-12-29 TextField/TextBox API semantics

- **VERIFIED** `test_lcdui` runs **14,343 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_text_input_api` covers full
  constraint-word validation, NUMERIC/DECIMAL legality, null clearing for
  `setString`/`setChars`, `getChars` destination bounds, `insert` position
  clamping and result validation, `delete` bounds and caret movement,
  maxSize truncation without partial state changes, and null initial input
  mode handling for both TextField and TextBox.
- Implementation: an unknown constraint kind or bit throws; NUMERIC accepts
  only `-?digits+` and DECIMAL only one optional sign/dot form; incompatible
  `setConstraints` clears text; `getChars` throws AIOOBE when the destination
  is too short; insert clamps its position and validates the full result;
  delete validates the result and adjusts the caret; `setMaxSize` validates
  the truncated prefix before committing.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (14,343 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [TextField/TextBox API](notes/2026-12-29-textfield-textbox-api.md).

## 2026-12-29 Display API validation and method signature

- **VERIFIED** `test_lcdui` runs **13,881 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_constants` covers the official
  `LIST_ELEMENT=1`, `CHOICE_GROUP_ELEMENT=2`, `ALERT=3` values;
  `test_display_api` covers invalid image-query types, `setCurrentItem`
  null/unowned/Alert-owned failures and Form switching, the minimum alpha
  level of 2, negative backlight/vibration durations, and the boolean
  backlight/vibration results.
- Implementation: corrected the Display constant table and initialization,
  validated `getBestImageWidth/Height` image types, made `setCurrentItem`
  reject unowned and Alert-owned Items, made `numAlphaLevels` return at
  least 2, changed the instance `flashBacklight` and stub declaration from
  `(I)V` to `(I)Z`, and added negative-duration validation.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,881 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Display API validation](notes/2026-12-29-display-api-validation.md).

## 2026-12-29 DateField state, input mode and time zone

- **VERIFIED** `test_lcdui` runs **13,947 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_widgets` covers the uninitialized
  field returning null, `setDate(null)`, minute precision, DATE time clearing,
  TIME zero-epoch validation, invalid input modes throwing without changing
  the mode, and a GMT+02:00 DATE conversion.
- Implementation: DateField keeps an explicit `dfValid` state; input mode is
  handled by `dfMode` with validation; date arithmetic uses the selected or
  default TimeZone and truncates to minute precision as required by the mode.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,947 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [DateField state/mode/timezone](notes/2026-12-29-datefield-state-mode-timezone.md).

## 2026-12-29 Alert image snapshots and null title/type

- **VERIFIED** `test_lcdui` runs **13,767 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_alert_image_snapshot` checks the
  immutable display snapshot for a mutable Alert image (red before source
  mutation, blue after `setImage(alert.getImage())`), distinct snapshots on
  constructor and `setImage`, clearing on `setImage(null)`, and acceptance of
  null for `Alert.setType` and `Displayable.setTitle`.
- Implementation: Alert paints a distinct `alSnapshot` produced by
  `img_createImage_copy`; `getImage` keeps returning the original object.
  `Alert.setType(null)` and `Displayable.setTitle(null)` clear the fields.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,767 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Alert image/title/type](notes/2026-12-29-alert-image-title-type.md).

## 2026-12-29 Alert command and default-listener semantics

- **VERIFIED** `test_lcdui` runs **13,677 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_alert_timeout` covers the
  implicit `DISMISS_COMMAND`, explicit add/remove no-ops, replacing and
  restoring DISMISS through a game command, duplicate-add suppression for
  Alert, modal timeout cancellation with `getTimeout() == FOREVER`, restoring
  the stored timeout after leaving modal state, and the built-in listener
  advancing to the saved next screen while an application listener disables
  that advance.
- Implementation: Alerts initialize with DISMISS, override
  `addCommand`/`removeCommand`, report `FOREVER` while modal, cancel and
  re-arm the timeout as command count crosses the modal boundary, route
  FIRE through the current command list, and use the built-in listener when
  the listener is null. `Displayable.addCommand` and `Alert.addCommand`
  ignore duplicate commands by object identity.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,677 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Alert command semantics](notes/2026-12-29-alert-command-semantics.md).

## 2026-12-29 Command command-type validation

- **VERIFIED** `test_lcdui` runs **13,542 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_command` covers invalid
  command-type rejection by all three `Command` constructors (type 0 in the
  3-argument form and the short/long-label form, type 9 in the mnemonic form)
  and confirms that `Command.ITEM` (8) is accepted.
- Implementation: the constructors validate `commandType` is in 1..8 and
  throw `IllegalArgumentException` otherwise.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,542 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Command type validation](notes/2026-12-29-command-type-validation.md).

## 2026-12-29 Item command list semantics

- **VERIFIED** `test_lcdui` runs **13,527 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_item_commands` covers identity
  deduplication in `addCommand`, `removeCommand` removing a third copy,
  `setDefaultCommand` implicitly adding its command, clearing the default
  while retaining the command (`setDefaultCommand(null)` and removing the
  default), removing one of two commands, and treating null/missing removals
  as no-ops. Each state is checked through its effect on
  `Alert.setIndicator`.
- Implementation: `Item.itCmds` stores commands by object reference;
  `setDefaultCommand` adds a missing command; `removeCommand` removes it and
  clears the default when necessary. `Alert.setIndicator` now checks the
  command list instead of the legacy `itCmdType` field.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,527 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Item commands](notes/2026-12-29-item-commands.md).

## 2026-12-29 Item preferred size, Gauge labels, and Alert indicators

- **VERIFIED** `test_lcdui` runs **13,416 assertions per round, 0 failures**
  in three create/run/destroy rounds. `test_alert_indicator_rules` covers
  the Gauge label constructor/`setLabel` round-trip, all locked Item methods
  (`setLabel`, `setLayout`, `addCommand`, `setItemCommandListener`,
  `setDefaultCommand`, `setPreferredSize`) throwing `IllegalStateException`
  on an Alert indicator, rejection of invalid indicator candidates
  (interactive, labelled, command/listener-bearing, sized, laid out,
  Form-owned, or belonging to another Alert) with
  `IllegalArgumentException`, Form rejection of an indicator, and lock
  release after `setIndicator(null)`.
- Also verified that `setLayout` preserves a preferred size locked through
  `setPreferredSize(80, 30)`: `getPreferredWidth`/`getPreferredHeight`
  remain 80/30.
- Implementation: removed the preferred-size reset in `item_setLayout`;
  Gauge labels use `Item.itLabel`; `Item.itAlert` marks active Alert
  indicators, validates all `Alert.setIndicator` constraints, and blocks
  restricted Item setters and Form ownership.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,416 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [Item/Alert restrictions](notes/2026-12-29-item-alert-restrictions.md).

## 2026-12-29 ImageItem mutable-image snapshot

- **VERIFIED** `test_lcdui` runs **13,263 assertions per round, 0 failures**
  in all three create/run/destroy rounds. The new snapshot test constructs
  an `ImageItem` from a mutable image, paints the mutable image again, and
  verifies through the stored snapshot pixels that the item still shows the
  construction-time red image while `getImage()` remains the live original.
  A fresh `setImage` refreshes the snapshot; `setImage(null)` clears it.
- Implementation: constructors and `setImage` store an immutable copy in
  `Item.itImage` (used by painting and measurement) and keep the original
  object in `ImageItem.iiImage` for `getImage()`.
- Full build succeeds. `ctest` is **235/238** (three pre-existing
  unprovisioned `check_reference_frame*` failures). ASan `test_lcdui`
  passes (13,263 assertions); the 119.jar headless 5-frame smoke run
  completes (Doom.Doom, 1,156 host blocks released).
- Details: [ImageItem snapshot](notes/2026-12-29-imageitem-snapshot.md).

## 2026-12-29 ImageItem appearance mode and Spacer restrictions

- **VERIFIED** `test_lcdui` runs **13,188 assertions per round, 0 failures**
  in all three create/run/destroy rounds. New checks cover four-argument
  `ImageItem` reporting `PLAIN` even with `LAYOUT_LEFT` / `LAYOUT_RIGHT`,
  explicit five-argument appearance modes, and Spacer's forbidden
  `addCommand` / `setDefaultCommand` / `setLabel` methods throwing
  `IllegalStateException` (including `addCommand(null)`).
- Implementation: the four-argument `ImageItem` constructor stores `PLAIN`
  instead of deriving the appearance mode from layout bits; Spacer now
  overrides the three restricted methods and declares them in its builtin
  method table.
- Full build succeeds. `ctest --test-dir build` reports **235/238**, with
  only the three pre-existing unprovisioned `check_reference_frame*`
  failures. ASan `test_lcdui` passes (13,188 assertions); the 119.jar headless
  5-frame smoke run completes (Doom.Doom, 1,156 host blocks released).
- Details: [ImageItem and Spacer API](notes/2026-12-29-imageitem-spacer-api.md).

## 2026-12-29 StringItem preferred-font fallback

- **VERIFIED** `test_lcdui` runs **13,116 assertions in each of three
  create/run/destroy rounds, 0 failures**. The new StringItem block proves
  that `getFont()` reports the implementation default before any font is
  set, returns the application font after `setFont(custom)`, and returns
  the default again after `setFont(null)`.
- Implementation: `setFont(null)` no longer throws `NullPointerException`;
  `getFont()` falls back to `Font.getDefaultFont()` (shared `sDefault`
  cache) instead of exposing a null field.
- Full build succeeds. `ctest --test-dir build` reports **235/238**; the
  three failures are the pre-existing unprovisioned
  `check_reference_frame*` tests. The ASan build of `test_lcdui` passes
  (13,116 assertions, 0 failures), and the 119.jar headless 5-frame smoke
  run completes (Doom.Doom, 1,156 host blocks released).
- Details: [StringItem preferred font](notes/2026-12-29-stringitem-font.md).

## 2026-12-29 ChoiceGroup selection, flags and per-element fonts

- **VERIFIED** `test_lcdui` runs **13,092 assertions in each of three
  create/run/destroy rounds, 0 failures**. The new ChoiceGroup block
  exercises MULTIPLE independent flags and `getSelectedIndex() == -1`,
  single-choice exclusive selection and ignored `false` updates, invalid
  indexes, null/short/oversized flags arrays, insert/delete/deleteAll
  selection and cursor movement, constructor validation, per-element fonts
  with null reset/default fallback, and fit-policy 0..2 validation.
- Implementation: `ChoiceGroup` now stores per-element fonts in `cgFonts`
  and selection flags in `cgSelected`; append and insert share one path,
  selection/font arrays move with the element arrays, and selection
  runtime/UI state is kept consistent across insertion, deletion and
  deletion of all elements. `setFont`/`getFont` allow null and reject
  indexes outside 0..size-1; `setFitPolicy` accepts only the three
  documented policies.
- Full build succeeds. `ctest --test-dir build` reports **235/238**; the
  three failures are the pre-existing unprovisioned
  `check_reference_frame*` tests. The ASan build of `test_lcdui` passes
  (13,092 assertions, 0 failures), and the 119.jar headless 5-frame smoke
  run completes (Doom.Doom, 1,156 host blocks released).
- Details: [ChoiceGroup selection and fonts](notes/2026-12-29-choicegroup-api.md).

## 2026-12-29 List selection, flags and per-element fonts

- **VERIFIED** `test_lcdui` runs **12,765 assertions in each of three
  create/run/destroy rounds, 0 failures**. A new List block exercises
  MULTIPLE independent selection flags, `getSelectedIndex` returning -1 for
  MULTIPLE, `isSelected`/`setSelectedIndex(index, boolean)` per element,
  `getSelectedFlags`/`setSelectedFlags` with short/extra arrays, default
  selection at construction, selection/font shifts across insert/delete,
  `deleteAll`, `setSelectedIndex` validation for every list type,
  `setFitPolicy` range validation, and per-element `setFont`/`getFont`
  including null reset and index validation.
- Implementation: `List` now stores `lsSelected` (boolean[]), `lsFonts`
  (Font[]) and keeps `lsIndex` only as the single-choice cursor/cache.
  Selection and font arrays are allocated/resized with the element list;
  single-choice types keep exactly one selection, while MULTIPLE uses
  independent flags. `getFont` returns the per-element font or
  `Font.getDefaultFont()`. `setFitPolicy` rejects values outside 0..2.
- Full build (136 targets) succeeds. `ctest --test-dir build` reports
  **235/238**; the three failures are the pre-existing unprovisioned
  `check_reference_frame*` tests. The ASan build of `test_lcdui` passes
  (12,765 assertions, 0 failures), and the 119.jar headless 5-frame smoke
  run completes (Doom.Doom, 1156 host blocks released).
- Details: [List selection and fonts](notes/2026-12-29-list-api.md).

## 2026-12-29 Form item ownership

- **VERIFIED** `test_lcdui` runs **12,765 assertions in each of three
  create/run/destroy rounds, 0 failures**. A new ownership block proves:
  appending, inserting or setting an item already owned by the same or another
  Form throws `IllegalStateException` without changing the destination;
  replacing an item with `set`, removing it with `delete`, or clearing with
  `deleteAll` releases ownership so it can be appended elsewhere; and a failed
  `Form(String, Item[])` constructor (externally owned item or duplicate)
  detaches the otherwise free items it had already added.
- Implementation: `src/midp/lcdui/screens.inc` now validates `Item.itOwner` in
  `form_add_item` and `form_set`, clears `itOwner`/`itGraphics` when removing
  or replacing items (`form_clear_item`), and rolls back owners when
  `form_init_items` fails (`form_rollback_items`). This restores the MIDP
  single-Form ownership rule and stops removed items from notifying a prior
  Form's `ItemStateListener`.
- Existing fixtures no longer put the same `StringItem`/`Spacer` into two
  Forms; ownership state is released before re-inserting an item into the
  same Form. Full build (136 targets) succeeds and
  `ctest --test-dir build` reports **235/238**; the three failures are the
  pre-existing unprovisioned `check_reference_frame*` tests.
- Details: [Form item ownership](notes/2026-12-29-form-item-ownership.md).

## 2026-12-29 GameCanvas key states follow visibility

- **VERIFIED** `test_game` runs **795 assertions x 3 rounds (2,385), 0
  failures**, including hidden `getKeyStates()` returning 0, a newly shown
  GameCanvas starting with no latched or held keys, and a key held across a
  screen switch not being reported until released and pressed again. The tests
  call the public `Display.setCurrent`/GameCanvas methods with the headless
  port; the engine rules are shared with the real ports.
- Implementation: `gc_getKeyStates` in `src/midp/nj_lib_game.c` now checks
  `Displayable.isShown()` semantics (current Displayable, plus delivered
  `showNotify` when the port uses asynchronous shows). `nj_midp_set_current` in
  `src/midp/lcdui/display.inc` clears a newly shown Canvas's `cKeys` and
  `cHeld` so state from a previous showing cannot leak into the next one.
- **No regression** in `test_text_input` (1,061 checks, 0 failures),
  `test_lcdui` (11,880 checks, 0 failures), or `test_gamecanvas_flush` (16,922
  checks, 0 failures).

## 2026-12-29 GameCanvas suppresses only game-key callbacks

- **VERIFIED** `test_lcdui` runs **12,483 assertions in each of three
  create/run/destroy rounds, 0 failures**, and `test_game` runs **795
  assertions x 3 rounds, 0 failures**. The LCDUI fixture observes real
  `Canvas.keyPressed/keyReleased/keyRepeated` callbacks for a plain Canvas and
  both GameCanvas suppression modes while dispatching numeric, directional,
  FIRE, GAME_A..D, CLEAR, volume and both soft-key encodings.
- Key-code validation is also covered: `Canvas.getGameAction(0)`,
  `Canvas.getKeyName(0)` and `CustomItem.getGameAction(0)` throw
  `IllegalArgumentException`, while unknown nonzero vendor key codes remain
  accepted for compatibility; `Canvas.getKeyCode()` rejects non-game-action
  inputs (`0, 3, 4, 7, 13, -1`).
- Implementation: `canvas_key_is_game()` in `src/midp/lcdui/input.inc`
  classifies the port key before MIDP code translation. This is necessary
  because `KEY_SOFTKEY1`, `KEY_SOFTKEY2` and `KEY_CLEAR` share MIDP codes with
  `GAME_A` (-6), `GAME_B` (-7) and `GAME_C` (-8); checking the translated code
  wrongly suppressed soft keys and CLEAR. Both `keyPressed/keyReleased` and
  `keyRepeated` paths use the helper.
- Full build (135 targets) succeeds. `ctest --test-dir build` reports **235/238
  passed**; the three failures are the pre-existing environment-dependent
  `check_reference_frame*` tests. AddressSanitizer builds of `test_lcdui` and
  `test_game` also pass.

## 2026-12-29 Canvas.repaint ignores non-visible rectangles

- **VERIFIED** `test_display_serially` runs **1,188 checks, 0 failures**,
  including a new `test_repaint_rectangle` case covering the four-argument
  `Canvas.repaint(x, y, w, h)` contract: empty rectangles (zero/negative
  width/height) and rectangles wholly outside the canvas leave
  `repaint_pending` clear and produce no paint, while a partially visible
  rectangle still requests one repaint.
- Implementation: `c_repaint` in `src/midp/lcdui/canvas.inc` now tests the
  requested rectangle against `displayable_width()/displayable_height()` with
  a 64-bit sum overflow guard before calling `nj_midp_repaint()`. Damage
  rectangles are still not tracked individually because the runtime repaints
  the whole displayable; the intersection test enforces the MIDP "no effect"
  rule for non-visible rectangles.
- Regressions: canvas/display subset passed (`test_lcdui`,
  `test_display_serially`, `test_gamecanvas_flush`, `test_canvas_direct`,
  `test_text_input`, `test_game`), and 119.jar headless 5-frame smoke run
  passed. Full `ctest --test-dir build` reports 235/238 (the same three
  unprovisioned `check_reference_frame*` tests); ASan builds of
  `test_display_serially` and `test_lcdui` pass.

## 2026-12-27 JSR-226 M2G and SVG support

- **VERIFIED** `test_m2g` runs **605 checks, 0 failed** and covers the 23
  official M2G/DOM/event/SVG types, interface assignability, constants,
  `createImage` from stream/URL (including `IOException` on bad XML),
  `ExternalResourceHandler` deduplication and `requestCompleted`, trait
  validation/defaults, DOM insertion/removal/duplicate-ID rules, SVG path
  segments, geometry/viewport/CTM, mouse/focus/activation events and the
  `ScalableGraphics`/`SVGAnimator` state checks, plus FileConnection
  hidden-file, getPath/getName root-prefix semantics, stream invalidation on rename/delete and
  open streams surviving connection close, `directorySize` includeSubDirs rules, list-filter and
  Connector mode validation, and percent-encoding policy checks.  The test is registered in
  `cmake/tests/Formats.cmake` and also passes in the `build-asan` tree
  (`ASAN_OPTIONS=detect_leaks=0 ./build-asan/test_m2g`, 605/0, no sanitizer
  reports).
- **VERIFIED** `cmake --build build -j 8` completes the full build; full
  `ctest --test-dir build -j 8` passes every test except the three local
  `check_reference_frame*` checks, which need the unprovisioned FreeJ2ME
  reference harness (the three fail with `reference run exited 1` before any
  M2G code runs).  The headless run
  `./build/nj2me --port headless --size 240x320 --run-frames 5 119.jar`
  reaches Doom.Doom, exits 0 and releases 1156 host blocks, confirming that
  the previously missing `SVGImage`/`SVGAnimator`/`SVGEventListener` symbols
  are resolved.
- **Scope** — `src/midp/nj_m2g.h`, `nj_m2g_svg.c`, `nj_m2g_render.c`,
  `nj_lib_m2g.c` and the `.inc` class/native/API tables implement the parser,
  DOM/SVG traits, 2D renderer with raster `<image>` drawing,
  external-resource callback path, a minimal SMIL animation timeline
  (animate/set/animateColor/animateTransform with timer-driven playback and
  queued `invokeLater`, spline/paced interpolation) and the animator state
  machine.  The parser also rejects missing REQUIRED attributes (shape
  geometry, `<path>` data, `<image>` size/href), impermissible geometry,
  color and presentation values, local `<image>` URIs, and unterminated XML
  comments/processing instructions; malformed element start tags are freed
  without leaking host blocks.  Remaining limits are the wider SVG 1.2/SMIL
  features (full
  event-triggered timing, filters, gradients/patterns and CSS stylesheets).  Details:
  [the M2G note](notes/2026-12-27-m2g-jsr226.md).

## 2026-12-27 Vulkan present font sharpness

- **VERIFIED** enabling the Android 「Vulkan 3D 面片渲染」 switch no longer
  coarsens 2D fonts.  The Vulkan presenter's half-size upload is now opt-in
  (`debug.nj2me.vk_present_soft=1` / `NJ_VK_PRESENT_SOFT=1`), CPU frames upload
  at the display size by default, and both the half-size path and sharpen post
  pass require a genuinely supersampled frame (`frame > display`).  Frames
  smaller than the display use the nearest-neighbour blit like the GLES2
  presenter.  See
  [the Vulkan font present note](notes/2026-12-27-vulkan-font-present.md).
- **VERIFIED** on AVD `OpenHV_API36_googleapis` (x86_64, SwiftShader,
  `debug.nj2me.vk_allow_cpu=1`, `hd_vulkan=1`, 320x640 after
  `wm size/density reset`), TextDemo ran with
  `vulkan: CPU frames are uploaded at the displayed size`,
  `vulkan: present post pass ready sharp=0.35` and repeated `present ok`.
  Glyph strokes are complete and match the GLES2 reference, while the old
  default screenshot loses strokes/blocks.  Evidence:
  `.local-tools/debug-runs/vulkan-font-fix-20261227/` (`old_bug_vulkan.png`,
  `default_vk_fix4.png`, `reference_gl.png`, `compare_gl_fix4_default.png`,
  `default_vk_fix4.log`).
- **VERIFIED** at 1080x1920 with display rectangles 720x960 (zoom 0.75) and
  1080x1440 (`--ef zoom 1.0`), the 2x HD frame is non-supersampled and was
  presented through the nearest-neighbour path with clean text
  (`view1080_zoom1.png` in the same evidence directory).  Explicitly setting
  `debug.nj2me.vk_present_soft=1` restored `half the displayed size` and
  `sharp=0.45` logs, confirming the opt-in path still works; it was reset to 0
  afterwards.
- **VERIFIED** M3G regression: `tests/fixtures/m3gdemo.jar` on the same AVD
  logged `vulkan: renderer ready on SwiftShader Device (Subzero)`,
  `vulkan: resident HD mirror enabled` and `3D triangles: Vulkan ready`, then
  completed `M3G checks=148 failures=0 first=-`.  The change is compiled only
  under `__ANDROID__`; desktop present paths are unchanged.

## 2026-12-27 Android Bluetooth runtime permissions

- **VERIFIED** `PlatformBluetooth` now raises the Android 12+ Nearby devices
  runtime-permission request on the first JSR 82 use, waits for the answer on
  the VM thread (60 s deadline, woken by the Activity or by `detach()`), and
  re-reads the actual grant state afterward.  A refusal leaves the existing
  radio-less fallback: `LocalDevice.getLocalDevice()` raises
  `BluetoothStateException` and the MIDlet keeps running.  Non-Bluetooth
  MIDlets and already-granted app starts never see the prompt, and the legacy
  APK build does not contain this class.
- **VERIFIED** Android 12+ startup no longer calls `getBondedDevices()` before
  consent: with a clean logcat the fresh-install prompt run contains zero
  `SecurityException`/`paired devices could not be listed` lines before the
  permission is granted.
- **VERIFIED** on AVD `OpenHV_API36_googleapis` (API 36, x86_64) with a fresh
  install of `build/android-bt/nj2me.apk` (`tools/build_android_apk.sh --abi
  x86_64 --out build/android-bt --gles2`): `BtDemo` shows the Nearby devices
  permission dialog; Allow grants `BLUETOOTH_CONNECT`, `BLUETOOTH_SCAN` and
  `BLUETOOTH_ADVERTISE`, then BtDemo reads the adapter and reaches the
  discoverability/inquiry path.  Relaunch after granting goes straight to
  `GameActivity` (no permission dialog; only the platform's separate
  discoverability confirmation appears).  Deny leaves all three ungranted,
  logs the expected `BLUETOOTH_CONNECT is not granted` fallback and `BT done`,
  and returns to `GameActivity` with no crash and no socket call.  Clearing
  the app and launching `KeysDemo` shows no permission prompt and logs
  `running KeysDemo`.
- **VERIFIED** `tools/check_android_java.sh`: all modern and legacy Java checks
  pass (`check_android_java: ok`).  Evidence:
  `.local-tools/debug-runs/android-bt-permission-20261227/final/` (prompt,
  discoverability, granted, denied, non-Bluetooth screenshots/UI dumps/logs).
  Details:
  [the Bluetooth runtime-permission note](notes/2026-12-27-android-bluetooth-runtime-permission.md).

## 2026-12-26 M3G RGB565 flat repeat-texture spans

- **VERIFIED** a new RGB565 flat-texture repeat span loop preserves output
  and lowers Doom3 user CPU: five alternating 3000-frame runs measured a
  median of 3.334 s to 3.172 s (-4.9 %) and a minimum of 3.328 s to 3.153 s
  (-5.3 %).  Deterministic 30-frame PPM dumps (frames 5, 10, 15, 20, 25, 30)
  are SHA-256 identical before and after.
- **VERIFIED** `tests/test_m3g_targets.c` now covers repeat wrapping on both
  axes, MODULATE blending, alpha writes, depth test/write and depth rejection
  against the ARGB reference, reporting **2,458,626** checks.
- **VERIFIED** `ctest --test-dir build -j 4`: **237/237 passed**.  A separate
  Release build with `-DNJ_M3G_FAST_PATHS=0` passes `test_m3g`,
  `test_m3g_targets`, `test_m3g_triangles` and `test_save` (4/4).  Evidence:
  `.local-tools/debug-runs/m3g-flat565-20261226/`.  Details:
  [the flat RGB565 note](notes/2026-12-26-m3g-flat565-repeat.md).

## 2026-12-26 M3G RGB565 Gouraud spans and background images

- **VERIFIED** a new RGB565 Gouraud nearest-RGBA MODULATE span loop and a
  16-bit RGB565 background-image packed store preserve output and reduce
  Doom3 CPU work.  Five alternating 3000-frame runs on CPU 5 measured user
  CPU (before median 3.796 s, after median 3.419 s; 9.9% lower median,
  8.2% lower minimum).  The 12000-frame `-pg` profile sample total fell
  from 13.36 s to 12.23 s, with the new span function (4.05 s, 33.12%)
  replacing the general `sw_span` cost.
- **VERIFIED** deterministic 30-frame PPM dumps (frames 5, 10, 15, 20, 25,
  30) are SHA-256 identical between the before and after binaries.
- **VERIFIED** `ctest --test-dir build --output-on-failure -j 8`:
  **237/237 passed**.  A separate Release build with
  `-DNJ_M3G_FAST_PATHS=0` also builds and passes `test_m3g`,
  `test_m3g_targets` and `test_m3g_triangles` (3/3).  Evidence:
  `.local-tools/debug-runs/m3g-rgb565-20261226/`.  Details:
  [the RGB565 Gouraud note](notes/2026-12-26-m3g-rgb565-gouraud.md).

## 2026-12-26 JAR `FullCanvas`/`FullCn` override

- **VERIFIED** a JAR shipping both `com/nokia/mid/ui/FullCanvas` and
  `com/hellomoto/fullscreen/FullCn`, with `FullCanvas` extending `FullCn`,
  now gets its own class hierarchy: `test_fullcanvas_override` checks
  `instanceof FullCn`, the bundled dimensions and the superclass, while
  `test_fullcanvas_builtin` checks that a JAR without `FullCn` keeps the
  built-in Nokia `FullCanvas` (superclass `javax.microedition.lcdui.Canvas`).
- **VERIFIED** `3D FerrariExperience.jar` reaches its first frame instead of
  failing with `ClassCastException`. The corpus gate reports
  `3D FerrariExperience 176x208 15 frames 246 colours CHANGED=2 THR=2 IO=8
  GFX=4973 PASS`, `passed: 1 failed: 0`; a 120-frame headless run exits 0.
- **VERIFIED** fatal-only sweep over 53 distinct collected JARs that bundle
  both classes: **0 fatal / 53**, `known 0` (16 MB heap, 150 frames, 30 fps).
- **VERIFIED** full `ctest --test-dir build --output-on-failure -j4`:
  **237/237 passed**. Details:
  [the FullCanvas override note](notes/2026-12-26-fullcanvas-override.md).

## 2026-12-26 Media `resource://` locator

- **VERIFIED** `Manager.createPlayer(String)` now opens `resource://` JAR entries
  through the normal stream Player path. `tests/test_audio.c` drives the
  regenerated `tests/fixtures/audiodemo.jar` (`tools/make_audio_jar.sh`) and
  passes **80 checks, 0 failures**: the resource WAV reports duration `200000`
  and reaches PREFETCHED (`300`), a missing entry raises
  `javax.microedition.io.ConnectionNotFoundException` naming the URL,
  `Manager.getSupportedProtocols(null)` includes `resource`, and `http://` still
  reports `unsupported protocol: http`. The resource Player does not open the
  PCM device, so the existing port counters remain `pcm_opens=3` and
  `pcm_frames=7070`.
- **VERIFIED** `3DBoxing.jar` now loads `sound/m1.wav`-`m4.wav` and
  `sound/bgm.mid` through `resource://`; a 300-frame headless run exits 0 with
  `initWav End` and `initMidiI End` and no `MediaException`. The corpus gate
  reports `3DBoxing 176x208 15 frames 14 colours CHANGED=1 THR=2 IO=0 GFX=3600
  PASS (static picture)`, `passed: 1 failed: 0`.
- **VERIFIED** full `ctest --test-dir build --output-on-failure -j4`:
  **235/235 passed**. Details:
  [the media resource locator note](notes/2026-12-26-media-resource-locator.md).

## 2026-12-25 Vodafone J3D

- **VERIFIED** `tests/test_mascot.c` adds a J3D section and passes with
  **333 checks, 0 failures**. It covers registration of all ten
  `com.vodafone.v10.graphics.j3d` classes, `Graphics` assignability to the
  `Graphics3D` interface and the six added methods, all 47 interface constants
  and both shading constants, `Vector3D`, `AffineTrans` (including its
  truncating `transPoint`), `Figure`/`ActionTable`/`Texture` loading from
  resources, `FigureLayout`'s eager identity transform, `Light` defaults and
  null checks, `Effect3D` validation/threshold unpacking and `Util3D`.
- **VERIFIED** `3DBoxing.jar` now renders through the J3D layer. The corpus
  gate (`tools/run_game_corpus.sh`, 600 frames, 20 s timeout) reports
  `3DBoxing 176x208 15 frames 14 colours CHANGED=1 THR=2 IO=0 GFX=3600 PASS
  (static picture)`, `passed: 1 failed: 0`. A 120-frame headless run exits 0.
  The title's caught `MediaException: unsupported protocol: resource` messages
  for its sound/MIDI resources are a separate, pre-existing resource-URL gap;
  there are no J3D linkage errors or uncaught exceptions.
- **VERIFIED** full `ctest --test-dir build --output-on-failure -j4`:
  **235/235 passed**. A separate `NJ_ENABLE_MASCOT=0` build compiles, skips
  `test_mascot`, and passes `test_lcdui` (11862 assertions) and `test_save`
  (2669 checks, 0 failures). The added Graphics methods keep the previous
  64-method layout readable through `legacy_method_prefix()` in
  `src/core/nj_save.c`.
- **VERIFIED** the Emscripten build (`build-web`, `NJ_ENABLE_MASCOT=1`)
  recompiled after the J3D change and
  `node tools/web_test/web_smoke_test.mjs` passed **7/7 checks**.
- This closes the J3D part of the Extra2 gap recorded below; the three
  `javax.microedition.m2g.SVG*` classes were still open then (now implemented;
  see the 2026-12-27 JSR-226 M2G entry above). Details:
  [the Vodafone J3D note](notes/2026-12-25-vodafone-j3d.md).

## 2026-12-25 StopTimeControl and vendor tail

- **VERIFIED** `StopTimeControl` on every Player: `test_lib` (1865 passed,
  0 failed) covers default `RESET`, set/reset, negative rejection, membership
  in `getControls()`, and the stop transition when media time passes the stop
  time; `test_video_control_mp4v` now expects Volume, Video and StopTime.
  `test_save` reports 2669 checks with 0 failures. The Player field
  `pStopTime` is appended after the existing fields; old snapshots that store
  a live Player are refused (no field-prefix migration exists).
- **VERIFIED** `SoundPlayer.disposeTrack` and
  `com.mot.iden.multimedia.Vibrator.vibratorOff` through the regenerated
  Siemens fixture (`tools/check_siemens.sh` PASS); old method-prefix
  snapshots are accepted through `legacy_method_prefix()` in
  `src/core/nj_save.c`.
- **VERIFIED** `tools/api_audit.py` resolves all 982 reference members;
  full `ctest --test-dir build --output-on-failure -j4` passes **235/235**.
  The post-fix coverage pass over the 1432 extra2 JARs leaves only the nine
  Vodafone J3D classes used by `3DBoxing.jar`; the known corpus leaves the
  three M2G SVG classes in 119.jar. `JWhizTrial.jar` is a Swing/Java SE
  program and its Java SE member references were excluded as false positives.
  Details: [the stop-time note](notes/2026-12-25-stop-time-and-vendor-tail.md).
  The nine J3D classes are now implemented and `3DBoxing` passes (see the
  2026-12-25 Vodafone J3D row above); the three SVG classes were still open
  then and are implemented by the 2026-12-27 JSR-226 M2G entry above.

## 2026-12-25 Vendor APIs, engine gaps and the 808-title audit

- **VERIFIED** full `ctest --test-dir build --output-on-failure -j4` passes
  **235/235**. `tools/check_siemens.sh` passes the expanded Siemens/Vodafone/
  RIM fixture, and `tools/check_arrcls.sh` passes the runtime-created primitive
  array regression (`tests/arrcls/ArrClsDemo.java`). `tools/api_audit.py`
  reports every one of the 982 reference members resolves.
- **VERIFIED** the fetched 808-JAR batch was launch-scanned for missing
  classes/members/fields in `.local-tools/debug-runs/api-scan-20261225-extra-v2/rows.jsonl`:
  **808 rows, zero linkage errors**. Of those rows, 794 report no uncaught
  exception, timeout or escaped exception; 9 end in an uncaught exception, 5
  time out, and 5 carry escaped exceptions (45 in total). The batch is
  out-of-tree and not part of the 404-title compatibility matrix.
- **VERIFIED** the fixes against the titles that exposed them in that batch:
  `365BoardGames2-10in1_s40v6-C3-00.jar`, the connect2media titles and
  `Fantasy_Warriors_2_176x220.jar` now return rc 0 with no linkage error or
  uncaught exception, and `DevilsAndDemons_BlackBerry8800_8320_500k_EN_1_0.jar`
  reaches a clean return after the RIM surface was added.
- **VERIFIED** the supporting changes are in `5bf4822d` (Siemens API and
  `Image.createImageFromBitmap`), `8fe92cd7` (`DeviceControl`), `5fb5f9d8`
  (`ServiceRecord.populateRecord`, media superclass fixes), `1510cd7c`
  (resource path normalization and Siemens 2 bpp images), `132afcfb`
  (runtime-created primitive arrays carry their array class) and `1479178b`
  (RIM classes and `NJ_MAX_CLASSES=1024`). The detailed write-up is
  [the corpus-gap note](notes/2026-12-25-corpus-gaps-and-vendor-apis.md).

## 2026-12-25 Extra2 batch: Form, DirectGraphics and Nokia Sound

- **VERIFIED** the 717-row extra2 scan recorded 690 `ok`, 13 `failure`, 7
  `bad-jar`, 3 `title-exception`, 2 `timeout`, 1 `title-exit` and 1 `no-frame`;
  no runtime API linkage gap was found (the only `NoClassDefFoundError` is
  `3D Boxing`'s unbundled Vodafone `Vector3D`, since supplied by the J3D
  implementation above). The 18 uppercase `.JAR`
  files left out of the lowercase scan were run directly: 17 exit 0 and
  `FOWLING.JAR` is not a usable suite, again with no linkage error.
- **VERIFIED** three fixes against their failing titles:
  `Form(String, null Item[])` now creates an empty form
  (`tests/test_lcdui.c`); `DirectGraphics.getNativePixelFormat()` reports the
  display's native format so `short[]` pixel access works on Racing Rescue
  (`tests/test_directgraphics.c`, `tools/check_nokiademo.sh`); and invalid OTT
  tone data leaves a Nokia `Sound` uninitialized instead of throwing
  (`tests/test_nokia_sound.c`, 66 checks). Jungle Commando, Pro Mahjong and
  Racing Rescue each ran 120 headless frames at exit 0 with no thrown exception.
- **VERIFIED** full `ctest --test-dir build --output-on-failure -j4` passes
  **235/235**. The detailed write-up is
  [the extra2 fixes note](notes/2026-12-25-extra2-scan-and-fixes.md).

## 2026-12-23 Synthetic repeats for held keys

- **VERIFIED** the synthetic-repeat policy with `tests/test_text_input.c`
  (`synthetic_repeat_test`): 500 ms first delay, 50 ms interval, release
  stops repeats, an explicit host repeat reschedules instead of doubling,
  and a long stall yields one repeat. Existing repeat-policy fixtures still
  pass; `test_text_input` reports 1061 checks and full CTest passes 232/232.
- **VERIFIED** the original Alladin JAR headlessly against the 0.6.2 release
  binary and the fixed build with the same script
  (`200:soft1,260:fire`, repeated `right` taps at 500–560, `620:soft2`,
  `700:right:down,860:right:up`). Both reached the same tutorial room and
  market; on the held Right the baseline stayed in the first room after one
  step, while the fixed build walked continuously through the market from
  frame 700 and reached the next hint screen at 860. Evidence:
  `.local-tools/debug-runs/issue3-alladin-hold-016-{baseline,fixed}/`,
  `issue3-alladin-hold-016-compare.png`, and
  [the repeat note](notes/2026-12-23-synthetic-key-repeat.md).
- **OPEN** physical target devices (libretro handheld and standalone
  Android) and a physical controller are not in this environment.

## 2026-12-22 Android gamepad button mapping

- **VERIFIED** the mapping table and its persistence: `tools/check_android_java.sh`
  passes the full suite, including the new `GamepadMapTest` (108 checks: all 31
  standard gamepad key codes, defaults, remap/reset, changed count, serialization
  round trip, malformed and missing entries).
- **VERIFIED** on the `OpenHV_API36_googleapis` x86_64 emulator (320×640,
  x86_64 debug APK): the in-game panel's 游戏 → 手柄映射 row opens the dialog
  with A→确定, B→右软键, C→未映射, X→左软键, Y→游戏 A; remapping A to
  右软键 persists `96:4` in `SharedPreferences("pad")`; injecting
  `adb shell input keyevent 96` moves the 1942 test title from its sound prompt
  to the title screen; 恢复默认映射 restores `96:23`. Evidence:
  `.local-tools/debug-runs/android-gamepad/` (`gamepad-dialog.png`,
  `after-keyevent96.png`, `gamepad-reset.png`).
- **OPEN** physical Bluetooth/wired controllers and left-stick/hat axis input;
  this pass had no controller attached, so the axis path was only compiled and
  unit-adjacent code reviewed, not observed on hardware. See
  [the gamepad note](notes/2026-12-22-android-gamepad-mapping.md).

## 2026-11-11 Complete ZIP names and Image resource lookup

VERIFIED a reproducible resource lookup defect: truncated ZIP CENTRAL names
could alias a different entry, and Image.createImage(String) could lose the
end of a UTF-8 path. Lookup now compares full CENTRAL names and exact lengths;
Image retains its stack fast path for short names and allocates a complete
buffer for longer names. Decoder error messages use bounded appends. Public
ZIP entry layout, Java builtin members and snapshot format are unchanged.
See the [resource compatibility record](notes/2026-11-11-image-resource-names.md).

The same self-contained real-JAR fixture records **11589 passed / 57 failed**
with the old library and **11646 passed / 0 failed** after repair, in both
ordinary Release and strict sanitizer builds. All 57 old failures belong to
new cases; the original 11499 LCDUI checks remain intact. Three VM rounds
release 1020 host blocks each. Original ZIP/inflate/manifest **423/0** and
codec/provider **54/0** also pass in both profiles. Strict runs enable ASAN,
UBSAN, float-cast-overflow and leak detection with no diagnostics. The two
libraries retain their 76 member order and 74 unchanged payloads; only ZIP
and LCDUI change. Old/new LCDUI share the same compiled fixture object.

This is focused verification, not a new full-171 or formal benchmark run.
New fault injection for OOM/provider exceptions was not performed. Old ZIP
lookup prevented the 254/255-byte malformed-image cases from reaching decode;
no old sanitizer overflow reproduction is claimed. Evidence is under
`.local-tools/debug-runs/image-resource-20261111-{source,lead}/`.

OPEN JB1: a separate single instrumented run of the pre-repair e32374c runtime
completed all five phases and displayed Results. Paint and serially boundaries
returned NJ_OK despite the same single caught division-by-zero log. The earlier
cube stall was not reproduced, its cause remains unknown, and diagnostic scores
are excluded from formal results. No observer code enters the product. Evidence:
`.local-tools/debug-runs/jb1-state-20261111-{diagnostic,lead}/`.

## 2026-11-11 Four-JAR benchmark observation at e32374c

VERIFIED four sequential runs using the published `e32374c37fe1ec56d79f4e5988f787fe2de35b96`
runtime and CLI SHA-256
`26b085867dba09839af6f65e361de16d7f6a5fd4d393ec52eb7ca27d30f8a65f`.
These are desktop observations at 240x320, a fixed 16 MiB heap with growth
explicitly disabled, CPU3 affinity, uncapped frames, speed 100%, SDL2 X11 and
the software renderer. Each JAR uses private state, RMS and filesystem paths.
See the [versioned benchmark record](notes/2026-11-11-jbenchmark-e32374c.md).

| Original JAR | Actual result observed |
|---|---|
| JBenchmark 1.1.1 | OPEN: no Results within the 120-second limit; four late samples show the same cube frame. No score recorded. |
| JBenchmark2 2.1.1 | Overall **8672**; Image 2155, Text **47290**, Sprites 59352, 3D Transform 2342, User Interface 2418. Components are not summed to obtain the overall score. |
| JBenchmark3D 3.1.0 | HQ **12278**, LQ **34458**, triangles **4882425/s**, texture **1909412 kTexels/s**. |
| JBenchmarkHD 4.0.3 | Bilinear Success 92%; trilinear Failed/Not supported; perspective Success 99%; Z-buffer Failure 7 bit; smooth 8309694, textured 6750051, Fill literal Failed, Gaming **9624 (320.8 fps)**. |

HD's information screen displays M3G 1.0 and maximum viewport dimension 4096.
It also reports Form dimensions **0x0**, Canvas **240x320** and Fullcanvas
**240x320**; the zero values are retained as observed. JBenchmark3D's bottom
version/dimension fields were not captured; its version above comes from the
original JAR metadata. This cohort does not establish a before/after speed
increase or Android performance.

The first JBenchmark attempt was aborted after a stale X11 window ID caused
`BadWindow`. Its logs remain separate. The observer was corrected to rediscover
and validate the same process's visible window before screenshots and input;
one explicitly authorized recovery followed. No other target was repeated.
The first three completed runs ended through their deadline SIGTERM, with
wall times 119.2165, 179.1192 and 299.2084 seconds. HD ended through one F10 at
628.4776 seconds. Process exit zero is not used as proof of Results.

OPEN JBenchmark diagnosis: the single logged division by zero lies inside the
original Java `catch (Exception)` range. JB2 logs 54 analogous throws and still
reaches Results. Read-only bytecode and bridge review has not established the
cause of JBenchmark's missing Results; neither a caught exception nor cumulative
paint counts prove a stalled Java thread. The Text digit in JB2 was resolved
against matching glyph pixels in its original screenshot: **47290**.

Independent offline review verifies all 210 protected inputs, four original
JAR hashes, sequential run records, 154 artifact hashes and 115 screenshots at
960x1280. Original games, saves and root build remain unchanged. Evidence:
`.local-tools/debug-runs/jbenchmark-e32374c-20261111/` and the independent
`jbenchmark-e32374c-20261111-lead/` review. The earlier 171-test and nine-group
sanitizer results below retain their original validation identity.

## 2026-11-11 GameCanvas flush ownership and restore boundaries

Integrated upstream `a2e5ba84` through merge `1fe6a2a7`, retaining the viewport
validation in `48bd7322`. Explicit GameCanvas flushes now own the displayed
frame, so the adaptive paint pump and input do not publish an unfinished buffer
between flushes. Explicit repaint requests and legacy non-flushing canvases
retain their paint paths.

VERIFIED two additional boundaries: both flush overloads are no-ops for a
hidden GameCanvas, while offscreen `paint(Graphics)` remains usable; successful
snapshot restore clears the four host-only paint ownership/cadence fields.
An early CRC rejection preserves the running application's frame ownership.
The same final fixture reports **14,214 checks, 15 failures** against each old
library and **14,214 checks, zero failures** against each repaired library,
using Release and strict sanitizer builds. The old failures are twelve hidden
flush checks and three live-VM restore checks; fresh restore, startup and CRC
rejection controls pass. See [boundary details](notes/2026-11-11-gamecanvas-state-boundaries.md).

The merged normal suite passes all **171 registered tests**. The aggregate is
153 complete first-pass results, 17 directed recoveries and the parallel M3G
test, with each name counted once. Missing private game dependencies, three
internal skip paths and two stale fixture assumptions were corrected before
counting success. The Game fixture now displays its canvas through the public
API before testing visible flushes; the device fixture expects an empty
property key to throw `IllegalArgumentException`. Original pixel assertions
remain. Three real-game FreeJ2ME frame comparisons pass (MAE 6.96, 4.86 and 1.82
out of 255); the real M3G probe accepts 985 files with no refused objects.

Strict ASan/UBSan/float-cast-overflow/leak checks pass nine groups: Save,
GameCanvas flush, LCDUI, Display callbacks, Game, Form scroll, Form snapshot,
M3G and VM lifecycle/properties. Warnings are errors and sanitizer recovery is
disabled. Parallel M3G completes 234 forks and 117,504,000 compared bytes; the
unchanged test uses a private `tmpfile` adapter for the host's `/tmp` quota.
The default build has `NJ_ENABLE_ENGINE=0`, so the engine test performs zero
engine checks. The static-source audit excludes an ESP32 example requiring its
SDK and libretro's process-global ABI entry points; these coverage limits are
not claims of extra coverage.

VERIFIED original Minecraft JAR and preserved world resume at 240x320, 16 MiB
initial heap with growth enabled. A paced 90-frame headless replay sends raw P
(key 27) down at frame 20 and up at 24; the actual game menu appears over the
world. Heap grows from 16 to 32 MiB under its 128 MiB cap, with no OOM or uncaught
exception. Original JAR, world, RMS and root build remain unchanged. The 489
caught datagram receive errors after restoring native handles remain a known
limitation; they do not establish a networking fix. This replay is not a speed
measurement, and earlier benchmark scores retain their original identities.

Evidence: `.local-tools/debug-runs/gamecanvas-upstream-20261111-main/`,
`gamecanvas-upstream-20261111-sanitize/` and
`gamecanvas-upstream-20261111-scene/`. Final CLI SHA-256:
`26b085867dba09839af6f65e361de16d7f6a5fd4d393ec52eb7ca27d30f8a65f`.

## 2026-11-11 M3G viewport dimension validation

VERIFIED `Graphics3D.setViewport` rejects nonpositive dimensions and dimensions
above the declared 4096-pixel width or height limit with
`IllegalArgumentException`, before writing any of the four viewport fields.
Coordinates retain their full integer range, and the setter works without a
bound render target.

The same extended M3G fixture reports 1127 checks and 75 failures against each
old library, and 1127 checks with zero failures against each repaired library.
All 75 old failures belong to the 15 invalid-size cases: exception type and
preservation of all four getter values. The existing 935 checks remain intact;
the 192 added checks also cover six legal boundary combinations, extreme
coordinates, no target and recovery after rejection.

Both Release and strict builds pass. Strict validation uses ASan, UBSan,
float-cast-overflow checking and leak detection with warnings treated as errors
and sanitizer recovery disabled. The related VM fixture passes System/M3G
property checks and its three create/run/destroy rounds in each build. Each
archive retains its original 76-member order, with only the M3G object changed.
See [viewport validation](notes/2026-11-11-m3g-viewport.md) and the retained
`.local-tools/debug-runs/m3g-viewport-20261111-main/` evidence. This is a focused
regression; the earlier full 170-test result and benchmark scores keep their
original runtime identities.

## 2026-11-11 M3G discovery and System properties

The ordinary HD observation below exposed a missing discovery property. With
M3G enabled, `System.getProperty("microedition.m3g.version")` now returns `1.0`.
`Graphics3D.getProperties()` also includes `maxViewportDimension`, equal to the
minimum of its existing width and height limits (4096). The same checkpoint
corrects `System.getProperty("")` to throw `IllegalArgumentException`, as required
by CLDC 1.1; null still throws `NullPointerException` and unknown nonempty keys
still return null.

The same extended VM fixture fails exactly these three checks against each old
library and passes against each repaired library, in both Release and strict
sanitizer builds. Its existing three load/run/destroy rounds remain intact.
See [M3G discovery](notes/2026-11-11-m3g-version.md) for the focused regression
results and normative references. There are still 170 registered tests; the
previous full-suite result remains associated with its earlier runtime.

This checkpoint repairs discovery and the property table. Its focused regression
did not cover viewport size enforcement; that validation is recorded separately
above. It does not establish M3G conformance or additional texture capabilities.
The earlier benchmark scores retain their measured binary identity.

## 2026-11-11 ordinary JBenchmark3D and HD observations

These observations use source `51d784b`, ordinary Release CLI
`213c576af70a48febd5b0123cbe49e87f3c3b30b4df4cd4449640ae6d3bc55f2`,
CPU 3, 240×320, fixed 16 MiB heap, uncapped software SDL2 and 100% speed.
Original JARs and private input directories retain their identities. The earlier
runtime rows below remain historical observations.

| area | verdict and evidence | detailed record |
| --- | --- | --- |
| JBenchmark3D | VERIFIED actual final Results: HQ 12658, LQ 36100, 4,989,297 triangles/s and 1,922,275 kTexels/s. Results appear by 105.274 seconds and remain identical through the 280-second capture; F10 exits normally. No observer or explicit frame budget. | [Versioned measurements](notes/2026-11-10-jbenchmark-baseline.md); `.local-tools/debug-runs/jbenchmark3d-51d784b/` |
| JBenchmark HD | VERIFIED observed Results: Bilinear Success 92%, Trilinear Failed/Not supported, Perspective Success 99%, Z-buffer Failure 7 bit, Smooth 8,390,400 and Textured 7,078,325 triangles/s, Fill Failed, Gaming 10511 (350.4 fps), version 4.0.3. Individual Down presses expose Gaming and the system page. Final Results precede the supervisor's deadline SIGTERM at 598 seconds; the process handles quit/teardown and exits zero. | [Versioned measurements](notes/2026-11-10-jbenchmark-baseline.md); `.local-tools/debug-runs/jbenchmarkhd-51d784b/` |
| HD capability and discovery paths | VERIFIED static cause: Trilinear requires mipmapping and Fill requires two texture units; the renderer declares false/one. The measured runtime also omits `microedition.m3g.version`, causing HD to display M3G No and skip its separate capability query. Blank fields are not zeros. | [Versioned measurements](notes/2026-11-10-jbenchmark-baseline.md) |

These are single desktop observations, without an A/B speedup or Android FPS
claim. JBenchmark 1/2 results retain their earlier runtime identities. The earlier
3D failure to expose Results has no established cause; this successful run does
not establish an SDL2, CPU-affinity or scheduler repair.

## 2026-11-11 optional Java heap growth

The isolated Release build passed all 170 registered tests. Five focused tests also passed with ASan, UBSan and leak checking, including 69 assertions for heap growth and restore. The original Minecraft JAR opened its own menu on P in both 90-frame runs from the same saved world. At 16 MiB fixed it logged an image OOM and reduced view distance; with growth enabled the same binary expanded to 32 MiB and showed neither symptom in the replay. See [heap growth](notes/2026-11-11-auto-heap.md) for the setup and limits.

## 2026-11-11 platform Power key (historical, superseded)

The following checkpoint records `7f2fca9`. Its event-consuming behavior has
since been withdrawn at the user's request: the current code delivers raw 27
to the original game's menu/back handler again. Avoiding that menu did not
repair its image allocation failure. The recorded results below describe the
old experiment, not the current intended behavior.

The SDL2 overlay's `P` button represents the platform Power key. Its internal
value, 27, previously reached Canvas callbacks through the raw-key fallback.
The original Minecraft JAR explicitly treats 27 as Back. This checkpoint
consumes canonical Power press, release and repeat events at the MIDP boundary;
it does not implement a power, pause or quit action.

| area | verdict and evidence | detailed record |
| --- | --- | --- |
| Power input | VERIFIED with the same extended LCDUI fixture: both previous libraries report 11202 passed and 81 failed; both repaired libraries report 11283 passed and zero failed. Canvas and both GameCanvas suppression modes retain callback counts, character, held/latch state, current displayable and running state across Power events. | [Power key](notes/2026-11-11-power-key.md); `.local-tools/debug-runs/power-key-20261111-main/` |
| Normal input and regressions | VERIFIED: ordinary game keys, both soft-key conventions, raw printable keys and explicitly typed character 27 remain functional. Normal and strict LCDUI, Form and Game tests pass with three identical teardowns. | [Power key](notes/2026-11-11-power-key.md) |
| Original Minecraft Power replay | VERIFIED in a separate pair using the original JAR and identical copies of a compatible saved world: 16 MiB, headless 240×320, 90 frames, canonical Power down/up at frames 20/24. The previous library opens Game menu and records one `Image.createImage(String)` OOM episode with “Render distance reduced by 1 chunk”; the repaired library retains the world/HUD image with no OOM. Both genuinely resume and exit normally, without startup fallback or signal. | `.local-tools/debug-runs/mc-power-oom-20261111/power-pair/` |
| Image allocation cause | OPEN: this pair verifies that consuming Power avoids the unintended menu/OOM path in this scene. It does not establish the exact failed image, fragmentation or a general memory-allocation repair. Caught UDP receive errors after restoration occur in both runs and remain a separate known limitation. | [Power key](notes/2026-11-11-power-key.md) |

Strict coverage includes ASan, UBSan, float-cast-overflow and leak detection,
with warnings as errors. The test registration count remains 169; this is a
focused regression checkpoint, not a new full-suite invocation. Built-in layouts,
original JARs, RMS and worlds retain their identities.

## 2026-11-11 ImageItem alternate text

The [MIDP ImageItem contract](https://docs.oracle.com/javame/config/cldc/ref-impl/midp2.0/jsr118/javax/microedition/lcdui/ImageItem.html)
permits null alternate text in both constructors and the setter. This checkpoint
follows `fca2cd857a91d38e6cd26538871a92e00888ecb1`.
There are now 169 registered tests. The new ImageItem fixture and four affected
LCDUI/Form paths pass against both normal and strict sanitizer libraries.
The preceding 168-test cohort remains recorded with its original runtime below.

| area | verdict and evidence | detailed record |
| --- | --- | --- |
| Nullable alternate text | VERIFIED with the same fixture before and after the repair: each old library reports 348 checks and 16 failures; each repaired library reports 778 checks and zero failures. Both constructors accept null, the setter clears text repeatedly, empty text stays distinct from null, and illegal layout/appearance still throws IllegalArgumentException. Failed old constructors skip subsequent checks, explaining the different totals. | [ImageItem alternate text](notes/2026-11-10-imageitem-alttext.md); `.local-tools/debug-runs/imageitem-nullalt-20261110-main/` |
| GC and getters | VERIFIED: the Item alone retains label, immutable Image and alternate text after temporary input roots are released and GC actually runs. Public getters preserve contents and image dimensions. | [ImageItem alternate text](notes/2026-11-10-imageitem-alttext.md) |
| Focused regressions | VERIFIED in normal and strict builds: LCDUI 8826 checks with three identical teardowns; Form overflow, wrapping, chrome, focus and Gauge; snapshot roundtrip 752 checks with 2,119,650 serialized bytes; old-layout snapshot refusal followed by fresh startup 585 checks. | [ImageItem alternate text](notes/2026-11-10-imageitem-alttext.md) |

Strict coverage uses ASan, UBSan, float-cast-overflow and leak detection with
warnings as errors. It covers these focused tests. The repair removes three
incorrect null checks and preserves built-in member layouts. Benchmark results
remain associated with the earlier runtime identities in the versioned note.

## 2026-11-10 upstream Form integration

Merge `b184dba01e0ed67180bff6ee631c6c305430690f` retains the callback,
Bluetooth and skin repairs below and integrates upstream Form scrolling.
Its independently built CLI is
`5bb6b36f6356c6348aff14bf2905cab8d6b8245455af838be83cb8a80f511893`.
The preceding CLI1733 measurements remain historical records.

| area | verdict and evidence | detailed record |
| --- | --- | --- |
| Regression suite | VERIFIED across 168 registered tests: Save first, remaining 165, the unchanged parallel executable with the private anonymous-file adapter, then the added Form snapshot fixture. This is combined verification, not one clean 168-test invocation. | [Form integration](notes/2026-11-10-form-integration.md); `.local-tools/debug-runs/form-upstream-20261110-main/` |
| Form snapshot and references | VERIFIED: 752 roundtrip checks preserve nonzero scroll, title, listener, items and owners, Image pixels and cached buffer across two VMs, GC, painting, key and pointer input. A separate 585-check invocation rejects an older whole-VM snapshot before arena installation, preserves the current graph and permits fresh MIDlet startup. The upstream `Screen.fmScroll` field changes the snapshot layout; strict rejection remains required. | [Form integration](notes/2026-11-10-form-integration.md) |
| Original Minecraft | VERIFIED on the merged CLI: 1600 paced SDL frames and genuine new-snapshot resume for 300 frames, without uncaught exception or startup fallback. Actual terrain/HUD/held-block images match; caught UDP receives after restoration remain open. Paced FPS is not a speed comparison. | [Form integration](notes/2026-11-10-form-integration.md) |
| JBenchmark HD | PARTIAL actual Results: Bilinear Failure (88%), Trilinear Failed/Not supported, Perspective Success (99%), Z-buffer Failure (7 bit), Smooth 8,263,722 tri/s, Textured 6,578,422 tri/s, Fill rate Failed. Gaming, displayed version and six screen dimensions remain unavailable. No cross-version gain claim. | [Versioned benchmark measurements](notes/2026-11-10-jbenchmark-baseline.md); `.local-tools/debug-runs/jbenchmark-fixed-20261110/form-b184/` |
| JBenchmark3D | OPEN: ordinary CLI reaches the 300-second observation boundary without final Results. A separate instrumented CPU2/explicit-loop diagnosis reaches stage 8 and shows Results; those values do not substitute for ordinary CPU3/default-loop scores. | [Versioned benchmark measurements](notes/2026-11-10-jbenchmark-baseline.md) |

Original game JARs, RMS and world inputs remain unchanged. The targeted
sanitizer coverage and the separately discovered null-ImageItem-altText gap
are recorded in the Form integration note.

## 2026-11-10 callback, Bluetooth and skin compatibility

The measured runtime is based on `6a135819c026183cf8409e9d79948c735ad54dd6`
plus the repairs in this commit. Its CLI SHA-256 is
`1733fc812bbfaf0031df891d25d7c656fb921fe2a666f18c86d162cee1a985d1`.
Earlier corpus sweeps and benchmark versions below remain historical records.

| area | verdict and evidence | detailed record |
| --- | --- | --- |
| Regression suite | VERIFIED across 166 tests: 165 pass in the initial final-runtime run; the remaining parallel-render test passes with its **unchanged executable** after redirecting anonymous capture files to a private filesystem. The original failure is actual `/tmp` user-quota exhaustion (`EDQUOT`, errno 122), not a pixel mismatch. The recheck retains 234 forks and comparison of 117,504,000 color/depth bytes. This is combined verification, **not one clean 166-test invocation**. | [Display scheduling](notes/2026-11-10-display-serially.md); `.local-tools/debug-runs/display-serially-20261110-main/` |
| Display scheduling | VERIFIED: 1050 fixture checks; FIFO, post-present ordering, queue roots, nested frames and fresh/coalesced repaint behavior. Original Java pixel tests retain their thresholds: RepaintDemo red 33600; SavedGfx red 1600 and blue 64. | [Display scheduling](notes/2026-11-10-display-serially.md) |
| Bluetooth and native slots | VERIFIED: 64 Java property queries and 296 checks. Targeted strict ASan/UBSan/float-cast-overflow/LSan checks also pass for Save (2521), Lifecycle (2301), Bluetooth (296) and three VM create/run/destroy cycles. The corrected static call retains the original two-local snapshot ABI; unused local slots are fully cleared. SDK compilation independently rejects the old instance declaration and emits `invokestatic` with the corrected stub. | [Bluetooth property](notes/2026-11-10-bluetooth-property.md) |
| M3G skin records | VERIFIED: 18 public Loader fixtures, 2798 checks; the old runtime fails 15 checks. The real HD resource has 482 transform-reference records for 42 bones. This verifies bounded record loading and skeleton references, not new texture capabilities. | [Skin records](notes/2026-11-10-m3g-skin-records.md) |
| Original Minecraft | VERIFIED on this CLI: SDL2 1600 frames plus genuine old-2a and newly-created snapshot resumes of 300 frames each. No cold-start fallback or uncaught exception; captured terrain/HUD pixels match. Caught UDP receives after snapshot restoration remain a known native-handle limitation. | [Display scheduling](notes/2026-11-10-display-serially.md); `.local-tools/debug-runs/mc-20261110-screen-depth-main/display-serially-compat-*` |
| JBenchmark 1 and 2 | VERIFIED original Results pages: JBenchmark 1.1.1 **10769**; JBenchmark2 2.1.1 **7428**, at Java 240×320 / 16 MiB / uncapped software SDL2 / 100% speed. These single desktop measurements do not establish a percentage speed gain or Android performance. | [Versioned benchmark measurements](notes/2026-11-10-jbenchmark-baseline.md); `.local-tools/debug-runs/jbenchmark-fixed-20261110/compat/` |
| JBenchmark HD | PARTIAL actual Results: Bilinear 91%, Trilinear Failed/Not supported, Perspective 99%, Z-buffer Failure (7 bit), Smooth 7,669,405 tri/s, Textured 6,637,914 tri/s. Fill/Gaming remain unavailable below the old Form viewport. The quality test's 7 bit does not establish buffer storage width. | [Versioned benchmark measurements](notes/2026-11-10-jbenchmark-baseline.md) |
| JBenchmark3D | OPEN: first attempt interrupted by supervisor SIGTERM; separately authorized recovery reaches the 300-second boundary without observed final Results. Four fields remain unavailable; no inferred Java hang or successful completion. | [Versioned benchmark measurements](notes/2026-11-10-jbenchmark-baseline.md) |

The earlier, separate fixed-work Minecraft GEN sample is documented in
[the native profile](notes/2026-11-10-minecraft-gen-profile.md): source `a154302`,
9582 samples, unchanged world hashes and byte-identical Release interpreter code.
It is a diagnostic profile, not a before/after timing comparison or Java-opcode
heat map. The targeted sanitizer runs above are not a claim that all 166 tests
ran under sanitizers. Original JARs and user saves are preserved.

## Corpus snapshot

The gate over all collected titles, most recent full sweep:

* build `build/` — Release, canonical configure (`NJ_BUILD_TESTS`,
  `NJ_BUILD_CLI`, `NJ_BUILD_EMBEDDED_PORTS`, `NJ_BUILD_LIBRETRO`,
  `NJ_BUILD_POSIX_NETWORK` on), working tree at commit `2f86a4b`
  (`fix(midp): run the pumped frame, skip only the paint`); run through
  `tools/run_game_corpus.sh` with the same passes as before (uncapped, paced,
  wall-clock, device re-run, heap re-runs), in four parallel shards of the
  same title list.
* Result: **397 passed, 2 failed** of 399 titles. Both failures are the
  title's, not the runtime's.  Re-run 2026-10-30 on the current tree
  (400 titles, sequential, `tools/run_game_corpus.sh --dir tests/games
  --bin build/nj2me`): **398 passed, 2 failed of 400**, the same two titles
  below - the corpus gained a title, not a failure.  Both re-checked
  individually the same day (`not a usable MIDlet suite` and `授权过期`),
  evidence `.local-tools/debug-runs/corpus-sweep-20261029/failures/`; the
  full run takes ~25 minutes uncapped.

| title | verdict | why |
| --- | --- | --- |
| `鲁宾逊漂流记汉化BT版_4677` | GAME ASSET | the JAR is truncated — 286,534 bytes with no end-of-central-directory record; `unzip -l` fails and python's `zipfile` refuses it too. Nothing to load. |
| `乱世Q三国_1649` | GAME-SIDE | the title's own licence check expires: its boot prints `授权过期` ("licence expired") and calls `notifyDestroyed()`. The reference emulator prints the same and exits the same way (`.local-tools/debug-runs/corpus-tail-20261027/ref-c1/ref.log`, re-checked 2026-10-27; the older `corpus-r3` log is no longer in the checkout). The sweep supplied a fresh RMS directory, so this is the first-install path. |

History: the sweep before this one (`8a54e23`, with round 91 merged) counted
**396 passed, 3 failed**, and its third row was `纽约人生_1339`, written up as
a loader thread that blocks inside `paint()`.  That was wrong: it was round
91's own regression.  Refusing the pumped frame still counted as a frame in
`run_frame_hook()`, so the run spent its budget on refused pumps and ended
after one presented picture (`frames=1 paints=1` in 12 ms) although the title
was loading normally.  The nested frame now runs and only the paint is skipped
(`2f86a4b`), the title passes, and `tools/check_paint_pump.sh` (ctest
`check_paint_pump`) pins the budget.  The 393/2 sweep older than that one is
also history: that snapshot's build was `239ccec`, and the sweep before it
(`/tmp/nj-r3`) counted **392 passed, 3 failed** with a third row,
`实况足球经理2009_10609`, written up as a flaky game-side title whose loader
thread raced its own `paint()`.  That was also wrong: its loader died at a
`DataInputStream.reset()` the runtime had bound to an empty slot, so it read
its packed container 44 bytes off.  The fix (`239ccec`,
`docs/notes/2026-10-21-datainput-rewind.md`) makes the boot deterministic and
the title passes; the 393/2 sweep predates `乱世Q三国_1649`'s licence row being
reproduced on a fresh RMS.  All older sweeps are in `docs/COMPATIBILITY.md`;
treat this snapshot as the measured one.

## Real-game verifications

| title / jar | what was verified | evidence | commit |
| --- | --- | --- | --- |
| 实况足球经理2009_10609 | the packed-resource loader now rewinds its `DataInputStream`: sound confirmation dialog at frame ~300 (same dialog as the reference at 9 s), main menu (NEW CAREER / SHARE TEAM / ABOUT / OPTIONS / EXIT) at frame 900, player-creation form at frame 1900, on a fresh RMS at 176x208 and at 240x320; 2,100 framed run at 29.9 fps, 914.9 M bytecodes, heap 5.33/5.39 MiB of 16; SDL2 smoke run 600 frames exit 0 | `docs/notes/2026-10-21-datainput-rewind.md`; `.local-tools/debug-runs/rfmanager-r4/` | `239ccec` |
| Doom 3 (`毁灭战士3_10598.jar`) | boots past the 12 s sleep, menu navigation with held keys, New Game enters the level; corridor, dark room and the EXIT door render with textures and the HUD; forward/backward movement and left/right turning each change the picture (symmetric turns within 36 px after the same hold); 900 framed run at 26.7 fps with only the title's own caught `NullPointerException` in `Doom.video()` and a missing menu image left | `.local-tools/debug-runs/doom-gameplay-round18/`, `doom-heldkeys/` | `2e7f1f1`, `7b7a117` |
| 极品飞车16：亡命狂飙_1519.jar (The Run) | the race renders: menus and car selection as before, then the World through its own active camera - yellow Camaro in the tunnel, road markings, minimap and positions (P3 376M / P2 357M / P1 317M), 1008 distinct colours in frame 03150 where the old capture had two. A 3,300-frame headless run reaches the race at 29.8 fps with 588,645 triangles and 55,991 renders. Behind it are three JSR 184 semantics fixes: `render(World)` prefers the World's active camera over `setCamera()`, `Transform.setTransform(null)` means identity, and `Node.getTransformTo()` works between siblings | `docs/notes/2026-10-21-m3g-camera-semantics.md`, `docs/notes/2026-10-21-nfs-the-run-m3g.md`; `.local-tools/debug-runs/nfs-prod-r10o/` | `1e47d9a` |
| Doom 3 audio | the MP4 container's `samr` track decodes: the theme is 6001 frames, the run reports `pcm_frames=960160` (= 6001×160); pistol cues 35/30 frames and `doom.3gp` 624 frames all open | `docs/notes/2026-10-21-doom-mp4-amr.md`; `8805928` | `8805928` |
| 极品飞车：热血追踪 (`极品飞车14之热力追踪中文版_4160.jar`) | the looping streamed MIDI race track keeps its song bytes rooted: pre-fix `78c4de1` shows `seek FAIL open fresh NULL` after seven loops and then silence for the rest of an 8,000-frame run (`pcm_frames=11,890,477`); the fixed build loops through the whole run with 43 collections happening (`pcm_frames=30,385,250`, race still drawing, exit 0). Whole-song replay after a restart is pixel/PCM-identical, a corrupted song reports a failed restart, and a looping Player survives `nj_gc_run()` (`tests/test_midi.c`, `tests/test_media_replay.c`); full ctest 122/122 | `docs/notes/2026-10-27-midi-loop-restart.md`; `.local-tools/debug-runs/nfs-midi-loop-20261027/` | this commit |
| NFS Hot Pursuit (`极品飞车14之热力追踪中文版_4160.jar`), road seam | the dark dotted diagonal through the tutorial's yellow marking and asphalt came from a second half-pixel subtraction in M3G scanline bounds: outside fragments extrapolated negative texture u and wrapped into dark border texels. Correct pixel-index bounds plus top-left edge ownership restore the continuous marking. The Java-level regression checks both windings, flat/textured/general spans, and transparent shared edges with depth writes disabled; `test_m3g` 805/0 with fast paths on and off; canonical ctest 122/122. Identical-state and normal-clock game replays reach tutorial 1/11 | `docs/notes/2026-10-28-m3g-pixel-centres.md`; `.local-tools/debug-runs/nfs-seam-20261028/` | this commit |
| Doom 3 lighting | each `World` is lit by its own `Light` nodes instead of reusing the first collected set; the level is no longer black, and the two-World regression test fails on the old code (`tests/test_m3g.c`) | `docs/notes/2026-10-21-m3g-world-lights.md`; `.local-tools/debug-runs/doom-lights-fix/` | `cbe8633` |
| Ancient Empires 2 (`远古帝国2汉化版.jar`) | cold RMS load in a fresh process, commander move (4,6)→(4,4), AI turn, one attack exchange (100→89 and 100→44 HP) and return to the map, Chinese dialogue rendered, Motorola `-21`/`-22` raw softkeys; both headless and SDL2 ports | `.local-tools/debug-runs/ancient-rms-round17/`; `docs/notes/2026-10-20-motorola-softkeys.md` | `9106b79`, `de6d5c8`, `c6b1e9a` |
| Stranded 2 (`孤岛余生2时间之谜汉化版_7371.jar`) | boot chain (language, music prompt, title, main menu, new game) into the opening room; right-taps move the character and pan the camera (33,085 px changed over 150 frames, then blocked by furniture); 8,100 framed run at 30.2 fps with 1,923,010 triangles. A 6,200-frame boot now snapshots (`room.njs`, 15.5 MB, after the M3G `Image2D` root fix) and a fresh process resumes it at 29.9 fps. Saving still writes store 0 = 528 B and stores 1/2 = 18 B each, and "load and continue" is **OPEN**: neither 80 key taps in each of the four directions nor touch taps at the green door / lower-right floor / left door produced a room transition or an auto-save | `.local-tools/debug-runs/stranded-round2/`, `stranded-save/`, `stranded-r5/` | `2ce09a3`, `7b7a117`, `46d75fc` |
| 3D Rally (`3D拉力赛-进化汉化版_6366.jar`) | race renders through the software rasteriser (car, road, snow, HUD; 120,397 triangles over 2,700 frames); its `TimerTask` NPE is the title leaking timer tasks — the reference prints `Cannot invoke "a.repaint()" because "Rally.f" is null` and dies the same way | `docs/notes/OPEN-issue-m3g-render-unreached.md`, `docs/notes/M3G-sprite3d-repair.md`; `docs/images/rally3d-race.png` | `cbe8633`, `2ce09a3` |
| Tumbleweed (`jump.jar`) | plays at 176x208 and 176x220 (countdown, sprite, score); at 128x160/240x320 it shows its own "Screen too small/large" alert, byte-for-byte the same behaviour as the reference (verified both sizes) | `.local-tools/debug-runs/jump-sizes/`, `jump-ref/`; `tests/test_lcdui.c` Alert wrap test | `35eb1f2` |
| `1945空战英雄_6105.jar` | its platform check demands a Nokia prefix; `--device nokia6230` boots to the mission menu (default profile intentionally does not spoof it; the reference does so by rewriting the literal) | `docs/notes/2026-10-20-corpus-game002-uwan-platform.md` | `4f5e3c1` |
| `蹦球传说_7801.jar` | its `q.<clinit>` reads the JAR's own `META-INF/MANIFEST.MF`, extracts the `Nokia-Platform:` value (`Nokia*`) and calls `System.exit(0)` unless `microedition.platform` matches it; with `--device nokia6230` at 176x208 it passes the story screen into gameplay (0/30 eggs, 0:05 timer, 30.2 fps, exit 0) — the default profile exits by the title's own check, same class as 1945 and consistent with the no-spoof policy | `docs/notes/2026-10-21-bounce-platform-gate.md`; `.local-tools/debug-runs/bounce-r8/` | this commit |
| 僵尸危机2 (`game-087`) | the `callSerially` drain no longer starves the frame loop: one snapshot of the queue per paint, self-requeued runnables defer to the next frame; regression test fails on the old drain (64 runs on one paint) | `docs/notes/2026-10-20-callserially-drain.md`; `.local-tools/debug-runs/` | `134499f` |
| HighSpeed3D (`RMS`) | an empty record (`addRecord(null,0,0)`) is returned as a zero-length array instead of `null`, restoring the menu; covered by the RMS tests | `docs/notes/2026-10-20-*` RMS notes | shipped before `cbe8633` |
| Downloaded corpus (29 JARs, 27 unique SHA-256) | every one of the 29 files in `/home/lucinhu/Downloads/jar` was actually run and re-run, and each row records the furthest stage reached, a screenshot with its SHA-256, the exception text verbatim, a compatibility verdict (可用 / 部分可用 / 受限 / 外部阻塞 / 应用侧缺陷) and a runnable repro (headless `--keys` script, or the SDL2 `drive.py` plan). The matrix also lists the limits an emulator cannot fix: the MMORPG/login servers are down, accounts do not exist, UC's 41-byte response is a locally-built stand-in and not the real server's reply, and there is no real arm64 handset | `docs/notes/2026-10-22-corpus-29-compat-matrix.md`; `docs/notes/2026-10-17-download-corpus.md` | this commit |
| 极品飞车16：亡命狂飙 (The Run), 2026-10-22 regression | two full laps on **two** binaries (clean HEAD build `9f6325a7…` and the workspace snapshot `e8459c13…`, which contains the UC crash fix) - both reach `RESULTS / YOU LOSE…` (`TIME: 03:49.3` and `03:25.8`) and the `RETRY EVENT / DO YOU WISH TO PLAY AGAIN?` dialog. The 3D region (window x∈[240,760), y∈[0,900)) carries **215-944 distinct colours and 2-67 per row**, and the old bug's flat olive (135,128,100) appears **0.0000 times in all 1509 race frames**; the pre-fix flat frame had **27** colours, 91.33 % flat, one colour per row. Progress advances 7→100 % monotonically, speed 30→109 MPH, and the player's orange-pixel centroid moves between **302 px and 553 px** with left/right, so steering really enters the game logic. A third, independent run by the lead on the current binary measured 323/370/348/377/802 colours, **0 flat rows in 109 sampled rows**, and 168 of 363 consecutive frame pairs differing (median 966,958 px). The root cause stays the camera semantics of commit `1e47d9a`, **not** frame timing or a clear-screen overwrite | `docs/notes/2026-10-22-nfs16-regression.md`; `.local-tools/debug-runs/nfs16-regress-20261022/`, `nfs16-lead-check-20261022/` | `1e47d9a` |
| Chinese text input, Android | the system Google Pinyin IME composes "ni hao" and the space key commits it; `GameActivity$ImeEditor` → `finishComposingText/commitText` → JNI `updateNativeText` → MIDP `TextField`, and the game's own 注册 form shows `游戏账号: 你好`. API 26 x86_64 emulator; re-verified on an APK that **contains the core fix** (SHA-256 `a10061b9b2461ba0236785615baa830d7894fb0f35e10228242d3c9fcc8112c5`), where the committed frame (`10-after-menu.png`, SHA-256 `7577f4cbb298bd…`) shows the same text; no FATAL in logcat; the JAR's SHA-256 is unchanged | `docs/notes/2026-10-22-android-desktop-ime-regression.md`; `.local-tools/debug-runs/android-regress-20261022/`, `android-fix-20261022/` | this commit |
| Chinese text input, desktop | the host fcitx5 5.1.23 (real IME, `Control+Space` → `nihao` → space) commits 你好 into the MIDP editor; the committed screenshot is byte-identical (SHA-256 `b5ccef81115db433…`) across the 2026-10-21, 2026-10-22a, 2026-10-22b and 2026-10-22c runs, the last three on a clean HEAD build. One run in four does not commit (the host IME context did not switch to pinyin), so the verdict must be read off the screenshot hash, not the exit code | `docs/notes/2026-10-22-android-desktop-ime-regression.md`; `.local-tools/debug-runs/desktop-ime-20261022/` | this commit |
| Interpreter fast paths (other session, now committed) | **CORRECTION (2026-10-22):** the earlier claim that the working tree's `NJ_ENABLE_SUPERINSTR` + `NJ_ENABLE_JUMP_THREADING` break real titles was measured on an **intermediate** build, not on the tip. On a clean build of the committed tip (`2a6292e`, binary SHA-256 `4d2625ebf7dd…`) 孤岛余生2 runs 900 frames with exit 0, no uncaught throw, heap 2.59 MB and **142 distinct colours** in the last frame, and 都市赛车6 runs 1200 frames with exit 0 and 226,524 gfx calls - the other session reproduced the same numbers independently (commit `2e0f0b2`, `docs/PERFORMANCE.md`). The historical measurement and the isolation-build recipe are kept in the note | `docs/notes/2026-10-22-superinstr-regression.md`; `.local-tools/debug-runs/tipcheck-20261022/` | `2a6292e` |
| Classless array dispatch (UC crash) | an array created by a **native** (`String.getBytes()`) has no class, and the `invokevirtual` dispatch used to build its "does not implement" message out of `recv->cls->name` - a null dereference that segfaulted UC while the MIDlet was painting (exit -11). Now a classless receiver is dispatched against `java/lang/Object`, the error message renders `[B`/`[I`/... from the element kind, and `Object.toString()` returns `"[B@…"`, which is what a handset returns. The check is `check_arrcls`: the fixture exits **139 on the old binary every time** and 0 on the new one, printing `[B@…` for both a heap array and a native array and a `ClassCastException` for a non-String argument | `docs/notes/2026-10-22-uc-null-class-crash.md`; `tests/arrcls/ArrClsDemo.java`, `tests/fixtures/arrcls.jar`, `tools/check_arrcls.sh` | this commit |
| `String.startsWith`/`endsWith`/`equals` with an empty argument | UBSan reported `null pointer passed as argument 2, which is declared to never be null` in `src/core/nj_lib_string.c`: an empty prefix reached `memcmp(x, NULL, 0)`, which the C standard does not allow. The comparison is guarded now; the **observable** result is unchanged (an empty prefix still matches) - only the undefined behaviour is gone | `docs/notes/2026-10-22-uc-null-class-crash.md` | this commit |
| `Displayable.getKeyChar()` and Canvas text input | the runtime had **no** `getKeyChar()` at all, so a title that asked for the character of the key that was pressed got `NoSuchMethodError` on the first key press and lost the input. It now answers the MIDP keypad table (`KEY_NUM5` -> `'5'`, `KEY_STAR` -> `'*'`, `KEY_FIRE` -> none) and a port can hand over the character the user really typed (`nj_event.key_char`). The desktop port delivers typed characters to a Canvas that draws its own editor: ASCII through the key path, and a host-IME commit through the text path (`NJ_SDL2_TEXT=always`) - `a` -> `code=97 char=97`, fcitx5 pinyin `nihao` + space -> `code=20320 char=20320` (U+4F60) and `code=22909 char=22909` (U+597D). The IME's preedit does not leak, so an editor does not receive `nihao` and then `你好`. The check is `check_keychar` (the 92nd test) plus a new case in `test_text_input`; the cost is **+136 bytes** | `docs/notes/2026-10-22-keychar-and-canvas-text.md`; `tests/keychardemo/KeyCharDemo.java`, `tools/check_keychar.sh` | this commit |
| Controlled network on Android | against a local proxy, a 503 makes the game show 请检查设备网络连接是否已经开启！ after 5 `GameComm` POSTs, while a 200 with an empty body produces only 2 POSTs and no error page - the failure path is distinguishable. Proves the request left the device and the response was consumed, **not** that any game server is alive | `docs/notes/2026-10-22-android-desktop-ime-regression.md` | this commit |
| Mascot Capsule V3 rasteriser (`鬼泣3D中文版_3486.jar`, `浴火银河_10189.jar` / `_3621.jar`) | at `9d32766` two checked-in titles drive the software rasteriser with JSR 184 off (`tris > 0`, `m3g = 0`): 鬼泣3D reaches mission select, briefing and mission-1 combat - movement holds and sword swings change the picture, enemies render, the health HUD drains, the fail screen 任务失败 / 继续? appears at frame 3800 and retry respawns into gameplay at 3900 (1,800 frames 377,387 triangles; 4,500 frames 1,233,810; a stand-still run that dies at the first enemy 2,649,104); 浴火银河 reaches its space flight at ~2300 (ship, stations, planet, asteroids, shield/ammo HUD, waypoint distances, blaster fire, left/right banking holds; 4,500 frames 811,839 triangles). No uncaught throw in any run - only the titles' own caught EOFException / RecordStoreNotFoundException. Exact triangle totals vary between replays because the guest clock is wall time. 生化危机3D is not a rasteriser title (M3G renderer; stalls at its own data-folder gate) | `docs/notes/2026-10-27-mascot-evidence-refresh.md`; `.local-tools/debug-runs/micro3d-head-20261027/` | this commit |
| Street Fighter II (`街头霸王2冠军典藏版_1812.jar`) | the early-soft-key hang was a **runtime** defect, not the title's load path: answering the sound prompt starts a loader whose state machine lives in `paint()`; the blocking-native frame pump ran a nested `nj_midp_frame()` on top of the still-running paint, the nested frame's tail cleared `painted_in_frame`, and the next pump pass re-entered `paint()`.  The loader advanced twice and skipped the step that fills the sample table (`dB`); the next frame read the NULL array and the title's own empty catch loop hung the run.  `nj_midp_paint()` marks `paint_active` for the whole call (blocking included) and the frame pump no longer re-enters it; round 92 narrowed that from refusing the whole pumped frame to skipping only the paint, so a title that blocks inside `paint()` keeps its frames and its budget (`2f86a4b`).  Parks outside a paint (TimerDemo) still get pumped frames.  The replay `--run-frames 600 --keys 400:soft1` returns 0, logs no NPE, and reaches the main title screen (126 colours, identical at frames 650/700), matching FreeJ2ME-Plus's same-key replay; `tools/check_sf2_loader.sh` (ctest `check_sf2_loader`) pins it - budget 600 on purpose, 550 passes even without the fix | `docs/notes/2026-10-27-street-fighter-loader-hang.md`; `docs/COMPATIBILITY.md` round-91 section | `783bdc2` |
| `纽约人生_1339` (frame pump under a blocked `paint()`) | round 91's paint-atomic fix refused the whole frame the blocking-native pump offered, and `run_frame_hook()` counts every pumped frame towards the run budget whether the frame ran or not - so a title whose loader blocks inside `paint()` spent the budget on refused pumps and was recorded as "nothing was ever presented", although it had passed before round 91 (`frames=219 paints=70` in 9.7 s at 320x240, against `frames=1 paints=1` in 12 ms with the defect).  The nested frame now runs (input drain, scheduler slice, present) and only the paint is skipped while `paint_active` is set: the title presents 200 frames at its loader pace.  `tools/check_paint_pump.sh` (ctest `check_paint_pump`) fails on the pre-fix source with `frames=1` and passes here; full ctest 122/122; the corpus sweep is back to its pre-round-91 pass set | `docs/notes/2026-10-27-paint-pump.md`; `tools/check_paint_pump.sh`; `docs/COMPATIBILITY.md` round-92 section | `2f86a4b` |
| Full-screen Canvas presented from its own HD companion (`傲世三国志－群雄争霸_5633`, `合金弹头4(完美汉化版)_4053`, `合金弹头2011_5629`, `1942空战_10403`) | at 8x a full-screen 2D title spent **6.78 ms of a 9 ms frame** in one blit: `present()` expanded the *logical* Canvas into the screen's physical companion (1920x2560x4 = **19.7 MB per frame**) although every draw inside `paint()` had already expanded into the Canvas' own companion. When the Canvas covers the screen, is opaque, the port has `display_hd`, `scale >= 2`, `ssaa == 1`, `smooth_assets == NJ_ASSET_NEAREST`, no video overlay is active and the companion's scale matches the frame's, `nj_midp_hd_present_image()` presents the Canvas' companion directly (`NJ_PRESENT_CANVAS_DIRECT`, default 1; every other case and a missing companion keep the old path). 900 frames, resident, deterministic: **8x 6.605 s -> 1.861 s user (7.34 -> 2.07 ms/frame)**, 1x 0.092 -> 0.087 s, 2x 0.227 -> 0.200 s, 4x 0.573 -> 0.368 s, with `paints=901 gfx=44084 tris=0 m3g=0` and 12 dumped frames at 8x byte-identical to HEAD. Doom3's gate (`846057676cfed67a` / `543cc0ea37d9d37d` / `30564de52ed86047`) is unchanged (transparent Canvas, old path), and the three GameCanvas titles compare byte-identical. Full ctest **223/223** (software) and **225/225** (Vulkan); corpus fatal gate **fatal 0 / 404, known 2** | `docs/notes/2026-11-29-direct-canvas-present.md`; `docs/COMPATIBILITY.md` "A full-screen Canvas is presented from its own HD companion"; `docs/PERFORMANCE.md` round 123 | this change |
| Thread.yield() clock-waits are paced (`傲世三国志－群雄争霸_5633`) | the title's game loop is `repaint(); while (deadline > System.currentTimeMillis()) Thread.yield();` with a 70 ms deadline. `yield()` returned at once and the spinner kept its quantum, so each frame was split with the painter: gprof over 900 frames at 8x shows **1,841,232,557** `nj_invoke_native` calls, 920.6 M `sys_currentTimeMillis` and 920.6 M `thread_yield`, with `paints=901` (one per frame). Past `NJ_YIELD_SPIN_LIMIT` (1000) yields inside one display frame the native parks the thread for 1 ms and `nj_vm_frame_done()` resets the count; the MIDlet main thread, UI callbacks and the paint owner are exempt (parking them would leave the frame with nobody to finish it). 900 frames: **22.39 s → 4.59 s at 8x** (24.9 → 5.10 ms/frame) and **16.62 s → 0.287 s at 1x**, with `paints=901 gfx=44084`, frames 10/20/30 at 1x and 8x byte-identical, and `bytecodes` 4,603,707,373 → 5,254,874. A blanket 1 ms park was rejected first: Doom3 calls `yield()` 219 times in 200 frames as a load handshake and its gate diverged (`gfx` 625 → 401, `tris` 168946 → 89931, `m3g` 436 → 212); with the threshold Doom3's gate stats are unchanged and frames 60/120/180 are byte-identical (`846057676cfed67a` / `543cc0ea37d9d37d` / `30564de52ed86047` - the 120/180 values in the 11-27 note no longer match even a pristine HEAD build). New fixture `tests/yielddemo/YieldDemo.java` + `tools/check_yield_pace.sh` (ctest `check_yield_pace`): < 5000 spins per presented frame, < 2 M bytecodes, red last frame; unpaced it reaches 1.7 M spins by frame 5 and does not finish. Full ctest **223/223** (software) and **225/225** (Vulkan + `check_android_java` + `test_gfx_vulkan`); corpus fatal gate **fatal 0 / 404, known 2** | `docs/notes/2026-11-29-yield-spin-pacing.md`; `docs/COMPATIBILITY.md` "A Thread.yield() clock-wait is paced"; `docs/PERFORMANCE.md` round 122 | this change |
| Android release APK, v0.3.0 (`nj2me-0.3.0-android-universal.apk`, SHA-256 `92dacdf2a4666a0caea049867dbc9ded0f9ba52eaada7a26d1fa54a524d56307`) | the **shipped** universal APK installs on an API 21 x86_64 emulator (Android 5.0.2, AVD `NJ_API21`) and runs a title through the real app path: an `adb` VIEW intent imports `1942空战_10403.jar` into the library (`导入成功`, 240x320 preset chosen), `GameActivity` starts the MIDlet with `display_init: logical 240x320, window 320x640`, the title screen renders with the default on-screen keypad, a keypad soft-left tap answers the ¿SONIDO? prompt, the MPEG-4 intro is displayed, the main menu and OPTIONS screen are navigable with keypad taps, and `dumpsys media.audio_flinger` reports five AudioTrack sessions with `3 Tracks of which 2 are active` while the menu is up. No FATAL and no uncaught throw in logcat; the only repeated line is the title's own `Character ﻿ not found`. The APK's package, `versionCode` 30 and `versionName` 0.3.0 match the release asset | `docs/notes/2026-10-27-android-release-qa.md`; `.local-tools/debug-runs/android-release-0.3.0-qa/` | this commit |
Titles and platforms verified in the same repository before this ledger existed
are summarised in `docs/COMPATIBILITY.md` and the dated notes; recent ones are
commits `7146c42` (Townsmen 6 variants), `1870218` (Android HTTP against a
controlled local server), `8e9c2c7` (Android Pinyin IME), `7399362` (Asphalt 6
and NFS The Run), `d44f5fa` (Android default handset layout), `41c584e`
(Asphalt 4), `bd98e54`/`80e9494` (desktop text input). Their detailed evidence
lives in the commit message and body, not in this table.

## Subsystem verifications

| area | verdict | evidence |
| --- | --- | --- |
| Unit/assertion tests | **140/140** under ctest on the current build (the new `check_keychar` was the 92nd test, `check_paint_pump` the 122nd, `check_codec_trim` compiles every affected unit with `-Werror`, `test_https` / `check_https_types` cover JSR 75 security types, `check_tempo_control` covers JSR 135 tempo and `check_pim` the PIM half and `check_samsung_sms` the vendor SMS helper and `check_port_sources` the embedded source list, while `check_superinstr_digest` compares 27 superinstruction results against the desktop JVM and `check_threaded_dispatch` proves the two interpreter bodies agree) | `ctest` log |
| Computed-goto interpreter | **fixed**: every dispatch-table entry reached `L_haveop` after a single fetch; converted and switch interpreters produce identical bytecode counts and byte-identical frames on `1945空战英雄_6105` | `tools/check_threaded_dispatch.sh`; `docs/notes/OPEN-issue-threaded-dispatch.md`; commit `3f0dd46` |
| Key-script holds | `--keys` supports `frame:key:down` / `:up`; a held key stays down across frames, an explicit up edge releases once; mutation of the release pass fails two assertions | `tests/test_poke.c` (24 checks); `docs/notes/2026-10-21-key-script-holds.md`; commit `7b7a117` |
| `DataInputStream` mark/reset | `mark`, `reset` and `markSupported` forward to the wrapped stream (FilterInputStream semantics); base `InputStream.reset` raises `IOException`, `mark` stays a no-op; binding `reset` back to the empty slot fails the tests | `tests/test_ioapi.c` (166 checks); `docs/notes/2026-10-21-datainput-rewind.md`; commit `239ccec` |
| M3G World lights | each World renders with its own Light nodes; regression test rejects the old shared-light behaviour | `tests/test_m3g.c`; `docs/notes/2026-10-21-m3g-world-lights.md`; commit `cbe8633` |
| M3G camera and node transforms | `render(World)` uses the World's active camera even when `Graphics3D.setCamera()` is also set (the reverse left The Run's race camera at its menu pose); `Transform.setTransform(null)` resets to the identity; `Node.getTransformTo()` computes `inv(Wb) * Wa` for any two nodes in one graph, not just ancestors. Each fix has a regression block; reverting the camera precedence fails exactly its assertion | `tests/test_m3g.c` (321 checks); `docs/notes/2026-10-21-m3g-camera-semantics.md` |
| M3G lighting cost | each draw reads its `Light` objects once into a 16-slot table (the JSR caps a Graphics3D at 8 lights) instead of six `nj_field_lookup()` calls per vertex per light - a Doom 3 profile showed 29.6 M lookups on that path. Same-source A/B over 900 Doom frames: user CPU 4.769 s -> 3.249 s (-31.9 %) with byte-identical frames 150..900; NFS The Run -3.9 % (its race simulation is wall-clock driven, so only the pre-race frames compare). `test_m3g` 321 checks, full ctest 87/87, trimmed `-Werror` build clean | `docs/notes/2026-10-21-m3g-light-table.md`; `.local-tools/debug-runs/m3g-light-table-r11/` |
| M3G rasteriser | textured/lit geometry for 3D Rally and Doom; depth, culling, perspective-correct texture and per-vertex lighting covered by `test_m3g`, `test_m3g_file`, `check_m3g_reals`, `check_m3g_api`, `check_m3gdemo` | `docs/COMPATIBILITY.md` JSR 184 section |
| M3G two-sided lighting (`PolygonMode.TWO_SIDED_LIGHTING`) | a back-facing polygon is lit with its vertices' normals reversed instead of the front colour. 43 PolygonModes in six titles ask for it (生化危机3D 15, 科林麦克雷 13, 杀戮机器 9, CS 3, 3D拉力赛-进化 2, 蓝牙真3D格斗 1); the corpus writes all 1513 PolygonMode payloads as eighteen bytes with the three booleans at 15..17 (only 0/1). The loader carries the flags (presence-marked, so a payload without them keeps the spec defaults), `jr_fetch` computes the second colour only when asked, and `sw_tri` selects it with the same facing test it already used for culling, before any shading flag is read - one-sided draws pay nothing and the per-pixel loops are unchanged. Regression: the new tests fail 5+1 checks on a HEAD-source build and pass here | `tests/test_m3g.c` (746 checks), `tests/test_m3g_file.c` (101), `tools/check_m3g_polygon_modes.py`, `tools/check_m3g_reals.sh` (975 files, 0 rejected, 1513/1513 in range), `docs/m3g-twosided-results.json`, `docs/notes/2026-10-27-m3g-two-sided-lighting.md`; full ctest 118/118. The six titles' in-game before/after runs are a documented **null result**, not a pending item: two reach their 3D scene with 0 changed pixels in the 3D region (noise-baselined), one is nondeterministic, three never reach 3D; an independent decode of every Light in the six JARs shows five have no DIRECTIONAL/OMNI/SPOT light (unlit or ambient-only, where `rgb2` is bit-identical to `rgb`), and 生化危机3D - the only one with directional lights - is blocked by its offline data-folder download gate. Evidence `.local-tools/debug-runs/twosided-games-20261027/report.md` |
| M3G animation `AnimationTrack.COLOR` (258) | the one COLOR track in the 2,092 corpus tracks (蓝牙真3D格斗's `sadan.m3g`, attached to a Background, keys grey 0x9E9E9E -> white over the first 55 ms) now animates. Three-component 0..1 values are scaled to eight bits and written to the colour fields of the classes the JSR allows a COLOR track to target (Background, Fog, Light), preserving alpha; `clear()` then fills with the animated colour. Regression: with the new tests on a HEAD-source worktree 6 checks fail; here `test_m3g` 757/0. A before/after real-game run is deliberately not claimed: the title is nondeterministic run to run (same binary twice differs by 1,101 px at frame 500, 28,626 px over the dump) and the reachable arena is pixel-identical because its sky is another file's geometry | `tests/test_m3g.c` (757 checks); `docs/notes/2026-10-27-m3g-animation-colour.md`; `.local-tools/debug-runs/anim-colour-20261027/`; full ctest 118/118 |
| M3G skinning pose memory | posing a `SkinnedMesh` no longer allocates host memory per frame: the position/normal/weight buffers are one cached `[F` array (seven floats per vertex) kept on the mesh, grown only when the vertex count grows, reclaimed by the collector with the mesh. Measured corpus work: 59 skinned meshes / 22,461 vertices in five titles -> at least 359 KB of host allocation churn every frame (10.8 MB/s at 30 fps; up to 629 KB with normals) and >=118 allocator round trips per frame; now zero after a mesh's first frame, for at most 350 KB retained by the heaviest title. The test counts allocations through the port's `alloc` hook: HEAD source fails exactly the 2 caching/allocation checks, here the count does not move and the same array is reused | `tests/test_m3g.c` (762 checks); `docs/notes/2026-10-27-m3g-pose-cache.md`; `.local-tools/debug-runs/m3g-pose-cache/`; full ctest 118/118 |
| M3G `SkinnedMesh.duplicate()` | JSR 184 gives the duplicate its own skeleton and remaps the bone records onto it; the generic copy used to leave the source skeleton shared, so the copy rendered its bind pose and could not be posed at all (moving its own bone changed nothing). The copy now duplicates the skeleton through the same object-copy path, maps each bone by its position in the tree (`m3g_matching_node`, the reference's `Node.matchingNode` rule), zeroes records it cannot map, and clears the inherited pose cache; vertex/index buffers and appearances stay shared as the spec requires. Regression: on a HEAD-source worktree 3 of the new checks fail (`its skeleton is a copy...`, `...owns a copied bone`, `moving the duplicate's own bone moves its pose`); here `test_m3g` 772/0, and the render check pins independence: moving the source bone leaves the duplicate's frame bit-identical, moving the copy's bone shifts its centroid >20 px | `tests/test_m3g.c` (772 checks); `docs/notes/2026-10-27-m3g-duplicate-bones.md`; `.local-tools/debug-runs/m3g-duplicate-bones/`; full ctest 118/118 |
| M3G Texture2D transform matrix | the general 4x4 a Texture2D may carry is now proved end to end, not just decoded: the loader puts it in the Transformable's general slot and recomposes, and the sampler applies its 2D part to the texture coordinates before reading a texel. Corpus: 1,585 Texture2D objects, exactly **5** with a general transform, all in `CS反恐精英(蓝牙对战)_6858`'s maps (scale+translate 15x/-7, 2x/-0.5, 18x/-8.5, diag(1,4) with -1.5, 2x/-0.5), measured by `tools/check_m3g_texture_transforms.py` (`docs/m3g-texture-transform-results.json`). New decode fixture uses the same ninety-byte payload shape; new frame test scales and translates a four-colour strip across the 240-pixel quad and asserts the nearest-texel colours at chosen pixels (identity, half scale, +0.5 translate with clamp, reset). Mutation that disables the matrix application fails exactly the scale and translate checks (2 of 779). No CS gameplay frame is claimed: the title's 1,600-frame headless run never leaves its loading screen (`tris=0 m3g=0`) | `tests/test_m3g.c` (779 checks), `tests/test_m3g_file.c` (105), `tools/check_m3g_texture_transforms.py`, `docs/m3g-texture-transform-results.json`, `docs/notes/2026-10-27-m3g-texture-transform.md`; `.local-tools/debug-runs/m3g-texture-transform/`; full ctest 118/118 |
| MPEG-4 Part 2 (`mp4v`) decode and Player | P-VOPs now decode end to end: the median 8x8 motion-vector predictor, 16x16 and 4MV macroblocks, half-pel motion compensation with both rounding types, the inter residual and an exact transcription of FFmpeg's Simple IDCT. `nj_av_video_mpeg4` is registered next to H.263 and `createPlayer()` opens `mp4v` instead of refusing it. The corpus's three movies - `1942.3gp` (176x144), `vid/doom.3gp` (320x240) and HAWX's `movie.3gp` (240x180) - match the system FFmpeg (n9.0.2 / libavcodec 63.1.102) for 16 frames each: Y/U/V max-abs-diff **0** and **100.00%** equal samples; the RGB565 output is byte-identical through the provider handle and through the Java-level `Manager.createPlayer()` + `nj_media_frame()` pump (48/48 frames per path). Five defects were found against the reference and fixed: first AC escape form, third-escape sign bit, intra AC dequantisation, `vop_rounding_type`, and the exact IDCT. Tests: `test_m4v` 118, `test_h263` 97, `test_avcodec` 102, `test_lib` 912, ASan+UBSan clean, H.263 path untouched. The two decoder boundaries this row used to list were then closed against FFmpeg-generated fixtures: video packet/resync headers (`e0c069f`; real `-threads 3` sliced 96x64 movie with two packets per VOP, 6/6 frames all planes exact) and AC prediction (`0201ac6`; real `-flags +aic` movie with 13/24 intra macroblocks predicted, 4/4 frames exact, reference alternate scans + ROUNDED_DIV neighbour rescale); the corpus movies were re-verified 16 frames each after both. `VideoControl` display landed in `fa2e504` (next row). Playback pacing now follows the movie's real-time clock on a frame-capped port (an uncapped port keeps the deterministic one-sample-per-call contract); what remains is documented in `docs/CODECS.md`: the other Part 2 profiles (partitioning, reversible VLC, interlace, qpel, sprites, B-VOPs, studio) are refused on purpose. One oracle caveat is recorded: FFmpeg's x86 SIMD Simple IDCT is not bit-exact with its own C reference on every input (1 chroma sample on the AC fixture), so those fixture hashes come from a `--disable-x86asm` build; this decoder matches the C reference exactly and the corpus movies match both | `docs/notes/2026-10-27-m4v-pvop-inter4v.md`, `docs/notes/2026-10-27-m4v-decode-boundaries.md`, `docs/CODECS.md`, `tools/refdecode_m4v.c`, `tools/m4v_dump.c`, `tools/compare_m4v.py`, `tests/m4v_clip.h`, `tests/m4v_slice_clip.h`; evidence `.local-tools/debug-runs/m4v-movies-20261027/`, `.local-tools/debug-runs/m4v-boundaries-20261027/`, and the Lead's independent reproductions in `.local-tools/debug-runs/m4v-pvop-2026-10-27/lead-repro/`; commits `a7c597b`, `c4bfa91`, `cbf5fbc`, `ccc272f`, `e0c069f`, `0201ac6` |
| JSR 135 (MMAPI) system properties | all eight properties the specification defines are answered instead of null: `supports.mixing` (`false`), `supports.audio.capture`/`supports.video.capture`/`supports.recording` (`false`), `audio.encodings` and `video.encodings` (the formats a Player here accepts), and the defined-but-empty `video.snapshot.encodings`/`streamable.contents`. 1942空战 calls `System.getProperty("supports.mixing").equals("true")` without a null check; the NullPointerException used to land in its own catch and cost it the media init path. `tests/devicedemo/DeviceDemo.java` reports the eight on a second `DEVM` line (the `DEV` line had been long enough that the runner's log buffer cut the pre-existing long-key checks away) and `tools/check_device_props.sh` asserts each one | `tests/devicedemo/DeviceDemo.java`, `tools/check_device_props.sh`, `src/core/nj_lib_system.c`; commit `95673ff`; `check_device_props` passes, full ctest 118/118 |
| JSR 135 `VideoControl` (direct video) | `getControl("VideoControl")` used to return null because the class was an interface stub, so every title that owns a movie skipped it inside its own `catch`.  The control is real now: `initDisplayMode(USE_DIRECT_VIDEO, canvas)` returns null as specified, the display setters/getters and `getSnapshot("RGB888")` work, and `getControls()` lists it beside `VolumeControl`.  The display state lives on the Player (`pV*` fields); a started+visible video Player's RGB565 frame is drawn over the display at the frame boundary in `nj_midp_present()` (after Canvas content, before `display_present`), scaled nearest-neighbour to the requested rectangle.  The video pump now advances only while the Player is `STARTED`.  Verified on the two corpus titles that own a movie: 1942空战 plays its intro over its black movie canvas between frames ~155-412 (previously it went straight to the logo/menu), and Doom 3 plays its intro where it previously stayed on the starfield splash.  `test_lib` 912/0 with a new `test_video_control_mp4v`; full ctest 118/118 | `tests/test_lib.c`, `docs/notes/2026-10-27-midp-videocontrol.md`; evidence `.local-tools/debug-runs/m4v-videocontrol-20261027/` (before/after sheets, logs); full ctest 118/118, this commit.  Playback now follows the movie's own real-time clock on a frame-capped port (sample n at start + n/fps, restart-safe; an uncapped port keeps the deterministic one-sample-per-call contract the comparison tools use): HAWX's 17.1 s clip runs ~17 s where the unpaced build showed it in ~8.6 s, and 1942空战's 11 s intro runs ~10.1 s.  The movie's own AMR sound track is played too: at start() the Player decodes the whole track (bundled 5-frame samples included) to PCM and the pump feeds the port on the same real-time clock as the picture, with volume/mute applied, so the intros are no longer silent - the port's accepted-frame counter gains exactly the movie's PCM (1942空战 +87,200 PCM frames, Doom 3 +99,840, H.A.W.X. +137,160 of 137,600; A/B against the pre-audio binary in `.local-tools/debug-runs/m4v-videocontrol-20261027/movie-audio/`; `nj_media_movie_amr_decode()` is unit-tested on the synthetic dual-track fixture).  The third movie also plays in-game now: the supposed HAWX "download gate" was the title's startup sound question - with `--keys '460:soft2'` the intro plays and all 257/257 in-game frames match FFmpeg's samples (RGB MAE 5.87, RGB565 quantisation); evidence `.local-tools/debug-runs/videocontrol-hawx-20261027/` |
| 2D compositing (ARGB8888 -> RGB565) | the translucent ARGB8888 row blit into an RGB565 surface blends inline (`nj_blend565()`) instead of two nested calls per pixel; a 16-colour matrix compared against `nj_gfx_blend_pixel()` passes and a biased-formula mutation fails it. No measured real-game effect: the Doom 3 profile that motivated it pushed the ARGB-to-ARGB pair (next row), and a 57-title x 240-frame counter scan found zero translucent pixels on this pair | `tests/test_gfx.c` (324 assertions); `docs/notes/2026-10-21-blend565-inline.md` (2026-10-22 correction) |
| 2D compositing (ARGB8888 -> ARGB8888) | the translucent layers a title draws into its own ARGB8888 surface blend inline (`nj_blend_argb()`). Doom 3 900 frames: `nj_gfx_blend_pixel()` 14,947,022 -> 1,120 calls, six dumped frames byte-identical, -6.1 % mean user CPU. `浴火银河2瓦尔基里(汉化)_3067` 900 frames: every one of five interleaved pairs is faster, paired mean **-26.4 %**, six dumped frames byte-identical - a 240-frame counter build shows it pushes 20.1 M translucent pixels on this pair. A 57-title scan found the pair in 10 titles and the ARGB8888-to-RGB565 pair in none. Equivalence matrix with rounding-boundary colours: 324 assertions, `+127 -> +126` mutation fails exactly one | `tests/test_gfx.c` (324 assertions); `docs/notes/2026-10-22-argb-blend-inline.md`; `.local-tools/debug-runs/argb-blend-r13/`, `.local-tools/debug-runs/blend-coverage-r14/` |
| M3G `Image2D` ref roots | `Image2D(int, Object)` releases the ref root it takes while converting an LCDUI image to RGBA bytes; the leak pinned the array for the VM's life and made every snapshot of a title using the constructor refuse with `temp root held` (`NJ_ERR_STATE`); a regression assertion fails if the release is dropped | `tests/test_m3g.c` (309 checks); `docs/notes/2026-10-21-m3g-image2d-root-leak.md`; commit `46d75fc` |
| M3G node-light roots | `render(Node, Transform)` on a scene whose Lights are nodes builds a temporary `Light[]` + matrix array and releases their roots once the Graphics3D fields hold them; an assertion fails if the release is dropped (the old code was the only failure: `render(Node) with scene lights leaves no ref root behind`, 312 checks / 1 failure). Preventive: a root scan of all 26 M3G JARs stays at zero | `tests/test_m3g.c` (312 checks); `docs/notes/2026-10-21-m3g-node-light-roots.md`; commit `c270bfb` |
| CJK + Latin antialiased fonts | 4× supersample + Lanczos + packed 2bpp, mono build bit-identical text, `+438880 B` constants and zero heap; both fonts included only under `NJ_ENABLE_FONT_CJK_AA` | `docs/notes/2026-10-20-latin-font-aa.md`; commit `96cfb44` |
| `callSerially` drain | snapshot of the queue per paint; self-requeue deferred to the next frame | `tests/test_lcdui.c`; commit `134499f` |
| VM snapshots | a snapshot can only be written at a frame boundary; a run that never reaches one (a title blocked in a native for its whole budget, e.g. Doom 3's constructor `join`) now reports **why** instead of silently writing nothing, and a boundary beyond the run is reported too. Regression: `waitdemo.jar` blocked constructor and a 5-frame run asking for boundary 50 | `tests/savestate/run.sh` (5 sections); `docs/notes/2026-10-21-snapshot-frame-boundary.md`; commit `8133cc4` |
| Alert body wrapping | `ui_text()` wraps at panel width; regression test fails if wrapping is disabled | `tests/test_lcdui.c`; commit `35eb1f2` |
| JSR 82 `LocalDevice.getProperty` | answers the three properties the specification defines (`bluetooth.sd.attr.retrievable.max` = `64`, `bluetooth.connected.devices.max` = `7`, `bluetooth.sd.trans.max` = `1`); the name buffer had been one byte shorter than the longest name, so the first property was silently always null, which the trimmed `-Werror` build reported as `-Wstring-compare`; shortening the buffer again fails exactly that assertion | `tests/test_wireless.c` (18 checks, fake radio on the headless port); `docs/notes/2026-10-21-trim-builds.md` |
| Trimmed builds | every `NJ_ENABLE_*` switch `nj_config.h` documents is a CMake cache option, and eight configurations (default, `VIDEO=0`, `AMR=0`, `MP3=0`, `MASCOT=0`, `M3G=0`, lean 2D, minimal) build from scratch with **zero warnings** under `-DNJ_WERROR=ON`.  That claim had gone stale: the default configuration stopped compiling under `-Werror` (an operator-precedence warning in `AffineTrans.setRotation`, which was a real rotation bug - a 60 degree rotation shrank the model by half), and `VIDEO=0`/`H263=0`/`M4V=0` carried unused static code.  All four are fixed, `check_codec_trim` now compiles with `-Wall -Wextra -Werror`, and reverting any one fix fails exactly its check | `docs/notes/2026-10-29-werror-trim.md`, `docs/notes/2026-10-21-trim-builds.md` (matrix and `size` table), `tools/check_codec_trim.sh` |
| `System.out` text | output is UTF-8, so a title's own Chinese diagnostics are readable in the log (previously one `?` per character); lone surrogates and 4-byte code points covered by `test_ioapi` | `tests/test_ioapi.c` |

| Mascot Capsule `AffineTrans.setRotation` | the general axis-angle overload built a wrong matrix: the three diagonal terms were written `cos + (...) >> 12`, so the shift divided the cosine as well as the product.  A 60-degree rotation about x produced `m00 = 2049` (0.5 instead of 1.0) and `m11 = 1` (instead of 2048), i.e. a rotation that shrinks the model by half; the single-axis `rotationX/Y/Z` forms were already correct.  Regression: `r7_math` compares `setRotation(unit-x, 60deg)` with `rotationX(60deg)` entry for entry plus the translation column; the old precedence fails exactly 2 checks | `tests/test_mascot.c` (242 checks); `docs/notes/2026-10-29-werror-trim.md`; found by the `-Werror` build (GCC `-Wparentheses`) |
| Movie audio through a port AMR decoder | `nj_media_movie_amr_decode()` consults the provider registry with the track's elementary `#!AMR` stream, so a phone with AMR in firmware serves a 3GP/MP4 movie's sound too; the built-in software provider is skipped there (it would hold the whole track twice), the frame count is clamped to the PCM buffer, and a provider that opens but produces no PCM falls back to `nj_amr.c` rather than silencing the intro.  Regressions: a sentinel provider proves the movie's PCM comes from the port, a "deaf" provider proves the byte-identical built-in fallback, and the pre-fix code fails exactly those two checks | `tests/test_avcodec.c` (205 checks); `docs/notes/2026-10-29-port-amr-movie-track.md`; full ctest 124/124, sanitized suite clean |

| JSR 75 connection security types | `javax.microedition.io.HttpsConnection`, `SecurityInfo`, `SecureConnection` and `javax.microedition.pki.Certificate` existed nowhere: 急速公路狂飙－新年版_84 evaluates `c instanceof HttpsConnection` on every request and the interpreter resolves that class before it can answer, so a working http:// request died with NoClassDefFoundError; book7's checkers sample names the other three.  `Connector.open("https://...")` now returns an `HttpsImpl` whose chain is HttpsConnection -> HttpConnection, a plain http:// connection stays an `HttpImpl` and is **not** an HttpsConnection (verified in both directions), and `getSecurityInfo()` raises IOException because the port's HTTP hook does not expose the TLS session.  Regressions: `tests/test_https.c` (types, both instanceof directions, per-class field state, ports 80/443, getResponseCode, IOException, ssl:// refusal) and the Java-level `check_https_types` fixture, which on the pre-change binary prints `HTTPS ERROR java.lang.NoClassDefFoundError: javax/microedition/io/HttpsConnection` and passes here | `tests/test_https.c`, `tests/httpsdemo/HttpsDemo.java`, `tools/check_https_types.sh`; `docs/notes/2026-10-29-https-types.md`; full ctest 127/127; `tools/api_audit.py` all 982 reference members resolve |

| JSR 135 `TempoControl` / `RateControl` | both interfaces and their control object existed nowhere, and a MIDlet that names `TempoControl` gets a linkage error even when it null-checks the control: our `checkcast`/`instanceof` resolve the class. 速度与激情6_9 asks its music Player for `TempoControl`, null-checks it and catches `Exception`, so before this it degraded silently to the file's own tempo.  The renderer now scales its tick->sample map: `setTempo(milli-bpm)` and `setRate(milli-rate)` re-time the song without re-reading the file, keep the position (the tick the next pull would start at is re-mapped), update `getDuration()`, and survive seek/restart.  A platform-synthesizer Player is taken over into the renderer at the position the synth reached on first use, because a MediaPlayer cannot be told a tempo.  Regressions: `tests/test_midi.c` (length doubles at half tempo, position kept within 2 frames, rate round-trip, restart keeps the tempo) and the Java-level `check_tempo_control`, which on a build without the classes reports `TEMPO ERROR java.lang.NoClassDefFoundError: javax/microedition/media/control/TempoControl` and here prints control=1 ... nulls=0 tempos=1 | `tests/test_midi.c`; `tests/tempodemo/TempoDemo.java`, `tools/check_tempo_control.sh`; `docs/notes/2026-10-29-tempo-control.md`; full ctest 128/128 |

| JSR 75 PIM (contact list) | `javax.microedition.pim` existed nowhere: 3D孤胆枪手2010_4634 opens the contact list (`PIM.getInstance().openPIMList(CONTACT_LIST, READ_ONLY)`, `checkcast ContactList`, `isSupportedField`/`items`/`close`) inside its own phone-book feature and got NoClassDefFoundError there.  The package is present now with an **empty** store, which is what a fresh phone answers: the contact list opens, `isSupportedField()` is false for every field, `items()` is a real empty `Enumeration`, `close()` returns; a type with no store raises `PIMException` and an unknown mode `IllegalArgumentException`.  Contact values/labels/serial formats remain unimplemented and are documented as such - there is no store to configure.  Regressions: the `check_pim` fixture (through the interpreter) reports `PIM ERROR java.lang.NoClassDefFoundError: javax/microedition/pim/PIM` on the pre-change build and the full line here | `src/midp/nj_lib_pim.c`, `tests/pimdemo/PimDemo.java`, `tools/check_pim.sh`; `docs/notes/2026-10-29-pim.md`; full ctest 129/129 |

| JSR 75 `FileConnection` semantics | a closed connection kept working: `delete()` after `close()` really unlinked the file, and the mode flags were ignored, so a `READ` connection could `create()`/`mkdir()`/`delete()` and a `WRITE`-only one could query `exists()`/`fileSize()`/`lastModified()`/`list()`/`canRead()`/`canWrite()`/`isHidden()` and open an input stream.  Now a closed connection raises `ConnectionClosedException`, the mode-restricted calls are refused, `getName()` keeps a directory's trailing slash, `fileSize()` is -1 for a missing file and throws `IOException` for a directory, `lastModified()` is 0 when the file is missing, `availableSize()` reports the volume's free space via `statvfs()` instead of the file's own length, and `canRead()`/`canWrite()` use `access()`.  `tests/test_fs.c` went from 66 checks / 24 failures against the old behaviour to **132 checks / 0 failures**.  An `isOpen()` method was deliberately not added: a builtin class's method count is part of the saved-state ABI hash, and adding it made `world.state` refuse to resume at `src/core/nj_save.c:1767`.  The Android "storage init: cannot create directory" report that motivated the audit turned out to be a root-owned `adb push` of `files/fs` (stat fails before `mkdir`), not the runtime. **Superseded 2026-12-25:** `isOpen()`, `totalSize()`, `usedSize()` were appended with a saved-state prefix migration (29 -> 32 methods), `setFileConnection()` and the permission setters were implemented, `directorySize()` returns -1 for a missing target, and `tests/test_fs.c` now holds 194 checks; see `docs/notes/2026-12-25-bmp-and-fileconnection.md` | `src/midp/nj_lib_fc.c`, `tests/test_fs.c`, `tests/fsdemo/FsDemo.java`, `tools/make_fs_jar.sh`; `docs/notes/2026-11-01-jsr75-file-connection.md`; commit `0dc3b4a`; full ctest 140/140; evidence `.local-tools/debug-runs/mc-bugs-r2-storage-artifact/` |

| Samsung `SM`/`SMS` (vendor) | the classes did not exist, so a title building a billing/share message died on NoClassDefFoundError inside its own feature.  `SM` is now a value object that keeps its data and destination, `SMS.isSupported()` is false and `SMS.send()` raises the `IOException` the Samsung API declares - the honest answer from a device with no SMS transport, not a fabricated success.  Three corpus titles use exactly this subset.  Regressions: `check_samsung_sms` through the interpreter; on the pre-change build it reports `SMS ERROR java.lang.NoClassDefFoundError: com/samsung/util/SMS` | `src/midp/nj_lib_samsung.c`, `tests/samsungdemo/SamsungDemo.java`, `tools/check_samsung_sms.sh`; `docs/notes/2026-10-29-vendor-sms.md`; full ctest 130/130 |

| Fast corpus gate (400 titles, parallel) | `tools/corpus_fatal.sh` now isolates each title's save directory (it shared one, so titles calling their store "config" read each other's records and one failed on another game's data) and reports the four documented non-runtime failures as `known` against `tools/corpus_fatal_known.txt`.  Current result: **fatal 0 / 400, known 4** in ~4.5 min on 8 cores | `docs/notes/2026-10-29-vendor-sms.md`, `tools/corpus_fatal.sh`, `tools/corpus_fatal_known.txt` |

| Embedded ports after the desktop rounds (ESP32-S3, Android) | the hand-written ESP-IDF source list had gone stale: the ESP32-S3 image **did not link** (`nj_avcodec_*`, `nj_mp4_*`, the datagram and PIM/Samsung tables undefined) after the avcodec split and five new modules.  The list now carries them and sets `NJ_MP4_SEPARATE`/`NJ_ENABLE_TTF=0`, and ctest `check_port_sources` compares it with the desktop `NJ_SOURCES` in both directions so it cannot drift again.  The build then exposed a real portability bug: the datagram module used `getnameinfo(..., NI_NUMERICHOST)`, which lwIP neither implements nor defines - the numeric source address is now formatted from the sockaddr bytes instead, removing a resolver dependency from the per-packet path everywhere.  ESP32-S3 builds and boots under esp-emu (`classes=286`, `bytecodes=70514376`, `NJ2ME DONE rc=0`); the Android APK builds for four ABIs and runs 1942空战 on an API 26 x86_64 emulator through import → 240x320 → ¿SONIDO? prompt → intro → logo, with an active AudioTrack and no FATAL/uncaught exception | `tools/check_port_sources.py`, `tests/embedded/idf/components/nj2me/CMakeLists.txt`, `src/midp/nj_lib_datagram.c`; `docs/notes/2026-10-30-embedded-ports.md`; evidence `.local-tools/debug-runs/embedded-android-20261030/` |
| M3G texture sampling: texel centres, level filtering, paletted images | MinecraftJ2ME_PE_0.6.1_V2.2 rendered its water crossed by 1 px magenta `(255,0,255)`/green stripes along the triangle grid, and its sky had no clouds, against a FreeJ2ME-Plus frame of the same world.  Three sampler bugs: (1) the nearest/linear mapping used the `i/(W-1)` texel-centre convention, so a tile edge at `v=0.750` on a 256 px atlas rounded to row 191 instead of 192 and every water quad sampled one row of the neighbouring tile - `gui/items.png`'s lavender `(214,127,255)` filler (proved with a rasteriser probe: `uvbox 0.812..0.875,0.750..0.812 uvint=223,191 texel=ffd67fff`); the fix is the GPU convention `[i/W,(i+1)/W)`. (2) `Texture2D.setFiltering()` level filter was stored and never read, so a `FILTER_BASE_LEVEL` (the constructor default, and what Minecraft asks for) texture still took mip averages across neighbouring atlas tiles; the LOD gate now honours 208 vs 209/210.  (3) JSR 184's five-argument paletted `Image2D` constructor kept the palette in `_nj_palette` and never expanded it, so the sampler read one-byte indices as R,G,B,A - Minecraft's `environment/clouds.png` became near-black flecks instead of white blocks.  One shared `m3g_expand_palette()` now serves the format loader and the Java constructor (index clamp, reserved-alpha-byte opaque rule, spec argument errors).  Measured on the striped region: 221 px -> 49 (texel centres) -> 0 (level filter) -> clean water, and the cloud layer appears; final frames match the reference composition | `tests/test_m3g.c` (818 checks, sampling table regenerated from an independent model, four palette cases), `tests/m3gdemo/M3GDemo.java` (146 checks; the minified checkerboard case now asks for `FILTER_NEAREST` instead of relying on the old always-mip behaviour), `docs/notes/2026-10-30-m3g-sampler-conventions.md`; evidence `.local-tools/debug-runs/mc-user-20261030/` and `.local-tools/debug-runs/minecraft-m3g-fix-20261030/`, reference `.local-tools/debug-runs/minecraft-reference-world-r01/world.png`; full ctest 131/131, sanitized 131/131, `check_m3g_titles` 26/26 clean (1,056,779 triangles deep pass) |
| Frame pacer: spend the wait on the MIDlet's threads, aim at an absolute deadline | MinecraftJ2ME_PE_0.6.1_V2.2 loaded a world four times slower at `--fps 30` than uncapped and ran under the cap in game: `frame_pace()` spent the end of every frame in `sleep_ms()`, which parks the whole VM, so the title's own `MC.run()` loader/render thread only got the frame loop's 8 ms `nj_scheduler_frame()` slice - 8 of every 33 ms at 30 fps.  The wait is now a scheduler pump (`nj_run_pending()` in <=4 ms steps, new `nj_scheduler_has_threads()`; it must count sleeping threads, because a loader sleeps between chunks and is woken by the scheduler advancing its deadline - gating on runnable only reproduced the old numbers exactly).  Same wall clock, same cap, both builds on `BuildWorldScreen`: bytecodes 0.18 B -> 15.6 B (0.92 -> 74.43 M/s), i.e. 85x the application work while still presenting 30 fps.  Second half: pacing is now an absolute microsecond deadline (`vm->frame_due_us`, advanced by `1000000/cap`, with re-anchor and bounded-debt guards), because the old per-frame `budget - elapsed` discarded overshoot and the integer `budget = 1000/cap` turned `--fps 60` into 62.5 fps.  Measured caps on 1942: 30 fps -> 29.9, 60 fps 62.4 -> 59.8, 120 fps -> 119.4; Minecraft saved world 30 fps 27.4 -> 29.5 (33.0 ms traced periods, 0.6 s resume included), while its 60 fps run (25.3 M triangles per 1200 frames) is limited by its own work, not the pacer; uncapped runs unaffected (4347 fps on 1942, 260 fps on the world) | `src/midp/nj_lib_midlet.c`, `src/core/nj_thread.c`, `src/core/nj_internal.h`; `test_speed` (171 checks), full ctest 131/131, sanitized 131/131; `docs/notes/2026-10-30-frame-pacer.md`; evidence `.local-tools/debug-runs/minecraft-m3g-fix-20261030/` (`fps30.log`, `fps60.log`, `frames/`) |

| Android frame-rate cap (30 / 60 / 不限制) | The port had capped a phone at 30 fps since it existed; the new `debug.nj2me.stats` counter (one line every 5 s, because a MIDlet's virtual clock cannot report a real frame rate) showed an API 26 x86_64 emulator drawing a saved Minecraft PE world at `59.4 fps, 298 frames in 5014 ms` with the cap lifted.  The cap is a player setting now: a 帧率上限 row in the library's display settings and in the game panel (30 = the port's own default, 60, or uncapped), a `Settings.frameCap` preference, `nativeSetFrameCap` writing `android_state.frame_cap_req`, and `android_input_poll` applying it on the run thread at the top of a frame.  The runtime channel is `nj_vm_set_frame_cap()`/`nj_vm_frame_cap()` because `nj_run()` copies the caller's `nj_port` into its frame loop - a UI-thread write to the port would never be read, the same reason speed goes through `nj_vm_set_speed`; the MIDlet pacer and the Player video pacing both read `nj_vm_frame_cap()`.  Measured on emulator-5554 (versionName 0.4.1, versionCode 41): default -> `fps: cap -1`, `stats: 30.0 fps` in world; game panel -> 60 -> `fps: cap 60`, `stats: 59.4 fps`; -> 不限制 -> `fps: cap 0 = uncapped`, 59.4 fps; back to default -> 30.0 fps.  `debug.nj2me.fps <n>` still overrides the launch cap and the player setting is applied on top | `tests/test_speed.c` (179 checks: override, -1 handback, 0..1000 clamp, NULL tolerance), `src/core/nj_thread.c`, `src/midp/nj_lib_midlet.c`, `src/midp/nj_lib_media.c`, `src/port/android/nj_port_android.c`, `src/port/android/java/com/lucinhu/nj2me/Settings.java`, `LibraryActivity.java`, `GameActivity.java`, `docs/PORTING.md`; full ctest 131/131; evidence `.local-tools/debug-runs/android-fps-setting-20261030/`; commits `121ab1d`, this release |

| Java monitors: `synchronized`, `Object.wait`/`notify`, snapshot v3 | the runtime had no mutual exclusion: `monitorenter` recorded the monitor on the frame, `monitorexit` dropped it, nothing blocked, and the claim that a cooperatively scheduled thread is never preempted inside a critical section was false at the quantum boundary. A two-thread fixture (`tests/lockdemo/LockDemo.java`, 200 iterations each, `Thread.yield()` inside the critical section) printed `LOCK counter=400 overlap=true` against the old runtime and `overlap=false` against this one. `monitorenter` on a held monitor now parks the thread (`NJ_THREAD_BLOCKED`, pc rewound to the instruction so resuming re-executes it); `Object.wait()` removes the monitor from the thread's list, records the depth, wakes a blocked entrant and parks with `NJ_WAIT_OBJECT`; the scheduler reacquires before running it, and the C-to-Java pump reacquires too (a paint() that blocked on a monitor used to be reported as a failed paint - NBA篮球2007_10887 escaped 10 times before that). `notify()`/`notifyAll()` require ownership, and a synchronized method takes its monitor before its first bytecode and releases it on return, throw or unwind. No lock word was added to the object header: ownership is a scan of the small thread table, so the heap footprint and the GC roots (which now include each thread's held monitors) are unchanged. Recursion is counted per thread; more than `NJ_MAX_MONITORS` (8) nested monitors raises `IllegalStateException`, which is documented rather than silent. Save format v3 carries `nmonitors`, each monitor's reference and depth, and the wait kind/ready/depth triple; a v2 snapshot is refused by the version check. `check_lockdemo` (CTest, `SKIP_RETURN_CODE 77` when the fixture or a JDK is missing) pins the fixture output; `tests/test_speed` pins the frame cap; full `ctest` 132/132, corpus gate `fatal 0 / 400, known 4`, Minecraft PE world load and a 34 MB v3 snapshot resume both clean; `docs/notes/2026-10-30-monitors.md` | `src/core/nj_thread.c`, `src/core/nj_interp.c`, `src/core/nj_lib_object.c`, `src/core/nj_vm.c`, `src/core/nj_save.c`, `src/core/nj_heap.c`, `src/core/nj_internal.h`; `tests/lockdemo/`, `tools/check_lockdemo.sh` |

| Fog evaluated per fragment, and a 60 fps default | Minecraft PE's sky was one flat sheet of fog colour against a FreeJ2ME-Plus frame of the same saved world: the reference runs from `(58,116,202)` at the top to `(105,183,228)` at the horizon, ours was `(96,176,224)` - the fog colour - everywhere.  The rasteriser evaluated the fog factor per vertex and let the interpolator carry it; the sky plane's 58 vertices all sit past `fog_far` (0.1..640 units out, fog `near=12.8 far=48`), so every vertex said "fog colour" and the gradient between them was lost.  The factor is now computed per pixel from the interpolated `1/w` in all four raster loops (fast reciprocal: bit-trick estimate plus two Newton steps, because one step leaves 0.2% and that is one unit of an 8-bit channel; `LINEAR` and `EXPONENTIAL`, RGB mixed, alpha kept); the per-vertex path and `jr_fog()` are gone.  Same frame/geometry comparison: mean absolute RGB difference 41.4 -> 13.8, sky rows within 1-4 units per channel (top 58,116,202 vs 56,112,200; y=20 62,121,204 vs 56,120,200; y=40 70,132,208 vs 64,132,208; y=60 82,149,215 vs 80,148,216; horizon 104-105,180-183,224-228 both).  Remaining difference is the clouds (ours brighter) and animation phase, documented rather than averaged away.  Cost: 3000 in-world headless frames 244.6-250.1 fps with fog vs 259.4-256.8 without, 3-5%.  Same release: the SDL2 and Android ports now default to a 60 fps cap instead of 30 (the Android counter had shown 59.4 fps available with the cap lifted); the player setting still offers 30/60/uncapped and `--fps` still overrides, ESP32 keeps 30 | `src/midp/nj_lib_m3g.c` (`sw_fog()`, all raster loops, `jr_setup` fog state), `src/port/posix/nj_port_sdl2.c`, `src/port/android/nj_port_android.c`, `tests/m3gdemo/M3GDemo.java` (fog check allows one unit per channel and says why); `docs/notes/2026-10-30-per-fragment-fog.md`; full ctest 132/132, corpus gate `fatal 0 / 400, known 4`, reference `.local-tools/debug-runs/mc-vis-20261030/refrun/ref.png`, evidence `.local-tools/debug-runs/mc-vis-20261030/` |

| Frame rate default: uncapped (2026-10-31) | The ports no longer cap frames by default: the SDL2 renderer asks for vsync and an Android SurfaceView only swaps when the display takes a frame, so presenting immediately is the low-latency setup and the display paces it. Measured on the 240 Hz laptop: a saved Minecraft PE world ran 600 frames in 10.45 s (57.4 fps) under the old 60 cap, 4.90 s (122.5 fps) uncapped, and 314.4 fps headless; the Android 帧率上限 setting is 不限制（默认）/ 60 / 30 and still applies to a running VM through `nj_vm_set_frame_cap()`. libretro keeps 60 (frontend-paced) and ESP32 keeps 30. Evidence: `.local-tools/mc051/sdl-uncapped.log`, `.local-tools/mc051/headless.log`; tests: `ctest` 132/132, corpus fatal 0/400. |

| Fog fast paths in the rasteriser (2026-10-31) | Fog cost 18% of a saved-world Minecraft PE frame (ablation: 3.03-3.10 s -> 2.49-2.57 s user CPU for 1200 headless 240x320 frames), and the LINEAR factor spent a divide per fogged pixel. `sw_fog()` now returns immediately on the two saturated sides of the fog ramp - at or nearer than `fog_near` the colour is unchanged (`f = 1`), at or past `fog_far` it is exactly the fog colour (`f = 0`), both of which are what the spec's clamp produces - and the remaining ramp multiplies by a `1/(far-near)` prepared in `jr_setup` instead of dividing, with `1-f` computed once. Minecraft's sky and most near terrain fall into the saturated cases. Measured on the same saved world, 1200 frames pinned to one core, user CPU, alternating runs: 3.263/3.217/3.266 s -> 2.946/2.890/2.908 s, **-9.2% to -11.6%**; uncapped headless throughput in-world ~370 -> ~405 fps. The sampled texel is byte-identical: a frame dump of the same state differs only in the sky/cloud band where the title animates clouds from the wall clock (the unmodified binary differs from itself by the same amount), the near terrain, ground and hotbar are pixel-identical. Gates: `ctest` 127/127 with fixtures in a clean v0.5.2 worktree, `M3G checks=148 failures=0`, corpus `fatal 0 / 400, known 4`. Rejected after measurement: one reciprocal for both texture coordinates (1-2%, within noise, and it moves the texel by an ulp), a bit-trick/Newton reciprocal (slower than `divss` here) and integer fog mixing (untested, and its +/-1 rounding is what the pixel tests check) | `src/midp/nj_lib_m3g.c` (`m3g_sw.fog_inv_*`, `sw_fog()`, `jr_setup`); `docs/notes/2026-10-31-fog-fast-paths.md`; profiler and ablation evidence were temporary and are not committed - the note records how they were made |
| Class and field lookup memos (2026-10-31) | The 3D scene walk resolved the same fields once per node per draw: a 1200-frame saved-world run made 22,400 `nj_class_lookup()` and 14,000 `nj_field_lookup()` calls per frame (26.98 M / 16.8 M total), almost all on the already-linked fast path but still paying a pointer/hash probe and the inherited-field walk - 8.7% + 5.7% of the frame in the round-2 profile. Both lookups now keep a per-VM memo (`fld_memo[1024]`, `cls_memo[128]`, pointer-hashed), and every hit is re-validated by `strcmp` on the class/field/descriptor text, so a caller that reuses a buffer for different names falls through instead of getting the previous answer; `desc == NULL` keeps its name-only meaning by bypassing the memo, and a snapshot restore clears both tables. Same saved world, 1200 headless 240x320 frames pinned to one core, user CPU, alternating runs: 2.705/2.713/2.725 s -> 2.433/2.447/2.474 s, **-9.2% to -10.1%**; frame dumps differ only in the sky/cloud band the title animates from the wall clock (the unmodified binary differs from itself by the same amount), near terrain/ground/hotbar pixel-identical. `--stats` reports `findcache=hits/misses` (26.7 M/1.63 M here); the tables cost 9,232 B per VM at the defaults on x86-64 (`nj_vm_sizeof()` 7,040 -> 16,272 B, this tree's Release build with JIT off) and both sizes are CMake options; a 4096-slot field table cut misses to 239 K with no measurable CPU change, so misses are not the cost | `src/core/nj_vm.c` (`ptr_hash()`, `nj_class_lookup()`, `nj_field_lookup()`), `src/core/nj_internal.h` (`fld_memo`/`cls_memo`, `NJ_FIELD_CACHE_SLOTS`/`NJ_CLASS_CACHE_SLOTS`), `src/core/nj_save.c`, `include/nj2me/nj_vm.h` (the pointer-fast-path contract), `tests/test_lookup_cache.c` (15 checks); `docs/notes/2026-10-31-lookup-memo.md`; `docs/PERFORMANCE.md`; full ctest 139/139, corpus gate `fatal 0 / 400, known 4` |
| Rasteriser fast paths (2026-10-31) | The flat textured path was 40% of a Minecraft PE in-world frame (ablations: skipping it removed 1.0 s of 2.47 s for 1200 headless 240x320 frames; removing only its texel fetch 21%, its fog 8%, writing it opaque 6%, skipping 1/255-alpha fragments 5.3%). Three changes now divide once per fragment instead of three times, and skip work a triangle cannot change. (1) The loop computes `rcp = 1/pg` once, multiplies the texture coordinates and passes the depth to a new `sw_fog_d()`; that is not bit-identical to two divisions, and `tests/test_m3g.c`'s repeat-wrap test caught a 1-ulp flip on a tile boundary, so the fused reciprocal is only taken for `WRAP_CLAMP` textures (Minecraft terrain clamps, its clouds repeat) while repeat keeps the divisions. (2) A triangle whose vertices are all nearer than `fog_near` has no fog and one whose vertices are all past `fog_far` is exactly the fog colour, so per-triangle `fog_state` picks the per-pixel path, the plain colour, or the constant; the sky plane and near terrain get the last two. (3) Fragments whose source alpha is 1/255 (80% of the cloud texture) are skipped after the depth write, because they move the destination by at most one unit - the only non-bit-exact part, documented in `docs/COMPATIBILITY.md`. Measured on the same saved world, 1200 frames pinned to one core, user CPU, alternating: 2.760/2.766/2.773 s -> 2.261/2.274/2.252 s, **-17.8% to -18.8%** (ablation attribution: fused reciprocal about -13%, fog saturation about -4%, faint skip about -6%). Correctness: `test_m3g` 818 checks / 0 failures, `M3GDemo` 148/0, ctest 134/134 in the scratch worktree and **140/140** in this tree, corpus gate `fatal 0 / 400, known 4`, and frame dumps of the same snapshot differ only in the sky/cloud band the title animates from the wall clock (the unmodified binary differs from itself by the same amount; near terrain/ground/hotbar pixel-identical) | `src/midp/nj_lib_m3g.c` (`sw_fog_d()`, `st_outer` clamp check, `fog_state`, faint skip in the flat loops, one `rcp` per fragment); `docs/notes/2026-10-31-raster-fast-paths.md`; `docs/PERFORMANCE.md`; `docs/COMPATIBILITY.md`; profiler, draw census and ablation hooks were temporary and are not committed |
| Replicated interpreter in the Android APK (2026-11-01) | The Android build compiles the runtime by hand, so the CMake default for `NJ_THREADED_DISPATCH` never reached it and every APK shipped the portable switch. `tools/build_android.sh` now passes `-DNJ_THREADED_DISPATCH=1` by default (`NJ_ANDROID_THREADED=0` for A/B). Fresh Minecraft PE world on the x86_64 API-21 emulator, interleaved runs sA/tB/tC/sD: `MCJ: GEN` 69,051/78,253 ms switch vs 45,204/42,556 ms threaded, initial 22 MB save 15,571/18,331 vs 11,322/10,577 ms, load-back prepare 21,034/20,261 vs 13,602/11,648 ms - means **-40% / -35% / -39%**, about 1.65x for the Start-to-in-world phase. `nm` shows the pair differs (`nj_interp_run.nj_dispatch` label table, .so +28 KB); `tools/check_threaded_dispatch.sh` keeps both bodies equivalent under ctest; on the emulator `tests/fixtures/bench.jar` prints the same `BENCH sum=-136042548 s=5` and lifecycle log on both APKs, and `keysdemo`/`colordemo` give identical logcat and 0 differing screenshot pixels. World creation and digging being interpreter-bound (not I/O/GC/M3G upload) is proved separately in `docs/notes/2026-11-01-minecraft-android-costs.md`; full ctest 140/140, corpus gate `fatal 0 / 400, known 4` | `tools/build_android.sh`, `CMakeLists.txt` (cross-build comment); `docs/notes/2026-11-01-minecraft-android-costs.md`, `docs/PERFORMANCE.md`; evidence `/home/lucinhu/nj-work/runs/{sA,tB,tC,sD}` and `/home/lucinhu/nj-work/fixtures/{thr,sw}` (local, not committed); this release |
| M3G argument validation and scene-graph cycles (2026-11-01) | Five API-boundary bugs, all with regression checks: `VertexArray.get` indexed before the backing array on a negative `firstVertex`; `VertexArray.set` computed `numVertices*numComponents` in 32 bits so `VertexArray(0x40000000,4,2)` allocated zero shorts and then stored out of bounds (pre-fix ASan SEGV in `m3g_varr_set_values` and UBSan "signed integer overflow: 1073741823 * 4"); `TriangleStripArray` constructors accepted NULL or negative/oversized strip tables so `jr_strip()` read past the Java `int[]` (renderer now also clamps a corrupt table that arrives from the loader); `Image2D(fmt,w,h,byte[])` accepted `w/h<=0`, NULL pixels or storage shorter than `w*h*bpp` and the texture sampler over-read it; `Group.addChild` accepted self/ancestor edges, so `render`/`find` walks recursed until the stack died. Pre-fix ASan+UBSan `test_m3g` was 848 checks / 15 failures plus the SEGV; post-fix 848/0, sibling M3G tests pass, ctest `-R m3g` 7/7, a 60-frame Minecraft ASan run from the saved world state is clean, and the saved-world PPM frames are unchanged outside the wall-clock cloud band | `src/midp/nj_lib_m3g.c`, `tests/test_m3g.c` (+383 lines, 30 new checks); `docs/notes/2026-11-01-minecraft-android-costs.md`; commit `3c79789`; this release |
| M3G caller-controlled index bounds and a seeded fuzz harness (2026-11-02) | A deterministic Java fuzz driver over M3G and FileConnection edge cases, plus an audit of every native that sizes an array or table from a Java-visible index, found three reachable overflows/unbounded growths. (1) `Graphics3D.setLight()` grew its Java light and matrix tables to whatever index the caller passed, and the matrix element count `(index + 1) * 16` was computed while still signed: `setLight(Integer.MAX_VALUE, ...)` hit UBSan `signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'` at `src/midp/nj_lib_m3g.c:14128` and then threw OutOfMemoryError from the wrapped allocation instead of refusing; the renderer's per-draw tables are `NJ_M3G_LIGHTS` (16) wide, so `index >= 16` is now refused with `IndexOutOfBoundsException` and `addLight()` inherits the bound. (2) `Mesh.setAppearance(int, Appearance)` grew its submesh `Vector` in an unbounded loop to `index + 1`: `setAppearance(0x7FFFFFFF, ...)` sized a two-billion-element Vector (OOME at best, signed wrap in the loop at worst) and on a one-submesh mesh `setAppearance(1, ...)` silently created a submesh past the count fixed at construction; an index outside the submesh count is now `IndexOutOfBoundsException` while the lazy single-submesh path (count 0, index 0) still works. (3) `Graphics3D.getLight(int, Transform)` was bounded by the Java array length, which has slack (`index + 8`) and keeps stale slots after `resetLights()`: `getLight(16)` after `setLight(15, ...)` returned null without throwing and `getLight(0)` after `resetLights()` returned a stale light; it is now bounded by `_nj_nlights`. Pre-fix ASan+UBSan `test_m3g` was 865 checks / 5 failures (the new checks only, plus the UBSan report; the INT_MAX case runs in a forked probe with a 20 s alarm so a regression cannot hang the suite); post-fix 865/0 with no sanitizer output, Release also 865/0, full ctest 140/140, and a 30-frame Minecraft ASan resume from the saved world state is clean. The audit checked setLight/getLight/addLight, `m3g_g3d_slot`, Appearance texture units, VertexBuffer texcoords, Mesh/IndexBuffer submeshes and setAppearance/getAppearance, Group.getChild, Object3D.getAnimationTrack/find, keyframes, image/texture mips, MorphingMesh/SkinnedMesh children, alignment and Camera; only the three above were unbounded - `Transform.transform(VertexArray, ...)` loops a large stored `numVertices` (slow, not unsafe) and is left alone by design. The harness is committed as `tests/fuzzdemo/FuzzDemo.java` (deterministic LCG, seeds, 33 operation families, every call logged, expected exceptions caught) with `tools/make_fuzzdemo_jar.sh`; post-fix waves with the committed seeds and six fresh seeds ran 1,122-2,244 operations each with no ASan/UBSan/LSan output. | `src/midp/nj_lib_m3g.c`, `tests/test_m3g.c` (+17 checks: 848 -> 865), `tests/fuzzdemo/FuzzDemo.java`, `tools/make_fuzzdemo_jar.sh`; `docs/notes/2026-11-02-m3g-fuzz.md`; commit `4e04800`; this release |
| Dig-burst duplicate scans resolve `equals` once (2026-11-02) | Breaking a block makes Minecraft PE rebuild the chunk mesh and add each part with `Group.addChild()`, whose duplicate check calls `java.util.Vector.indexOf(child)`: the scan compared every element through the interpreter's `Object.equals` dispatch (class lookup by name, bridge lookup, native call, ~167 ns per element) over a child vector holding 678-695 M3G nodes - about 114 us per scan and ~1.5 ms of a 5.7 ms burst frame across 13 scans. `obj_equals_is_identity()` now resolves the receiver's dynamic `equals` once per scan (`nj_method_lookup`); when it resolves to `java.lang.Object.equals` (native, no bytecode) the scan compares references directly, which is exact because `Object.equals(o, e)` is `o == e`. Classes that override `equals`, in Java or as another native, keep the per-element path unchanged, and no cross-VM cache is kept because class pointers can be recycled after `nj_vm_destroy()`. | Dig replay from `.local-tools/mc051/world.state`, 240x320, `--fps 0`, 700 frames, 5 interleaved rounds per side, 15 bursts per side: the render frame of the burst 5.75 -> 3.49 ms (-39%), the whole burst 20.9 -> 18.6 ms (-11%), post-startup p99 6.10 -> 3.77 ms (-38%); the two Java mesh-rebuild frames are unchanged (7.64/7.56 vs 7.55/7.52 ms), as are steady frames and run CPU (0.5% of a run is bursts). Idle-world replays before/after are bit-identical outside the animated cloud band. `test_m3g` 865/0 (also ASan+UBSan), M3GDemo 148/0, full ctest 140/140. `src/midp/nj_lib_util.c` (+37/-4); `docs/notes/2026-11-02-dig-burst-runtime.md`; commit `0be1951`; this release |
| Android surface resize reaches the picture (2026-11-02) | Rotating the phone, entering multi-window or running `adb shell wm size` never resized the game picture: `GameActivity.surfaceChanged()` was an empty callback and `win_w`/`win_h` were cached at surface creation, so a 320x640 buffer was stretched across 480x800 by the compositor (the status overlay still reported 320x640). `surfaceChanged()` now calls `nativeSetWindowSize()`, which re-applies `ANativeWindow_setBuffersGeometry()` and stores the new size, and `display_present()` adopts the locked buffer's own dimensions instead of the stale window size; non-Android ports compile a `!__ANDROID__` stub. Two round trips 320x640 -> 480x800 -> 320x640 on an API-21 x86_64 image: logcat shows `window buffer 320x640` -> `window buffer 480x800 stride 480 format 1, 4 bytes/px` after `wm size 480x800` (before the fix it stayed 320x640), the overlay window is 480x800 scale 2.00, SurfaceFlinger buffers are [480x800], and touch at the scaled coordinates still hits the HUD pause icon and menu rows; worktree ctest 137/137 (main 140), desktop/headless unchanged. The same audit found the settings panel deliberately does not pause the VM (~33% of one core with it open) and HOME/back/kill-9 lifecycle behaviour is clean (HOME parks the VM at 0% CPU, a kill mid-gen leaves the world intact). | `include/nj2me/nj_port.h`, `src/port/android/nj_port_android.c`, `GameActivity.java`, `tools/build_android_apk.sh`; `docs/notes/2026-11-02-android-lifecycle.md`; commit `0f4cf05` (`69185f7` on main); evidence `.local-tools/debug-runs/mc-r5-android/` (screenshots 11/12, logcat.txt) and `/home/lucinhu/workspace/wt/evidence-r5-android/` |
| M3G `AnimationTrack` inheritance and legacy saved-state migration (2026-11-02) | `AnimationTrack` was registered as extending `java/lang/Object` instead of `Object3D`, so `duplicate()`, `animate()`, `setUserID()` and casts threw `NoSuchMethodError` (the fuzzer hit it by duplicating a Loader-built track); the class-table entry now says `Object3D` (+7 checks). Because the fix grows the instance from 64 to 96 bytes and the saved-state ABI check compares per-class field/method/array counts and instance size, `src/core/nj_save.c` gained a bounded, generic migration: only a pure instance-size growth with identical declarations is accepted; the legacy ABI hash is recomputed with the old size and the non-static offsets shifted back by the growth, then the arena's object table is walked and the load refused with a clear diagnostic if the state actually holds an instance of a migrated class (old offsets are never dereferenced; every other class stays strict). Observed on the original `.local-tools/mc051/world.state`: `class javax/microedition/m3g/AnimationTrack: migrating legacy shape (saved inst=64, have inst=96)` then `resumed MinecraftMIDlet`; a legacy state that really holds such an instance is refused instead of half-loading; a new-format round trip works; `tools/m3g_fuzz2_state_evidence.sh <new> <legacy> <state> <jar>` reruns all three cases. `test_m3g` 874 -> 878 checks (ASan+UBSan and Release 878/0), `test_fs` 132/0, full ctest 140/140, Minecraft headless resume clean, original JAR and `world.state` hashes unchanged. | `src/midp/nj_lib_m3g.c`, `src/core/nj_save.c`, `tests/test_m3g.c`, `tests/fuzzdemo/AnimStateDemo.java`, `tools/m3g_fuzz2_state_evidence.sh`; `docs/notes/2026-11-02-m3g-fuzz2.md`; commit `8883348` (`e752c51` on main); evidence `.local-tools/debug-runs/mc-bugs-r5-fuzz/` |
| M3G integer-overflow hardening from fuzz round 2 (2026-11-02) | Two more UBSan overflows, both reachable from public Java values. (1) `Background.clear()` with `setCrop()` given Java int extremes: `2147483647 + 1073741823` overflowed at `src/midp/nj_lib_m3g.c:4102`; sampling now runs in double, rejects out-of-int-range values (also covers NaN and a zero-height viewport), wraps in 64 bits and adds the crop origin in `nj_s8`. (2) Loader-built implicit strips whose `firstIndex` is near INT_MAX overflowed in `jr_strip()` (`2147483647 + 1`) and in `jr_draw()`'s strip-base accumulation (`2147483647 + 3`); index/base arithmetic is 64-bit and unrepresentable indices end/skip the strip. The fuzz driver grew from 33 to 41 op families and 5 to 8 seeds (animation, skinned/morphing meshes, Texture2D mipmaps/compositing, synthetic `.m3g` containers, immediate mode, JSR-75), with the expected exceptions caught and every call logged; a final wave reports `FUZZ DONE ops=3552 exc=6089 oom=0 kinds=12` and zero ASan/UBSan/LSan output. | `src/midp/nj_lib_m3g.c`, `tests/test_m3g.c`, `tests/fuzzdemo/FuzzDemo.java`; `docs/notes/2026-11-02-m3g-fuzz2.md`; commit `8883348` (`e752c51` on main); evidence `.local-tools/debug-runs/mc-bugs-r5-fuzz/` (pre-fix UBSan logs `prefix-bg-crop.log`, `prefix-jr-strip.log`) |
| Raster loop specialised for the Android `-Os` codegen (2026-11-02) | Every earlier raster optimisation was measured with gcc `-O3`, but the APK ships clang `-Os`, where `flat_texargb` is 20.1% of in-world run time (0.53 s of the 1,200-frame baseline; clang `-Os` 3.283 s vs clang `-O3` -4.7% and gcc `-O3` -5.7% on the same world). Two bit-exact specialisations: (1) the clamp-wrap sampler path with sampler fields and the alpha threshold hoisted and `sw_near_texel()` inlined for clamp; (2) the dominant flat/textured/alpha-tested flag combination as its own loop with the provably dead per-pixel branches removed. ABBA, 8 rounds, 1,200 frames pinned, user CPU: change 1 alone 2.9491 -> 2.9210 s (**-0.95%**, 8/8 rounds faster); both changes 2.9946 -> 2.9267 s (**-2.27%**, 8/8); gcc `-O3` side -0.34% (neutral-to-better). Frame dumps pixel-identical on sampled frames; `test_m3g` 865/0 at that commit (Release and ASan+UBSan; 878 after the fuzz commit), M3GDemo 148/0, `check_no_statics` clean, worktree ctest 137/137. | `src/midp/nj_lib_m3g.c`, `docs/notes/2026-11-02-raster-os.md`; commit `3971629` (`cdaddce` on main); evidence `/home/lucinhu/workspace/wt/evidence-r5-m3g/` |
| Save-path fusions measured on the target: no merge (2026-11-02) | Appending two bytes to `chunks.dat` forces the in-place `saveChunks0()` path so the 22 MB save can be measured without the first-write cost. The Android save window is 444.5M interpreter dispatches in ~2.37 s (desktop gcc `-O3` SAVE 1266 ms; Android `MCJ: SAVE 2487 ms`), with six uncovered byte-packing families covering about 20% of the dispatches. Two fusions (`aload*;iload*;<array load>` reusing `NJ_ARRAY_LOAD_BODY`; `i<arith>;ireturn` reusing `do_fused_ireturn`) pass the digest: desktop gcc `-O3` save 1294.4 -> 1147.8 ms (**-11.3%**), clang `-Os` 1451.8 -> 1407.4 ms (-3.1%), but the actual x86_64 `-Os` APK on the API-21 image measures base 2500/2570/2754 ms vs candidate 2517/2632/2599 ms (means 2608 vs 2583, **-1.0%**, inside the +/-3% drift), so nothing is merged; the recipe, profile table and all A/B runs are in the note. In-place quit save is 289 ms against 5,328 ms for the first full save on the same build. | `src/core/nj_interp.c` (candidate only, not merged); `docs/notes/2026-11-02-save-path.md`; commit `d012e2e` (`37debf9` on main); evidence `/home/lucinhu/workspace/wt/evidence-r5-save/` |
| Android soft-key double action and gamepad mapping (2026-11-03) | One BACK press did both of its jobs: `GameActivity.dispatchKeyEvent()` sent KEYCODE_BACK to the MIDlet as the right soft key and on key-up also called `onBackPressed()` -> `showPanel()`, so the game's own menu appeared with the port settings panel on top (before: `input keyevent 4`, then dismissing the panel revealed the game menu underneath). BACK is now decided on release: a short press (under 550 ms) becomes one complete soft-key press/release pair for the game and nothing for the port; a hold of 550 ms+ opens the panel and sends no key; `onBackPressed()` stays as the fallback for framework/OEM routes. Separately, gamepad buttons 96-110 (A/B/X/Y, L1/R1/L2/R2, START/SELECT) were unmapped and dropped by `nj_port_android_push_key()`; the new `k_gamepadmap` (consulted only when `k_keymap` misses, so `nativeKeyTable()` and the on-screen pad editor keep listing phone keys) maps A/R2 -> fire, B/SELECT -> right soft, X/START -> left soft, Y -> game A, L1/R1/L2 -> game B/C/D. Evidence on the API-26 x86_64 emulator with the saved Minecraft PE world: after the fix a short BACK opens only the game menu (`fix-back-short.png`, logcat `back: short press -> MIDP soft-right`), a 550 ms+ sendevent hold opens only the panel (logcat `back: long press -> port panel`), gamepad A closed the game menu and raised the status `keys=` counter 6 -> 12 (`g3-overlay-padA3.png`), SELECT opened the menu (`g4-padselect-menu.png`), unmapped BUTTON_C left keys at 14. Touch after resize at 480x800 still hits the picture (HUD pause icon at (456,20) opens the menu), with an open observation about the menu rows' rendered y positions recorded; worktree ctest 137/137, desktop build warning-free, Minecraft load/quit smoke unchanged. | `src/port/android/java/com/lucinhu/nj2me/GameActivity.java`, `src/port/android/nj_port_android.c`; `docs/notes/2026-11-03-input.md`; commit `cac808f`; evidence `.local-tools/debug-runs/r7-input/` |

| Desktop client: library window, drag-and-drop, settings (2026-10-31) | The SDL2 build opens a games-library window when no `.jar` is given, and the same window is reachable from a finished game: pick with `Enter`/click, browse with `O`, rescan with `R`, edit the games directory/scale/on-screen keys/fps cap with `S`, quit with `Esc`/`Q`. A `.jar` dropped on the launcher or on a running game runs after the current run ends cleanly (`NJ_EV_QUIT`), a directory dropped on the launcher becomes the library, and an unreadable drop is only a toast - the port validates a drop with the same ZIP+manifest probe the library uses before it is allowed to end a run, so it can never kill a running title. `F10` and the game window's close button both end the run; the client decides whether that means "back to the library" or "exit", and `nj_run`/its teardown are unchanged. The launcher is drawn by `nj_gfx` + the built-in bitmap faces into one ARGB8888 texture, so Chinese game names need no toolkit; the UI model never touches SDL and is driven headless in tests. `--print-library` reports `400 games, 399 runnable` on the corpus (`鲁宾逊漂流记汉化BT版_4677` is the documented non-ZIP). Tests: `test_library` 252 checks (probe/name/icon/list/scan on real fixtures and the three broken archives), `test_client_ui` 191 (all modes, resize, drops, row hit-testing), `test_client_config` 36 (defaults, XDG, UTF-8, hostile file), `test_port_drop` 20 under the SDL dummy driver (refused `.txt`, accepted `.jar`, short buffer, `F10`, `SDL_QUIT`, re-entry) and `check_sdl2_client` end to end (headless launcher PPM 720x540, `--print-library`, a broken jar reported `bad`, `--client --run-frames 4`); full `ctest` 137/137. The launcher was also captured on a real display; `check_port_sources` gained the four desktop-only client units with reasons | `src/client/nj_library.c`, `src/client/nj_client_ui.c`, `src/client/nj_client_config.c`, `src/port/posix/nj_sdl2_client.c`, `src/port/posix/nj_port_sdl2.c` (`sdl_drop_queue`, `sdl_request_quit`, `nj_port_sdl2_take_dropped`), `apps/nj2me_main.c`, `tools/check_sdl2_client.sh`, `tools/check_port_sources.py`; `docs/notes/2026-10-31-desktop-client.md`; evidence `.local-tools/debug-runs/client-shot/`, `.local-tools/debug-runs/ui-frames/`, `docs/images/readme-desktop-client.png` |
| Settable game keys and the twelve-row settings page (2026-10-31) | The twelve game actions (arrows, fire, soft-left/right, clear, A-D) are now remappable from the client: a 「按键映射」 page captures the next key, refuses the port's own F3/F5/F10/F11/F12/Tab controls and lone modifiers, resolves duplicate keys case-insensitively, and stores the choice by SDL key name in `client.conf` (`map_up = W`; empty means default; `=` is the separator and cannot be bound). Digits and `*`/`#` stay the fixed phone keypad. The port exposes `nj_port_sdl2_bind()`/`bound()`/`key_for()`; a bound slot uses only its key (0 = defaults, `bound()` reports -1 when another slot took the key), and `KEYDOWN`/`KEYUP` share one lookup, so a remap applies without a restart. The settings page grew from five rows to twelve, adding scale filter, fullscreen, software/accelerated renderer, heap (自动/8/16/32/64 MB), mute and the network switch; the client hands them to the port through the documented environment knobs (`NJ_SDL2_FILTER/FULLSCREEN/ACCEL/MUTE/NO_NETWORK`) via `nj_client_apply_game_settings()`, which also installs bindings and returns the heap size, and `F11` toggles fullscreen during play. A direct `nj2me game.jar` run reads the same file for heap/display/mute/network, while `--scale`, `--fps`, `--keys` and `--heap` still win. Tests: `test_port_binds` 96 checks (defaults, remap/reset, refusals, move semantics, real SDL events through `display_present`, env knobs, fresh-port `take_dropped`), `test_client_config` 72 (new defaults, bind table, full round trip, only changed bindings written, hostile files), `test_client_ui` 322 (all twelve rows and values, wraps, bind page navigation/scrolling/pointer, capture overlay and every capture rule, reset, save/load), and `check_sdl2_client` now also writes a `client.conf` and proves a direct run honouring it exits cleanly; full `ctest` 138/138 (62.31 s), `check_no_statics` clean (75 objects), `nj2me_main.c` compiles with and without `NJ_HAVE_SDL2`. Evidence: `.local-tools/debug-runs/settings-shot/` (`frame-settings.png`, `frame-binds.png`, `frame-capture.png`, `frame-binds-bound.png`, 720x540) | `include/nj2me/nj_port.h`, `include/nj2me/nj_client.h`, `src/port/posix/nj_port_sdl2.c`, `src/client/nj_client_config.c`, `src/client/nj_client_ui.c`, `src/port/posix/nj_sdl2_client.c`, `apps/nj2me_main.c`, `tests/test_port_binds.c`, `tests/test_client_config.c`, `tests/test_client_ui.c`, `tools/check_sdl2_client.sh`; `docs/notes/2026-10-31-key-mapping-and-settings.md`; `docs/images/readme-client-settings.png`, `docs/images/readme-client-binds.png` |
| Client polish: search, F1 sheet, scaled icons, 13-row settings, window memory, gamepad (2026-10-31) | The library window is now searchable and the port is playable with a controller. Typing filters rows by display name, file name or MIDlet class: ASCII compares case-insensitively, non-ASCII bytes compare exactly (a Chinese title search is a substring), the buffer stops at 120 UTF-8 bytes on a codepoint boundary, `Backspace` deletes a codepoint, `Esc` clears the filter before it means quit, and the header counts matches out of the whole library; selection, scrolling, `row_rect()` and pointer hit-testing all follow the filtered list. `F1` (new `NJ_CLIENT_KEY_HELP`, mapped in the shell) opens a modal sheet listing the library, game-window and settings keys plus the `client.conf` path and the window-size note; `F1`/`Esc`/`Enter` close it and other keys, wheels, drops and pointer events are ignored while it is up. Row icons are no longer cropped at 32x32: smaller images are nearest-neighbour upscaled, larger ones use an alpha-weighted box filter into a 32x32 ARGB buffer composited over the row, with a format guard and bounds checks. The settings page gained a thirteenth row 手柄 (`gamepad`, saved on change); `nj_client_apply_game_settings()` passes it to the port as `NJ_SDL2_GAMEPAD`. The SDL2 port now owns controller support: `SDL_INIT_GAMECONTROLLER`, the first pad opened at construction and by hotplug `CONTROLLERDEVICEADDED`, `CONTROLLERDEVICEREMOVED` closes it and releases every held key; fixed map A fire, B/X/Y game A/B/C, LB/RB soft keys, Back clear, Start game D, d-pad and left stick (16000 deadzone) directions, with d-pad+stick merged so one direction gives exactly one `NJ_EV_KEY_DOWN`/`NJ_EV_KEY_UP` per hold and a held stick does not repeat; `NJ_SDL2_GAMEPAD=0` skips the subsystem and all pad events. The library window size is remembered: a resize writes `settings->launcher_w/h`, `nj_client_run()` prefers `options->launcher_width/height`, then the saved size, then 720x540, and the exit save writes `window = WxH`; the e2e script proves a saved 880x660 opens at 880x660 and survives the exit save. Tests: `test_client_ui` 436 checks (search filtering/editing/escaping and filtered hit-testing, help sheet open/close/keys, icon scaling up/down/format guard, thirteen rows including 手柄), `test_port_gamepad` 45 under the dummy driver using `SDL_JoystickAttachVirtual` (button map, hold-without-repeat, stick axes, deadzone jitter, d-pad+stick merge, hotplug attach before/after construction, removal releasing held fire, unknown joystick ignored, `NJ_SDL2_GAMEPAD=0` inert), `test_client_config` 83 (`gamepad` and `window` round-trip, malformed/small sizes ignored, missing file defaults), `test_library` 252, `test_port_drop` 20, `test_port_binds` 96; full `ctest` 140/140 (53.58 s) and `check_no_statics` clean (75 objects). Evidence: `.local-tools/debug-runs/polish-lead/frame-search.png`, `frame-help.png`, `frame-settings-gamepad.png`, `frame-settings-bottom.png` (720x540); `docs/images/readme-client-search.png`, `docs/images/readme-client-help.png` | `include/nj2me/nj_client.h`, `src/client/nj_client_ui.c`, `src/client/nj_client_config.c`, `src/port/posix/nj_sdl2_client.c`, `src/port/posix/nj_port_sdl2.c`, `apps/nj2me_main.c`, `tests/test_client_ui.c`, `tests/test_client_config.c`, `tests/test_port_gamepad.c`, `tools/check_sdl2_client.sh`; `docs/notes/2026-10-31-client-polish.md` |
| Recently played, favourites and a named game window (2026-10-31) | The library list opens with a dim 最近玩过 header and the last ten jars that ran, newest first, then 全部游戏 and the directory. The rows come from `recent = <path>` lines in `client.conf` resolved through the new `nj_library_find_path()` (exact path string, the same rule `nj_lib_add()` uses); a jar that moved or was deleted drops out, and when nothing resolves the list is the old flat list with no headers. Header rows are 28 px, non-selectable (keys, wheel and clicks skip them), scroll with the content, and the list scroll math includes their height; `row_rect()` keeps the historical entry-index meaning while a search filter is active and uses selectable-row indices otherwise. `F2` (new `NJ_CLIENT_KEY_FAVORITE`, mapped in the shell) toggles a star `★` drawn opaque amber (`0xFFFFD166`) in a reserved 18 px column, saved as `favorite = <path>` lines in starred order (cap 32, oldest dropped) with 已收藏/已取消收藏 toasts. Every launch is recorded through `nj_client_ui_record_run()`: `take()` calls it for a library RUN and the SDL loop calls it for `--client <jar>` and for a jar dropped on a running game, moving the path to the front (dedupe, cap 10, oldest dropped) and saving the settings. A running game's window is titled `nano_j2me - <display name>` (file name when the manifest has none). The settings reset restores switches/binds/window and leaves recent/favourites alone (the scratch copy lives on the stack - the first cut used two static arrays and `check_no_statics` caught it). Tests: `test_client_ui` 544 checks (section presence/absence, header skipping, recent order/cap/stale paths, star geometry and getter, F2 both directions, record_run dedupe/cap, filter hiding sections, reset preserving lists, two 30-row scroll walks), `test_library` 390 (`nj_library_find_path` hit/miss/NULL/progressive-scan/clear/rescan), `test_client_config` 121 (recent/favourite order, dedupe, relative paths rejected, caps, empty list absent from the file), `test_client_ui`/config unchanged others; full `ctest` 140/140 (53.9 s), sanitized suite 140/140 (502 s, ASan+UBSan+LSan), `check_no_statics` clean (75 objects), and `tools/check_sdl2_client.sh` proves `--client <jar>` writes one `recent =` line and a second launch still has one. Evidence: `docs/images/readme-client-recent.png`, `docs/images/readme-client-favorite.png`; `.local-tools/debug-runs/polish-shot/10_recent.png`, `10b_favourite.png`, `10c_long_recent.png` | `include/nj2me/nj_client.h`, `include/nj2me/nj_library.h`, `src/client/nj_client_ui.c`, `src/client/nj_client_config.c`, `src/client/nj_library.c`, `src/port/posix/nj_sdl2_client.c`, `apps/nj2me_main.c`, `tests/test_client_ui.c`, `tests/test_client_config.c`, `tests/test_library.c`, `tools/check_sdl2_client.sh`; `docs/notes/2026-10-31-recent-and-favorites.md` |
| Windows x86_64 build: mingw-w64, wide paths, wine (2026-10-31) | 0.5.2 ships `nj2me.exe` for Windows, cross-compiled from Linux with mingw-w64 and the SDL2 2.32.10 mingw package (`tools/build_windows.sh` + `tools/toolchain-mingw-w64.cmake`; SDL2 is the only DLL a user needs, libgcc and winpthread are static). Windows paths are UTF-16: `src/port/posix/nj_posix_win32.h` collects the wide fopen/stat/remove/rename/replace, `mkdir_p`, `getcwd` and `FindFirstFileW` helpers and `nj_posix_dir.h` backs the shared directory API with it, so the library window scans, names and runs Chinese jar names; args are rebuilt through `CommandLineToArgvW` because the CRT would pass GBK or `?` bytes for `1942空战_10403.jar`; JIT code pages use `VirtualAlloc`/`VirtualProtect`/`VirtualFree`; settings and saves live under `%APPDATA%\nano_j2me` and save through `MoveFileExW` (the CRT `rename` refuses an existing target, which silently broke the second save). Under wine 11.20: `--version` and `--help` exit 0, `--print-library --games tests/games` prints 402 lines ending `400 games, 399 runnable` with UTF-8 Chinese rows, headless `alphademo` 60 frames and `1942空战_10403.jar` 120 frames exit 0 with the same title-thrown exception and run-ended line as Linux, and the headless client writes a 720x540 launcher PPM with 1417 colours (icons and Chinese names present). Artifact `build/nj2me-0.5.2-windows-x86_64.zip`, 2,139,213 B, sha256 `f9d7871d…ca3e`. Linux is unchanged by design (every edit is `#if defined(_WIN32)` or a CMake fallback pkg-config never reaches): fresh configure, `ctest` 138/138, `check_no_statics` clean. Limits, all stated in the note: no libretro core or libcurl network port on Windows, SDL2 pinned to the bundled 2.32.10, x86_64 only, unsigned exe, verified under wine only, and the Windows build runs the interpreter (no JIT) so `1942` measures ~0.18 M/s vs ~29.5 M/s on Linux. The release tree was also put through the sanitizer suite: ASan + UBSan + LSan 138/138 green (520 s, `tools/run_sanitized_tests.sh`) after the sdl2-compat drop leak was fixed in `tests/test_port_drop.c` | `src/port/posix/nj_posix_win32.h`, `src/port/posix/nj_posix_dir.h`, `src/port/posix/nj_posix_clock.h`, `src/port/posix/nj_port_headless.c`, `src/client/nj_library.c`, `src/client/nj_client_config.c`, `src/midp/nj_lib_fc.c`, `src/midp/nj_lib_datagram.c`, `src/runner/nj_run.c`, `apps/nj2me_main.c`, `CMakeLists.txt`, `tools/toolchain-mingw-w64.cmake`, `tools/build_windows.sh`, `tools/windows/README.txt`; `docs/notes/2026-10-31-windows-build.md`, `docs/images/readme-client-windows.png` |

| M3G fuzz round 3: cyclic animate, null loader roots, foreign vertex buffers (2026-11-03) | Three real bugs from the extended seeded driver, each with a pre-fix failing test. (1) `Node.animate()` recursed without bound on a cyclic `Group` graph loaded from a `.m3g` (the loader links child references with no ancestor test, so two Groups naming each other form a cycle); `m3g_animate_object()` now carries the same depth-32 guard as the render walks (pre-fix ASan stack-overflow). (2) `Loader.load()` returned an array of nulls when every object was referenced: the roots fallback counted objects but the fill loop still skipped reference-marked ones, violating JSR 184's no-nulls guarantee; the fallback flag now disables the mark filter for the fill pass. (3) A malformed `.m3g` could name a foreign object (Material/Camera) as a Mesh vertex buffer, so `jr_setup()` read VertexBuffer field offsets out of it (pre-fix UBSan "member access within misaligned address" and ASan SEGV inside `nj_field_read_ref`); a class guard in `jr_setup()` makes a non-VertexBuffer vertex buffer draw nothing. Harness now 46 operation families / 8 seeds x 400 ops; final wave 3,552 ops, `exc=5895 oom=0 kinds=13`, zero ASan/UBSan/LSan output. `test_m3g` 881/0 (Release and ASan+UBSan), `test_fs` 132/0, worktree ctest 137/137, M3GDemo 148/0, Minecraft resume clean, original JAR/`world.state` hashes unchanged | `src/midp/nj_lib_m3g.c`, `tests/test_m3g.c`, `tests/fuzzdemo/FuzzDemo.java`, `docs/notes/2026-11-02-m3g-fuzz3.md`; commit `8e3ae85` (`e95b613` on main); evidence `.local-tools/debug-runs/r6-bugs/` |
| JSR 184 constants seeded (2026-11-03) | 34 declared-but-unseeded `static final int` constants are now seeded in `nj_m3g_late_init()`: Material AMBIENT 1024 / DIFFUSE 2048 / EMISSIVE 4096 / SPECULAR 8192; Fog EXPONENTIAL 80 / LINEAR 81; KeyframeSequence 176-180/192/193; AnimationTrack 256-276 (21 values). No field or method is added, so the saved-state ABI is untouched (old `world.state` resumes with no migration diagnostic). `test_constant_seeds()` pins 34 exact values plus two nonzero negative controls; pre-fix 36 failures, post-fix 881 -> 917 checks Release and ASan+UBSan 917/0. 22 dead late-init entries stay (ABI-neutral, they become live with the P2 append-only migration). Gates: worktree ctest 137/137, main 140/140, M3GDemo 148/0, `check_no_statics` OK, JAR/world hashes unchanged | `src/midp/nj_lib_m3g.c`, `tests/test_m3g.c`; commit `0149f16` (`ff41b99` on main) |
| Background crop reset and narrow texture widening (2026-11-03) | `Background.setImage()` now resets the crop to the whole image per JSR 184; the runtime kept a stale 0x0 crop, so a `Background` image was skipped entirely (real title 毁灭战士3 binds two images and never calls `setCrop`? the blit ran but covered nothing). A synthetic 2x2 image probe confirms whole-target coverage, quadrant alignment, BORDER outside colour and REPEAT tiling; pre-fix exactly the 4 new checks fail. ALPHA (96) / LUMINANCE (97) / LUMINANCE_ALPHA (98) textures - legal `Texture2D` formats that `jr_setup()` accepted only as RGB/RGBA - are widened to RGBA once per image (white+alpha, L->RGB, L+A), cached in the image's unused `_nj_mips` field so `Image2D.set()` invalidates through `m3g_image_dirty()`; adding a new field was tried first and broke every saved state (the snapshot loader compares per-class field counts: `saved inst=128 f=7 ... have inst=128 f=8` -> `NJ_ERR_FORMAT`). MODULATE is exact for all three, LUMINANCE/LUMINANCE_ALPHA under REPLACE exact, ALPHA under REPLACE documented approximation; no mip chain for widened images (default FILTER_BASE_LEVEL exact). 917 -> 933 checks; pre-fix "933 checks, 4 failures", post-fix 933/0 Release and ASan+UBSan, M3GDemo 148/0, no_statics OK, worktree ctest 137/137, Doom 3 menu frames 0 differing pixels, original JAR hashes unchanged | `src/midp/nj_lib_m3g.c`, `tests/test_m3g.c`, `docs/notes/2026-11-03-background-coverage.md`; commit `dbddc20` (`f515371` on main); evidence `/home/lucinhu/workspace/wt/evidence-r7-background/` |
| JSR 184 API surface audit (2026-11-03) | Docs-only audit of the M3G builtin surface against the spec. Surface is complete: 30/30 spec classes present with no missing constructors or methods; 18 runtime-only extension members (documented as extensions), the `Sprite` alias, and `RayIntersection extends Object3D` where the spec says Object. Constants: 79 spec `static final int`s, the runtime declared 38 (only Light's 4 were seeded correctly), 34 declared-but-unseeded (now seeded, previous row), 41 never declared, 22 `nj_m3g_late_init` entries dropped because their target classes are absent. Adding the 41 changes `field_count` on 8 classes (Background+2, Camera+3, CompositingMode+5, Graphics3D+4, Image2D+5, Node+5, PolygonMode+7, Texture2D+10; instance sizes unchanged), so it needs the append-only prefix-hash saved-state migration plus a per-class static-slot remap; P1 was ABI-free and is done, P2 is that migration, P3 is enforcing `Graphics3D` lifecycle exceptions (double `bindTarget`, null target, clear without target). Corpus scan: 400 jars / 27 M3G titles / 290 members, 0 missing members and 0 `getstatic` reads of M3G fields (javac inlines), so observed compatibility impact is zero; it matters for reflection and tooling. Also notes `Object3D.release()` is not part of JSR 184 (only `Graphics3D.releaseTarget`) | `docs/notes/2026-11-02-m3g-api-gaps.md`; commit `b7bd9e4` (`ab560b1` on main) |
| The x86_64 JIT backend, measured: the interpreter is still faster (2026-11-03) | The JIT contract had testable backends only for phones; a System V x86_64 backend (`src/core/nj_jit_x86_64.c`, 1,507 lines; `tests/test_jit_x86_64.c`, 4,416 assertions) was added behind `NJ_ENABLE_JIT=1`, off by default, to find the ceiling on measurable hardware. It compiles 32% of executed bytecodes (7.305e9 of 15.352e9) into native blocks averaging 10.5 bytecodes and is slower: desktop Minecraft GEN 13,102 -> 20,807 ms gcc `-O3` (+34% wall) and 14,212 -> 23,641 ms clang `-Os`; `bench.sh 5` 0.177 -> 0.279 s (+57%) / 0.192 -> 0.292 s (+52%). Structural ceiling: 5-10 bytecode blocks end before the 15-20 ns C-to-JIT boundary amortises, and a JIT build disables the interpreter's superinstructions. Gates: JIT-off ctest 140/140, JIT-on build ctest 141/141, `check_superinstr_digest` 27/27; default builds unchanged. Verdict: completing the ARM64 backend is not justified; the harness stays for a future fused-sequence/block-chaining experiment | `src/core/nj_jit_x86_64.c`, `tests/test_jit_x86_64.c`, CMake build wiring, `docs/notes/2026-11-02-jit_x86_64.md`; commit `3ba080f` (`3bf10cf` on main) |
| Heavy-scene `-Os` projection hoist (2026-11-03) | New deterministic heavy state (`bh.state`: aim at the shoreline before the save; 3,283 tris/frame over 1,200 frames, 2,005,022 tris in 600 frames; two replays differ by 6 cloud-band px and 0.17% triangle count). clang `-Os` frame profile: `jr_emit` 43.7% (setup 21.7% + `flat_texargb` 22.7%), `jr_project` 17.0% (44.1M calls), `jr_fetch` 8.1%, `nj_crc_update` 5.3% that is the 34 MB snapshot load, not frame work, `sw_fog` 2.0% (37.3M calls). `jr_project` divided by the reciprocal once per vertex but multiplied by half-viewport values at four call sites; `0.5f*vw`/`0.5f*vh` are hoisted into `m3g_jr` (exact for w < 2^24). 8 clean ABBA rounds: 4.2221 -> 4.1024 s mean user CPU (**-2.84%**, -2.77% median, 8/8 faster); gcc `-O3` side -3.12%; inlining the body was tried and rejected (+2.7% slower). Frame dumps identical to pristine on 9/12 sampled frames, at most 3 cloud-band px otherwise; `test_m3g` 878/0 Release+ASan+UBSan at that commit, M3GDemo 148/0, no_statics OK, ctest 137/137 | `src/midp/nj_lib_m3g.c`, `docs/notes/2026-11-02-heavy-scene-os.md`; commit `8b48612` (`6bb74c2` on main); evidence `/home/lucinhu/workspace/wt/evidence-r6-m3g/` |
| Field/class resolution memo: measured, rejected on target codegen (2026-11-03) | The on-device attribution put `nj_field_lookup` at 2.8% and `strcmp` at 4.3%; a gprof call graph shows 18.7M lookups per 1,200 in-world frames (15.6K/frame) and the callers are M3G/lcdui library code (`vec_elementAt` 8.0M, `m3g_fof` 5.74M, `collect_walk` 1.89M, `jr_setup` 731K, `nj_m3g_collect_meshes` 547K), not the interpreter; `nj_class_lookup` 3.73M calls, 2.74M from `vm_invoke()` owner-class resolution. A per-VM pointer-triple memo that skips the three `strcmp` validations when the same `(cls, name, desc)` pointers repeat is measured: gcc `-O3` in-world -2.7% wall, clang `-Os` +0.2% (noise), `bench.sh` +1.2%, Android x86_64 `-Os` APK guest CPU 6.439 -> 6.321 ms/frame (-1.8% with mixed pair signs, inside the +/-2% spread) - the same gcc-only pattern as the save path, so not merged. Next owner: resolve field offsets once per M3G node/attribute inside the accessors. Candidate source was reverted; only the note is kept | `docs/notes/2026-11-03-field-lookup.md`; commit `21989cd` (`33350f7` on main); evidence `.local-tools/debug-runs/r7-lookup/` |
| Android in-world headroom: the AVD is vsync-locked (2026-11-03) | In-world landscape scene on the x86_64 APK (22 MB / 753K-block world, emulator-5570): uncapped `frameCap=0` and 60-capped runs both present exactly 60.0 fps, SurfaceFlinger frame intervals p50 = p95 = p99 = max = 16.667 ms, zero frames above 17 ms; guest process CPU 3.48 ms/frame uncapped and 3.51 ms/frame capped - about 21% of one core, ~79% headroom. Consequence: fps and p99 cannot validate guest-side optimisations on this AVD (it explains the flat 56-60 fps of earlier rounds); use guest CPU ms/frame here or a real device. `perf` attribution (633 samples): kernel 29.4% (GPU ioctls/syscalls), `android_pixel` 15.0%, `nj_interp_run` 10.3%, `android_display_present` 6.8%, `nj_region_draw` 5.7%, `memcpy` 4.3%, `strcmp` 4.3%, `nj_field_lookup` 2.8%, `nj_565_row_from_argb` 1.9%, `memset` 1.7%. Reusable recipe: `/system/bin/perf` under adb root (NDK 30 simpleperf cannot run on API 21), SurfaceFlinger `--latency` for pacing, `display.xml` `frameCap=0`, `input keyevent 20`+`23` title navigation, portrait 240x320 window at offset (40,31) | `docs/notes/2026-11-03-android-headroom.md`; commit `f68fa21` (`a0fcfc6` on main); evidence `.local-tools/debug-runs/r7-headroom/` |
| Android audio focus and held-key release (2026-11-03) | The port never requested audio focus, so MIDI kept playing over a phone call: it now requests focus in `onResume` and abandons it in `onPause`, with a listener pausing/resuming `MidiPlayer` (proof: `adb emu gsm call 5551234` -> `audio focus: paused (change=-2)`, hangup -> `audio focus: gained`, focus stack GAIN). Held pad and hardware keys are released on pause and when the port panel opens, via tracked `heldKeys` and `pad.releaseAllKeys()` (defensive; `ACTION_CANCEL` already covered the observed cases). Worktree ctest 137/137, APK from the branch installs and the r5 smoke is unchanged. The BACK short/long decision and the gamepad 96-110 mapping are a separate row below | `GameActivity.java`, `docs/notes/2026-11-02-android-input.md`; commit `404f4fc` (`0bf9048` on main); evidence `.local-tools/debug-runs/r6-android/` |
| Android API 36 compatibility smoke (2026-11-03) | AVD OpenHV_API36_googleapis (API 36 / SDK 36 release 16, swiftshader) on port 5562, cold install of the r6 APK: create `GEN 26,719 ms, save 5,150 ms, prepare 9,983 ms`, quit save 652 ms, reload `read 6,973 / prepare 9,550 ms`, resize 480x800 verified, audio focus works, HOME/resume parks the VM, panel dialogs render, no exceptions. One report-only gap: on API 31+ `BluetoothAdapter.getBondedDevices()` throws `SecurityException` without the `BLUETOOTH_CONNECT` runtime permission (`bluetooth: the paired devices could not be listed`), so the Bluetooth menu reports off; it needs the manifest permission plus a runtime request and a denied fallback. **Follow-up 2026-12-27:** runtime Nearby devices permission request with denied fallback implemented; see [the runtime-permission note](notes/2026-12-27-android-bluetooth-runtime-permission.md) | evidence `.local-tools/debug-runs/r6-android-api36/`; no source change |
| Android storage-failure matrix (2026-11-03) | 12 scenarios on an API-26 x86_64 image with a real 22 MB Minecraft world: `install -r` upgrade preserves data and the world loads; ENOSPC during the full save surfaces the game's own `IOException "cannot write the file"`, leaves `chunks.dat` byte-identical (baseline md5), the app alive, and the next save after freeing space succeeds (tmp renamed into place); ENOSPC during the in-place save succeeds (it only needs offsets); read-only world dir -> `IOException` at `create`, originals intact; read-only `chunks.dat` in-place -> `IOException` at open, the game falls back to the full save which succeeds; `kill -9` during the full save, during the creation save, and just after quit leaves `chunks.tmp` but the old world intact and reloadable, and the next save works; creation under ENOSPC leaves a listed-but-empty "Unnamed world-" (the game's own post-IOException state); app start on a full disk works; uninstall + fresh install gives empty data; different-signature APK fails cleanly with `INSTALL_FAILED_UPDATE_INCOMPATIBLE` and leaves data untouched; tar-restore needs `chown` + `restorecon` on API 26+ (harness artifact). No crash/ANR, no silent truncation, no unrecoverable world. Two pre-existing deviations recorded for a product decision: `fc_truncate(len > size)` is a silent no-op instead of JSR 75's `IllegalArgumentException` (project tests assert "never extend"), and `FileConnection.totalSize()/usedSize()/directorySize()` are absent from the builtin class table (calls -> `NoSuchMethodError`; adding methods changes the saved-state ABI hash). **Follow-up 2026-12-25:** the official JSR 75 javadoc says `truncate` at or beyond the current length returns without changing the file, so the no-op is the specified behaviour; the three size methods and `isOpen()`/`setFileConnection()`/permission setters are implemented, and saved states with the old 29-method FileConnection layout resume under a prefix migration. See `docs/notes/2026-12-25-bmp-and-fileconnection.md` | `docs/notes/2026-11-03-android-storage.md`; commit `4bba083` (`3d4231a` on main); evidence `.local-tools/debug-runs/r7-storage/` |
| 3D corpus fidelity sweep (2026-11-03) | 28 M3G-carrying JARs (one corrupt: `鲁宾逊漂流记汉化BT_4677` is truncated, not a zip); 27 valid titles swept twice (240 frames at 30 fps, then 900 frames with menu-driving keys), PPM + `--stats`: 21/27 draw at least one triangle (17 above 1k), 4 never reach 3D (CS反恐精英 Bluetooth-only, 世嘉头文字D stuck 载入中, 头文字D之疾风骤雨, 生化危机3D splash), one game-side `NumberFormatException` (杀戮机器, 425 times), zero crashes and zero renderer black-screens. Heaviest: Minecraft 7.6M tris, ski-jump 6.45M, 浴火银河2 2.3-2.7M, 急速狂飙 461k, NFS16 286k, Doom 3 menu 1.35M. The ski-jump "black sky" is the title's own opaque black clear colour with a BORDER background and no image (FreeJ2ME's light-blue frame was a different phase; candidate closed); the runtime Image2D luminance/alpha bind gap it surfaced is fixed in `f515371`; AlpineSki `ArithmeticException` and Doom 3 fire input are game-side. Reference harness `.local-tools/run-freej2me-headless.sh` (engine `baca76a4`); 27 JAR hashes unchanged; test_m3g 881/0 at that commit, M3GDemo 148/0, ctest 137/137 | `docs/notes/2026-11-03-3d-fidelity.md`; commit `c7ba63b` (`44c8ec0` on main); evidence `/home/lucinhu/workspace/wt/evidence-r6-m3g/` |

| Mutation fuzz of the real corpus `.m3g` assets (2026-11-03) | The 27 M3G-carrying corpus JARs carry 975 `.m3g` files (10,499,928 bytes), not ~27: all were extracted with a sha256 inventory. 846 load standalone; the other 129 throw the spec-required `IOException` because they reference external PNG textures that were not extracted with the model. Under ASan+UBSan+LSan (abort_on_error, leak detection on), 10,000 deterministic mutants (bit flips, byte overwrites, truncation, u32 overwrites, section/object-header scheme/clen/ulen corruption, payload corruption, delete, append; LCG `0x5eed31`) went through `Loader.load()`, `duplicate()`, the main getters and 3,078 rendered scenes into a 32x32 `Image2D` target with a synthetic perspective camera: every rejection was a clean Java `IOException`, with zero NPE/AIOOBE/CCE/OOM from internals, zero sanitizer and LeakSanitizer reports, zero crashes or hangs during the whole wave. Behaviour-only spec gaps were investigated and deliberately not tightened (Texture2D null/non-POT/oversized images, VertexBuffer setter format checks, permissive Graphics3D lifecycle, out-of-range indices silently skipped) because the renderer already bounds every sample and strictness would reject assets that currently load; the 129 external-texture assets exercise only the loader's error path and are the top remaining coverage gap. Harness committed as `tests/m3gmutdemo/` + `tools/m3g_mutation_fuzz.py`, log and mutant->seed map in evidence | `tests/m3gmutdemo/M3gMutDemo.java`, `tools/m3g_mutation_fuzz.py`, `tools/make_m3gmutdemo_jar.sh`, `docs/notes/2026-11-03-m3g-mutation-fuzz.md`; commit `5c3a130` (`959fc8a` on main); evidence `.local-tools/debug-runs/r7-m3gfuzz/` |

| Independent verification: JIT ceiling and heavy-scene hoist (2026-11-03) | A fresh worktree (verify-r7, at f515371; `git diff f515371 e18ebb0 -- src/core src/midp/nj_lib_m3g.c CMakeLists.txt` empty, so the results cover frozen main) re-ran both round-7 hot-path claims without the authors' scripts. JIT: default build has `NJ_ENABLE_JIT` 0 and no JIT symbols in `nj2me`, ctest 137/137 (140 in the main tree, the 3 `check_reference_frame*` tests need the local FreeJ2ME tool), `test_m3g` 933/0, M3GDemo 148/0, digest 27/27; the JIT-on build passes ctest 141/141 (test_jit, test_jit_x86_64, test_jit_perf) with the path demonstrably executing (test_jit_perf: native_bytecodes 379,455/380,013 locals, 817,635/820,453 mixed) and unsupported blocks declined/negative-cached, guarded faults re-executed by the interpreter; the slowdown reproduces independently - `bench.jar` min CPU 0.196 -> 0.334 s (+70.2%, 6 interleaved rounds), Minecraft GEN per 1000 blocks 9.03 -> 13.43 ms (+48.8%), load-back prepare 3,440 -> 5,174 ms (+50.4%); measured native coverage 41.1% of bench bytecodes and 31.2% of GEN bytecodes, matching the note. Heavy scene: the pristine baseline is the hoist's parent e95b613 (44c8ec0 already contains it); clang `-Os` ABBA 8 rounds, 1,200 frames from `bh.state`, pinned: 4.2702 -> 4.1719 s (**-2.30% mean, -2.44% median, 8/8 faster**, per-round -0.80%..-4.17%, host load ~13 makes it noisier than the author's -2.84%); gcc `-O3` 4 rounds 4.0765 -> 3.9531 s (-3.03% mean, no regression); frame dumps pixel-identical on the same-phase frames, every diff (3-15 px) in the wall-clock cloud band with baseline-vs-baseline jitter up to 42 px. All original JAR hashes unchanged; no source changes in the verification worktree | evidence `/home/lucinhu/workspace/wt/evidence-r7-verify/` (suite-rc, ctest-default/jit logs, test_m3g/demo/digest/statics/asan, jit-perf, heavy-abba, o3-abba, frames-r7v, bench/gen ABBA); verifier worktree verify-r7, baselines base-r7v@e95b613, heavy-r7v@6bb74c2; no commit (report-only) |

| Final round-7 release APK and Android smoke (2026-11-03) | Release built from the frozen code tree (HEAD e18ebb0; the only later commits are docs). Artifacts: `.local-tools/apk-r7/nj2me-release.apk` 1,652,965 B SHA-256 `7b94031c2021c4bbd12c527582a1cb29aafdd804c99f6a6f3fdc3d25609f5c86`, arm64-v8a lib 2,160,344 B + armeabi-v7a lib 1,746,496 B, both carry `nj_interp_run.nj_dispatch`, badging 0.5.4/54, minSdk 21, apksigner rc=0; x86_64 validation APK 923,801 B SHA-256 `9a8440c0d98aef47a879c4a39f3cf0802a0c2cd0d211892be2a053b90603afb2`, apksigner rc=0. The verification agent reproduced the static checks and then, on emulator-5560 with the x86_64 APK: `install -r` over existing r5 world data (md5s unchanged, `LOAD read 7595/prepare 8860 ms`); fresh `pm clear` -> create `GEN 25876 ms, save 5184 ms` -> in-world 30 s at 59.2-59.3 fps (vsync-locked) -> short-BACK pause -> quit save `SAVE 574 ms` (`chunks in place 27`) -> world card -> reload `read 6754 / prepare 7474 ms` -> quit `SAVE 576 ms`; `wm size 480x800` shows `window=480x800 scale=2.00` and reset returns to 320x640; short BACK logs `back: short press -> MIDP soft-right` with no panel, 550 ms hold logs `back: long press -> port panel` at +550 ms and sends no key; `input keyevent 96` (BUTTON_A) reaches the MIDlet (activated Start Game at the title; the in-world menu selection is game-side); `adb emu gsm call` -> `audio focus: paused (change=-2)` then `gained`; no FATAL/ANR/crash in either logcat stream. Evidence `.local-tools/debug-runs/r7-verify/` (NOTES.md, 21 screenshots, 2 logcat streams) and `/home/lucinhu/workspace/wt/evidence-r7b/` | docs/README, `.local-tools/apk-r7/{nj2me-release.apk,nj2me-x86_64-validation.apk}`; no source change |

## Known game-side defects — do not "fix" these in the runtime

| title | behaviour | proof |
| --- | --- | --- |
| 3D Rally | leaks `java.util.Timer` tasks across its lifecycle; a stale task calls `repaint()` on a null field, kills its `Timer`, and later `schedule()`s get `Timer cancelled` | reference emulator throws the same `NullPointerException` from `TimerThread.mainLoop` |
| Doom 3 | `FIRE` has no visible effect before a weapon/ammo exists (HUD shows `0 0`); `Doom.video()` NPEs on the missing `VideoControl`; one menu image is absent from the JAR | caught exceptions in the run log; bytecode of `Doom/m.ig()`/`video()` |
| Ancient Empires 2 | `e.b(11,1)`/`e.e(10)` index its own 9-entry sound table; the game catches the `ArrayIndexOutOfBoundsException` it causes | `docs/notes/2026-10-20-motorola-softkeys.md` |
| Tumbleweed | rejects screens outside 150..250 px; renders its own alert | reference emulator identical |
| 1945空战英雄_6105 | demands `microedition.platform` start with `Nokia` | its MIDlet constructor; reference emulator's literal rewrite |
| 乱世Q三国_1649 | licence-time check prints `授权过期` and exits | reference emulator identical |
| 魂斗罗 / 斩妖伏魔录 / etc. | the corpus triage's remaining rows; all reproduced with the reference or in their own bytecode | `docs/notes/2026-10-20-corpus-triage.md` |

## Open verification gaps

* **Stranded 2** — loading a checkpoint and continuing gameplay is not
  verified: the save slots are written (store 0 = 528 B, stores 1/2 = 18 B), no
  checkpoint payload has been produced yet, so the "continue" path has nothing
  to read. The opening room was explored from the snapshot - 80 key taps in
  each of the four directions, and touch taps at the green door, the lower-right
  floor and the left door - with no room transition and no auto-save. The N97
  variant of the same title did auto-save when leaving the interior, so the
  trigger exists in the game; where this 240x320 build puts its exit is the open
  question.
* **Doom 3** — a completed mission, or combat with an actual weapon, is not
  verified; the level and movement are. Mid-run snapshots are not possible:
  the MIDlet constructor joins the game thread, so the first native call
  consumes the whole run; the runner reports that instead of writing nothing
  (`docs/notes/2026-10-21-snapshot-frame-boundary.md`).
* **Ancient Empires 2** — mission completion and a full campaign are not
  verified; movement, one AI turn and one combat exchange are.
* **Mascot Capsule** — the rasteriser itself is no longer an open gap: two
  checked-in titles reach it (see the real-game row above and
  `docs/notes/2026-10-27-mascot-evidence-refresh.md`).  Still unobserved in
  鬼泣3D: the pause menu, the arena door, the bosses, mission completion and
  save/continue.  生化危机3D never leaves its startup data-folder gate, and
  its 3D path is M3G, not this rasteriser.
* **Host text input** — verified against a real IME on Android (Google Pinyin,
  `docs/notes/2026-10-22-android-desktop-ime-regression.md`) and on the desktop
  (fcitx5).  Two limits stand: the desktop port shows the pre-edit only through
  the host's own candidate window - the composing text never enters the widget
  (`src/port/posix/nj_port_sdl2.c:1128-1130` sets `ime_composing` only), and the
  other ports (ESP32, bare metal) are still unverified.
* **Registration / login / online play** — no account was created on any of the
  online titles, so the MMORPG and UC flows stop before authentication.  The
  servers are also unreachable from here; a locally built response is not the
  server's answer.
* **Finished-thread `DEAD` reclamation** — deferred: the shortcut regressed the
  Doom constructor wait. Ordinary worker join is verified.
* **The downloaded corpus still has named open ends** (details and per-title
  repro in `docs/notes/2026-10-22-corpus-29-compat-matrix.md`):
  * 文明5 — the turn **never advances**, and the verdict is **app-side / input-channel,
    not an emulator defect**. The turn counter `g.bl` is advanced only by `g.ae()`,
    whose two call sites are "every unit has spent its AP" and "right softkey button
    18"; `g.af()` disables button 18 whenever `g.V <= 0`, and `g.V` is only written
    when a battle is initialised or a save is loaded - so in a new game the button is
    permanently disabled and the turn can only move through real move orders. The
    「回合: N」 pixel region (window crop `30x45+786+68`) kept the md5 `4c2d290ab6b7`
    across 78 screenshots and every input combination tried (26 keys × 4 presses,
    the C unit cycle, 1000 ms long presses on neighbouring hexes, clicks and 1400 ms
    long presses on ▶ / 🔨 / the round circle / the digits, and the tutorial flow).
    The pointer channel itself is honest: **both** the XTEST mouse and the uinput
    virtual touchscreen delivered real `pointerPressed/Released` (kind=1/0, 112 NJPTR
    events) to the game class; the only pointer interaction that works is tapping the
    settler, which draws the yellow selection ring. Two further traps are the title's
    own: a **key latch** (`b[i]` never returns to 0, so every 3rd press is the visible
    one and a 12 ms `xdotool key` is lost entirely - use keydown → hold ≥ 0.15 s →
    keyup) and the per-cell hit test with strict inequalities plus a long-press timer.
    `docs/notes/2026-10-22-civ5-ap-turn.md`, `docs/notes/2026-10-22-civ5-turn.md`.
  * 家园6 — the village, the action menu, the residents panel and the tutorial
    overlay are reached, **building works**, free mode is reachable and the
    **save/restart round trip is verified**: exit through the pause menu,
    restart on the same `--rms-dir` and the village comes back whole
    (`docs/notes/2026-10-22-townsmen6-build-combat-save.md`).
    javap shows the N73 build registers **no pointer handling at all**
    (`pointerPressed`/`pointerReleased`/`pointerDragged` are `0: return`), so the
    title is keyboard-only and a touch route can never drive it. **Building** is
    reproduced on the current build with a pixel proof: the green "can build"
    plot becomes a wooden scaffold with the new building's panel after `fire`
    (18400 px changed in that region). An earlier "does not reproduce on the
    clean build" note was a **rendering** difference of that build (no action-menu
    icons, no shadow, no plot highlight), not a statement about the title.
    **Combat is blocked by construction**: the region panel's point-rectangle
    hit test is called only from the touch path and the keyboard resolves grid
    coordinates only (`hg/HG.a(int,boolean)` → `s.a(II)Z`), so the "dispatch"
    button cannot be pressed without a touch; the campaign's first level also
    has no combat objective.
  * UC 浏览器 — the controlled chain reaches the URL editor and the real
    homepage renders, but typing into **UC's own self-drawn address bar** is
    still not shown to work: the runtime's IME bridge covers MIDP
    `TextBox`/`TextField` only (`src/midp/nj_lib_lcdui.c:8511-8566`), and UC's
    own classes never call `getKeyChar` (no reference in the unpacked classes),
    so they read raw key codes instead. The runtime now **can** hand a typed
    character to a Canvas (`Displayable.getKeyChar()`, plus a key press that
    carries the character), which is what such an editor needs, but whether UC
    renders it has not been run yet. The crash that used to happen while
    typing is fixed.
  * 远古帝国2 — **re-checked 2026-10-29, the "freezes after frame 44" reading no
    longer reproduces** on the current build.  A cold start with repeated `fire`
    reaches the mission dialogue and the village, and a 1700-frame replay with
    held direction keys keeps changing the picture (held `up`/`down`/`right`
    each move it, 146 distinct colours around the village, no uncaught
    exception); `--dump-organised` frame sampling shows 0 changed pixels only
    after the last input at frame 1600, i.e. while waiting for a key.  Unit
    movement and combat themselves remain unverified.  Evidence:
    `.local-tools/debug-runs/ancient-freeze-20261029/`.
