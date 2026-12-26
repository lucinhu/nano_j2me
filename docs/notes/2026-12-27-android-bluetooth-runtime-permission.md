# Android Bluetooth runtime permissions (2026-12-27)

## The gap

Android 12 split Bluetooth behind the runtime "Nearby devices" permission
group (`BLUETOOTH_CONNECT`, `BLUETOOTH_SCAN`, `BLUETOOTH_ADVERTISE`).  The
bridge deliberately never raised the prompt: on API 31+ a MIDlet that touched
`javax.bluetooth` got `BluetoothStateException` ("no radio") unless the user
had pre-granted the permissions with `adb shell pm grant`.  The API 36 smoke
in November recorded the `getBondedDevices()` `SecurityException` this caused
as the one report-only gap, and the bridge also tried to seed paired devices
from `init()` before any MIDlet had asked for Bluetooth, producing a
misleading startup warning.

## The fix

`PlatformBluetooth` now keeps a weak reference to the running `GameActivity`
(`init(Context, Activity)`, `attach(Activity)` and `detach(Activity)`) and
uses `Activity.requestPermissions()` the first time a MIDlet actually touches
the radio:

- `available()` calls `ensurePermission(BLUETOOTH_CONNECT)` before reading the
  adapter; `grantedScan()` asks for `BLUETOOTH_SCAN`; `setDiscoverable()` asks
  for `BLUETOOTH_ADVERTISE` before showing its platform dialog.  All three
  permissions live in the same Nearby devices group, so the first request asks
  for all outstanding members in one prompt.
- The VM runs on its own worker thread, so the request is posted through a
  main-looper `Handler`; the worker waits on `PERMISSION_LOCK`, separate from
  the discovery lock, for up to 60 seconds.  `GameActivity.onRequestPermissionsResult`
  and `detach()` wake the waiter.  The result is always re-read from
  `checkSelfPermission()`.
- A refusal or timeout returns the existing 0/no-radio path and is remembered
  for the current Activity so JSR 82 does not prompt again; a new Activity can
  ask again.  A MIDlet that never touches JSR 82 never reaches
  `ensurePermission()`, and an already-granted app never shows a dialog.
- `init()` no longer calls `seedBonded()` on API 31+ until
  `BLUETOOTH_CONNECT` is granted; `available()` seeds the paired-device table
  once the grant has landed.  Before API 31 everything is unchanged, and the
  legacy APK does not compile `PlatformBluetooth` at all.
- `AndroidManifest.xml` and `docs/PORTING.md` were updated to describe the
  prompt and the denied fallback.

## Verification

- `tools/check_android_java.sh`: all modern and legacy Java checks pass
  (`check_android_java: ok`).
- Built with
  `tools/build_android_apk.sh --abi x86_64 --out build/android-bt --gles2`
  (x86_64, NDK 30, API 21 family).  Installed on the API 36 x86_64 AVD
  `OpenHV_API36_googleapis` and tested with `tests/fixtures/btdemo.jar`:
  - Fresh install, Start: `GrantPermissionsActivity` shows the Nearby devices
    dialog; a clean logcat contains zero `paired devices could not be listed`
    warnings before the answer.
  - Allow: all three permissions become `granted=true`; BtDemo reports the
    adapter name/address/class, starts discoverability (after the platform's
    own confirmation dialog) and opens its RFCOMM server.
  - Force-stop and relaunch with the grants intact: `GameActivity` resumes
    directly with no `GrantPermissionsActivity`; only the separate
    discoverability confirmation appears.
  - Deny (`pm clear`, Start, "Don't allow"): permissions stay false, the log
    shows the `BLUETOOTH_CONNECT is not granted` fallback and
    `BluetoothStateException` / `BT done`, the app returns to `GameActivity`,
    and no socket call is made.
  - Non-Bluetooth `keysdemo.jar` on a cleared app: no permission prompt,
    `GameActivity` starts and the log shows `running KeysDemo`.
- Evidence: `.local-tools/debug-runs/android-bt-permission-20261227/final/`
  (`01-prompt*`, `02-discoverable*`, `03-granted*`, `04`/`05-denied*`,
  `06-nonbt*`, `07-regranted*`).  A clean logcat was captured with
  `adb logcat -c` before each scenario.
