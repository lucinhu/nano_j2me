#!/usr/bin/env bash
# Android versionCode helper sourced by the release scripts.
#
# Android compares versionCode as an integer.  Encode each version component
# in its own decimal lane so a new minor release is above every earlier patch:
# 0.5.68 -> 568, 0.6.0 -> 600.  Deleting the dots instead would turn 0.6.0
# into 60, which Android rejects as a downgrade from a 0.5.x build.
nj_android_version_code() {
    local version=${1:-} major minor patch

    if [[ ! $version =~ ^([0-9]+)\.([0-9]+)\.([0-9]+)$ ]]; then
        echo "invalid version '$version'; expected major.minor.patch" >&2
        return 2
    fi
    major=${BASH_REMATCH[1]}
    minor=${BASH_REMATCH[2]}
    patch=${BASH_REMATCH[3]}
    if (( 10#$minor >= 100 || 10#$patch >= 100 )); then
        echo "invalid version '$version'; minor and patch must be below 100" >&2
        return 2
    fi
    printf '%d\n' "$((10#$major * 10000 + 10#$minor * 100 + 10#$patch))"
}
