# 2026-12-29 Image.getRGB bounds, stride, and atomicity

## Specification

`Image.getRGB(int[] rgbData, int offset, int scanlength, int x, int y,
int width, int height)` requires:

- `x >= 0`, `y >= 0`, `x + width <= imageWidth`, and
  `y + height <= imageHeight`; otherwise it throws
  `IllegalArgumentException` (the source region is not clipped).
- If `width <= 0` or `height <= 0`, no exception is thrown and no pixels are
  copied (after the source-bound checks).
- `|scanlength| >= width`; otherwise it throws `IllegalArgumentException`.
- Negative `scanlength` is allowed and writes rows backwards in the array.
- The destination array must contain every row index; otherwise it throws
  `ArrayIndexOutOfBoundsException` **and leaves the array unchanged**.
- A null destination array throws `NullPointerException`.

## Defect and fix

The implementation previously clipped the requested source rectangle to the
image (clamping negative `x`/`y` and shrinking `width`/`height`), accepted any
`scanlength`, and started copying rows before detecting a destination
overflow. As a result, invalid `getRGB` calls silently returned partial or
misleading pixels, and an out-of-bounds copy could leave the destination
partially modified before throwing.

`img_getRGB` now:

1. rejects a null destination with `NullPointerException`;
2. checks the source rectangle in 64-bit arithmetic and throws
   `IllegalArgumentException` instead of clipping;
3. returns without copying when `width <= 0 || height <= 0`;
4. validates `|scanlength| >= width` using 64-bit arithmetic so `INT_MIN`
   does not overflow;
5. checks the complete destination span before writing anything, throwing
   `ArrayIndexOutOfBoundsException` with the array untouched;
6. supports negative scan lengths and full-width fast copies.

The test helper `img_pixel()` probes coordinates outside the image to mean
"nothing painted there"; it now filters out-of-range probes itself instead of
depending on the old clipping behaviour.

## Verification

`test_image_getrgb_rules()` covers negative strides, null arrays, clipping
coordinates, non-positive extents, invalid strides of both signs, atomic
destination-overflow failure, and sub-rectangles with non-zero offsets.
`test_lcdui` reports **14,631 assertions per round, 0 failures** over three
create/run/destroy rounds. Full build, ASan `test_lcdui`, `ctest` (235/238
with the three known unprovisioned `check_reference_frame*` failures) and the
119.jar headless 5-frame smoke run pass.
