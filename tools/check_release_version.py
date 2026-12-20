#!/usr/bin/env python3
"""Check the shared release version string and the Android versionCode."""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def version_code(version: str) -> str:
    helper = ROOT / "tools" / "android_version_code.sh"
    result = subprocess.run(
        [
            "bash",
            "-c",
            '. "$1" && nj_android_version_code "$2"',
            "check_release_version",
            str(helper),
            version,
        ],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        raise RuntimeError(
            f"nj_android_version_code({version!r}) failed: "
            f"{result.stderr.strip() or f'exit {result.returncode}'}"
        )
    return result.stdout.strip()


def main() -> int:
    errors: list[str] = []

    match = re.search(
        r"^project\(nano_j2me VERSION ([0-9]+\.[0-9]+\.[0-9]+)\b",
        read("CMakeLists.txt"),
        re.MULTILINE,
    )
    if not match:
        print("CMakeLists.txt: cannot find the project version", file=sys.stderr)
        return 1
    version = match.group(1)
    major, minor, patch = version.split(".")

    header = read("include/nj2me/nj.h")
    for macro, expected in (
        ("NJ_VERSION_MAJOR", major),
        ("NJ_VERSION_MINOR", minor),
        ("NJ_VERSION_PATCH", patch),
        ("NJ_VERSION_STRING", version),
    ):
        found = re.search(rf'^#define {macro} "?([^"\s]+)"?$', header, re.MULTILINE)
        if not found or found.group(1) != expected:
            actual = found.group(1) if found else "missing"
            errors.append(
                f"include/nj2me/nj.h: {macro} is {actual}, expected {expected}"
            )

    info = read("src/port/libretro/nano_j2me_libretro.info")
    found = re.search(r'^display_version = "([^"]+)"$', info, re.MULTILINE)
    if not found or found.group(1) != version:
        actual = found.group(1) if found else "missing"
        errors.append(
            f"src/port/libretro/nano_j2me_libretro.info: "
            f"display_version is {actual}, expected {version}"
        )

    for script in (
        "tools/build_android_apk.sh",
        "tools/build_android_legacy.sh",
        "tools/build_android_apks.sh",
    ):
        text = read(script)
        if "android_version_code.sh" not in text or "nj_android_version_code" not in text:
            errors.append(
                f"{script}: does not use tools/android_version_code.sh"
            )

    for sample, expected in (("0.5.68", "568"), ("0.6.0", "600")):
        try:
            actual = version_code(sample)
        except RuntimeError as exc:
            errors.append(str(exc))
        else:
            if actual != expected:
                errors.append(
                    f"Android versionCode for {sample} is {actual}, expected {expected}"
                )

    try:
        current_code = int(version_code(version))
    except (RuntimeError, ValueError) as exc:
        errors.append(str(exc))
    else:
        # 568 was the last versionCode made by deleting the dots (0.5.68).
        # A release must not fall back to that scheme and appear as an upgrade.
        if current_code <= 568:
            errors.append(
                f"Android versionCode for {version} is {current_code}, "
                "which is not above 0.5.68's versionCode 568"
            )

    if errors:
        for error in errors:
            print(f"FAIL: {error}", file=sys.stderr)
        return 1

    print(f"release version {version}; Android versionCode {current_code}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
