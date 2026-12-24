# Libretro submission bundle

Updated 2026-12-25. The [library page](https://docs.libretro.com/library/nano_j2me/)
is live. [Core info #2204](https://github.com/libretro/libretro-super/pull/2204)
was merged on 2026-12-24; Core Downloader availability is not yet verified.
See the [submission record](../../LIBRETRO_SUBMISSION.md#upstream-status-2026-12-25)
for the release comparison and Buildbot checks.

| Repository | Contents | Record |
| --- | --- | --- |
| libretro/docs | The [prepared 0.6.3 page](nano_j2me.md), navigation, core list, licenses and related cores. The archived patch targets the pre-merge tree at `2ccb1c33`. | [#1239](PR-libretro-docs.md) |
| libretro/libretro-super | [Core information](nano_j2me_libretro.info) for `dist/info/`. The prepared patch applies to master `c1bf9485`; PR merged 2026-12-24. | [#2204](PR-libretro-super.md) |

The snapshots describe v0.6.3 and include the JAD, network, Bluetooth, sensor
and rumble options. Release packages use the metadata under
`src/port/libretro/`. The linked PR records describe the last state pushed
upstream; the fork branches and live library page still carry the v0.5.68
submission. Refresh these snapshots again when publishing the next release.

## Verification

Run from the core repository. The first command checks the tracked files.
The second checks the supplied working trees for merged files or applicable
patches. It also checks all four indexes when the library page is present.

```sh
tools/check_libretro_submission_bundle.sh --source-only
tools/check_libretro_submission_bundle.sh --source-only \
  --super-clone /path/to/libretro-super --docs-clone /path/to/docs
```

Add `--apply-clones --mkdocs /path/to/mkdocs` to build the site in a
temporary snapshot of the supplied HEADs. Use full offline clones for this
mode. The check leaves local edits and untracked files untouched.
Use `--dist /path/to/libretro-dist` to check all eight newly packaged cores
and require their metadata to match the source byte for byte.
