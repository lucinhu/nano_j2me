# Built-in BMP and the rest of FileConnection (2026-12-25)

This pass started from a corpus-wide audit for missing or differently
implemented APIs.  All 404 collected titles were replayed; no
`NoClassDefFoundError`/`NoSuchMethodError` was thrown.  The findings below were
the two concrete gaps reached from that audit (a game shipping a BMP named
`mt.png`, and the FileConnection methods that the old docs deliberately left
out).

## FileConnection (JSR 75)

The official JSR 75 `FileConnection` javadoc was re-read instead of relying on
the old notes.  It corrects two things recorded in the earlier audit:

* `truncate(byteOffset)` says that when the offset is **at or beyond the current
  file size**, the method returns without changing the file.  Only a negative
  offset raises `IllegalArgumentException`.  The existing no-op/never-extend
  behaviour was already correct; the older docs claiming JSR 75 asked for
  `IllegalArgumentException` for a larger length were wrong and are annotated
  as corrected.
* `totalSize()`, `usedSize()` and `availableSize()` report volume bytes (or -1
  when the filesystem is inaccessible); `directorySize(boolean)` returns -1 for
  a missing target and throws `IOException` only when the target is a file.

Implemented in `src/midp/nj_lib_fc.c`:

* `isOpen()`, appended `totalSize()` and `usedSize()` after the existing 29
  methods, so `fc_methods` now has 32.  The volume queries share one
  `statvfs()`/legacy-`statfs()` helper with `availableSize()`; `usedSize` is
  total minus free.  Each returns -1 for a missing/inaccessible target and
  keeps the closed and WRITE-only exceptions.
* `setFileConnection()`: changes the connection to an existing child of the
  current directory or to its parent (`..`), refuses names with path
  separators/colon/backslash and traversal above the sandbox root, and requires
  the current connection to be an existing directory.
* `setReadable()`/`setWritable()` apply `chmod` on hosts with libc/POSIX; hosts
  without the attribute accept the call as a no-op.  `setHidden()` is accepted
  and ignored and `isHidden()` answers false, as JSR 75 allows where no hidden
  attribute exists.
* `directorySize(boolean)` returns -1 for missing/ unresolvable targets as the
  javadoc specifies; a file still throws `IOException`.

Saved-state migration: the three new methods are a suffix, so
`src/core/nj_save.c` now has `legacy_method_prefix()`, which accepts the old
29-method FileConnection layout when hashing the saved class against the
current 32.  The earlier `directorySize` insertion (28 -> 29) was in the middle
of the table and has no migration; 28-method snapshots still refuse.

Tests: `tests/fsdemo/FsDemo.java` covers `isOpen`, the volume queries,
`setFileConnection` (child, `..`, refusal cases) and the permission setters;
`tests/test_fs.c` asserts those answers.  It now performs **194 checks, 0
failures**.  `tests/test_save.c` gains a FileConnection snapshot loop (saved 29
accepted, saved 28 refused) and passes.  The test capture buffer in
`test_fs.c` was enlarged from 8192 to 32768 bytes for the extra output.

## Built-in BMP decoder

`歪歪隋唐英雄传_11206.jar` stores `/mt.png` as a 58-byte, 1x1 24-bit BMP
(`BM`, 54-byte header + BGR pixel), which previously produced the actionable
"no BMP decoder" refusal and was caught by the title.  A built-in decoder is
now `src/gfx/nj_bmp.c`, enabled by default with `NJ_ENABLE_BMP=1` in
`CMakeLists.txt`, `cmake/NjEspSources.cmake` and `include/nj2me/nj_config.h`,
and registered in `src/gfx/nj_codec.c` at `NJ_CODEC_PRIO_BUILTIN`; when cut,
the existing unavailable provider stays at `NJ_CODEC_PRIO_FALLBACK`.

It decodes BITMAPCOREHEADER and BITMAPINFOHEADER/V4/V5, bottom-up and
top-down, uncompressed 1/4/8/16/24/32 bpp, palette and `BI_BITFIELDS` masks
(including embedded V4/V5 masks and alpha), RLE8/RLE4 with absolute/delta runs,
and mask alpha for 32-bit and `BC_ALPHABITFIELDS`; output is ARGB8888.  It
checks every offset/stride/run against the input bounds, limits images to
4096x4096 pixels, and reports malformed data instead of reading out of bounds.
Profiles/gamma are ignored (nothing in MIDP exposes them).  Documentation in
`docs/COMPATIBILITY.md`, `docs/PORTING.md`, `docs/FOOTPRINT.md` and the Android
provider comments now reflects the built-in decoder; `tests/test_bmp.c` holds
197 checks and `cmake/tests/Formats.cmake` runs it.

Verification:

* `./build/test_bmp`: 197 checks, 0 failures.
* `./build/test_fs tests/fixtures/fsdemo.jar`: 194 checks, 0 failures.
* `./build/test_save`: pass; full `ctest --test-dir build --output-on-failure
  -j4`: **235/235** passed.
* `tools/run_game_corpus.sh --dir /tmp/bmp-target` on `歪歪隋唐英雄传_11206`
  with `NJ_FRAMES=400`: PASS (176x208, static picture, 4 colours, 1604
  changed pixels in the settled frame).
* `tools/make_platformimg_jar.sh` default desktop run now prints `pic.bmp OK`,
  `pic.webp FAILED` (unrecognised format), `pic.png OK`, `tone.mp3 OK`,
  `tone.amr OK`; the PORTING.md example was updated to that and to
  `IllegalArgumentException` for the MIDlet-visible refusal.
* A separate host build configured with `-DNJ_ENABLE_BMP=0` compiled and ran
  the same fixture: `pic.bmp` now reports `this runtime has no BMP decoder`
  while PNG, MP3 and AMR stay OK; the other four assets and the runtime exit
  are unchanged.
* `tools/build_android.sh` and `tools/build_android_apk.sh` accept `--no-bmp`
  (the former already compiled the source via its wildcard and enabled BMP by
  the config default).  The Android build was not rerun here; the device
  `install_codecs` path is unchanged and priority -1 now fills BMP only when
  `NJ_ENABLE_BMP=0` (and still fills WebP).  `tests/fixtures/fsdemo.jar` and
  `platformdemo.jar` are ignored build products regenerated by their scripts.

Remaining / follow-ups: the Android `PlatformImage` comment and docs now agree
with the built-in BMP; a device run of the `--no-bmp` fallback was not made in
this pass.  The corpus scan and `api_audit.py` otherwise found no missing core
members; the remaining title-side failures are missing resources or caught
HTTP/stream errors rather than absent API methods.
