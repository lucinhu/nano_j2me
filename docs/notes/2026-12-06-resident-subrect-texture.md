# Resident mode: sub-rectangle image draws indexed the compact texture block

Round 0.5.68 fixes 2D sub-rectangle image draws on the resident mirror.

## Defect

`nj_vk_renderer_mirror_texture()` (`src/port/vulkan/tri_draw.inc`) stages only
the requested `sw x sh` source rectangle as a compact texel block, but the
material it pushed used the full source dimensions (`mat.width =
src->width`), and the quad's texture coordinates spanned
`[sx / width, (sx + sw) / width]`.  The fragment shader computes its texel index
as `uv * vec2(m.width, m.height)` (see `src/port/vulkan/tri.frag`), so for any
sub-rectangle the index ran past the compact block by `sx`, `sy` and the
difference in row pitch, reading neighbouring rows or past the range.  That is
undefined behaviour and showed up as garbage texels for clipped/sprite-sheet
draws, e.g. MIDP `drawRegion`.  Full-source draws (`sx = sy = 0`,
`sw x sh == full`) were correct, which is why this stayed hidden.

## Fix

The material describes the staged rectangle itself: `mat.width = sw`,
`mat.height = sh`, and texture coordinates span `[0, 1]`.  The shader's clamp
then confines nearest-neighbour sampling to the block.  `resident_image()`
always requests nearest filtering (208), so no partially covered filtered
neighbours are sampled.

## Evidence

`tests/test_gfx_vulkan.c`, `mirror_textures()`: a new sub-rectangle case stages
the 2x2 centre of a 4x4 source and scales it over the whole 64x64 mirror,
checking every pixel against the expected source cell.  With the old indexing
the test reports 4,096 mismatched pixels; with the fix 0.  The full
`test_gfx_vulkan` run (resident mirror, mirror regions, texture and triangle
list checks included) stays green.
