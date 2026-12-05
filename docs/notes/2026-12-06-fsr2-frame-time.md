# FSR2 on/off frame time at 2x (0.5.68 tree)

Date: 2026-12-06

## Method

`Doom3D` (`tests/games/毁灭战士3_10598.jar`), headless Vulkan port, 2x render
scale, `--deterministic --fps 0 --run-frames 300`, 720x960 logical output
(1440x1200 physical).  Each configuration ran three times interleaved on a
24-core workstation (load average 7 at the time, no other renderer running);
the table lists the range of wall time and the derived per-frame cost.

| configuration | wall time (300 frames) | per frame |
|---|---|---|
| single-packet 3D | 1.69-1.95 s | 5.6-6.5 ms |
| single-packet 3D + FSR2 | 3.51-3.79 s | 11.7-12.6 ms |
| resident mirror 3D | 1.79-1.94 s | 6.0-6.5 ms |
| resident mirror 3D + FSR2 | 4.30-4.95 s | 14.3-16.5 ms |

## Findings

- FSR2 costs about **6.1 ms/frame** at 2x.  A frame issues two dispatches (one
  per 3D bind/release pair), so ~3.0 ms per dispatch, which matches the GPU
  fence wait measured earlier (`ffxFsr2ContextDispatch` plus the synchronous
  fence).  The CPU bridge (colour conversion, depth/motion copy, R/B swap) is
  only ~0.7 ms/dispatch and not worth SIMD work.
- The resident mirror is neutral at 2x without FSR2 (6.0-6.5 vs 5.6-6.5 ms,
  inside noise) and costs ~+2.5 ms/frame with FSR2, because the temporal
  capture reads the resident colour/depth back through the mirror export.
- Reducing dispatch count by deferring each frame's first dispatch to the
  second was measured earlier and abandoned: `Graphics` calls between the two
  passes flush the HD target (`NJ_M3G_FLUSH_GFX`), so no two dispatches can be
  merged for this title without changing 2D/3D ordering semantics.
- Remaining lever would be to skip the dispatch when the temporal capture is
  bit-identical to the previous frame (static scenes), which needs a capture
  hash; it was not implemented in this round because the measured titles
  animate their 3D backgrounds between passes, leaving little hit rate.
