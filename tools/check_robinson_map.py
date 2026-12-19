#!/usr/bin/env python3
"""Replay the locally supplied Robinson 702 JAR. Needs Pillow, NumPy and ~420 MiB of scratch space."""

import argparse
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image

from frame_health import FLICKER_BLOB, largest_blob


FIRST, LAST = 730, 1900  # opening dialogue and the movement tutorial have finished


def route():
    events = [(f, "fire") for f in (150, 235, 318, 380, 551, 630, 707)]
    events.extend([(490, "6:down"), (521, "6:up")])
    for i, key in enumerate(["8", "4", "6", "2", "down", "left", "right", "up"] * 3):
        start = 640 + i * 51
        events.extend([(start, key + ":down"), (start + 31, key + ":up")])
    return ",".join(f"{frame}:{action}" for frame, action in sorted(events))


def motion(center, neighbor):
    """The map scrolls by eight pixels per step. Match a sparse grid of terrain."""
    h, w = center.shape
    sample = center[8:-8:7, 8:-8:7]

    def score(offset):
        y, x = offset
        return np.count_nonzero(sample == neighbor[8+y:h-8+y:7, 8+x:w-8+x:7])

    return max(((0, 0), (8, 0), (-8, 0), (0, 8), (0, -8)), key=score)


def transient(left, center, right, previous, following):
    """Compare the same world pixels in three distinct frames, excluding newly exposed edges."""
    y0, x0 = previous
    y1, x1 = following
    top, bottom = max(0, -y0, -y1), center.shape[0] - max(0, y0, y1)
    lo, hi = max(0, -x0, -x1), center.shape[1] - max(0, x0, x1)
    a = left[top+y0:bottom+y0, lo+x0:hi+x0]
    b = center[top:bottom, lo:hi]
    c = right[top+y1:bottom+y1, lo+x1:hi+x1]
    return (a == c) & (a != b)


def check(folder):
    left = center = None
    previous = None
    changes = worst = 0
    directions = set()
    for i in range(FIRST, LAST + 1):
        with Image.open(folder / f"{i:05d}.ppm") as image:
            if image.size != (240, 320) or image.getpixel((35, 7))[1] < 150:
                raise RuntimeError(f"frame {i}: missing game HUD")
            # Exclude the status bar and action icons. Pack pixels for exact comparisons.
            right = np.asarray(image.convert("RGBA")).view(np.uint32)[24:296, :, 0]
        if center is not None and np.array_equal(center, right):
            continue  # repeated presentations can hide a one-update flash
        if np.unique(right).size < 150:
            raise RuntimeError(f"frame {i}: blank, incomplete or still in a dialogue")
        if center is not None:
            changes += 1
            following = motion(center, right)
            directions.add(following)
            if left is not None:
                mask = transient(left, center, right, previous, following)
                if np.count_nonzero(mask) > worst:
                    worst = max(worst, largest_blob(mask))
                    if worst >= FLICKER_BLOB:
                        raise RuntimeError(f"frame {center_index}: transient patch of {worst} pixels")
            previous = tuple(-v for v in following)
        left, center, center_index = center, right, i
    if changes < 100 or len(directions - {(0, 0)}) != 4:
        raise RuntimeError(f"insufficient map movement: {changes} changes, offsets {directions}")
    print(f"PASS: {LAST-FIRST+1} frames, {changes} changes, largest transient patch {worst} px")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("emulator", type=Path)
    parser.add_argument("jar", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="nj-robinson-") as tmp:
        folder = Path(tmp)
        (folder / "rms").mkdir()
        subprocess.run([str(args.emulator.resolve()), "--port", "headless", "--deterministic",
                        "--size", "240x320", "--heap", "10", "--fps", "30",
                        "--rms-dir", str(folder / "rms"), "--keys", route(),
                        "--run-frames", str(LAST), "--dump-frames", str(folder),
                        "--dump-every", "1", str(args.jar.resolve())], check=True, timeout=120)
        check(folder)


if __name__ == "__main__":
    main()
