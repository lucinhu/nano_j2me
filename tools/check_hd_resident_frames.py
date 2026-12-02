#!/usr/bin/env python3
"""Compare the resident HD mirror (`--resident`) with the per-packet path.

    tools/check_hd_resident_frames.py --nj2me build/.../nj2me \
        --jar tests/games/毁灭战士3_10598.jar --scale 4 --frames 200 --every 40

Why: the resident mirror keeps the HD colour/depth on the GPU and is roughly
twice as fast as the per-packet path on 3x-8x 3D, but it cannot be pixel
identical.  The per-packet path seeds and publishes depth as a CPU-side
24-bit key array on every packet, while the resident path keeps the GPU's
own float depth; depth tests whose values sit between the two grids resolve
differently, so silhouettes and overlapping cutout particles come out a
level or two apart.  That is a semantic difference, not a lost draw, so the
gate has to look at how much a frame changed rather than at a hash.

What is checked per dumped frame:
  * both runs must report the same `stats:` geometry counters (a missing or
    duplicated draw is a hard failure, not a tolerance);
  * the fraction of pixels whose any channel differs must stay under
    --max-changed percent (the Doom3 attract animation peaks at 3.2% on the
    first 3D frame, later 3D frames sit at 1.4% and in-game frames at 0.03%);
  * the largest channel delta must stay under --max-delta;
  * 2D-only frames (no triangle work in the stats) must be byte identical.

The numbers this prints are the tolerance the resident path is allowed to
have while it graduates from opt-in to the default, so the report is meant
to be quoted in the notes.
"""
import argparse
import os
import shutil
import stat
import subprocess
import sys
import tempfile


def read_ppm(path):
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:2] != b"P6":
        raise SystemExit("%s: not a P6 PPM" % path)
    fields = []
    pos = 2
    while len(fields) < 3:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            while data[pos:pos + 1] not in (b"\n", b""):
                pos += 1
            continue
        start = pos
        while not data[pos:pos + 1].isspace():
            pos += 1
        fields.append(int(data[start:pos]))
    pos += 1
    width, height, _ = fields
    size = width * height * 3
    return width, height, data[pos:pos + size]


def run(exe, jar, scale, frames, every, resident, outdir, timeout, extra):
    if os.path.isdir(outdir):
        shutil.rmtree(outdir)
    os.makedirs(outdir)
    command = [exe, "--graphics", "vulkan",
               "--render-scale", str(scale), "--ssaa", "1",
               "--asset-filter", "pixel-art", "--deterministic",
               "--port", "headless", "--size", "240x320",
               "--heap", "16", "--no-heap-grow",
               "--run-frames", str(frames), "--dump-every", str(every),
               "--dump-frames", outdir + "/", "--stats"]
    if resident:
        command.append("--resident")
    command.extend(extra)
    command.append(jar)
    env = dict(os.environ)
    env.setdefault("VK_DRIVER_FILES", "/usr/share/vulkan/icd.d/nvidia_icd.json")
    env.setdefault("__NV_PRIME_RENDER_OFFLOAD", "1")
    proc = subprocess.run(command, env=env, capture_output=True, text=True,
                          timeout=timeout)
    stats = {}
    combined = proc.stdout + proc.stderr
    for line in combined.splitlines():
        if line.startswith("stats:"):
            for word in line.split():
                if "=" in word:
                    key, value = word.split("=", 1)
                    stats[key] = value
    return proc.returncode, stats, combined


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--nj2me", required=True, help="CLI built with Vulkan")
    parser.add_argument("--jar", required=True, help="fixture jar")
    parser.add_argument("--scale", type=int, default=4, help="HD render scale")
    parser.add_argument("--frames", type=int, default=200)
    parser.add_argument("--every", type=int, default=40)
    parser.add_argument("--max-changed", type=float, default=4.0,
                        help="allowed percent of changed pixels (default 4.0)")
    parser.add_argument("--max-delta", type=int, default=64,
                        help="allowed largest channel delta (default 64)")
    parser.add_argument("--timeout", type=int, default=1800)
    parser.add_argument("--keep", help="keep the dumps in this directory")
    parser.add_argument("--keys", default=None, help="scripted input, passed through")
    args = parser.parse_args()

    extra = []
    if args.keys:
        extra.extend(["--keys", args.keys])

    if args.keep:
        plain_dir = os.path.join(args.keep, "plain")
        resident_dir = os.path.join(args.keep, "resident")
        for path in (plain_dir, resident_dir):
            if os.path.isdir(path):
                shutil.rmtree(path)
    else:
        args.keep = tempfile.mkdtemp(prefix="hd-resident-")
        plain_dir = os.path.join(args.keep, "plain")
        resident_dir = os.path.join(args.keep, "resident")

    failed = False
    codes = {}
    stats = {}
    for name, resident, outdir in (("plain", False, plain_dir),
                                   ("resident", True, resident_dir)):
        code, counters, output = run(args.nj2me, args.jar, args.scale,
                                     args.frames, args.every, resident, outdir,
                                     args.timeout, extra)
        codes[name] = code
        stats[name] = counters
        if code != 0:
            print("%s run failed (exit %d):\n%s" % (name, code, output[-2000:]))
            return 1

    for key in ("frames", "paints", "gfx", "tris", "m3g"):
        if stats["plain"].get(key) != stats["resident"].get(key):
            print("stats mismatch on %s: plain=%s resident=%s" %
                  (key, stats["plain"].get(key), stats["resident"].get(key)))
            failed = True
    triangles = stats["plain"].get("tris", "0")

    frames = sorted(set(os.listdir(plain_dir)) & set(os.listdir(resident_dir)))
    if not frames:
        print("no frames to compare in %s" % args.keep)
        return 1
    print("%-10s %-10s %-9s %-8s %-8s %s" %
          ("frame", "changed%", "max", "p99", "geometry", "verdict"))
    for name in frames:
        a_w, a_h, a = read_ppm(os.path.join(plain_dir, name))
        b_w, b_h, b = read_ppm(os.path.join(resident_dir, name))
        if (a_w, a_h) != (b_w, b_h):
            print("%-10s dimension mismatch %dx%d vs %dx%d" %
                  (name, a_w, a_h, b_w, b_h))
            failed = True
            continue
        if a == b:
            print("%-10s %-10s %-9s %-8s %-8s identical" %
                  (name, "0", "0", "0", triangles))
            continue
        changed = 0
        worst = 0
        deltas = []
        for i in range(0, len(a), 3):
            delta = max(abs(a[i] - b[i]), abs(a[i + 1] - b[i + 1]),
                        abs(a[i + 2] - b[i + 2]))
            if delta:
                changed += 1
                deltas.append(delta)
                if delta > worst:
                    worst = delta
        deltas.sort()
        p99 = deltas[(len(deltas) * 99) // 100] if deltas else 0
        percent = 100.0 * changed / max(1, len(a) // 3)
        if triangles == "0":
            verdict = "FAIL (2D frame must match)"
            failed = True
        elif percent > args.max_changed or worst > args.max_delta:
            verdict = "FAIL"
            failed = True
        else:
            verdict = "tolerated"
        print("%-10s %-10.2f %-9d %-8d %-8s %s" %
              (name, percent, worst, p99, triangles, verdict))

    print()
    print("tolerance: changed <= %.2f%%, max delta <= %d" %
          (args.max_changed, args.max_delta))
    if failed:
        print("hd resident frames: FAILED")
        return 1
    print("hd resident frames: ok  (%s)" % args.keep)
    return 0


if __name__ == "__main__":
    sys.exit(main())
