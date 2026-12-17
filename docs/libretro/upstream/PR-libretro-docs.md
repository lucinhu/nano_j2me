# libretro/libretro/docs#1239 — library page

PR: https://github.com/libretro/libretro/docs/pull/1239
State: OPEN, MERGEABLE; GitHub reports `UNSTABLE` while the workflow runs on the head are `action_required` pending maintainer approval
Title: `docs: add nano_j2me (Mobile - J2ME)`
Branch: `lucinhu/docs:add-nano_j2me` @ `16971949af38fb3847682f42b5736211fb3bfe69`
Base: `libretro/docs` master `2ccb1c3311e8e49a57b71fec19c73f7e3af0b414` (rebased 2026-12-17)
Patch: `docs/libretro/upstream/libretro-docs-nano_j2me.patch` (5 files, +306 lines; applies cleanly to the base)

## Body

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

## Validation

- The patch applies cleanly to `libretro/docs` master `2ccb1c33`; the page copy in `docs/libretro/upstream/nano_j2me.md` matches the file in the PR branch.
- `mkdocs build --strict` passes locally with the page and index updates applied.
- No relative Markdown links; the offline submission validator checks the five-file set, front matter and patched site build.
- The Build Docs and Typos workflow runs on the current PR head are `action_required` pending maintainer approval; the fork account has only pull permission on `libretro/docs` and cannot approve them. No upstream merge or acceptance is claimed.

## Checklist

- [x] page added under `docs/library/` with `title`/`description` front matter
- [x] `mkdocs.yml` nav entry in the right group
- [x] `core-list.md` row added
- [x] `licenses.md` row added
- [x] `see-also.md` entry added
- [x] `mkdocs build --strict` passes locally with the patch applied
- [x] branch rebased and PR body updated
- [ ] maintainer approval of workflow runs and upstream `mkdocs build` CI
- [ ] upstream review and merge
