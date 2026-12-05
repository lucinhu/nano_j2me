# Resident HD mirror: FSR2 requests must not remove the export hook

Round 0.5.66 fixes the report "Vulkan + FSR2 both on and the 3D scene
disappears" (Redmi Note 12 Turbo, Adreno 725, Android 15; reproduced with
`孤岛余生2时间之谜`, also seen in Minecraft J2ME; `3D拉力赛` unaffected).

## Defect

`nj_midp_hd_target()` installed the resident export hook only when the
render quality asked for no FSR2:

```c
e->mirror.sync = vm->port && !vm->render_quality.fsr2 ? vm->port->hd_mirror_sync : NULL;
```

The reasoning was "FSR2 renders the HD target on the CPU (temporal mesh walk),
so a GPU resident copy must not take part".  But FSR2 is a request, not a
promise.  `m3g_temporal_bind()` falls back whenever:

- `nj_fsr2_create()` fails - no Vulkan 1.2 compute device (many Adreno
  drivers report 1.1), or the mirror dimension exceeds FSR2's 3x per-axis
  envelope (3x render scale + 4 samples = 6x), or
- the mesh does not satisfy the temporal capture rules and the GPU resident
  path draws it instead.

With `sync == NULL` the resident backend drew the 3D scene into its mirror and
never exported it; `hd_present_frame()` presented the stale CPU copy, so only
the 2D layers (HUD, portraits, dialogue) appeared, on a flat clear colour.

## Fix

- `nj_render_mirror` gains `cpu_final` ("the target holds the final,
  CPU-authored copy of the frame").  `hd_bind()` initialises it to 0.
- `nj_midp_hd_target()` always installs `hd_mirror_sync`.  The presenter
  decides with `cpu_final` whether exporting is safe:
  `hd_present_frame()` skips the export when it is set.
- The M3G raster paths mark their frames: `jr_hd_mesh()` clears the flag at the
  start of every mesh pass (a GPU batch is authoritative again), then sets it
  after the temporal CPU walk and after the software fallback's
  `jr_draw_walk()`; `jr_sprite()` sets it after its two CPU triangles.
  `jr_hd_sync()` returns early on a CPU-final frame instead of overwriting it.
- `tests/test_m3g_hd.c` pins both halves: a requested FSR2 capture keeps the
  export hook, a CPU-final frame is presented without an export, and a GPU
  frame is exported exactly once before presentation.

## Evidence

Desktop, `tests/games/孤岛余生2时间之谜汉化版_7371.jar` 240x320, 3x + four
samples, `--graphics vulkan --resident --fsr2 --run-frames 2400`:

| build | frame 2400 | flat clear-colour pixels |
| --- | --- | --- |
| 0.5.65 (HEAD) | `/tmp/p260/f02400.ppm` | 65.7 % of the frame `[52,58,22]` |
| fixed | `/tmp/p261/f02400.ppm` | full jungle scene |

The fixed frame differs from the defect by 454,233 pixels (mean 47.6); frames
300-2100 are byte-identical, and the non-resident path with `--fsr2` on/off is
identical at every dumped frame (0 changed pixels).

Device (Redmi Note 12 Turbo, Android 15, Adreno 725, system Vulkan 1.1):
`孤岛余生2` showed the flat green world before the fix and the full 3D scene
after it; `3D拉力赛` renders normally in both.  FSR2 cannot initialise on that
driver at all - the log prints one
`FSR2 unavailable for ...; drawing at native resolution` warning and the fixed
fallback draws through the resident path, which is exactly the path the old
code broke.

Suites: canonical ctest 228/228, software suite 218/218,
`tools/check_android_java.sh` 33/33, `tools/check_no_statics.sh` clean.
