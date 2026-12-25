# Extra2 corpus batch and three compatibility fixes (2026-12-25)

The `fetch_corpus.py` fetch into `.local-tools/debug-runs/corpus-20261225-extra2`
added 735 files. A launch scan covered the 717 lowercase `.jar` names; the
remaining 18 uppercase `.JAR` files were run directly afterwards. The fixes
below came from the failures in that batch.

## Scan totals

`api-scan-20261225-extra2/rows.jsonl` has 717 rows:

| Verdict | Rows |
|---|---:|
| `ok` | 690 |
| `failure` | 13 |
| `bad-jar` | 7 |
| `title-exception` | 3 |
| `timeout` | 2 |
| `title-exit` | 1 |
| `no-frame` | 1 |

`3D Boxing` is the only row with a linkage error
(`NoClassDefFoundError: com/vodafone/v10/graphics/j3d/Vector3D`); its own
classes do not bundle that class, so it is recorded as `title-exception`.
The missing Vodafone J3D classes were implemented later the same day, so
`3D Boxing` now runs; see [the J3D note](2026-12-25-vodafone-j3d.md).
The 18 uppercase files were run for 60 frames at 240x320: 17 exit 0 and
`FOWLING.JAR` reports that it is not a usable MIDlet suite. Neither pass
found a runtime API member missing.

## Fixed

1. **`Form(String, null Item[])` creates an empty form.**
   `src/midp/lcdui/screens.inc` raised `NullPointerException("items is null")`
   for a null array. JSR 118 and J2ME-Loader's `Form.java` make a null item
   array valid (it is documented there as the empty-form case); Pro Mahjong
   passes null. `tests/test_lcdui.c` now asserts the constructor succeeds with
   `size() == 0`.

2. **`DirectGraphics.getNativePixelFormat()` reports the display format.**
   It reported the internal ARGB8888 store of a mutable `Image`. Racing
   Rescue passes that value to the `short[]` `getPixels`/`drawPixels`
   overloads, which accept 444/555/565/4444/1555 and rejected 8888.
   `src/midp/lcdui/direct_graphics.inc` now reports the display surface's
   native format (RGB565 on the normal builds), matching what J2ME-Loader's
   `DirectGraphicsImp` exposes by default. `tests/test_directgraphics.c` and
   `tools/check_nokiademo.sh` assert 565 on RGB565 builds.

3. **Unparseable Nokia `Sound` data leaves the sound uninitialized.**
   Jungle Commando constructs a FORMAT_TONE `Sound` from resource text. The
   OTT bit reader silently returned zeros past the end of the payload, which
   built an empty MIDI stream and reported `SOUND_STOPPED` instead of leaving
   the object uninitialized. It now sets the parser's bad-data flag at EOF,
   and `nokia_snd_init_data()` closes any player, clears `_nj_data`, sets
   state 3 (`SOUND_UNINITIALIZED`) and returns normally instead of throwing
   `IllegalArgumentException`. Null data and unsupported format types still
   throw as before. `tests/test_nokia_sound.c` adds a garbage-payload
   regression; the valid Rayman 3 tone data and its listener test still pass.

## Verification

- Full build and `ctest --test-dir build --output-on-failure -j4`: **235/235**
  passed.
- 120-frame headless replays of `JungleCommando.jar`, `ProMahjong.jar` and
  `Racing Rescue.jar` from the extra2 fetch all exited 0 with non-zero paint
  counts and no thrown exception.
- `test_nokia_sound` (66 checks), `test_directgraphics`, `test_lcdui`,
  `check_nokiademo`, `test_siemens` pass.
- Full diagnostic evidence is under `.local-tools/debug-runs/` and
  `.local-tools/debug-runs/api-scan-20261225-extra2/` and is not committed.

The other scan failures stay title-side or known limitations: unsupported
240x320 resource lookups (AlphaMania family and CannonBalls), missing
`FullCn` hierarchy (3D Ferrari Experience; fixed by the
[FullCanvas override note](2026-12-26-fullcanvas-override.md)), missing
MIDlet classes or classes
not bundled with the title (Caveman, El Castigador, Gasol Allstar; 3D Boxing's
J3D classes were added afterwards),
invalid colours in Decathlon, SMS URLs in PoolTime, and timeouts in
MightySword/Galaxy Hero. None indicates a missing runtime API member.
