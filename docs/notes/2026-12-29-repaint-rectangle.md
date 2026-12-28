# 2026-12-29 Canvas.repaint non-visible rectangle

## Specification

`javax.microedition.lcdui.Canvas.repaint(int x, int y, int width, int height)`
is a no-op when:

- the Canvas is not the current displayable,
- `width <= 0` or `height <= 0`, or
- the rectangle does not specify any visible region of the display.

## Defect

`c_repaint` in `src/midp/lcdui/canvas.inc` checked the first two conditions
but ignored `x` and `y` completely, so a positive rectangle lying wholly
outside the canvas still called `nj_midp_repaint()`. This runtime does not
track damage rectangles (each request paints the whole displayable), so x/y
were documented as unused; however the visibility intersection is still part
of the API contract and observably turned into a paint request.

## Fix

After the existing empty-size and current-displayable checks, `c_repaint`
now intersects the requested rectangle with the displayable size using a
64-bit sum guard:

```c
if (cw > 0 && ch > 0 &&
    (x >= cw || y >= ch ||
     (nj_s8)x + w <= 0 || (nj_s8)y + h <= 0)) {
    return NJ_OK;
}
```

Partially visible rectangles (including negative x/y) still request a
repaint. The width/height lookup only runs after the current-displayable
check, and falls back to the screen dimensions for an unshown canvas, as
`Displayable.getWidth()/getHeight()` already do.

## Verification

Added `test_repaint_rectangle` to `tests/test_display_serially.c` using the
headless port's asynchronous `repaint()` path:

- zero width and negative height leave `vm->repaint_pending == 0` and do not
  change the paint fixture's counter;
- rectangles starting at `x == width`, `y == height`, `x+w == 0` and
  `y+h == 0` are no-ops;
- a rectangle at `(-5, -5, 10, 10)` sets the pending flag and results in
  exactly one paint after the next frame.

`test_display_serially` reports 1,188 checks, 0 failures. The canvas/display
subset and the 119.jar headless smoke run remain green.
