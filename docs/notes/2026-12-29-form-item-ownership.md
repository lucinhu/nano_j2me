# 2026-12-29 Form item ownership

## Specification

MIDP `Form` (`javax.microedition.lcdui.Form`) allows an `Item` to belong to at
most one `Form`. From the JSR-118 Javadoc:

- `append(Item)`, `insert(int, Item)`, `set(int, Item)` and
  `Form(String, Item[])` throw `IllegalStateException` when the item is already
  owned by any Form, including the receiver. A null item throws
  `NullPointerException`; invalid indexes throw `IndexOutOfBoundsException`.
- Removing an item with `delete`/`deleteAll`, or replacing it with `set`, must
  end its ownership so it can be placed in another Form.
- The owner link is also what routes `Item.notifyStateChanged()` to the
  containing Form's `ItemStateListener`; a removed item must not keep
  notifying the old Form.

The contract was read from the official MIDP 2.0 Javadoc at
<https://docs.oracle.com/javame/config/cldc/ref-impl/midp2.0/jsr118/javax/microedition/lcdui/Form.html>.

## Defect

`src/midp/lcdui/screens.inc` kept `Item.itOwner` but never validated it:

- `form_add_item` (append/insert path) accepted an item already owned by a
  Form, so the same item could be placed in two Forms.
- `form_set` accepted an owned item and overwrote the previous item's link
  without clearing it.
- `form_delete` and `form_deleteAll` dropped items from the array but left
  `itOwner` pointing at the old Form, preventing re-use and keeping old
  listener notifications alive.
- A failed `Form(String, Item[])` constructor left items it had already added
  owned by the aborted Form.

## Fix

- Added `form_clear_item` to clear both `itOwner` and the cached `itGraphics`.
- `form_add_item` and `form_set` reject any item whose `itOwner` is non-null
  with `IllegalStateException`.
- `form_set` clears the replaced item, while `form_delete` and `form_deleteAll`
  clear each removed item.
- `form_init_items` calls `form_rollback_items` when construction fails (null
  element, externally owned item or duplicate in the array), clearing the
  owners of items it had added before reporting the exception.

## Verification

`tests/test_lcdui.c` adds an ownership block covering:

- append/insert/set of an owned item, whether owned by the same or another
  Form, throws `IllegalStateException`;
- `set` releases the old item for append into another Form;
- `delete` and `deleteAll` release items for re-append;
- failed `Form(String, Item[])` construction with an externally owned item or
  a duplicate detaches the free items while leaving the pre-existing owner
  intact.

Existing tests were adjusted so they no longer rely on the illegal
cross-Form reuse of `si`/`spacer`.

`test_lcdui` reports **12,483 assertions in each of three create/run/destroy
rounds, 0 failures**. Full build (136 targets) succeeds and
`ctest --test-dir build` reports **235/238**; the three failures are the
pre-existing unprovisioned `check_reference_frame*` tests. The ASan build of
`test_lcdui` passes, and the 119.jar headless 5-frame smoke run completes.
