#!/bin/sh
# Simulate the recorded upstream base and the merged state offline.
set -eu
command -v git >/dev/null 2>&1 || exit 77
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
check=$root/tools/check_libretro_submission_bundle.sh
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT INT TERM
repo="$tmp/checkout with spaces"
git init -q "$repo"
cd "$repo"
mkdir -p docs/library docs/meta docs/guides docs/development dist/info
cp "$root/docs/libretro/upstream/base/nano_j2me.md" docs/library/
cp "$root/docs/libretro/upstream/base/nano_j2me_libretro.info" dist/info/
for file in mkdocs.yml docs/guides/core-list.md docs/meta/see-also.md; do
    echo 'library/nano_j2me.md' > "$file"
done
echo 'nano_j2me' > docs/development/licenses.md
git add .
git -c user.name=Test -c user.email=test@example.invalid -c commit.gpgsign=false commit -qm 'Libretro base before the 0.6.5 update'
printf 'local edit\n' >> mkdocs.yml
echo keep > untracked
git status --porcelain > "$tmp/before"
"$check" --source-only --super-clone "$repo" --docs-clone "$repo" --apply-clones
git status --porcelain > "$tmp/after"
cmp "$tmp/before" "$tmp/after"
grep -qx 'local edit' mkdocs.yml
grep -qx keep untracked
cmp "$root/docs/libretro/upstream/base/nano_j2me.md" docs/library/nano_j2me.md
cmp "$root/docs/libretro/upstream/base/nano_j2me_libretro.info" dist/info/nano_j2me_libretro.info

# The merged files must also pass without using the update patches.
git checkout -- mkdocs.yml
rm untracked
cp "$root/docs/libretro/upstream/nano_j2me.md" docs/library/
cp "$root/docs/libretro/upstream/nano_j2me_libretro.info" dist/info/
git -c user.name=Test -c user.email=test@example.invalid -c commit.gpgsign=false commit -qam 'Merged libretro update'
"$check" --source-only --super-clone "$repo" --docs-clone "$repo"

# A modified page with no applicable patch must fail in dry-run mode.
echo stale >> docs/library/nano_j2me.md
if "$check" --source-only --docs-clone "$repo" > "$tmp/result"; then exit 1; fi
grep -q 'FAIL docs update patch applies to the clone (dry run)' "$tmp/result"
cp "$root/docs/libretro/upstream/nano_j2me.md" docs/library/

# A missing index entry must still fail when the snapshot file matches.
echo unrelated > docs/meta/see-also.md
if "$check" --source-only --docs-clone "$repo" > "$tmp/result"; then exit 1; fi
grep -q 'FAIL see-also' "$tmp/result"
