# libretro/docs#1279 — 0.6.5 library page update

Current PR: https://github.com/libretro/docs/pull/1279
State: OPEN, mergeable status UNSTABLE while the docs checks are queued (checked 2027-01-01)
Title: `docs: update nano_j2me library page for 0.6.5`
Branch: `lucinhu/docs:update-nano_j2me-0.6.5` @ `d1115143d2983fb214936daba3eaf13092494c9a`
Base: `libretro/docs` master `6af93e1508a25f2b1ec3b6495250ec18682f7a96`
Patch: `docs/libretro/upstream/libretro-docs-nano_j2me.patch` (one file, 102 insertions, 12 deletions; updates `docs/library/nano_j2me.md`)
Related: [libretro/libretro-super#2314](https://github.com/libretro/libretro-super/pull/2314) (core info), [#2313](https://github.com/libretro/libretro-super/issues/2313) (buildbot/mirror onboarding)

## Body

Updates the live [nano_j2me manual](https://docs.libretro.com/library/nano_j2me/) from the initial v0.5.68 submission (#1239) to v0.6.5.

- document local JAD loading and descriptor rules
- document the network, Bluetooth, sensor and rumble options (all 23 core options are covered)
- document JSR-226 M2G/SVG support: SVG Tiny parsing and rendering, DOM/geometry, `<image>` resources and the SMIL animation subset, with current limitations
- update heap, save-state, multi-touch, fonts and compatibility notes
- update the front-matter description

Only `docs/library/nano_j2me.md` changes; the navigation, core-list, licences and see-also entries from #1239 remain unchanged.

Companion core info update: libretro/libretro-super#2314.
Buildbot/mirror onboarding request: #2313.

Validation: `tools/check_libretro_option_docs.py` reports all 23 core options documented, and the page matches the v0.6.5 core metadata and release notes.

## Validation

- The recorded base is [base/nano_j2me.md](base/nano_j2me.md) (SHA-256 `0a2aaaa498c6078ef693a424b7f01d13544d1b0e34ad78e88275f8763c5ef43a`); the update patch applies to `libretro/docs` master `6af93e15`.
- Applying the patch to that base reproduces the submitted page byte for byte.
- `mkdocs.yml`, `docs/guides/core-list.md`, `docs/development/licenses.md` and `docs/meta/see-also.md` still carry the entries merged in #1239, so this update does not change them.
- The docs CI jobs (`Build with mkdocs --strict`, `Spell Check with Typos`) were queued at the last check and need maintainer approval to run on the fork branch.

## Earlier PR: #1239 (merged 2026-12-19)

This record describes the original five-file addition. At that time the local patch added the page and all four index entries; the current patch updates only the page.

PR: https://github.com/libretro/docs/pull/1239
State: MERGED in `0707866c`, [published](https://docs.libretro.com/library/nano_j2me/)
Title: `docs: add nano_j2me (Mobile - J2ME)`
Branch: `lucinhu/docs:add-nano_j2me` @ `16971949af38fb3847682f42b5736211fb3bfe69`
Base: `libretro/docs` master `2ccb1c3311e8e49a57b71fec19c73f7e3af0b414` (rebased 2026-12-17)
Patch at that time: `docs/libretro/upstream/libretro-docs-nano_j2me.patch` (5 files, +306 lines; applied cleanly to the base)

### Body

Adds a library page for the **nano_j2me** core (a J2ME/MIDP-CLDC runtime for RetroArch) and lists it next to the existing J2ME cores.

Files changed (5 files):

- `docs/library/nano_j2me.md` — new page with `title`/`description` front matter, features, core options, save states, known runtime limitations and build notes.
- `mkdocs.yml` — `'Mobile - J2ME (nano_j2me)': 'library/nano_j2me.md'` in the `Mobile Emulation` nav group, after FreeJ2ME-Plus.
- `docs/guides/core-list.md` — row for the J2ME row group.
- `docs/development/licenses.md` — MIT / OFL-1.1 / Apache-2.0 split, matching the core's shipped notices.
- `docs/meta/see-also.md` — new `## J2ME` section listing FreeJ2ME, FreeJ2ME-Plus, nano_j2me and SquirrelJME.

The feature and limitation statements describe the current core (v0.5.68), including M3G software 3D, MIDI/MP3/AMR/WAV/ADPCM media, MPEG-4 Part 2 and H.263 video, manual save states, rewind sizing guidance, multi-touch pointer delivery, and cheat search over the exposed JVM arena. The page makes no determinism, netplay or runahead claim, and states that the exposed memory is a debugging window, not a save channel.

Companion `.info` PR: libretro/libretro-super#2204.

Validation:

- Rebased onto current `libretro/docs` master (`2ccb1c33`).
- `mkdocs build --strict` passes locally with the page and index updates applied.
- No relative Markdown links; the offline submission validator checks the five-file set and front matter.

### Validation

- The patch applies cleanly to `libretro/docs` master `2ccb1c33`; the page copy in `docs/libretro/upstream/nano_j2me.md` matches the file in the PR branch.
- `mkdocs build --strict` passes locally with the page and index updates applied.
- No relative Markdown links; the offline submission validator checks the five-file set, front matter and patched site build.
- Both PR runs expired while awaiting approval. The post-merge build and
  deployment succeeded. See the [workflow links](../../LIBRETRO_SUBMISSION.md#upstream-status-2026-12-20).

### Checklist

- [x] page added under `docs/library/` with `title`/`description` front matter
- [x] `mkdocs.yml` nav entry in the right group
- [x] `core-list.md` row added
- [x] `licenses.md` row added
- [x] `see-also.md` entry added
- [x] `mkdocs build --strict` passes locally with the patch applied
- [x] branch rebased and PR body updated
- [x] upstream merge and Pages deployment
