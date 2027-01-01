# Libretro submission bundle

Updated 2027-01-01. The [library page](https://docs.libretro.com/library/nano_j2me/)
and [core list](https://docs.libretro.com/guides/core-list/) are live. The
original [core info PR #2204](https://github.com/libretro/libretro-super/pull/2204)
and [page PR #1239](https://github.com/libretro/docs/pull/1239) were merged on
2026-12-24 and 2026-12-19. For v0.6.5,
[libretro-super #2314](https://github.com/libretro/libretro-super/pull/2314)
refreshes the metadata and
[libretro/docs #1279](https://github.com/libretro/docs/pull/1279) refreshes the
page; [libretro-super #2313](https://github.com/libretro/libretro-super/issues/2313)
requests buildbot/mirror onboarding. See the
[submission record](../../LIBRETRO_SUBMISSION.md#upstream-status-2027-01-01)
for the release comparison and Buildbot checks.

| Repository | Contents | Current update | Earlier merge |
| --- | --- | --- | --- |
| libretro/docs | The [prepared 0.6.5 page](nano_j2me.md); navigation, core list, licenses and related-core entries came from the merged page PR. The [update patch](libretro-docs-nano_j2me.patch) changes only the page. | [#1279](https://github.com/libretro/docs/pull/1279) | [#1239](PR-libretro-docs.md) |
| libretro/libretro-super | [Core information](nano_j2me_libretro.info) for `dist/info/`. The [update patch](libretro-super-nano_j2me-info.patch) changes only that file. | [#2314](https://github.com/libretro/libretro-super/pull/2314) | [#2204](PR-libretro-super.md) |

The snapshots describe v0.6.5: JSR-226 M2G/SVG, JAD loading, and the network,
Bluetooth, sensor and rumble options. Release packages use the metadata under
`src/port/libretro/`.

The [base](base/) directory records the merged upstream files that the update
patches apply to:

* [libretro-super master `961ab3c9`](https://github.com/libretro/libretro-super/blob/961ab3c9ba48f6783644a8663dcbdf3b005700ce/dist/info/nano_j2me_libretro.info)
  (`base/nano_j2me_libretro.info`, SHA-256
  `6d3affcd691aa1d0fa847a109b7b689c19e830c6b8d173217aa8bdd5325082f2`)
* [libretro/docs master `6af93e15`](https://github.com/libretro/docs/blob/6af93e1508a25f2b1ec3b6495250ec18682f7a96/docs/library/nano_j2me.md)
  (`base/nano_j2me.md`, SHA-256
  `0a2aaaa498c6078ef693a424b7f01d13544d1b0e34ad78e88275f8763c5ef43a`)

The patches are exact-index updates from these base files. When an upstream file
changes, refresh the base copy and regenerate the corresponding patch from the
PR branch before updating the submission record.

## Verification

Run from the core repository. The first command checks the tracked files and
applies both update patches to the recorded base. The second checks the supplied
working trees for merged files or a still-applicable update patch. It also
checks all four indexes when the library page is present.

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
