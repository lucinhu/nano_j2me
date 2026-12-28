# 2026-12-29 Item preferred size, Gauge labels, and Alert indicators

## Specification

- `Item.setLayout` must not change a preferred width/height that was locked
  with `setPreferredSize`; only `setPreferredSize(-1, ...)` unlocks a
  dimension.
- `Gauge` inherits `Item.getLabel()` / `setLabel()`; its constructor label
  must therefore be visible through `getLabel()`, and changes to the label
  must update the drawn gauge text.
- `Alert.setIndicator(Gauge)` accepts only a non-interactive Gauge that is not
  owned by another Form or Alert, has no Commands or ItemCommandListener, has
  no label, has both preferred dimensions unlocked, and has
  `LAYOUT_DEFAULT`. While used as an indicator, the application cannot call
  the restricted Item methods (`setLabel`, `setLayout`, `addCommand`,
  `setItemCommandListener`, `setDefaultCommand`, `setPreferredSize`); those
  calls throw `IllegalStateException`. The indicator also cannot be appended
  or set into a Form.

Sources: MIDP 2.0 `Item`, `Gauge`, and `Alert` Javadocs.

## Defects and fixes

- `item_setLayout` cleared `itPrefW` / `itPrefH` to `-1` on every call with a
  non-default layout. Removed that reset.
- `gauge_init` wrote the constructor label to `gaLabel`, while
  `Item.getLabel()` read `itLabel` and `Gauge.setLabel()` updated `itLabel`;
  consequently `getLabel()` returned null for a constructed Gauge and
  `gauge_njText()` showed a stale constructor label after `setLabel`. Gauge
  now stores/reads its label in `Item.itLabel` (the legacy `gaLabel` field
  remains declared for compatibility but is unused).
- Added `Item.itAlert` and enforced the Alert restrictions:
  `alert_setIndicator` validates all indicator rules and rejects violations
  with `IllegalArgumentException`, marks the accepted Gauge, and clears the
  mark when the indicator is removed or replaced. The restricted Item setters
  throw `IllegalStateException` while marked. `Form.append`/`Form.set` reject
  a Gauge that is currently an Alert indicator.
- At the time of this change, Item command bookkeeping only recorded the most
  recent command type (`itCmdType`); the indicator restriction therefore
  treated `itCmdType != -1` or a non-null default command as having a
  Command. A later fix in this same sweep tracks the full command list by
  identity: [Item commands](2026-12-29-item-commands.md).

## Verification

`test_alert_indicator_rules` covers:

- Gauge constructor and `setLabel` visibility through `getLabel()`;
- every locked Item setter throwing `IllegalStateException` on an indicator;
- indicator detachment releasing the lock;
- rejection (with `IllegalArgumentException`) of interactive, labelled,
  command-bearing, listener-bearing, sized, laid-out, Form-owned, and
  other-Alert-owned Gauge candidates.

`test_lcdui` reports **13,416 assertions per round, 0 failures** in three
create/run/destroy rounds. Full build, ASan `test_lcdui`, `ctest` (235/238
with the three known unprovisioned reference-frame tests), and the 119.jar
headless 5-frame smoke run pass.
