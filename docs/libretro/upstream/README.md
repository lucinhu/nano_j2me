# Upstream submission bundle (PRs opened 2026-11-16; refreshed 2026-12-17)

The project author authorized libretro upstream submission on 2026-11-16, and
the prepared bundles were opened as pull requests from forks. Both remain open;
neither is merged:

* `libretro/libretro-super#2204` — `info: add nano_j2me (Mobile - J2ME)`
  (branch `add-nano_j2me` in `lucinhu/libretro-super`, commit `c79b6434902c4382f9bebac40ee465f249d7d48c`;
  base `libretro-super` master `93f0b2ea66d1a1ea335c18d6009245958cc3e4a0`;
  current 0.5.68 metadata; OPEN, MERGEABLE/CLEAN)
* `libretro/docs#1239` — `docs: add nano_j2me (Mobile - J2ME)`
  (branch `add-nano_j2me` in `lucinhu/docs`, commit `16971949af38fb3847682f42b5736211fb3bfe69`;
  base `libretro/docs` master `2ccb1c3311e8e49a57b71fec19c73f7e3af0b414`;
  OPEN, MERGEABLE; GitHub reports UNSTABLE while the workflow runs on the head
  are `action_required` pending maintainer approval)

Both patches in this directory were regenerated from the current PR branch
heads on 2026-12-17 and apply cleanly to the bases above. The `.info` in this
directory is byte-identical to `src/port/libretro/nano_j2me_libretro.info`,
and the docs page copy matches the page in PR #1239.

The bundle was originally prepared 2026-11-15. Its exact-index patches have
been refreshed as the upstream repositories and metadata evolved; the current
baselines are the two master commits listed above.

Re-check the whole bundle offline (including clean-clone apply and a docs
site build when you point it at scratch clones):

```sh
tools/check_libretro_submission_bundle.sh \
  --super-clone /path/to/libretro-super --docs-clone /path/to/libretro-docs \
  --apply-clones --mkdocs /path/to/mkdocs
```

It also runs without clones and is registered as the
`check_libretro_submission_bundle` CTest case.

## 1. `libretro/libretro-super`

Apply the prepared patch (adds exactly one file), or copy it by hand:

```
git apply libretro-super-nano_j2me-info.patch
# equivalent to:
nano_j2me_libretro.info  ->  dist/info/nano_j2me_libretro.info
```

The copy in this directory is byte-identical to
`src/port/libretro/nano_j2me_libretro.info`
(SHA-256 `6d3affcd691aa1d0fa847a109b7b689c19e830c6b8d173217aa8bdd5325082f2`, version 0.5.68).
The open PR title is `info: add nano_j2me (Mobile - J2ME)`; its branch,
current body text and checklist are in
[`PR-libretro-super.md`](PR-libretro-super.md).

## 2. `libretro/libretro/docs`

Apply the prepared patch, which adds the page and every index update in one
diff (5 files, +306 lines):

```
git apply libretro-docs-nano_j2me.patch
```

By hand, copy the page and update the four indexes (all paths relative to the
docs repository root):

```
nano_j2me.md  ->  docs/library/nano_j2me.md
```

- `mkdocs.yml`: add one nav entry in the library section, alphabetically with
  the other `Mobile - ...` pages:
  `'Mobile - J2ME (nano_j2me)': 'library/nano_j2me.md'`
- `docs/guides/core-list.md`: add a row for
  `Mobile - J2ME (nano_j2me)` like the neighbouring emulator entries.
- `docs/development/licenses.md`: add a `nano_j2me` entry describing
  `MIT` runtime code, `Apache-2.0` built-in AMR numeric data and
  `OFL-1.1` bundled font data (see the `.info` `license` field).
- `docs/meta/see-also.md`: the patch adds a `## J2ME` section listing
  FreeJ2ME, FreeJ2ME-Plus, nano_j2me and SquirrelJME as related cores.
- BIOS, softpatching, RetroAchievements pages: not applicable (core declares
  none of these).

Validate in the docs checkout:

```sh
python3 -m pip install -r docs/requirements.txt
mkdocs build
```

The open PR title is `docs: add nano_j2me (Mobile - J2ME)`. Its branch,
current body text and checklist are in
[`PR-libretro-docs.md`](PR-libretro-docs.md).

## 3. Core repository

The root `.gitlab-ci.yml` is already committed here and extends the upstream
CI templates. Registration of the repository/mirror with the libretro buildbot,
pipeline execution and artifact collection are maintainer actions; provide the
repository URL, core identifier `nano_j2me`, artifact subdirectory `libretro`,
desired jobs and the validation record when contacting them.

## What remains manual

- Answering upstream review comments and merging the two open PRs.
- A libretro maintainer approving the `libretro/docs` workflow runs; the fork
  account has only pull permission on `libretro/docs` and cannot approve them.
- Future metadata/page refreshes: regenerate patches from the PR heads and
  update the recorded bases and `.info` hash in this bundle.
- Optional retroarch-assets icons and libretro-database metadata improvements.
- Acceptance, platform selection and release timing are upstream decisions.
