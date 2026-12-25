# Vendor APIs, engine gaps and the 808-title audit (2026-12-25)

This pass followed the corpus beyond linkage: titles that now loaded were
checked for vendor classes, API shapes and runtime assumptions that MIDP does
not define. FreeJ2ME-Plus and J2ME-Loader were read only as behaviour
references; the C implementation and stubs here are original and no reference
source was copied. The resulting runtime changes are in `5bf4822d`,
`8fe92cd7`, `5fb5f9d8`, `1510cd7c`, `132afcfb` and `1479178b`.

## 808-title audit

The fetched batch in `.local-tools/debug-runs/corpus-20261225-extra` was
scanned for missing classes, methods and fields into
`.local-tools/debug-runs/api-scan-20261225-extra-v2/rows.jsonl`:

* **808 rows, 0 linkage errors.**
* 9 rows end in an uncaught exception, 5 rows time out, and 5 rows carry
  escaped exceptions (45 escaped exceptions in total); the remaining 794 rows
  report none of those.
* The batch is a launch/linkage audit, not a compatibility sweep, and its
  rows are not part of the 404-title matrix.

An earlier 130-title probe had found the first concrete gaps:
`javax.microedition.lcdui.Image.createImageFromBitmap` (used by `Mil.jar`) and
`siemens_ui_create_rgb` treating a valid byte array as missing, which made
`Melons5` exit with `RuntimeException(createRGBImage)`. Both were fixed before
this batch; the precomputed-image ABI now keeps the Image class table in sync
with old snapshots through `legacy_method_prefix()` in `src/core/nj_save.c`.

The scan's residual failures were title runtime behavior or missing data, not
linkage: for example `FingerBowling2`, the Worms 2011/Reloaded variants,
`paperboy` and `playboy` have uncaught title-side exceptions, and five Worms
2011/Reloaded variants reach the timeout budget. Their rows are the evidence.

## Vendor families added

**Siemens `com.siemens.mp.*`** — the scan used the API surface file in
`.local-tools/debug-runs/api-scan-20261225/siemens_refs_full.txt`. The runtime
now carries the color-game layers/sprites/tiled layers and `GameCanvas`,
`ExtendedImage` (1 bpp and 2 bpp), `GraphicObject`/`GraphicObjectManager`,
`Melody`/`MelodyComposer`, `Vibrator`/`Sound`, `ui.Image`, `io.File`/
`Connection`/`ConnectionListener`, `gsm.SMS`, `misc` helpers and the media
wrappers (`Manager`, `Player`, `Controllable`, `Control`, `PlayerListener`,
`VolumeControl`, `MediaException`). The game/2D classes use the MIDP graphics
pipeline; audio goes through the MIDP media implementation; IO uses the port
file hooks. `ExtendedImage.setPixels` now matches the reference clipping and
ignores source bytes beyond the supplied array instead of rejecting them,
which is what `RaymanGolf` used.

`Image.createImageFromBitmap(byte[], int, int)` converts 1 bpp rows with
most-significant-bit-first packing, where a set bit is black and a clear bit is
white. The `siemens_ui_*` image constructors copy their pixel bytes into a
runtime bitmap, so the image survives the input array. These methods went into
the `javax` Image class table, and `NJ_C_SIUI` now inherits `NJ_C_IMAGE`.

**Vodafone `com.vodafone.v10.*`** — `DeviceControl` is a singleton available
through `getDefaultDeviceControl()`. Battery and field intensity return 100,
key state returns 0; `VIBRATION` calls the port vibration hook for 2000 ms and
returns success, `BACK_LIGHT`/`EIGHT_DIRECTIONS` return success, and an
unknown device raises `IllegalStateException`. Listener setters and
`com.vodafone.v10.sound` are accepted no-ops, because the runtime has no
Vodafone audio backend.

**RIM/BlackBerry `net.rim.device.api.system`** — `Application`,
`KeyListener`, `KeypadListener`, `TrackwheelListener` and
`GlobalEventListener` are present with their documented constants.
`Application.getApplication()` returns a singleton and `invokeLater(Runnable)`
runs the runnable directly on the VM thread, preserving ordering
synchronously; there is no separate RIM event thread. Listener registration is
accepted and MIDP still delivers input. This was triggered by
`DevilsAndDemons_BlackBerry8800_8320_500k_EN_1_0.jar`.

**Samsung `com.samsung.util.AudioClip`** — the class links and its
constructors and lifecycle methods are accepted. `isSupported()` answers true
and `isRunning()` false; play/pause/resume/stop/close produce no audio. This is
an explicit compatibility surface, not a claim that an audio device exists.

**Bluetooth** — `ServiceRecord.populateRecord(int[])` was the last vendor
member missing from `Allods_100__rus_.jar`. It inspects the supplied attribute
IDs and returns true when any requested ID already has a stored value; the
stub now declares `throws java.io.IOException` like the JSR-82 method. The
method is in `src/midp/nj_lib_bt.c`; `tests/test_bluetooth_property.c` checks
the invocation and descriptor.

## Engine fixes reached by the batch

* **Class table size.** `NJ_MAX_CLASSES` was 512 in
  `include/nj2me/nj_config.h`. A 235-class title plus the runtime's built-in
  classes exhausted it, and the loader reported `NoClassDefFoundError` for a
  class that was present in the JAR. The default is now 1024; ports can lower
  it at compile time.
* **Resource separators.** Titles pass `resource:dir\file` to
  `getResourceAsStream`; `src/core/nj_app.c` now normalizes `\` to `/` in both
  `nj_app_has_resource()` and `nj_app_resource()`, and keeps the literal path
  as a fallback.
* **Primitive array classes.** `String.toCharArray()`, `String.getBytes()` and
  similar helpers used to create arrays without a class, so a title storing
  one in a `Vector` and casting it back raised `ClassCastException`.
  `nj_array_new_of()` now gives runtime-created `[C`, `[B` and `[Z` arrays
  their array class (`tests/arrcls/ArrClsDemo.java`).
* **2 bpp Siemens images.** `com.siemens.mp.ui.Image` can create a 2 bpp
  transparent image; that marker now follows the image (`NJ_F_IMG_2BPP` in
  `src/midp/nj_midp.h`) so `ExtendedImage.getPixel`, `setPixel`, `getPixelBytes`
  and `setPixels` use the right packing.
* **Saved-state compatibility.** Appending `Image.createImageFromBitmap` made
  the Image method table grow from 15 to 16 entries. The saved class
  fingerprint accepts the old prefix through `legacy_method_prefix()`; the
  Image-specific allowance is asserted in `tests/test_save.c`.

## Verification

* Full `ctest --test-dir build --output-on-failure -j4`: **235/235** passed.
* `tools/check_siemens.sh`: PASS (Siemens layer/sprite/extended image/resource
  exercise, plus the added Vodafone/RIM fixture cases).
* `tools/check_arrcls.sh`: PASS.
* `tools/api_audit.py`: every one of the 982 reference members resolves.
* The 808-title scan: 808 rows, 0 linkage errors; the counts above.
* Title evidence from the scan includes clean rc 0 returns for the two
  `365BoardGames`/connect2media titles, `DevilsAndDemons_BlackBerry8800_8320_500k_EN_1_0.jar`
  and `Fantasy_Warriors_2_176x220.jar`.
