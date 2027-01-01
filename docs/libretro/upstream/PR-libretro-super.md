# libretro/libretro-super#2314 — 0.6.5 core information

Current PR: https://github.com/libretro/libretro-super/pull/2314
State: OPEN, mergeable/CLEAN (checked 2027-01-01)
Title: `info: update nano_j2me to 0.6.5`
Branch: `lucinhu/libretro-super:update-nano_j2me-0.6.5` @ `1d5becbec3a440e3bb294c226e80363626dfebbd`
Base: `libretro-super` master `961ab3c9ba48f6783644a8663dcbdf3b005700ce`
Patch: `docs/libretro/upstream/libretro-super-nano_j2me-info.patch` (one file, 4 insertions, 4 deletions; updates `dist/info/nano_j2me_libretro.info`)
Related: [libretro/docs#1279](https://github.com/libretro/docs/pull/1279) (manual), [#2313](https://github.com/libretro/libretro-super/issues/2313) (buildbot/mirror onboarding)

## Body

Updates the nano_j2me core info for the v0.6.5 release:

- `display_version` 0.6.5
- `supported_extensions = "jar|jad"`
- refreshed description and notes for JAD loading, network/Bluetooth/sensor options, save states and rewind
- `libretro-super` core-info metadata stays byte-identical to `docs/libretro/upstream/nano_j2me_libretro.info` in the source tree

The earlier info PR #2204 and manual PR libretro/docs#1239 are merged. The manual page is now refreshed for v0.6.5 in libretro/docs#1279, and buildbot onboarding is tracked in #2313.

Metadata-only change; no recipes are added or changed.

## Validation

- The recorded base is [base/nano_j2me_libretro.info](base/nano_j2me_libretro.info) (SHA-256 `6d3affcd691aa1d0fa847a109b7b689c19e830c6b8d173217aa8bdd5325082f2`); the patch applies to `libretro-super` master `961ab3c9`.
- Applying the patch to that base reproduces the submitted `.info` byte for byte (SHA-256 `0f191fe26a85bbabb604fb512de85c703fef84c282e9ced5afd9f2bd39babd2f`).
- The validator checks `display_version = "0.6.5"` and `supported_extensions = "jar|jad"` in the patch and in the submitted copy.
- The root `.gitlab-ci.yml` declares the Linux, MinGW and Android templates; buildbot registration is requested separately in #2313.

## Earlier PR: #2204 (merged 2026-12-24)

This record describes the original addition. At that time `libretro-super-nano_j2me-info.patch` created the file; the current patch updates it to 0.6.5.

PR: https://github.com/libretro/libretro-super/pull/2204
State: MERGED 2026-12-24T16:15:20Z (snapshot below from 2026-12-20)
Title: `info: add nano_j2me (Mobile - J2ME)`
Branch: `lucinhu/libretro-super:add-nano_j2me` @ `c79b6434902c4382f9bebac40ee465f249d7d48c`
Base: `libretro-super` master `93f0b2ea66d1a1ea335c18d6009245958cc3e4a0` (rebased 2026-12-17)
Patch at that time: `docs/libretro/upstream/libretro-super-nano_j2me-info.patch` (added exactly one file; applied to the base)

### Body updated 2026-12-20

Adds `dist/info/nano_j2me_libretro.info` for [nano_j2me](https://github.com/lucinhu/nano_j2me), a native C99 J2ME runtime for RetroArch. The core loads local MIDlet JARs without an external JVM or BIOS. This PR only adds the info file.

- [Library page](https://docs.libretro.com/library/nano_j2me/) and [core list](https://docs.libretro.com/guides/core-list/) are live following the merge of libretro/docs#1239.
- [Release v0.5.68](https://github.com/lucinhu/nano_j2me/releases/tag/v0.5.68) includes binaries for Linux, Windows and Android. All eight packaged info files match the proposed fields except for the `notes` wording, which now clarifies the frontend rewind buffer requirement. Save state support remains `basic`.
- The existing playlist database is `Mobile - J2ME`. The core is flagged experimental and uses core options v2. Licenses cover MIT code, OFL-1.1 font data and Apache-2.0 AMR data.

#### Validation

- The patch applied cleanly to libretro-super master at `c1bf9485`. The file matched the [core source metadata](https://github.com/lucinhu/nano_j2me/blob/2a72740f44f269fd53cdd35972331d22db81e666/src/port/libretro/nano_j2me_libretro.info) byte for byte.
- A local Linux x86_64 release build with the [GitLab CI settings](https://github.com/lucinhu/nano_j2me/blob/2a72740f44f269fd53cdd35972331d22db81e666/.gitlab-ci.yml) produced `libretro/nano_j2me_libretro.so` and passed all 20 mock frontend checks.

#### Buildbot integration

The source repository provides Linux, MinGW and Android CMake jobs with `CORENAME=nano_j2me` and `EXTRA_PATH=libretro`. Please review the info file and let me know if a separate mirror or buildbot registration request is needed for Core Downloader distribution.

### Checklist

- [x] `.info` file added under `dist/info/`
- [x] `corename`, `display_name`, `supported_extensions` (`jar`) set
- [x] `savestate`, `core_options`, `needs_fullpath` set truthfully
- [x] `license` matches the shipped notices
- [x] `database = "Mobile - J2ME"` matches `libretro-database`
- [x] no `.info` keys outside the conventional set
- [x] metadata reflects the current release (`0.5.68`)
- [x] branch rebased and PR body updated
- [x] maintainer review, CI checks and merge (merged 2026-12-24T16:15:20Z)
