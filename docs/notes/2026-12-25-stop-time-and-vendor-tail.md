# StopTimeControl and the last vendor API tail (2026-12-25)

The 2026-12-25 corpus audits left two small, real API gaps after the scan fixes:
`javax.microedition.media.control.StopTimeControl` in `BallonHeadedBoy.jar`
and two vendor members — `com.vodafone.v10.sound.SoundPlayer.disposeTrack`
and `com.mot.iden.multimedia.Vibrator.vibratorOff`. All three are implemented
here. The class-level gaps that remain are much larger modules, listed at the
bottom.

## JSR 135 StopTimeControl

`StopTimeControl` is a property of the Player, not of a media type, so every
Player now exposes one through `getControl("StopTimeControl")` and
`getControls()`. `getStopTime()` starts at `RESET` (`Long.MAX_VALUE`),
`setStopTime()` rejects negative times with `IllegalArgumentException`, and
`RESET` clears the schedule. When playback starts, seeks, or during the
media frame pump, the Player's position is read from the same clock as
`getMediaTime()` and compared with the stop time. Reaching it stops the
playing Player (state 300) and fires the `stopped` event, including on
platform-synthesized MIDI and PCM streams.

The Player gained one instance field (`pStopTime`), appended after all
pre-existing player fields. That is still an instance-layout change for
saved-state snapshots: snapshots containing a live Player from an older build
are refused. Method additions on `SoundPlayer` and `com.mot.iden.Vibrator`
stay compatible with older snapshots through the `legacy_method_prefix()`
entries in `src/core/nj_save.c` (saved 3→4 methods for SoundPlayer, saved
1→2 for the vibrator).

## Vendor tail

- `com.vodafone.v10.sound.SoundPlayer.disposeTrack(SoundTrack)` releases the
  sound track. Our `SoundTrack` is a plain value holder, so this is a no-op
  after validating the call; it lets games that explicitly dispose tracks run.
- `com.mot.iden.multimedia.Vibrator.vibratorOff()` is the counterpart to
  `vibrateFor(int)` and is a no-op when no vibrator is exposed.

## Verification and remaining gaps

- `tests/test_lib.c` covers `getStopTime`, setting/resetting, negative
  rejection, inclusion in `getControls()`, and stopping a playing Player when
  the media time passes a zero stop time. The video test now expects three
  controls (Volume, Video, StopTime).
- `tests/siemensdemo/SiemensDemo.java` covers `disposeTrack` and
  `vibratorOff`; the regenerated fixture passes `tools/check_siemens.sh`.
- `tests/test_lib`: 1865 passed, 0 failed. `tests/test_save`: 2669 checks,
  0 failures. `tools/api_audit.py`: all 982 reference members resolve. Full
  `ctest --test-dir build --output-on-failure -j4`: 235/235 passed.
- Re-running `tools/check_api_coverage.py` over the known corpus and the 1432
  extra2 JAR scan (`api-coverage-extra2.txt`) leaves only the 9 missing
  `com.vodafone.v10.graphics.j3d` classes referenced by `3DBoxing.jar` and the
  3 `javax.microedition.m2g.SVG*` classes referenced by the 119.jar game.
  Those need a real J3D/SVG engine rather than a name-only stub and were not
  implemented in this pass.
- `JWhizTrial.jar` is a Java SE/Swing program (`ClockBox extends
  javax.swing.JLabel`), so its `FileOutputStream(File)`, `Integer(String)`,
  `Thread.resume/stop/suspend` and `Vector.clone/toArray` references are not
  J2ME gaps and were not added.

## Update (same day): J3D implemented

The nine `com.vodafone.v10.graphics.j3d` classes referenced by `3DBoxing.jar`
were implemented after this note. `3DBoxing` now passes the corpus gate and
`tests/test_mascot.c` reports 333 checks with 0 failures; the remaining known
class gap from this pass is the three `javax.microedition.m2g.SVG*` classes.
See [the Vodafone J3D note](2026-12-25-vodafone-j3d.md).
