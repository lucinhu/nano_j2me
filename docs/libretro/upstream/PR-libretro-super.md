# libretro/libretro-super#2204 — core information

PR: https://github.com/libretro/libretro-super/pull/2204
State: OPEN, MERGEABLE/CLEAN
Title: `info: add nano_j2me (Mobile - J2ME)`
Branch: `lucinhu/libretro-super:add-nano_j2me` @ `c79b6434902c4382f9bebac40ee465f249d7d48c`
Base: `libretro-super` master `93f0b2ea66d1a1ea335c18d6009245958cc3e4a0` (rebased 2026-12-17)
Patch: `docs/libretro/upstream/libretro-super-nano_j2me-info.patch` (adds exactly one file; applies cleanly to the base)

## Body

Adds `dist/info/nano_j2me_libretro.info` for the nano_j2me core, a J2ME (MIDP/CLDC) runtime for RetroArch.

- Upstream source: https://github.com/lucinhu/nano_j2me
- Current release: v0.5.68
- Library page PR: libretro/libretro-docs#1239
- Platform database entry: `libretro-database` `dat/Mobile - J2ME.dat`; the `.info` uses `database = "Mobile - J2ME"`.
- License: MIT for the core, OFL-1.1 for embedded font data, Apache-2.0 for built-in AMR decoder data. `.info` field: `license = "MIT|OFL-1.1|Apache-2.0"`.
- Metadata reflects v0.5.68: `display_version = "0.5.68"`, `savestate = "true"` (`basic`), `core_options` v2, `is_experimental = "true"`.

The repository's root `.gitlab-ci.yml` extends the standard libretro-infrastructure CI templates (`linux-cmake.yml`, `windows-cmake-mingw.yml` and `android-cmake.yml`) with `CORENAME=nano_j2me` and `EXTRA_PATH=libretro`.

This branch is rebased onto current `libretro-super` master (`93f0b2ea`), and the added `.info` file matches the metadata in the current core source tree.

## Validation

- The patch adds only `dist/info/nano_j2me_libretro.info` and applies cleanly to `libretro-super` master `93f0b2ea`.
- The `.info` file in this directory and the PR branch is byte-identical to `src/port/libretro/nano_j2me_libretro.info` (SHA-256 `6d3affcd691aa1d0fa847a109b7b689c19e830c6b8d173217aa8bdd5325082f2`; `display_version = "0.5.68"`).
- The PR branch is rebased onto the current base and its body reflects the current metadata. Upstream review and merge remain pending.

## Checklist

- [x] `.info` file added under `dist/info/`
- [x] `corename`, `display_name`, `supported_extensions` (`jar`) set
- [x] `savestate`, `core_options`, `needs_fullpath` set truthfully
- [x] `license` matches the shipped notices
- [x] `database = "Mobile - J2ME"` matches `libretro-database`
- [x] no `.info` keys outside the conventional set
- [x] metadata reflects the current release (`0.5.68`)
- [x] branch rebased and PR body updated
- [ ] maintainer review, CI checks and merge
