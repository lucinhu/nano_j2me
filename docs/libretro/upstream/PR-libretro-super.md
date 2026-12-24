# libretro/libretro-super#2204 — core information

PR: https://github.com/libretro/libretro-super/pull/2204
State: MERGED 2026-12-24T16:15:20Z (snapshot below from 2026-12-20)
Title: `info: add nano_j2me (Mobile - J2ME)`
Branch: `lucinhu/libretro-super:add-nano_j2me` @ `c79b6434902c4382f9bebac40ee465f249d7d48c`
Base: `libretro-super` master `93f0b2ea66d1a1ea335c18d6009245958cc3e4a0` (rebased 2026-12-17)
Patch: `docs/libretro/upstream/libretro-super-nano_j2me-info.patch` (adds exactly one file; applies cleanly to the base)

## Body updated 2026-12-20

Adds `dist/info/nano_j2me_libretro.info` for [nano_j2me](https://github.com/lucinhu/nano_j2me), a native C99 J2ME runtime for RetroArch. The core loads local MIDlet JARs without an external JVM or BIOS. This PR only adds the info file.

- [Library page](https://docs.libretro.com/library/nano_j2me/) and [core list](https://docs.libretro.com/guides/core-list/) are live following the merge of libretro/docs#1239.
- [Release v0.5.68](https://github.com/lucinhu/nano_j2me/releases/tag/v0.5.68) includes binaries for Linux, Windows and Android. All eight packaged info files match the proposed fields except for the `notes` wording, which now clarifies the frontend rewind buffer requirement. Save state support remains `basic`.
- The existing playlist database is `Mobile - J2ME`. The core is flagged experimental and uses core options v2. Licenses cover MIT code, OFL-1.1 font data and Apache-2.0 AMR data.

### Validation

- The patch applies cleanly to libretro-super master at `c1bf9485`. The file matches the [core source metadata](https://github.com/lucinhu/nano_j2me/blob/2a72740f44f269fd53cdd35972331d22db81e666/src/port/libretro/nano_j2me_libretro.info) byte for byte.
- A local Linux x86_64 release build with the [GitLab CI settings](https://github.com/lucinhu/nano_j2me/blob/2a72740f44f269fd53cdd35972331d22db81e666/.gitlab-ci.yml) produced `libretro/nano_j2me_libretro.so` and passed all 20 mock frontend checks.

### Buildbot integration

The source repository provides Linux, MinGW and Android CMake jobs with `CORENAME=nano_j2me` and `EXTRA_PATH=libretro`. Please review the info file and let me know if a separate mirror or buildbot registration request is needed for Core Downloader distribution.

## Checklist

- [x] `.info` file added under `dist/info/`
- [x] `corename`, `display_name`, `supported_extensions` (`jar`) set
- [x] `savestate`, `core_options`, `needs_fullpath` set truthfully
- [x] `license` matches the shipped notices
- [x] `database = "Mobile - J2ME"` matches `libretro-database`
- [x] no `.info` keys outside the conventional set
- [x] metadata reflects the current release (`0.5.68`)
- [x] branch rebased and PR body updated
- [x] maintainer review, CI checks and merge (merged 2026-12-24T16:15:20Z)
