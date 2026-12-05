# Resident mode: flush the CPU's dirty staging lines before the export copy

Round 0.5.68 fixes nondeterministic pixels in Vulkan resident mode.  The same
deterministic replay (`--deterministic`) produced different HD frames on two
runs of the same build.

## Defect

`--graphics vulkan --resident --render-scale 3`, `Doom3D`
(`tests/games/毁灭战士3_10598.jar`, 240x320) diverged between runs from frame
93 on: the first difference was 3 pixels at y=520, by frame 120 about 0.8-1 %
of the frame differed and the patches looked like television snow.  The guest
was deterministic (identical `--stats-every` counters), the software rasteriser
and the non-resident Vulkan path were byte-identical across runs, and isl2 in
resident mode was stable.  Only the resident mirror export varied.

## Root cause

`reserve_buffer()` gives `TRANSFER_DST` buffers `HOST_CACHED` (non-coherent)
memory - see the memory type choice in `src/port/vulkan/nj_gfx_vulkan.c`.  The
resident mirror's staging buffer doubles as the CPU surface: the 2D layers are
drawn into it directly, and `nj_vk_renderer_mirror_export()` /
`..._export_rect()` (`src/port/vulkan/tri_draw.inc`) copy the GPU result back
into the same range.

The export submitted `vkCmdCopyImageToBuffer` over the whole stage and then
called `vkInvalidateMappedMemoryRanges()` - but the dirty host lines written by
the CPU (2D drawing after the previous import) were never flushed.  Invalidating
a mapped range that contains host writes since the last flush is undefined;
the driver keeps the dirty lines, the CPU later writes them back and stale
pixels appear in the exported frame.  A poison experiment (fill the stage with
0xCD before the export) showed the device output only reaching the clean lines:
whole 64-byte cache lines stayed 0xCD after the export (40,202 of 43,200 lines
in the worst frame), i.e. the invalidate never touched them.

## Fix

`nj_vk_renderer_mirror_export()` and `nj_vk_renderer_mirror_export_rect()` flush
the staging buffer (`sync_buffer(r, &m->stage, 0)`) right before submitting the
copy, so the invalidate that follows the fence operates on clean lines only.
The buffer keeps its cached memory type.  Switching every mapped buffer to
coherent memory was measured as a fix but is 10-13x slower on the CPU side
(400 frames: user time 49-59 s vs 2.0-2.3 s), so it was rejected.

## Evidence

- Determinism: `Doom3D`, 3x resident, 400 frames, `--deterministic
  --dump-every 60`: before the fix the second run differed from the first at
  frames 120-360; after the fix three runs are byte-identical at frames 60,
  120, 180, 240, 300 and 360.
- The fixed frames are byte-identical to the coherent-memory variant of the
  same code, which is deterministic but too slow.
- `孤岛余生2时间之谜` 8x resident frame 2400 keeps the pre-fix checksum
  `4782cb1f0dfab9327e6e27d907fe26bd` (regression: no change to correct output).
- Performance A/B (Doom3D 400 frames: head vs fixed): real 3.80/4.03/4.10 s vs
  3.91/3.74/3.93 s, user 2.02-2.25 s vs 2.07-2.15 s - the extra flush is not
  measurable.
- Suites: canonical 229/229, software 218/218, `tools/check_android_java.sh`
  33/33, `tools/check_no_statics.sh` clean.

## The journal path had the same bug

The multi-packet journal (`NJ_VK_SESSION=1`) was also found to be
non-deterministic in the 8x verification runs of 0.5.64-0.5.67: three runs of
`Doom3D`, 8x, 400 frames, `--deterministic --dump-every 60` produced different
checksums.  That is the same staging cache-maintenance bug through the journal
list import/export path.  With this fix the same three runs are byte-identical
at every dumped frame (frames 60-360), so the journal path no longer needs the
"unreproducible pixels" warning; it remains opt-in because it is slower than
the single-packet path.
