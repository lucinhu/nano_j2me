/*
 * nano_j2me - tests/test_gfx.c
 *
 * Assertion-based test for src/gfx/nj_gfx.c: exact pixels after fills, lines,
 * rectangle outlines, arcs and triangles; clip/translate interactions; all
 * eight Sprite transforms; alpha blending against hand-computed values; XOR;
 * image blits, ROPs and masks; a stride-padding guard band fed wildly
 * out-of-range coordinates; and a PPM dump of a demo scene for eyeballing.
 *
 * The six font entry points and nj_gfx_draw_text()/nj_gfx_draw_char() come
 * from tests/stub_font.c (throwaway; src/gfx/nj_font.c owns them for real).
 *
 * Build:
 *   gcc -std=c99 -Wall -Wextra -Werror -pedantic -Iinclude \
 *       -o /tmp/test_gfx tests/test_gfx.c src/gfx/nj_gfx.c tests/stub_font.c -lm
 * Run from the repository root so the demo is written to tests/out/.
 */
#include "nj2me/nj_gfx.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Tiny assertion harness                                              */
/* ------------------------------------------------------------------ */
typedef struct tctx {
    unsigned checks;
    unsigned fails;
} tctx;

static void t_check(tctx *t, int ok, const char *expr, int line)
{
    t->checks++;
    if (!ok) {
        t->fails++;
        printf("  FAIL (line %d): %s\n", line, expr);
    }
}

#define CHECK(t, cond) t_check((t), (cond) ? 1 : 0, #cond, __LINE__)

/* ------------------------------------------------------------------ */
/* Test surfaces: visible area + a sentinel-filled stride guard band    */
/* ------------------------------------------------------------------ */
#define SENTINEL 0xA5u

typedef struct tsurf {
    nj_surface s;
    nj_u1     *buf;
    int        bpp;
    int        pad;      /* guard-band bytes per row */
} tsurf;

static int fmt_bpp_of(int fmt)
{
    return fmt == NJ_PIXFMT_RGB565 ? 2 : (fmt == NJ_PIXFMT_RGB888 ? 3 : 4);
}

static void ts_init(tsurf *ts, int w, int h, int fmt, int pad, nj_u4 bg)
{
    size_t n;

    memset(ts, 0, sizeof *ts);
    ts->bpp = fmt_bpp_of(fmt);
    ts->pad = pad;
    ts->s.width = w;
    ts->s.height = h;
    ts->s.format = fmt;
    ts->s.stride = w * ts->bpp + pad;
    ts->s.bpp = 0;                        /* nj_gfx_init() must cache it */
    n = (size_t)ts->s.stride * (size_t)h;
    ts->buf = (nj_u1 *)malloc(n ? n : 1u);
    if (!ts->buf) {
        printf("out of memory\n");
        exit(2);
    }
    memset(ts->buf, SENTINEL, n);
    ts->s.pixels = ts->buf;
    nj_surface_fill(&ts->s, bg);
}

static void ts_free(tsurf *ts)
{
    free(ts->buf);
    ts->buf = NULL;
    ts->s.pixels = NULL;
}

/* Every padding byte still holds the sentinel. */
static int ts_pad_ok(const tsurf *ts)
{
    int x, y;

    for (y = 0; y < ts->s.height; y++) {
        const nj_u1 *p = ts->buf + (size_t)y * (size_t)ts->s.stride
                       + (size_t)ts->s.width * (size_t)ts->bpp;
        for (x = 0; x < ts->pad; x++) {
            if (p[x] != SENTINEL) {
                return 0;
            }
        }
    }
    return 1;
}

/* FNV-1a over the whole buffer, padding included. */
static unsigned long ts_checksum(const tsurf *ts)
{
    size_t n = (size_t)ts->s.stride * (size_t)ts->s.height;
    unsigned long h = 2166136261ul;
    size_t i;

    for (i = 0; i < n; i++) {
        h ^= (unsigned long)ts->buf[i];
        h = (h * 16777619ul) & 0xFFFFFFFFul;
    }
    return h;
}

/* Exact bitmap comparison: '#' = ink, '.' = background. */
static void check_bitmap(tctx *t, const tsurf *ts, const char *const *rows,
                         nj_u4 ink, nj_u4 bg, int line)
{
    int x, y, bad = 0;

    for (y = 0; y < ts->s.height && !bad; y++) {
        for (x = 0; x < ts->s.width; x++) {
            nj_u4 got = nj_surface_get(&ts->s, x, y);
            nj_u4 want = (rows[y][x] == '#') ? ink : bg;

            if (got != want) {
                printf("  line %d: pixel (%d,%d) = 0x%08lX want 0x%08lX\n",
                       line, x, y, (unsigned long)got, (unsigned long)want);
                bad = 1;
                break;
            }
        }
    }
    t->checks++;
    if (bad) {
        t->fails++;
    }
}

static void check_px(tctx *t, const tsurf *ts, int x, int y, nj_u4 want,
                     const char *what, int line)
{
    nj_u4 got = nj_surface_get(&ts->s, x, y);

    t->checks++;
    if (got != want) {
        t->fails++;
        printf("  line %d: %s: pixel (%d,%d) = 0x%08lX want 0x%08lX\n",
               line, what, x, y, (unsigned long)got, (unsigned long)want);
    }
}

#define PX(t, ts, x, y, want, what) check_px((t), (ts), (x), (y), (want), (what), __LINE__)

/* Fill the whole surface with `bg` again. */
static void ts_clear(tsurf *ts, nj_u4 bg)
{
    nj_surface_fill(&ts->s, bg);
}

/* ------------------------------------------------------------------ */
/* Colours (all round-trip exactly through RGB565)                     */
/* ------------------------------------------------------------------ */
#define C_BLACK 0xFF000000u
#define C_WHITE 0xFFFFFFFFu
#define C_RED   0xFFFF0000u
#define C_GREEN 0xFF00FF00u
#define C_BLUE  0xFF0000FFu

/* ================================================================== */
/* 1. Formats and surface helpers                                      */
/* ================================================================== */
static void test_formats(tctx *t)
{
    tsurf ts;

    printf("[1] formats, surface get/set/fill\n");

    CHECK(t, nj_surface_format_color(NJ_PIXFMT_RGB565, C_RED) == 0xF800u);
    CHECK(t, nj_surface_format_color(NJ_PIXFMT_RGB565, C_GREEN) == 0x07E0u);
    CHECK(t, nj_surface_format_color(NJ_PIXFMT_RGB565, C_BLUE) == 0x001Fu);
    CHECK(t, nj_surface_format_color(NJ_PIXFMT_RGB565, C_WHITE) == 0xFFFFu);
    CHECK(t, nj_surface_format_color(NJ_PIXFMT_RGB888, 0xFF123456u) == 0x00123456u);
    CHECK(t, nj_surface_format_color(NJ_PIXFMT_ARGB8888, 0x80123456u) == 0x80123456u);

    /* RGB565 readback is expanded and opaque. */
    ts_init(&ts, 4, 4, NJ_PIXFMT_RGB565, 6, C_BLACK);
    nj_surface_set(&ts.s, 1, 1, C_GREEN);
    PX(t, &ts, 1, 1, C_GREEN, "565 set/get round trip");
    PX(t, &ts, 0, 0, C_BLACK, "565 neighbour untouched");
    CHECK(t, nj_surface_get(&ts.s, -1, 0) == 0u);
    CHECK(t, nj_surface_get(&ts.s, 4, 0) == 0u);
    CHECK(t, nj_surface_get(&ts.s, 0, 4) == 0u);
    nj_surface_set(&ts.s, -1, 0, C_RED);            /* must be a no-op */
    nj_surface_set(&ts.s, 4, 4, C_RED);
    PX(t, &ts, 0, 0, C_BLACK, "out-of-range set ignored");
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);

    /* RGB888 */
    ts_init(&ts, 4, 4, NJ_PIXFMT_RGB888, 5, C_WHITE);
    nj_surface_set(&ts.s, 2, 3, 0xFF123456u);
    PX(t, &ts, 2, 3, 0xFF123456u, "888 set/get round trip");
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);

    /* ARGB8888 keeps alpha, even on an odd (unaligned) row pitch. */
    ts_init(&ts, 4, 4, NJ_PIXFMT_ARGB8888, 3, 0x00000000u);
    nj_surface_set(&ts.s, 3, 2, 0x80112233u);
    PX(t, &ts, 3, 2, 0x80112233u, "argb8888 set/get round trip");
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);

    /* nj_gfx_init caches bpp; the surface helpers also work without it. */
    ts_init(&ts, 8, 8, NJ_PIXFMT_RGB565, 4, C_BLACK);
    {
        nj_gfx g;

        nj_gfx_init(&g, &ts.s);
        CHECK(t, ts.s.bpp == 2);
        CHECK(t, g.surf == &ts.s);
        CHECK(t, nj_gfx_get_color(&g) == C_BLACK);
        CHECK(t, nj_gfx_get_alpha(&g) == 255);
        CHECK(t, nj_gfx_get_clip_x(&g) == 0 && nj_gfx_get_clip_y(&g) == 0);
        CHECK(t, nj_gfx_get_clip_w(&g) == 8 && nj_gfx_get_clip_h(&g) == 8);
        {
            int tx = -1, ty = -1;

            nj_gfx_get_translate(&g, &tx, &ty);
            CHECK(t, tx == 0 && ty == 0);
            nj_gfx_get_translate(&g, NULL, NULL);   /* must be callable */
        }
    }
    ts_free(&ts);
}

/* ================================================================== */
/* 2. fill_rect, translate and clipping                                */
/* ================================================================== */
static void test_fill_rect(tctx *t)
{
    tsurf ts;
    nj_gfx g;

    printf("[2] fill_rect, translate, clip\n");

    ts_init(&ts, 16, 8, NJ_PIXFMT_RGB565, 8, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, C_RED);
    nj_gfx_fill_rect(&g, 2, 1, 3, 2);
    PX(t, &ts, 2, 1, C_RED, "fill_rect corner");
    PX(t, &ts, 4, 2, C_RED, "fill_rect far corner");
    PX(t, &ts, 1, 1, C_WHITE, "left of fill");
    PX(t, &ts, 5, 1, C_WHITE, "right of fill");
    PX(t, &ts, 2, 0, C_WHITE, "above fill");
    PX(t, &ts, 2, 3, C_WHITE, "below fill");
    CHECK(t, ts_pad_ok(&ts));

    /* Empty / negative extents draw nothing. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_rect(&g, 0, 0, 0, 5);
    nj_gfx_fill_rect(&g, 0, 0, 5, 0);
    nj_gfx_fill_rect(&g, 0, 0, -5, 5);
    nj_gfx_fill_rect(&g, 0, 0, 5, -5);
    PX(t, &ts, 0, 0, C_WHITE, "zero/negative fill_rect is a no-op");

    /* Wildly out-of-range coordinates clamp instead of wrapping. */
    nj_gfx_set_color(&g, C_BLUE);
    nj_gfx_fill_rect(&g, -100000, -100000, 200000, 200000);
    PX(t, &ts, 0, 0, C_BLUE, "huge fill_rect covers the surface");
    PX(t, &ts, 15, 7, C_BLUE, "huge fill_rect covers the far corner");
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_rect(&g, INT_MAX - 4, INT_MAX - 4, 10, 10);
    nj_gfx_fill_rect(&g, INT_MIN, INT_MIN, 10, 10);
    PX(t, &ts, 0, 0, C_WHITE, "INT_MAX/INT_MIN fill_rect is invisible");

    /* Translation offsets user coordinates. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_color(&g, C_RED);
    nj_gfx_translate(&g, 3, 2);
    CHECK(t, nj_gfx_dev_x(&g, 0) == 3 && nj_gfx_dev_y(&g, 0) == 2);
    nj_gfx_fill_rect(&g, 0, 0, 2, 2);
    PX(t, &ts, 3, 2, C_RED, "translated fill origin");
    PX(t, &ts, 4, 3, C_RED, "translated fill far corner");
    PX(t, &ts, 2, 2, C_WHITE, "not drawn before the translated origin");

    /* setClip is in USER coordinates: add the translate. */
    nj_gfx_set_clip(&g, 0, 0, 2, 2);
    CHECK(t, nj_gfx_get_clip_x(&g) == 3 && nj_gfx_get_clip_y(&g) == 2);
    CHECK(t, nj_gfx_get_clip_w(&g) == 2 && nj_gfx_get_clip_h(&g) == 2);
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_rect(&g, -50, -50, 100, 100);
    PX(t, &ts, 3, 2, C_RED, "clip keeps the origin pixel");
    PX(t, &ts, 4, 3, C_RED, "clip keeps the last pixel");
    PX(t, &ts, 5, 3, C_WHITE, "pixel right of clip untouched");
    PX(t, &ts, 3, 4, C_WHITE, "pixel below clip untouched");
    PX(t, &ts, 2, 2, C_WHITE, "pixel left of clip untouched");

    /*
     * The clip is a rectangle of PIXELS, and translate() does not move it.
     * MIDP 2.0 (Graphics.translate): "Operations on the coordinate system, such
     * as translate(), do not modify the clip.  The methods getClipX(),
     * getClipY(), getClipWidth() and getClipHeight() must return a rectangle
     * that, if passed to setClip without an intervening change to the Graphics
     * object's coordinate system, must result in the identical set of pixels in
     * the clip."  These getters are the raw device rectangle; the Java-visible
     * Graphics.getClipX() (src/midp/nj_lib_lcdui.c) subtracts the translate and
     * so reports the clip in the caller's own coordinates.
     *
     * This is what the black map of 帝国时代3-亚洲王朝_6288 was: it translated
     * to scroll its map and the clip scrolled with the origin, so nothing the
     * game drew afterwards landed inside it.
     */
    nj_gfx_translate(&g, 5, 5);
    CHECK(t, nj_gfx_get_clip_x(&g) == 3 && nj_gfx_get_clip_y(&g) == 2);
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_rect(&g, -100, -100, 300, 300);
    PX(t, &ts, 3, 2, C_RED, "the clip stays where it was");
    PX(t, &ts, 8, 7, C_WHITE, "translate did not carry the clip with it");

    /* clipRect intersects in user space. */
    nj_gfx_translate(&g, -5, -5);            /* back to (3,2) */
    nj_gfx_clip_rect(&g, 1, 0, 10, 10);      /* user (1,0) -> device (4,2) */
    CHECK(t, nj_gfx_get_clip_x(&g) == 4 && nj_gfx_get_clip_y(&g) == 2);
    CHECK(t, nj_gfx_get_clip_w(&g) == 1 && nj_gfx_get_clip_h(&g) == 2);
    nj_gfx_clip_rect(&g, 0, 0, 0, 5);        /* empty intersection */
    CHECK(t, nj_gfx_get_clip_w(&g) == 0 && nj_gfx_get_clip_h(&g) == 0);
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_rect(&g, 0, 0, 100, 100);
    PX(t, &ts, 4, 2, C_WHITE, "empty clip draws nothing");

    /* setClip beyond the surface is intersected with the surface. */
    nj_gfx_translate(&g, -3, -2);            /* back to the surface origin */
    CHECK(t, nj_gfx_dev_x(&g, 0) == 0 && nj_gfx_dev_y(&g, 0) == 0);
    nj_gfx_set_clip(&g, -1000, -1000, 5000, 5000);
    CHECK(t, nj_gfx_get_clip_x(&g) == 0 && nj_gfx_get_clip_y(&g) == 0);
    CHECK(t, nj_gfx_get_clip_w(&g) == 16 && nj_gfx_get_clip_h(&g) == 8);
    nj_gfx_set_clip(&g, 14, 6, 100, 100);
    CHECK(t, nj_gfx_get_clip_w(&g) == 2 && nj_gfx_get_clip_h(&g) == 2);
    nj_gfx_set_clip(&g, 0, 0, -4, 4);
    CHECK(t, nj_gfx_get_clip_w(&g) == 0 && nj_gfx_get_clip_h(&g) == 0);
    nj_gfx_set_clip(&g, 0, 0, 16, 8);

    /* nj_gfx_clear ignores clip and translate (device space). */
    nj_gfx_translate(&g, 5, 5);
    nj_gfx_set_clip(&g, 1, 1, 2, 2);
    nj_gfx_clear(&g, C_GREEN);
    PX(t, &ts, 0, 0, C_GREEN, "clear paints outside the clip");
    PX(t, &ts, 15, 7, C_GREEN, "clear paints the whole surface");
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

static void test_fill565_row_alignment(tctx *t)
{
    enum { WIDTH = 36, HEIGHT = 6 };
    tsurf actual, ref;
    nj_gfx g;
    ts_init(&actual, WIDTH, HEIGHT, NJ_PIXFMT_RGB565, 4, C_WHITE);
    ts_init(&ref, WIDTH, HEIGHT, NJ_PIXFMT_RGB565, 4, C_WHITE);
    nj_gfx_init(&g, &actual.s);
    nj_gfx_set_color(&g, C_BLUE);
    for (int left = 1; left <= 2; ++left) {
        for (int width = 1; width <= 33; ++width) {
            ts_clear(&actual, C_WHITE);
            ts_clear(&ref, C_WHITE);
            nj_gfx_set_clip(&g, left, 1, width, HEIGHT - 2);
            nj_gfx_fill_rect(&g, 0, 0, WIDTH, HEIGHT);
            for (int y = 1; y < HEIGHT - 1; ++y)
                for (int x = left; x < left + width; ++x)
                    nj_surface_set(&ref.s, x, y, C_BLUE);
            CHECK(t, memcmp(actual.buf, ref.buf, (size_t)actual.s.stride * HEIGHT) == 0);
        }
    }
    CHECK(t, ts_pad_ok(&actual));
    ts_free(&actual);
    ts_free(&ref);
}

/* ================================================================== */
/* 3. Lines                                                            */
/* ================================================================== */
static void test_lines(tctx *t)
{
    static const char *const diagonal[8] = {
        "#.......",
        ".##.....",
        "...##...",
        ".....#..",
        "........",
        "........",
        "........",
        "........"
    };
    static const char *const dotted[8] = {
        "#.#.#.#.",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........"
    };
    tsurf ts;
    nj_gfx g;

    printf("[3] lines (Bresenham, dotted, clipped)\n");

    ts_init(&ts, 8, 8, NJ_PIXFMT_RGB565, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, C_BLACK);

    nj_gfx_line(&g, 0, 0, 5, 3);
    check_bitmap(t, &ts, diagonal, C_BLACK, C_WHITE, __LINE__);

    /* Reversed direction paints the same pixels. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_line(&g, 5, 3, 0, 0);
    check_bitmap(t, &ts, diagonal, C_BLACK, C_WHITE, __LINE__);

    /* Single pixel, and vertical/horizontal. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_line(&g, 4, 4, 4, 4);
    PX(t, &ts, 4, 4, C_BLACK, "zero-length line paints one pixel");
    PX(t, &ts, 3, 4, C_WHITE, "zero-length line paints one pixel only");

    ts_clear(&ts, C_WHITE);
    nj_gfx_line(&g, 2, 0, 2, 7);
    PX(t, &ts, 2, 0, C_BLACK, "vertical line top");
    PX(t, &ts, 2, 7, C_BLACK, "vertical line bottom");
    PX(t, &ts, 1, 4, C_WHITE, "vertical line does not bleed left");
    PX(t, &ts, 3, 4, C_WHITE, "vertical line does not bleed right");

    ts_clear(&ts, C_WHITE);
    nj_gfx_line(&g, 0, 6, 7, 6);
    PX(t, &ts, 0, 6, C_BLACK, "horizontal line start");
    PX(t, &ts, 7, 6, C_BLACK, "horizontal line end");
    PX(t, &ts, 7, 5, C_WHITE, "horizontal line does not bleed up");

    /* DOTTED: one pixel on, one off along the path. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_stroke(&g, NJ_STROKE_DOTTED);
    nj_gfx_line(&g, 0, 0, 7, 0);
    check_bitmap(t, &ts, dotted, C_BLACK, C_WHITE, __LINE__);
    nj_gfx_set_stroke(&g, NJ_STROKE_SOLID);

    /* Clipping: a line from far outside keeps the same pixels inside. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_clip(&g, 2, 2, 4, 4);
    nj_gfx_line(&g, -100, -100, 100, 100);
    PX(t, &ts, 2, 2, C_BLACK, "clipped diagonal start");
    PX(t, &ts, 5, 5, C_BLACK, "clipped diagonal end");
    PX(t, &ts, 1, 1, C_WHITE, "clipped diagonal outside");
    PX(t, &ts, 6, 6, C_WHITE, "clipped diagonal outside (far)");
    PX(t, &ts, 3, 2, C_WHITE, "clipped line stays on the diagonal");

    /* The clip is inclusive at (2,2)..(5,5). Entirely outside
     * segments must be rejected even after translation, and a pair of
     * outside endpoints on opposite sides can still cross the clip. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_translate(&g, 1, 1);
    nj_gfx_line(&g, -1, 0, 0, 6);
    nj_gfx_line(&g, 5, 0, 6, 6);
    nj_gfx_line(&g, 0, -1, 6, 0);
    nj_gfx_line(&g, 0, 5, 6, 6);
    nj_gfx_line(&g, 1, 1, 4, 1);
    nj_gfx_set_stroke(&g, NJ_STROKE_DOTTED);
    nj_gfx_line(&g, 4, 4, 1, 4);
    nj_gfx_line(&g, 0, 2, 6, 2);
    {
        static const char *const clipped[8] = {
            "........", "........", "..####..", "...#.#..",
            "........", "...#.#..", "........", "........"
        };
        check_bitmap(t, &ts, clipped, C_BLACK, C_WHITE, __LINE__);
    }
    nj_gfx_set_stroke(&g, NJ_STROKE_SOLID);
    nj_gfx_translate(&g, -1, -1);

    /* Extreme endpoints must not overflow or hang. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_clip(&g, 0, 0, 8, 8);
    nj_gfx_line(&g, INT_MIN, INT_MIN, INT_MAX, INT_MAX);
    nj_gfx_line(&g, INT_MIN, INT_MAX, INT_MAX, INT_MIN);
    nj_gfx_line(&g, 0, 0, INT_MAX, 3);
    nj_gfx_line(&g, -100000, 4, 100000, 4);
    PX(t, &ts, 4, 4, C_BLACK, "extreme lines still draw");
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 4. Rectangle outlines                                               */
/* ================================================================== */
static void test_rect(tctx *t)
{
    static const char *const outline[10] = {
        "............",
        "............",
        "..#####.....",
        "..#...#.....",
        "..#...#.....",
        "..#####.....",
        "............",
        "............",
        "............",
        "............"
    };
    static const char *const degenerate[10] = {
        "............",
        "............",
        "..#.........",
        "..#.........",
        "..#.........",
        "..#.........",
        "............",
        "............",
        "............",
        "............"
    };
    tsurf ts;
    nj_gfx g;

    printf("[4] drawRect outline (MIDP covers width+1 pixels)\n");

    ts_init(&ts, 12, 10, NJ_PIXFMT_RGB565, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, C_BLACK);

    nj_gfx_rect(&g, 2, 2, 4, 3);
    check_bitmap(t, &ts, outline, C_BLACK, C_WHITE, __LINE__);
    CHECK(t, ts_pad_ok(&ts));

    /* width == 0 still draws the (h+1)-tall column; negative draws nothing. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_rect(&g, 2, 2, 0, 3);
    check_bitmap(t, &ts, degenerate, C_BLACK, C_WHITE, __LINE__);

    ts_clear(&ts, C_WHITE);
    nj_gfx_rect(&g, 2, 2, -1, 3);
    nj_gfx_rect(&g, 2, 2, 3, -1);
    PX(t, &ts, 2, 2, C_WHITE, "negative-size drawRect is a no-op");

    /* Zero width and height is a single pixel. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_rect(&g, 5, 5, 0, 0);
    PX(t, &ts, 5, 5, C_BLACK, "drawRect(0,0) is one pixel");

    /* Translating and clipping an outline. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_translate(&g, 1, 1);
    nj_gfx_set_clip(&g, 0, 0, 6, 6);         /* device (1,1)+(6,6) */
    nj_gfx_rect(&g, 0, 0, 10, 10);           /* mostly outside the clip */
    PX(t, &ts, 1, 1, C_BLACK, "clipped outline corner");
    PX(t, &ts, 6, 1, C_BLACK, "clipped outline top edge");
    PX(t, &ts, 1, 6, C_BLACK, "clipped outline left edge");
    PX(t, &ts, 6, 6, C_WHITE, "clipped outline: interior stays clear");
    PX(t, &ts, 7, 7, C_WHITE, "outline clipped away");
    PX(t, &ts, 0, 0, C_WHITE, "outline clipped away (before translate)");
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 5. Arcs (parametric MIDP angles, pie fills)                         */
/* ================================================================== */
static void test_arcs(tctx *t)
{
    tsurf ts;
    nj_gfx g;
    int ink, x, y;

    printf("[5] drawArc / fillArc\n");

    /* drawArc(0,0,23,23) covers 24x24 pixels; centre is at (12,12). */
    ts_init(&ts, 24, 24, NJ_PIXFMT_RGB565, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, C_BLACK);
    nj_gfx_arc(&g, 0, 0, 23, 23, 0, 90);

    PX(t, &ts, 23, 12, C_BLACK, "arc 3 o'clock endpoint");
    PX(t, &ts, 12, 0, C_BLACK, "arc 12 o'clock endpoint");
    PX(t, &ts, 0, 12, C_WHITE, "9 o'clock not in a 0..90 arc");
    PX(t, &ts, 12, 23, C_WHITE, "6 o'clock not in a 0..90 arc");
    PX(t, &ts, 12, 12, C_WHITE, "arc is an outline, not a fill");
    PX(t, &ts, 20, 3, C_BLACK, "arc passes through the upper right");
    PX(t, &ts, 17, 1, C_BLACK, "arc hugs the curve near 12 o'clock");
    PX(t, &ts, 4, 17, C_WHITE, "arc does not reach the lower left");

    ink = 0;
    for (y = 0; y < 24; y++) {
        for (x = 0; x < 24; x++) {
            if (nj_surface_get(&ts.s, x, y) == C_BLACK) {
                ink++;
            }
        }
    }
    /* A quarter circle of radius 12 is ~19 pixels long. */
    CHECK(t, ink >= 15 && ink <= 30);

    /* A full circle touches all four extremes. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_arc(&g, 0, 0, 23, 23, 0, 360);
    PX(t, &ts, 23, 12, C_BLACK, "full arc right");
    PX(t, &ts, 0, 12, C_BLACK, "full arc left");
    PX(t, &ts, 12, 0, C_BLACK, "full arc top");
    PX(t, &ts, 12, 23, C_BLACK, "full arc bottom");
    PX(t, &ts, 12, 12, C_WHITE, "full arc is hollow");

    /* Negative extent sweeps clockwise. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_arc(&g, 0, 0, 23, 23, 0, -90);
    PX(t, &ts, 23, 12, C_BLACK, "clockwise arc starts at 3 o'clock");
    PX(t, &ts, 12, 23, C_BLACK, "clockwise arc ends at 6 o'clock");
    PX(t, &ts, 12, 0, C_WHITE, "clockwise arc does not reach 12 o'clock");

    /* fillArc(0,0,24,24,0,90) is the upper-right pie wedge. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_arc(&g, 0, 0, 24, 24, 0, 90);
    PX(t, &ts, 21, 8, C_BLACK, "pie wedge upper right");
    PX(t, &ts, 12, 10, C_BLACK, "pie wedge near the apex");
    PX(t, &ts, 8, 3, C_WHITE, "pie wedge excludes upper left");
    PX(t, &ts, 21, 21, C_WHITE, "pie wedge excludes lower right");
    PX(t, &ts, 8, 21, C_WHITE, "pie wedge excludes lower left");
    PX(t, &ts, 23, 12, C_WHITE, "pixel centre just outside the wedge");

    /* A 360 degree fill is the whole ellipse. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_arc(&g, 0, 0, 24, 24, 0, 360);
    PX(t, &ts, 12, 12, C_BLACK, "full ellipse centre");
    PX(t, &ts, 0, 12, C_BLACK, "full ellipse left edge");
    PX(t, &ts, 23, 12, C_BLACK, "full ellipse right edge");
    PX(t, &ts, 12, 0, C_BLACK, "full ellipse top edge");
    PX(t, &ts, 12, 23, C_BLACK, "full ellipse bottom edge");
    PX(t, &ts, 0, 0, C_WHITE, "full ellipse excludes the corner");

    /* Half ellipse on the left: 90..270. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_arc(&g, 0, 0, 24, 24, 90, 180);
    PX(t, &ts, 2, 12, C_BLACK, "left half wedge contains 9 o'clock");
    PX(t, &ts, 21, 12, C_WHITE, "left half wedge excludes 3 o'clock");

    /* Degenerate sizes draw nothing. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_arc(&g, 0, 0, 0, 24, 0, 90);
    nj_gfx_fill_arc(&g, 0, 0, 24, 0, 0, 90);
    nj_gfx_arc(&g, 0, 0, -1, 24, 0, 90);
    PX(t, &ts, 12, 12, C_WHITE, "degenerate arcs draw nothing");

    /* Huge and extreme arcs must clamp without hanging. */
    nj_gfx_arc(&g, INT_MIN, INT_MIN, INT_MAX, INT_MAX, 0, 360);
    nj_gfx_fill_arc(&g, INT_MIN, INT_MIN, INT_MAX, INT_MAX, 0, 360);
    nj_gfx_arc(&g, -100000, -100000, 200000, 200000, 45, 270);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 6. Rounded rectangles                                               */
/* ================================================================== */
static void test_round_rect(tctx *t)
{
    tsurf ts, ref;
    nj_gfx g;
    int x, y, same;

    printf("[6] round rects\n");

    ts_init(&ts, 24, 24, NJ_PIXFMT_RGB565, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, C_BLACK);

    /* fillRoundRect(0,0,20,20,8,8): the corners are cut, the middle is not. */
    nj_gfx_fill_round_rect(&g, 0, 0, 20, 20, 8, 8);
    PX(t, &ts, 10, 10, C_BLACK, "round rect filled centre");
    PX(t, &ts, 0, 0, C_WHITE, "round rect corner cut");
    PX(t, &ts, 1, 0, C_WHITE, "round rect corner cut (2)");
    PX(t, &ts, 0, 1, C_WHITE, "round rect corner cut (3)");
    PX(t, &ts, 2, 0, C_BLACK, "round rect top row starts at the arc");
    PX(t, &ts, 1, 1, C_BLACK, "round rect inset row is filled");
    PX(t, &ts, 0, 2, C_BLACK, "round rect left column resumes");
    PX(t, &ts, 19, 19, C_WHITE, "round rect far corner cut");
    PX(t, &ts, 17, 19, C_BLACK, "round rect bottom row ends at the arc");
    PX(t, &ts, 0, 19, C_WHITE, "round rect bottom-left corner cut");
    PX(t, &ts, 10, 0, C_BLACK, "round rect top edge between the arcs");
    PX(t, &ts, 0, 10, C_BLACK, "round rect left edge between the arcs");
    PX(t, &ts, 19, 10, C_BLACK, "round rect right edge between the arcs");
    PX(t, &ts, 10, 19, C_BLACK, "round rect bottom edge between the arcs");

    /* The outline: straight edges plus four quarter arcs. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_round_rect(&g, 0, 0, 20, 20, 8, 8);
    PX(t, &ts, 5, 0, C_BLACK, "round rect outline top-left junction");
    PX(t, &ts, 17, 0, C_BLACK, "round rect outline top-right junction");
    PX(t, &ts, 10, 0, C_BLACK, "round rect outline top edge");
    PX(t, &ts, 0, 10, C_BLACK, "round rect outline left edge");
    PX(t, &ts, 20, 10, C_BLACK, "round rect outline right edge");
    PX(t, &ts, 10, 20, C_BLACK, "round rect outline bottom edge");
    PX(t, &ts, 0, 0, C_WHITE, "round rect outline corner is rounded");
    PX(t, &ts, 10, 10, C_WHITE, "round rect outline is hollow");

    /* arcWidth/arcHeight <= 0 degrade to a plain rectangle. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_round_rect(&g, 1, 1, 6, 4, 0, 3);
    ts_init(&ref, 24, 24, NJ_PIXFMT_RGB565, 4, C_WHITE);
    {
        nj_gfx g2;

        nj_gfx_init(&g2, &ref.s);
        nj_gfx_set_color(&g2, C_BLACK);
        nj_gfx_rect(&g2, 1, 1, 6, 4);
    }
    same = 1;
    for (y = 0; y < 24 && same; y++) {
        for (x = 0; x < 24; x++) {
            if (nj_surface_get(&ts.s, x, y) != nj_surface_get(&ref.s, x, y)) {
                same = 0;
                break;
            }
        }
    }
    CHECK(t, same);
    ts_free(&ref);

    /* arc sizes larger than the rectangle are clamped, not wrapped. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_fill_round_rect(&g, 0, 0, 10, 10, 100, 100);
    nj_gfx_round_rect(&g, 0, 0, 10, 10, 100, 100);
    PX(t, &ts, 5, 5, C_BLACK, "clamped round rect still paints");

    /* Extreme coordinates. */
    nj_gfx_fill_round_rect(&g, INT_MIN, INT_MIN, INT_MAX, INT_MAX, 100000, 100000);
    nj_gfx_round_rect(&g, -100000, -100000, 200000, 200000, 7, 9);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 7. Triangles                                                        */
/* ================================================================== */
static void test_triangles(tctx *t)
{
    static const char *const filled[5] = {
        "#####",
        "####.",
        "###..",
        "##...",
        "#...."
    };
    tsurf ts;
    nj_gfx g;

    printf("[7] triangles\n");

    ts_init(&ts, 5, 5, NJ_PIXFMT_RGB565, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, C_BLACK);

    nj_gfx_triangle(&g, 0, 0, 4, 0, 0, 4, 1);
    check_bitmap(t, &ts, filled, C_BLACK, C_WHITE, __LINE__);

    /* Outline: the three edges, hollow inside. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_triangle(&g, 0, 0, 4, 0, 0, 4, 0);
    PX(t, &ts, 0, 0, C_BLACK, "triangle outline vertex");
    PX(t, &ts, 4, 0, C_BLACK, "triangle outline vertex (2)");
    PX(t, &ts, 0, 4, C_BLACK, "triangle outline vertex (3)");
    PX(t, &ts, 2, 0, C_BLACK, "triangle outline top edge");
    PX(t, &ts, 0, 3, C_BLACK, "triangle outline left edge");
    PX(t, &ts, 2, 2, C_BLACK, "triangle outline hypotenuse");
    PX(t, &ts, 1, 1, C_WHITE, "triangle outline is hollow");

    /* Clipped and translated fill. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_translate(&g, 1, 1);
    nj_gfx_set_clip(&g, 0, 0, 3, 3);        /* device (1,1) 3x3 */
    nj_gfx_triangle(&g, 0, 0, 20, 0, 0, 20, 1);
    PX(t, &ts, 1, 1, C_BLACK, "clipped triangle top-left");
    PX(t, &ts, 3, 3, C_BLACK, "clipped triangle bottom-right");
    PX(t, &ts, 4, 4, C_WHITE, "triangle clipped away");

    /* Extreme vertices must not wrap or hang. */
    nj_gfx_set_clip(&g, 0, 0, 5, 5);
    nj_gfx_triangle(&g, INT_MIN, INT_MIN, INT_MAX, INT_MIN, 0, INT_MAX, 1);
    nj_gfx_triangle(&g, INT_MIN, 0, INT_MAX, 0, 0, INT_MAX, 1);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 8. Sprite transforms (table driven)                                 */
/* ================================================================== */
static const char *trans_name(int tr)
{
    switch (tr) {
    case NJ_TRANS_NONE:          return "NONE";
    case NJ_TRANS_MIRROR_ROT180: return "MIRROR_ROT180";
    case NJ_TRANS_MIRROR:        return "MIRROR";
    case NJ_TRANS_ROT180:        return "ROT180";
    case NJ_TRANS_MIRROR_ROT270: return "MIRROR_ROT270";
    case NJ_TRANS_ROT90:         return "ROT90";
    case NJ_TRANS_ROT270:        return "ROT270";
    case NJ_TRANS_MIRROR_ROT90:  return "MIRROR_ROT90";
    default:                     return "?";
    }
}

/* Source 3x2:  A B C      A..F are 0xFF010101 .. 0xFF060606
 *              D E F   */
static const char *const TRANS_SRC[2] = { "ABC", "DEF" };

static const struct trans_case {
    int         transform;
    int         tw, th;
    const char *rows[3];
} TRANS_CASES[8] = {
    { NJ_TRANS_NONE,          3, 2, { "ABC", "DEF", "" } },
    { NJ_TRANS_MIRROR_ROT180, 3, 2, { "DEF", "ABC", "" } },
    { NJ_TRANS_MIRROR,        3, 2, { "CBA", "FED", "" } },
    { NJ_TRANS_ROT180,        3, 2, { "FED", "CBA", "" } },
    { NJ_TRANS_MIRROR_ROT270, 2, 3, { "AD", "BE", "CF" } },
    { NJ_TRANS_ROT90,         2, 3, { "DA", "EB", "FC" } },
    { NJ_TRANS_ROT270,        2, 3, { "CF", "BE", "AD" } },
    { NJ_TRANS_MIRROR_ROT90,  2, 3, { "FC", "EB", "DA" } }
};

static void test_transforms(tctx *t)
{
    nj_u4 srcbuf[6];
    nj_image img;
    tsurf ts;
    nj_gfx g;
    int c, i, j, x, y;
    char want[8][9];

    printf("[8] all 8 Sprite transforms (3x2 asymmetric source)\n");

    for (i = 0; i < 6; i++) {
        srcbuf[i] = 0xFF000000u | ((nj_u4)(i + 1) * 0x010101u);
    }
    img.width = 3;
    img.height = 2;
    img.format = NJ_PIXFMT_ARGB8888;
    img.pixels = srcbuf;
    img.has_alpha = 1;

    ts_init(&ts, 8, 8, NJ_PIXFMT_ARGB8888, 4, C_BLACK);
    nj_gfx_init(&g, &ts.s);

    for (c = 0; c < 8; c++) {
        const struct trans_case *tc = &TRANS_CASES[c];
        int bad = 0;

        ts_clear(&ts, C_BLACK);
        nj_gfx_draw_image_rop(&g, &img, 1, 1, 0, 0, 3, 2, NJ_ROP_SET,
                              tc->transform);

        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                want[y][x] = '.';
            }
            want[y][8] = '\0';
        }
        for (j = 0; j < tc->th; j++) {
            for (i = 0; i < tc->tw; i++) {
                want[1 + j][1 + i] = tc->rows[j][i];
            }
        }
        for (y = 0; y < 8 && !bad; y++) {
            for (x = 0; x < 8; x++) {
                nj_u4 got = nj_surface_get(&ts.s, x, y);
                nj_u4 exp;

                if (want[y][x] == '.') {
                    exp = C_BLACK;
                } else {
                    exp = 0xFF000000u
                        | ((nj_u4)(want[y][x] - 'A' + 1) * 0x010101u);
                }
                if (got != exp) {
                    printf("  FAIL: %s: (%d,%d) = 0x%08lX want 0x%08lX\n",
                           trans_name(tc->transform), x, y,
                           (unsigned long)got, (unsigned long)exp);
                    bad = 1;
                    break;
                }
            }
        }
        t->checks++;
        if (bad) {
            t->fails++;
        }
    }

    /* Sanity: the source table and the source buffer really are A..F. */
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 3; j++) {
            CHECK(t, TRANS_SRC[i][j] == (char)('A' + i * 3 + j));
            CHECK(t, srcbuf[i * 3 + j]
                     == (0xFF000000u | ((nj_u4)(i * 3 + j + 1) * 0x010101u)));
        }
    }
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 9. Blending and XOR                                                 */
/* ================================================================== */
static void test_blend_xor(tctx *t)
{
    tsurf ts;
    nj_gfx g;

    printf("[9] alpha blending and XOR\n");

    /* 50% red over white: r=255, g=b=(255*127+127)/255=127 -> 0xFFFF7F7F */
    ts_init(&ts, 4, 4, NJ_PIXFMT_ARGB8888, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, 0x80FF0000u);
    nj_gfx_fill_rect(&g, 0, 0, 4, 4);
    PX(t, &ts, 0, 0, 0xFFFF7F7Fu, "50% red over white");
    PX(t, &ts, 3, 3, 0xFFFF7F7Fu, "50% red over white (corner)");

    /* 50% red over black in RGB565: r=128 -> 16 -> 0x8000 */
    ts_free(&ts);
    ts_init(&ts, 4, 4, NJ_PIXFMT_RGB565, 4, C_BLACK);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, 0x80FF0000u);
    nj_gfx_fill_rect(&g, 0, 0, 4, 4);
    /* 128 -> r5 = 16 -> expanded back to (16<<3)|(16>>2) = 132 = 0x84. */
    PX(t, &ts, 0, 0, 0xFF840000u, "50% red over black (565)");

    /* Fully transparent source paints nothing. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_color(&g, 0x00FF0000u);
    nj_gfx_fill_rect(&g, 0, 0, 4, 4);
    PX(t, &ts, 0, 0, C_WHITE, "alpha 0 leaves the destination alone");

    /* NJ_BLEND_NONE ignores alpha entirely. */
    nj_gfx_set_blend(&g, NJ_BLEND_NONE);
    nj_gfx_fill_rect(&g, 0, 0, 4, 4);
    PX(t, &ts, 0, 0, C_RED, "blend NONE ignores alpha");

    /* Alpha survives set_alpha/set_color_rgb round trips. */
    nj_gfx_set_blend(&g, NJ_BLEND_SRC_OVER);
    nj_gfx_set_alpha(&g, 200);
    CHECK(t, nj_gfx_get_alpha(&g) == 200);
    nj_gfx_set_color_rgb(&g, 1, 2, 3);
    CHECK(t, nj_gfx_get_alpha(&g) == 255);
    CHECK(t, nj_gfx_get_color(&g) == 0xFF010203u);

    /* XOR: dst ^= xor_color, and applying it twice restores the pixel. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_xor(&g, C_RED);
    nj_gfx_fill_rect(&g, 1, 1, 2, 2);
    PX(t, &ts, 1, 1, 0xFF00FFFFu, "XOR white ^ red565 = 0x07FF");
    nj_gfx_fill_rect(&g, 1, 1, 2, 2);
    PX(t, &ts, 1, 1, C_WHITE, "XOR twice restores");
    nj_gfx_clear_xor(&g);
    nj_gfx_set_color(&g, C_RED);
    nj_gfx_fill_rect(&g, 1, 1, 2, 2);
    PX(t, &ts, 1, 1, C_RED, "clear_xor restores normal painting");

    /* XOR also drives primitives that are not fills. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_xor(&g, C_BLUE);
    nj_gfx_line(&g, 0, 0, 3, 0);
    PX(t, &ts, 0, 0, 0xFFFFFF00u, "XOR line");
    PX(t, &ts, 0, 1, C_WHITE, "XOR line only touches its pixels");
    nj_gfx_clear_xor(&g);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 10. Images: draw, ROP, region masks, drawRGB                        */
/* ================================================================== */
/* Compare the packed red/blue blend with independent scalar channel
 * arithmetic. Each pass covers every possible RGB565 destination. */
static void test_paint565(tctx *t)
{
    nj_u4 src[256];
    nj_image img = {0};
    nj_gfx g;
    tsurf ts;
    nj_u4 seed = 13;
    ts_init(&ts, 256, 1, NJ_PIXFMT_RGB565, 7, C_BLACK);
    nj_gfx_init(&g, &ts.s);
    img.pixels = src;
    img.format = NJ_PIXFMT_ARGB8888;
    img.has_alpha = 1;
    img.width = 256;
    img.height = 1;
    /* Repeat the complete destination range with a uniform half-black
     * source, for both the row blitter and the mirrored scalar path. */
    for (unsigned pass = 0; pass < 3; ++pass) {
        for (unsigned high = 0; high < 256; ++high) {
            for (unsigned x = 0; x < 256; ++x) {
                nj_u2 dst = (nj_u2)((high << 8) | x);
                memcpy(ts.buf + 2*x, &dst, 2);
                seed = seed * 1664525u + 1013904223u;
                src[x] = pass ? 0x80000000u : (seed & 0xffffffu) | (((x + high) & 255u) << 24);
            }
            nj_gfx_draw_image_rop(&g, &img, 0, 0, 0, 0, 256, 1, NJ_ROP_PAINT,
                                  pass == 2 ? NJ_TRANS_MIRROR : NJ_TRANS_NONE);
            for (unsigned x = 0; x < 256; ++x) {
                nj_u4 v = (high << 8) | x, a = src[x] >> 24;
                nj_u4 r = v >> 11, green = (v >> 5) & 63u, b = v & 31u;
                r = (r << 3) | (r >> 2);
                green = (green << 2) | (green >> 4);
                b = (b << 3) | (b >> 2);
                r = (r * (255-a) + ((src[x] >> 16) & 255u) * a + 127) / 255;
                green = (green * (255-a) + ((src[x] >> 8) & 255u) * a + 127) / 255;
                b = (b * (255-a) + (src[x] & 255u) * a + 127) / 255;
                nj_u2 actual;
                memcpy(&actual, ts.buf + 2*x, 2);
                CHECK(t, actual == ((r >> 3) << 11 | (green >> 2) << 5 | (b >> 3)));
            }
        }
    }
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* Every packed colour, with the discarded source bits both clear and
 * set. A nonzero RGB value in a transparent border must remain invisible. */
static void test_opaque565_packing(tctx *t)
{
    nj_u4 src[264];
    nj_u2 dst[264], expected[264];
    nj_image img = { .pixels = src, .format = NJ_PIXFMT_ARGB8888,
                     .width = 264, .height = 1, .has_alpha = 1 };
    nj_surface surf = { dst, 264, 1, sizeof(dst), NJ_PIXFMT_RGB565, 2 };
    nj_gfx g;
    nj_gfx_init(&g, &surf);
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned high = 0; high < 256; ++high) {
            for (unsigned x = 0; x < 264; ++x) {
                dst[x] = expected[x] = (nj_u2)(0x4f53u + x);
                src[x] = 0x00ffffffu - x;
            }
            for (unsigned x = 0; x < 256; ++x) {
                nj_u4 v = (high << 8) | x;
                expected[x + 4] = (nj_u2)v;
                src[x + 4] = 0xff000000u | ((v & 0xf800u) << 8) |
                             ((v & 0x7e0u) << 5) | ((v & 31u) << 3) |
                             (pass ? 0x070307u : 0u);
            }
            nj_gfx_draw_region(&g, &img, 0, 0, 264, 1, NJ_TRANS_NONE,
                               0, 0, NULL, 0, 0, NJ_ROP_PAINT);
            CHECK(t, memcmp(dst, expected, sizeof(dst)) == 0);
        }
    }
}

/* Mix full opaque and transparent groups with partial alpha and every
 * possible four-pixel tail. The second output row is byte-aligned only. */
static void test_paint565_groups(tctx *t)
{
    nj_u4 src[2 * 39];
    nj_image img = { .pixels = src, .format = NJ_PIXFMT_ARGB8888,
                     .width = 39, .height = 2, .has_alpha = 1 };
    tsurf actual, reference;
    nj_gfx g;
    ts_init(&actual, 41, 2, NJ_PIXFMT_RGB565, 5, C_BLACK);
    ts_init(&reference, 41, 2, NJ_PIXFMT_RGB565, 5, C_BLACK);
    nj_gfx_init(&g, &actual.s);
    for (int width = 1; width <= 39; ++width) {
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < width; ++x) {
                nj_u4 v = (nj_u4)(x + y * 39 + width) * 2654435761u;
                if (x < 4) v &= 0x00ffffffu;
                else if (x < 8) v |= 0xff000000u;
                else if (x < 12) v = 0xff38e70fu;
                else if (x < 16) v = 0x80000000u;
                src[y * 39 + x] = v;
                nj_gfx_blend_pixel(&reference.s, x + 1, y, v, 255);
            }
        }
        nj_gfx_draw_region(&g, &img, 0, 0, width, 2, NJ_TRANS_NONE,
                           0, 0, NULL, 1, 0, NJ_ROP_PAINT);
        CHECK(t, memcmp(actual.buf, reference.buf, (size_t)actual.s.stride * 2u) == 0);
    }
    CHECK(t, ts_pad_ok(&actual));
    ts_free(&actual);
    ts_free(&reference);
}

static void test_images(tctx *t)
{
    /* 4x4 ARGB image; the middle two pixels of row 0 are transparent. */
    nj_u4 buf[16];
    nj_image img;
    tsurf ts, maskts;
    nj_gfx g;
    int i;

    printf("[10] images, ROP, masks, drawRGB\n");

    for (i = 0; i < 16; i++) {
        buf[i] = 0xFF000000u | ((nj_u4)(i + 1) * 0x00010101u);
    }
    buf[1] = 0x00000000u;                       /* fully transparent */
    buf[2] = 0x80008000u;                       /* 50% green        */
    img.width = 4;
    img.height = 4;
    img.format = NJ_PIXFMT_ARGB8888;
    img.pixels = buf;
    img.has_alpha = 1;

    ts_init(&ts, 10, 10, NJ_PIXFMT_ARGB8888, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);

    /* drawImage: transparent leaves the destination, partial blends. */
    nj_gfx_draw_image(&g, &img, 0, 0, 0, 0, 4, 4);
    PX(t, &ts, 0, 0, buf[0], "drawImage opaque pixel");
    PX(t, &ts, 1, 0, C_WHITE, "drawImage transparent pixel is skipped");
    PX(t, &ts, 2, 0, 0xFF7FBF7Fu, "drawImage 50% green over white");
    PX(t, &ts, 3, 3, buf[15], "drawImage last pixel");

    /* Source rectangle + clipping. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_set_clip(&g, 2, 2, 2, 2);
    nj_gfx_draw_image(&g, &img, 0, 0, 0, 0, 4, 4);
    PX(t, &ts, 2, 2, buf[2 + 2 * 4], "clipped drawImage takes src (2,2)");
    PX(t, &ts, 3, 3, buf[3 + 3 * 4], "clipped drawImage takes src (3,3)");
    PX(t, &ts, 1, 1, C_WHITE, "clipped drawImage outside");
    PX(t, &ts, 4, 4, C_WHITE, "clipped drawImage outside (far)");
    nj_gfx_set_clip(&g, 0, 0, 10, 10);

    /* ROP SET replaces even fully transparent source pixels. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_draw_image_rop(&g, &img, 0, 0, 0, 0, 4, 1, NJ_ROP_SET,
                          NJ_TRANS_NONE);
    PX(t, &ts, 1, 0, 0x00000000u, "ROP_SET writes transparent source pixels");

    /* ROP PAINT skips them. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_draw_image_rop(&g, &img, 0, 0, 0, 0, 4, 1, NJ_ROP_PAINT,
                          NJ_TRANS_NONE);
    PX(t, &ts, 1, 0, C_WHITE, "ROP_PAINT skips transparent pixels");
    PX(t, &ts, 0, 0, buf[0], "ROP_PAINT writes opaque pixels");

    /* An ARGB8888 image onto a 16-bit surface has its own copy loop - 浴火银河2
     * 完整版_7689 paints a screenful of them every frame - so hold it to the
     * same rule as the general loop: an opaque pixel replaces, a translucent
     * one blends, a transparent one is left alone, and SET copies all three. */
    {
        nj_u4 abuf[4];
        nj_image aimg;
        tsurf s16;
        nj_gfx g16;

        ts_init(&s16, 4, 1, NJ_PIXFMT_RGB565, 0, C_BLACK);
        nj_gfx_init(&g16, &s16.s);
        abuf[0] = C_RED;
        abuf[1] = 0x80FF0000u;              /* half transparent */
        abuf[2] = 0x00000000u;              /* invisible */
        abuf[3] = C_GREEN;
        aimg.width = 4;
        aimg.height = 1;
        aimg.format = NJ_PIXFMT_ARGB8888;
        aimg.pixels = abuf;
        aimg.has_alpha = 1;

        nj_gfx_draw_image_rop(&g16, &aimg, 0, 0, 0, 0, 4, 1, NJ_ROP_PAINT,
                              NJ_TRANS_NONE);
        PX(t, &s16, 0, 0, C_RED, "ARGB8888 onto RGB565: opaque is copied");
        PX(t, &s16, 1, 0, 0xFF840000u, "ARGB8888 onto RGB565: half red blends");
        PX(t, &s16, 2, 0, C_BLACK, "ARGB8888 onto RGB565: transparent is skipped");
        PX(t, &s16, 3, 0, C_GREEN, "ARGB8888 onto RGB565: the next pixel too");

        ts_clear(&s16, C_BLACK);
        nj_gfx_draw_image_rop(&g16, &aimg, 0, 0, 0, 0, 4, 1, NJ_ROP_SET,
                              NJ_TRANS_NONE);
        PX(t, &s16, 2, 0, C_BLACK, "ARGB8888 onto RGB565: ROP_SET writes it too");

        /* The per-pixel shortcut for that pair has to land on exactly the same
         * value as the general nj_gfx_blend_pixel() path it replaces, for any
         * source alpha and any destination pixel: compare a small matrix of
         * colours and alphas against that reference. */
        {
            static const nj_u4 srcs[] = {
                0x00000000u, 0xFF000000u, 0xFFFFFFFFu, 0xFF3366CCu,
                0x80204060u, 0x7F123456u, 0xFE00FF00u, 0x01FF8000u
            };
            static const int alphas[] = { 0, 1, 64, 127, 128, 200, 254, 255 };
            nj_u4 ibuf[8];
            nj_image im2;
            int k, row;

            im2.width = 8;
            im2.height = 1;
            im2.format = NJ_PIXFMT_ARGB8888;
            im2.pixels = ibuf;
            im2.has_alpha = 1;
            for (k = 0; k < 8; k++) {
                ibuf[k] = (srcs[k] & 0x00FFFFFFu) |
                          ((nj_u4)alphas[k] << 24);
            }
            for (row = 0; row < 2; row++) {
                nj_u4 back = row == 0 ? C_BLACK : 0xFF3366CCu;
                tsurf ref, wide;
                nj_gfx gw;

                ts_init(&ref, 8, 1, NJ_PIXFMT_RGB565, 0, back);
                ts_init(&wide, 8, 1, NJ_PIXFMT_RGB565, 0, back);
                nj_gfx_init(&gw, &wide.s);
                nj_gfx_draw_image_rop(&gw, &im2, 0, 0, 0, 0, 8, 1,
                                      NJ_ROP_PAINT, NJ_TRANS_NONE);
                for (k = 0; k < 8; k++) {
                    nj_gfx_blend_pixel(&ref.s, k, 0, ibuf[k], 255);
                }
                for (k = 0; k < 8; k++) {
                    CHECK(t, nj_surface_get(&wide.s, k, 0) ==
                                 nj_surface_get(&ref.s, k, 0));
                }
                ts_free(&ref);
                ts_free(&wide);
            }
        }
        ts_free(&s16);
    }

    /* The ARGB-to-ARGB shortcut blends in place as well, so it has to land on
     * exactly the value the general nj_gfx_blend_pixel() path writes for any
     * source alpha and any destination pixel: compare the same matrix. */
    {
        static const nj_u4 srcs[] = {
            0x00000000u, 0xFF000000u, 0xFFFFFFFFu, 0xFF3366CCu,
            0x80204060u, 0x7F123456u, 0xFE00FF00u, 0x01FF8000u,
            /* The next eight sit on the rounding boundary: their channel sums
             * are 128 modulo 255, where 127 and 126 round differently. */
            0x80010000u, 0x80000100u, 0x80000001u, 0x7F000100u,
            0x01000100u, 0x40008000u, 0xFE000100u, 0x20004000u
        };
        static const int alphas[] = {
            0, 1, 64, 127, 128, 200, 254, 255,
            128, 128, 128, 127, 1, 64, 254, 32
        };
        nj_u4 ibuf[16];
        nj_image im2;
        int k, row;

        im2.width = 16;
        im2.height = 1;
        im2.format = NJ_PIXFMT_ARGB8888;
        im2.pixels = ibuf;
        im2.has_alpha = 1;
        for (k = 0; k < 16; k++) {
            ibuf[k] = (srcs[k] & 0x00FFFFFFu) | ((nj_u4)alphas[k] << 24);
        }
        for (row = 0; row < 2; row++) {
            nj_u4 back = row == 0 ? C_BLACK : 0xFF3366CCu;
            tsurf ref, wide;
            nj_gfx gw;

            ts_init(&ref, 16, 1, NJ_PIXFMT_ARGB8888, 0, back);
            ts_init(&wide, 16, 1, NJ_PIXFMT_ARGB8888, 0, back);
            nj_gfx_init(&gw, &wide.s);
            nj_gfx_draw_image_rop(&gw, &im2, 0, 0, 0, 0, 16, 1,
                                  NJ_ROP_PAINT, NJ_TRANS_NONE);
            for (k = 0; k < 16; k++) {
                nj_gfx_blend_pixel(&ref.s, k, 0, ibuf[k], 255);
            }
            for (k = 0; k < 16; k++) {
                CHECK(t, nj_surface_get(&wide.s, k, 0) ==
                             nj_surface_get(&ref.s, k, 0));
            }
            ts_free(&ref);
            ts_free(&wide);
        }
    }

    /* Translation applies to image blits too. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_translate(&g, 3, 4);
    nj_gfx_draw_image_rop(&g, &img, 0, 0, 0, 0, 4, 1, NJ_ROP_SET,
                          NJ_TRANS_NONE);
    PX(t, &ts, 3, 4, buf[0], "translated image blit");
    PX(t, &ts, 0, 0, C_WHITE, "translated blit leaves the origin alone");
    nj_gfx_translate(&g, -3, -4);

    /* drawRegion with a mask: only opaque mask pixels are written. */
    ts_init(&maskts, 3, 1, NJ_PIXFMT_ARGB8888, 0, C_BLACK);
    maskts.s.bpp = 4;
    nj_surface_set(&maskts.s, 0, 0, 0x00000000u);
    nj_surface_set(&maskts.s, 1, 0, 0xFF000000u);
    nj_surface_set(&maskts.s, 2, 0, 0x00000000u);
    {
        nj_image mask;

        mask.width = 3;
        mask.height = 1;
        mask.format = NJ_PIXFMT_ARGB8888;
        mask.pixels = (nj_u4 *)maskts.s.pixels;
        mask.has_alpha = 1;

        ts_clear(&ts, C_WHITE);
        nj_gfx_draw_region(&g, &img, 0, 0, 3, 1, NJ_TRANS_NONE, 0, 0u,
                           &mask, 1, 1, NJ_ROP_SET);
        PX(t, &ts, 1, 1, C_WHITE, "masked region: column 0 blocked");
        PX(t, &ts, 2, 1, buf[1], "masked region: column 1 written");
        PX(t, &ts, 3, 1, C_WHITE, "masked region: column 2 blocked");
        PX(t, &ts, 0, 1, C_WHITE, "masked region outside");

        /* 90 degree rotation swaps the destination extent, so the mask has
         * the transformed dimensions (1 wide x 3 tall) and is indexed by
         * destination-local coordinates. */
        mask.width = 1;
        mask.height = 3;
        nj_surface_set(&maskts.s, 0, 0, 0x00000000u);
        nj_surface_set(&maskts.s, 1, 0, 0xFF000000u);
        nj_surface_set(&maskts.s, 2, 0, 0x00000000u);
        ts_clear(&ts, C_WHITE);
        nj_gfx_draw_region(&g, &img, 0, 0, 3, 1, NJ_TRANS_ROT90, 0, 0u,
                           &mask, 1, 2, NJ_ROP_SET);
        PX(t, &ts, 1, 2, C_WHITE, "rot90 masked region: row 0 blocked");
        PX(t, &ts, 1, 3, buf[1], "rot90 masked region: row 1 written");
        PX(t, &ts, 1, 4, C_WHITE, "rot90 masked region: row 2 blocked");
    }

    /* drawRegion XOR: the sprite's xor colour is used, and painted pixels
     * that are fully transparent are skipped unless the ROP is SET. */
    ts_clear(&ts, C_BLACK);
    nj_gfx_draw_region(&g, &img, 0, 0, 4, 1, NJ_TRANS_NONE, 1, C_GREEN,
                       NULL, 0, 0, NJ_ROP_PAINT);
    /* dst ^ source ^ xor_argb, over a 0xFF000000 destination. */
    PX(t, &ts, 0, 0, 0xFF01FE01u, "drawRegion XOR of src 0xFF010101");
    PX(t, &ts, 1, 0, C_BLACK, "drawRegion XOR skips transparent (PAINT)");
    PX(t, &ts, 2, 0, 0x80007F00u, "drawRegion XOR of 50% green");
    ts_clear(&ts, C_BLACK);
    nj_gfx_draw_region(&g, &img, 0, 0, 4, 1, NJ_TRANS_NONE, 1, C_GREEN,
                       NULL, 0, 0, NJ_ROP_SET);
    PX(t, &ts, 1, 0, 0x0000FF00u, "drawRegion XOR writes transparent (SET)");

    /* drawRGB: tightly packed 3-byte RGB, byte scan length (with padding),
     * pixel source offset and a global alpha. */
    {
        nj_u1 rgb[2 * 6 * 3];
        int k;

        memset(rgb, 0xEE, sizeof rgb);
        for (k = 0; k < 4; k++) {
            rgb[k * 3 + 0] = (nj_u1)(0x10 * (k + 1));
            rgb[k * 3 + 1] = 0x00;
            rgb[k * 3 + 2] = 0x00;
            rgb[18 + k * 3 + 0] = (nj_u1)(0x20 * (k + 1));
            rgb[18 + k * 3 + 1] = 0x00;
            rgb[18 + k * 3 + 2] = 0x00;
        }
        ts_clear(&ts, C_WHITE);
        nj_gfx_draw_rgb(&g, rgb, 18, 255, 1, 1, 1, 0, 2, 2, NJ_ROP_SET,
                        NJ_TRANS_NONE);
        PX(t, &ts, 1, 1, 0xFF200000u, "drawRGB src(1,0)");
        PX(t, &ts, 2, 1, 0xFF300000u, "drawRGB src(2,0)");
        PX(t, &ts, 1, 2, 0xFF400000u, "drawRGB src(1,1) with row padding");
        PX(t, &ts, 2, 2, 0xFF600000u, "drawRGB src(2,1) with row padding");
        PX(t, &ts, 0, 1, C_WHITE, "drawRGB honours the source offset");

        /* The global alpha scales the whole source (RGB has no alpha of its
         * own).  src (2,0) is #200000, so over white:
         *   r = (0x20*128 + 255*127 + 127)/255 = 143, g = b = 127. */
        ts_clear(&ts, C_WHITE);
        nj_gfx_draw_rgb(&g, rgb, 18, 128, 2, 1, 1, 0, 1, 1, NJ_ROP_PAINT,
                        NJ_TRANS_NONE);
        PX(t, &ts, 2, 1, 0xFF8F7F7Fu, "drawRGB global alpha 128 over white");
        ts_clear(&ts, C_WHITE);
        nj_gfx_draw_rgb(&g, rgb, 18, 0, 2, 1, 1, 0, 1, 1, NJ_ROP_PAINT,
                        NJ_TRANS_NONE);
        PX(t, &ts, 2, 1, C_WHITE, "drawRGB alpha 0 paints nothing");
    }

    /* A decoder may hand back a PACKED RGB565 or RGB888 frame
     * (nj_codec_image_new() allocates w*h*bytes(fmt)), so the source stride
     * is width*2 or width*3 and there is no alpha to composite. */
    {
        static const nj_u4 want565[6] = { C_RED, C_GREEN, C_BLUE,
                                          C_WHITE, C_BLACK, 0xFF848208u };
        nj_u2 frame[6];
        nj_u1 frame888[6 * 3];
        nj_image rgbimg;
        int k;

        frame[0] = 0xF800u;                  /* red   */
        frame[1] = 0x07E0u;                  /* green */
        frame[2] = 0x001Fu;                  /* blue  */
        frame[3] = 0xFFFFu;                  /* white */
        frame[4] = 0x0000u;                  /* black */
        frame[5] = 0x8401u;     /* r5=16 g6=32 b5=1 -> 0x84,0x82,0x08 */
        rgbimg.width = 3;
        rgbimg.height = 2;
        rgbimg.format = NJ_PIXFMT_RGB565;
        rgbimg.pixels = (nj_u4 *)frame;
        rgbimg.has_alpha = 0;

        ts_clear(&ts, 0xFF404040u);
        nj_gfx_draw_image(&g, &rgbimg, 0, 0, 0, 0, 3, 2);
        for (k = 0; k < 6; k++) {
            PX(t, &ts, k % 3, k / 3, want565[k],
               "packed RGB565 source image");
        }
        PX(t, &ts, 3, 0, 0xFF404040u, "RGB565 blit stops at the image edge");

        for (k = 0; k < 6; k++) {
            nj_u4 v = want565[k];

            frame888[k * 3 + 0] = (nj_u1)((v >> 16) & 0xFFu);
            frame888[k * 3 + 1] = (nj_u1)((v >> 8) & 0xFFu);
            frame888[k * 3 + 2] = (nj_u1)(v & 0xFFu);
        }
        rgbimg.format = NJ_PIXFMT_RGB888;
        rgbimg.pixels = (nj_u4 *)frame888;
        ts_clear(&ts, 0xFF404040u);
        nj_gfx_draw_image(&g, &rgbimg, 0, 0, 0, 0, 3, 2);
        for (k = 0; k < 6; k++) {
            PX(t, &ts, k % 3, k / 3, want565[k],
               "packed RGB888 source image");
        }
    }

    /* Whole-surface guard band after all that. */
    CHECK(t, ts_pad_ok(&ts));

    ts_free(&maskts);
    ts_free(&ts);
}

/* OPAQUE must match a source-alpha-forced copy followed by PAINT, including
 * the general transform/mask/XOR loop and unaligned destination rows. */
static void test_opaque_rop(tctx *t)
{
    static const int formats[] = { NJ_PIXFMT_RGB565, NJ_PIXFMT_RGB888, NJ_PIXFMT_ARGB8888 };
    static const nj_u4 alphas[] = { 0, 1, 127, 128, 254, 255 };
    nj_u4 source[20], opaque[20], original[20], masks[16];
    nj_image image = { .width = 5, .height = 4, .format = NJ_PIXFMT_ARGB8888,
                       .pixels = source, .has_alpha = 1 };
    nj_image reference_image = image;
    nj_image mask = { .width = 4, .height = 4, .format = NJ_PIXFMT_ARGB8888,
                      .pixels = masks, .has_alpha = 1 };
    int fi, transform, xor_mode, masked, clipped, i;

    printf("[10a] opaque source ROP\n");
    reference_image.pixels = opaque;
    for (i = 0; i < 20; ++i) {
        source[i] = (alphas[i % 6] << 24) | ((0x132547u * (nj_u4)(i + 1)) & 0x00ffffffu);
        opaque[i] = source[i] | 0xff000000u;
    }
    memcpy(original, source, sizeof source);
    for (i = 0; i < 16; ++i) masks[i] = i % 3 ? 0x80010203u : 0x00010203u;

    for (fi = 0; fi < 3; ++fi)
    for (transform = 0; transform < 8; ++transform)
    for (xor_mode = 0; xor_mode < 3; ++xor_mode)
    for (masked = 0; masked < 2; ++masked)
    for (clipped = 0; clipped < 2; ++clipped) {
        tsurf actual, expected;
        nj_gfx g, reference;
        ts_init(&actual, 8, 8, formats[fi], 3, 0x7f385a7cu);
        ts_init(&expected, 8, 8, formats[fi], 3, 0x7f385a7cu);
        nj_gfx_init(&g, &actual.s);
        nj_gfx_init(&reference, &expected.s);
        g.translate_x = reference.translate_x = 1;
        g.translate_y = reference.translate_y = 1;
        g.use_xor = reference.use_xor = xor_mode == 2;
        g.xor_color = reference.xor_color = 0x80204010u;
        nj_gfx_set_clip(&g, clipped ? 1 : -1, clipped ? 1 : -1,
                        clipped ? 2 : 8, clipped ? 2 : 8);
        nj_gfx_set_clip(&reference, clipped ? 1 : -1, clipped ? 1 : -1,
                        clipped ? 2 : 8, clipped ? 2 : 8);
        nj_gfx_draw_region(&g, &image, 1, 0, 3, 4, transform,
                           xor_mode == 1, 0x40201008u, masked ? &mask : NULL,
                           0, 0, NJ_ROP_OPAQUE);
        nj_gfx_draw_region(&reference, &reference_image, 1, 0, 3, 4, transform,
                           xor_mode == 1, 0x40201008u, masked ? &mask : NULL,
                           0, 0, NJ_ROP_PAINT);
        CHECK(t, memcmp(actual.buf, expected.buf, (size_t)actual.s.stride * actual.s.height) == 0);
        CHECK(t, ts_pad_ok(&actual));
        CHECK(t, memcmp(source, original, sizeof source) == 0);
        ts_free(&actual);
        ts_free(&expected);
    }

    /* RGB has no stored alpha: OPAQUE still honors draw_rgb's global alpha,
     * just as PAINT does, instead of accidentally turning it into SET. */
    {
        static const int weights[] = { 0, 1, 128, 255 };
        const nj_u1 rgb[] = { 0x13, 0x57, 0x9b, 0xe1, 0x82, 0x24 };
        int weight;
        for (fi = 0; fi < 3; ++fi)
        for (weight = 0; weight < 4; ++weight)
        for (xor_mode = 0; xor_mode < 2; ++xor_mode) {
            tsurf actual, expected;
            nj_gfx g, reference;
            ts_init(&actual, 3, 2, formats[fi], 1, 0x7f385a7cu);
            ts_init(&expected, 3, 2, formats[fi], 1, 0x7f385a7cu);
            nj_gfx_init(&g, &actual.s);
            nj_gfx_init(&reference, &expected.s);
            g.use_xor = reference.use_xor = xor_mode;
            g.xor_color = reference.xor_color = 0x80204010u;
            nj_gfx_draw_rgb(&g, rgb, 6, weights[weight], 0, 0, 0, 0, 2, 1,
                            NJ_ROP_OPAQUE, NJ_TRANS_NONE);
            nj_gfx_draw_rgb(&reference, rgb, 6, weights[weight], 0, 0, 0, 0, 2, 1,
                            NJ_ROP_PAINT, NJ_TRANS_NONE);
            CHECK(t, memcmp(actual.buf, expected.buf, (size_t)actual.s.stride * actual.s.height) == 0);
            CHECK(t, ts_pad_ok(&actual));
            ts_free(&actual);
            ts_free(&expected);
        }
    }
}

/* ================================================================== */
/* 11. Clipping leaves everything outside untouched                    */
/* ================================================================== */
static void draw_scene(nj_gfx *g, const nj_image *img)
{
    nj_gfx_set_color(g, C_RED);
    nj_gfx_fill_rect(g, 1, 1, 20, 12);
    nj_gfx_set_color(g, C_BLUE);
    nj_gfx_rect(g, 3, 3, 18, 14);
    nj_gfx_set_color(g, C_GREEN);
    nj_gfx_line(g, 0, 0, 31, 23);
    nj_gfx_set_color(g, 0xFF101010u);
    nj_gfx_fill_arc(g, 6, 4, 18, 14, 30, 250);
    nj_gfx_triangle(g, 2, 20, 20, 8, 26, 22, 1);
    nj_gfx_draw_image(g, img, 12, 10, 0, 0, 8, 8);
    nj_gfx_set_stroke(g, NJ_STROKE_DOTTED);
    nj_gfx_set_color(g, C_WHITE);
    nj_gfx_line(g, 1, 22, 30, 2);
    nj_gfx_set_stroke(g, NJ_STROKE_SOLID);
}

static void test_clip_isolation(tctx *t)
{
    nj_u4 imgpx[64];
    nj_image img;
    tsurf ref, clipped, expected;
    nj_gfx g;
    int x, y, bad;

    printf("[11] clip isolation (checksum against a reference render)\n");

    for (x = 0; x < 64; x++) {
        imgpx[x] = 0xC0000000u | ((nj_u4)(x * 3 + 1) & 0x00FFFFFFu);
    }
    img.width = 8;
    img.height = 8;
    img.format = NJ_PIXFMT_ARGB8888;
    img.pixels = imgpx;
    img.has_alpha = 1;

    ts_init(&ref, 32, 24, NJ_PIXFMT_ARGB8888, 5, C_BLACK);
    ts_init(&clipped, 32, 24, NJ_PIXFMT_ARGB8888, 5, C_BLACK);
    ts_init(&expected, 32, 24, NJ_PIXFMT_ARGB8888, 5, C_BLACK);

    nj_gfx_init(&g, &ref.s);
    draw_scene(&g, &img);

    nj_gfx_init(&g, &clipped.s);
    nj_gfx_set_clip(&g, 7, 5, 17, 13);       /* device rect (7,5) 17x13 */
    draw_scene(&g, &img);

    /* Reference "what the clip allows": background everywhere, the unclipped
     * render inside the clip rectangle. */
    for (y = 0; y < 24; y++) {
        for (x = 0; x < 32; x++) {
            nj_u4 v = C_BLACK;

            if (x >= 7 && x < 24 && y >= 5 && y < 18) {
                v = nj_surface_get(&ref.s, x, y);
            }
            nj_surface_set(&expected.s, x, y, v);
        }
    }

    bad = 0;
    for (y = 0; y < 24 && !bad; y++) {
        for (x = 0; x < 32; x++) {
            if (nj_surface_get(&clipped.s, x, y)
                != nj_surface_get(&expected.s, x, y)) {
                printf("  FAIL: clipped scene differs at (%d,%d)\n", x, y);
                bad = 1;
                break;
            }
        }
    }
    t->checks++;
    if (bad) {
        t->fails++;
    }
    CHECK(t, ts_checksum(&clipped) == ts_checksum(&expected));
    /* The scene really did draw something, so the comparison above means
     * something. */
    CHECK(t, ts_checksum(&ref) != ts_checksum(&expected));
    CHECK(t, ts_pad_ok(&ref) && ts_pad_ok(&clipped) && ts_pad_ok(&expected));

    ts_free(&expected);
    ts_free(&clipped);
    ts_free(&ref);
}

/* ================================================================== */
/* 12. Stride guard band vs. wildly out-of-range coordinates           */
/* ================================================================== */
static void wild_batch(nj_gfx *g, const nj_image *img, const nj_u1 *rgb)
{
    const int big = INT_MAX;
    const int neg = INT_MIN;

    nj_gfx_set_color(g, C_RED);
    nj_gfx_pixel(g, neg, neg);
    nj_gfx_pixel(g, big, big);
    nj_gfx_pixel(g, 100000, -100000);
    nj_gfx_line(g, neg, neg, big, big);
    nj_gfx_line(g, neg, big, big, neg);
    nj_gfx_line(g, -100000, 5, 100000, 5);
    nj_gfx_rect(g, neg, neg, big, big);
    nj_gfx_rect(g, -100000, -100000, 200000, 200000);
    nj_gfx_fill_rect(g, neg, neg, big, big);
    nj_gfx_fill_rect(g, -100000, -100000, 200000, 200000);
    nj_gfx_round_rect(g, neg, neg, big, big, big, big);
    nj_gfx_fill_round_rect(g, -100000, -100000, 200000, 200000, 99999, 99999);
    nj_gfx_arc(g, neg, neg, big, big, neg, big);
    nj_gfx_arc(g, -100000, -100000, 200000, 200000, 0, 360);
    nj_gfx_fill_arc(g, neg, neg, big, big, 0, 360);
    nj_gfx_fill_arc(g, -100000, 3, 200000, 9, -720, 1440);
    nj_gfx_triangle(g, neg, neg, big, neg, 0, big, 1);
    nj_gfx_triangle(g, neg, big, big, neg, 3, 3, 0);
    nj_gfx_draw_image(g, img, neg, neg, neg, neg, big, big);
    nj_gfx_draw_image(g, img, 100000, -100000, 0, 0, 8, 8);
    nj_gfx_draw_image_rop(g, img, neg, neg, 0, 0, 8, 8, NJ_ROP_SET,
                          NJ_TRANS_MIRROR_ROT90);
    nj_gfx_draw_image_rop(g, img, big, big, 0, 0, 8, 8, NJ_ROP_PAINT,
                          NJ_TRANS_ROT270);
    nj_gfx_draw_rgb(g, rgb, 8 * 3, 128, neg, neg, 0, 0, 8, 8, NJ_ROP_PAINT,
                    NJ_TRANS_ROT90);
    nj_gfx_draw_region(g, img, 0, 0, 8, 8, NJ_TRANS_ROT180, 1, C_GREEN,
                       NULL, neg, big, NJ_ROP_SET);
    nj_gfx_clear(g, C_BLUE);
}

static void test_guard_band(tctx *t)
{
    nj_u4 imgpx[64];
    nj_u1 rgb[8 * 8 * 4];
    nj_image img;
    tsurf ts;
    nj_gfx g;
    int i;

    printf("[12] stride guard band with extreme coordinates\n");

    for (i = 0; i < 64; i++) {
        imgpx[i] = 0xFF000000u | ((nj_u4)i * 0x00010101u);
    }
    for (i = 0; i < (int)sizeof rgb; i++) {
        rgb[i] = (nj_u1)(i * 7);
    }
    img.width = 8;
    img.height = 8;
    img.format = NJ_PIXFMT_ARGB8888;
    img.pixels = imgpx;
    img.has_alpha = 1;

    /* 16-bit panel with a generous pad, and a 32-bit panel with an odd pad so
     * that every row is misaligned for 4-byte access. */
    ts_init(&ts, 21, 9, NJ_PIXFMT_RGB565, 16, C_BLACK);
    nj_gfx_init(&g, &ts.s);
    wild_batch(&g, &img, rgb);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);

    ts_init(&ts, 21, 9, NJ_PIXFMT_ARGB8888, 13, 0x00000000u);
    nj_gfx_init(&g, &ts.s);
    wild_batch(&g, &img, rgb);
    CHECK(t, ts_pad_ok(&ts));

    /* Same batch, but everything confined to a tiny clip. */
    nj_gfx_set_clip(&g, 2, 2, 3, 3);
    wild_batch(&g, &img, rgb);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);

    /* RGB888 too. */
    ts_init(&ts, 21, 9, NJ_PIXFMT_RGB888, 7, C_BLACK);
    nj_gfx_init(&g, &ts.s);
    wild_batch(&g, &img, rgb);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 13. Text anchors (through the throwaway stub font)                  */
/* ================================================================== */
static void test_text_anchors(tctx *t)
{
    static const nj_u2 two[2] = { 'A', 'B' };
    tsurf ts;
    nj_gfx g;

    printf("[13] draw_text anchor maths (stub font)\n");

    /* The stub font is a 6x8 cell that paints a hollow 5x7 box at the cell
     * origin, so "AB" is 12 wide and 8 tall. */
    ts_init(&ts, 48, 32, NJ_PIXFMT_RGB565, 4, C_WHITE);
    nj_gfx_init(&g, &ts.s);
    nj_gfx_set_color(&g, C_BLACK);

    nj_gfx_draw_text(&g, two, 2, 20, 20, NJ_ANCHOR_TOP | NJ_ANCHOR_LEFT);
    PX(t, &ts, 20, 20, C_BLACK, "TOP|LEFT starts at the anchor");
    PX(t, &ts, 26, 20, C_BLACK, "second cell at x+6");
    PX(t, &ts, 22, 23, C_WHITE, "glyph box is hollow");
    PX(t, &ts, 19, 20, C_WHITE, "nothing left of the anchor");

    ts_clear(&ts, C_WHITE);
    nj_gfx_draw_text(&g, two, 2, 20, 20, NJ_ANCHOR_TOP | NJ_ANCHOR_HCENTER);
    PX(t, &ts, 14, 20, C_BLACK, "TOP|HCENTER starts at x - width/2");
    PX(t, &ts, 19, 20, C_WHITE, "HCENTER leaves the anchor column empty");

    ts_clear(&ts, C_WHITE);
    nj_gfx_draw_text(&g, two, 2, 20, 20, NJ_ANCHOR_TOP | NJ_ANCHOR_RIGHT);
    PX(t, &ts, 8, 20, C_BLACK, "TOP|RIGHT starts at x - width");
    PX(t, &ts, 18, 20, C_BLACK, "RIGHT text reaches the anchor - 1");
    PX(t, &ts, 19, 20, C_WHITE, "RIGHT text stops before the anchor");

    ts_clear(&ts, C_WHITE);
    nj_gfx_draw_text(&g, two, 2, 20, 20, NJ_ANCHOR_BOTTOM | NJ_ANCHOR_LEFT);
    PX(t, &ts, 20, 12, C_BLACK, "BOTTOM puts the box above the anchor (y-8)");
    PX(t, &ts, 20, 20, C_WHITE, "BOTTOM leaves the anchor row empty");

    ts_clear(&ts, C_WHITE);
    nj_gfx_draw_text(&g, two, 2, 20, 20, 64 | NJ_ANCHOR_LEFT);  /* BASELINE */
    PX(t, &ts, 20, 14, C_BLACK, "BASELINE puts the box at y - ascent (y-6)");

    ts_clear(&ts, C_WHITE);
    nj_gfx_draw_text(&g, two, 2, 20, 20, 0);                   /* == TOP|LEFT */
    PX(t, &ts, 20, 20, C_BLACK, "anchor 0 means TOP|LEFT");

    /* Text obeys clip and translate like any other primitive. */
    ts_clear(&ts, C_WHITE);
    nj_gfx_translate(&g, 2, 3);
    nj_gfx_set_clip(&g, 0, 0, 7, 7);
    nj_gfx_draw_text(&g, two, 2, 0, 0, NJ_ANCHOR_TOP | NJ_ANCHOR_LEFT);
    PX(t, &ts, 2, 3, C_BLACK, "translated text origin");
    PX(t, &ts, 8, 3, C_BLACK, "text fills the clip's last column");
    PX(t, &ts, 9, 3, C_WHITE, "text clipped on the right");
    nj_gfx_translate(&g, -2, -3);
    nj_gfx_set_clip(&g, 0, 0, 48, 32);

    nj_gfx_draw_char(&g, 'A', 40, 28);
    PX(t, &ts, 40, 28, C_BLACK, "draw_char honours the glyph origin");
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* ================================================================== */
/* 14. Demo scene dump                                                 */
/* ================================================================== */
static void write_ppm_demo(tctx *t)
{
    tsurf ts;
    nj_gfx g;
    FILE *f;
    const char *path = "tests/out/gfx_demo.ppm";
    int x, y;
    unsigned long written;

    printf("[14] PPM demo dump\n");

    ts_init(&ts, 200, 140, NJ_PIXFMT_RGB565, 0, 0xFF102040u);
    nj_gfx_init(&g, &ts.s);

    /* Sky gradient bands. */
    for (y = 0; y < 140; y += 10) {
        nj_gfx_set_color(&g, 0xFF000000u | ((nj_u4)(y * 3 / 4) << 16)
                               | ((nj_u4)(y * 2 / 3) << 8) | 0x60u);
        nj_gfx_fill_rect(&g, 0, y, 200, 10);
    }

    /* A big filled circle with a wedge cut out, plus its outline. */
    nj_gfx_set_color(&g, 0xFFFFD040u);
    nj_gfx_fill_arc(&g, 20, 20, 80, 80, 30, 300);
    nj_gfx_set_color(&g, 0xFF101010u);
    nj_gfx_arc(&g, 20, 20, 80, 80, 0, 360);

    /* Rounded rectangle, outline and fill. */
    nj_gfx_set_color(&g, 0xFF205020u);
    nj_gfx_fill_round_rect(&g, 115, 15, 70, 45, 24, 20);
    nj_gfx_set_color(&g, 0xFFA0FFA0u);
    nj_gfx_round_rect(&g, 115, 15, 70, 45, 24, 20);

    /* Triangle and a dotted frame. */
    nj_gfx_set_color(&g, 0xFFC04040u);
    nj_gfx_triangle(&g, 20, 120, 80, 60, 130, 120, 1);
    nj_gfx_set_color(&g, 0xFFFFFFFFu);
    nj_gfx_set_stroke(&g, NJ_STROKE_DOTTED);
    nj_gfx_rect(&g, 2, 2, 195, 135);
    nj_gfx_set_stroke(&g, NJ_STROKE_SOLID);

    /* Blit a small ARGB sprite (a checkerboard with an alpha ramp). */
    {
        nj_u4 px[16 * 16];
        nj_image img;
        int i;

        for (i = 0; i < 16 * 16; i++) {
            nj_u4 a = (nj_u4)(0x40 + (i / 16) * 12);
            nj_u4 c = ((i / 4 + i % 4) & 1) ? 0x00FFE0A0u : 0x004080FFu;
            px[i] = (a << 24) | c;
        }
        img.width = 16;
        img.height = 16;
        img.format = NJ_PIXFMT_ARGB8888;
        img.pixels = px;
        img.has_alpha = 1;
        nj_gfx_draw_image(&g, &img, 150, 90, 0, 0, 16, 16);
        nj_gfx_draw_image_rop(&g, &img, 170, 90, 0, 0, 16, 16, NJ_ROP_PAINT,
                              NJ_TRANS_ROT90);
        nj_gfx_set_color(&g, 0xFFFFFFFFu);
        nj_gfx_set_font(&g, NULL);
        {
            static const nj_u2 msg[5] = { 'n', 'j', '2', 'm', 'e' };

            nj_gfx_draw_text(&g, msg, 5, 100, 130,
                             NJ_ANCHOR_BOTTOM | NJ_ANCHOR_HCENTER);
        }
        nj_gfx_set_xor(&g, 0x00FFFFFFu);
        nj_gfx_line(&g, 120, 120, 195, 70);
        nj_gfx_clear_xor(&g);
    }

    f = fopen(path, "wb");
    if (!f) {
        path = "gfx_demo.ppm";
        f = fopen(path, "wb");
    }
    CHECK(t, f != NULL);
    if (!f) {
        ts_free(&ts);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", ts.s.width, ts.s.height);
    written = 0;
    for (y = 0; y < ts.s.height; y++) {
        for (x = 0; x < ts.s.width; x++) {
            nj_u4 v = nj_surface_get(&ts.s, x, y);
            unsigned char rgb[3];

            rgb[0] = (unsigned char)((v >> 16) & 0xFFu);
            rgb[1] = (unsigned char)((v >> 8) & 0xFFu);
            rgb[2] = (unsigned char)(v & 0xFFu);
            written += (unsigned long)fwrite(rgb, 1u, 3u, f);
        }
    }
    fclose(f);
    CHECK(t, written == (unsigned long)ts.s.width * (unsigned long)ts.s.height * 3ul);
    printf("      wrote %s (%lu bytes of pixels)\n", path, written);
    CHECK(t, ts_pad_ok(&ts));
    ts_free(&ts);
}

/* Forward Sprite transform for a slow source-ordered reference raster.
 * The production blitter traverses destination rows and inverse-maps. */
static void ref_transform(int tr, int x, int y, int w, int h, int *dx, int *dy)
{
    switch (tr) {
    case NJ_TRANS_MIRROR_ROT180: *dx = x; *dy = h - 1 - y; break;
    case NJ_TRANS_MIRROR: *dx = w - 1 - x; *dy = y; break;
    case NJ_TRANS_ROT180: *dx = w - 1 - x; *dy = h - 1 - y; break;
    case NJ_TRANS_MIRROR_ROT270: *dx = y; *dy = x; break;
    case NJ_TRANS_ROT90: *dx = h - 1 - y; *dy = x; break;
    case NJ_TRANS_ROT270: *dx = y; *dy = w - 1 - x; break;
    case NJ_TRANS_MIRROR_ROT90: *dx = h - 1 - y; *dy = w - 1 - x; break;
    default: *dx = x; *dy = y; break;
    }
}

static void test_transform_boundaries(tctx *t)
{
    static const int formats[] = {
        NJ_PIXFMT_RGB565, NJ_PIXFMT_RGB888, NJ_PIXFMT_ARGB8888
    };
    static const int sizes[][2] = { {3, 2}, {1, 1}, {1, 4}, {4, 1}, {5, 3} };
    static const struct {
        int dx, dy, cx, cy, cw, ch;
    } cases[] = {
        {0, 3, 0, 0, 9, 8},       /* whole image */
        {0, 3, 3, 3, 1, 1},       /* one pixel, or completely clipped */
        {0, 3, 0, 3, 9, 1},       /* one destination row */
        {0, 3, 3, 0, 1, 8},       /* one destination column */
        {-3, 0, 0, 0, 9, 8},      /* top/left outside the surface */
        {6, 7, 0, 0, 9, 8},       /* bottom/right outside the surface */
        {0, 3, 0, 0, 0, 8}        /* empty clip */
    };
    static const nj_u4 alpha[] = {0u, 1u, 127u, 128u, 254u, 255u};
    nj_u1 source[6 * (7 * 4 + 2) + 2], saved[sizeof source];
    nj_u1 actual[8 * (9 * 4 + 5) + 2], expected[sizeof actual];
    int f, entry, z, tr, paint, c;

    printf("[15] transformed copies: formats, unaligned buffers, stride and clip\n");
    for (f = 0; f < 3; f++) {
        int fmt = formats[f], bpp = fmt_bpp_of(fmt);

        /* drawRGB has a byte stride, which may include padding. */
        for (entry = 0; entry < (fmt == NJ_PIXFMT_RGB888 ? 2 : 1); entry++) {
            nj_surface src;
            nj_image img;
            int x, y;

            memset(source, SENTINEL, sizeof source);
            memset(&src, 0, sizeof src);
            memset(&img, 0, sizeof img);
            src.width = 7; src.height = 6; src.format = fmt;
            src.stride = 7 * bpp + (entry ? 2 : 0);
            src.pixels = source + 1;
            for (y = 0; y < 6; y++) {
                for (x = 0; x < 7; x++) {
                    nj_u4 color = (alpha[(x + y * 7) % 6] << 24)
                        | ((nj_u4)(19 + x * 31) << 16)
                        | ((nj_u4)(7 + y * 43) << 8) | (nj_u4)(x + y * 7);
                    nj_surface_set(&src, x, y, color);
                }
            }
            memcpy(saved, source, sizeof source);
            img.width = 7; img.height = 6; img.format = fmt;
            img.pixels = (nj_u4 *)(void *)(source + 1);
            img.has_alpha = 1;
            for (z = 0; z < 5; z++) {
                int w = sizes[z][0], h = sizes[z][1];
                for (tr = 0; tr < 8; tr++) {
                    for (paint = 0; paint < 2; paint++) {
                        int rop = paint ? NJ_ROP_PAINT : NJ_ROP_SET;
                        for (c = 0; c < (int)(sizeof cases / sizeof cases[0]); c++) {
                            tsurf ts, ref;
                            nj_gfx g;
                            int same;

                            memset(actual, SENTINEL, sizeof actual);
                            memset(expected, SENTINEL, sizeof expected);
                            memset(&ts, 0, sizeof ts);
                            ts.buf = actual + 1; ts.bpp = bpp; ts.pad = 5;
                            ts.s.width = 9; ts.s.height = 8; ts.s.format = fmt;
                            ts.s.stride = 9 * bpp + ts.pad;
                            ts.s.pixels = ts.buf;
                            ref = ts; ref.buf = expected + 1;
                            ref.s.pixels = ref.buf;
                            nj_surface_fill(&ts.s, 0x7F476B9Du);
                            nj_surface_fill(&ref.s, 0x7F476B9Du);
                            nj_gfx_init(&g, &ts.s);
                            nj_gfx_translate(&g, 2, -1);
                            nj_gfx_set_clip(&g, cases[c].cx - 2, cases[c].cy + 1,
                                            cases[c].cw, cases[c].ch);
                            if (entry) {
                                nj_gfx_draw_rgb(&g, source + 1, src.stride, 255,
                                                cases[c].dx, cases[c].dy, 1, 1,
                                                w, h, rop, TRANS_CASES[tr].transform);
                            } else {
                                nj_gfx_draw_region(&g, &img, 1, 1, w, h,
                                                   TRANS_CASES[tr].transform,
                                                   0, 0, NULL,
                                                   cases[c].dx, cases[c].dy, rop);
                            }
                            for (y = 0; y < h; y++) {
                                for (x = 0; x < w; x++) {
                                    int dx, dy;
                                    nj_u4 color = nj_surface_get(&src, 1 + x, 1 + y);

                                    ref_transform(TRANS_CASES[tr].transform,
                                                  x, y, w, h, &dx, &dy);
                                    dx += cases[c].dx + 2;
                                    dy += cases[c].dy - 1;
                                    if (dx < cases[c].cx || dy < cases[c].cy
                                        || dx >= cases[c].cx + cases[c].cw
                                        || dy >= cases[c].cy + cases[c].ch
                                        || dx < 0 || dy < 0 || dx >= 9 || dy >= 8) {
                                        continue;
                                    }
                                    if (paint) {
                                        nj_gfx_blend_pixel(&ref.s, dx, dy, color, 255);
                                    } else {
                                        nj_surface_set(&ref.s, dx, dy, color);
                                    }
                                }
                            }
                            same = memcmp(actual, expected, sizeof actual) == 0;
                            if (!same) {
                                printf("  fmt=%d entry=%d size=%dx%d tr=%s paint=%d clip=%d\n",
                                       fmt, entry, w, h, trans_name(TRANS_CASES[tr].transform),
                                       paint, c);
                            }
                            CHECK(t, same);
                            CHECK(t, ts_pad_ok(&ts));
                        }
                    }
                }
            }
            CHECK(t, memcmp(source, saved, sizeof source) == 0);
        }
    }
}

static void test_image_region_limits(tctx *t)
{
    static const int extents[][4] = {
        {1, 1, INT_MAX, 2},
        {1, 1, 2, INT_MAX},
        {1, 1, INT_MAX, INT_MAX},
        {INT_MIN, 1, INT_MAX, INT_MAX},
        {1, INT_MIN, INT_MAX, INT_MAX},
        {INT_MAX, 1, INT_MAX, INT_MAX},
        {1, INT_MAX, INT_MAX, INT_MAX}
    };
    nj_u4 pixels[9] = {
        0xFF010203u, 0xFF112233u, 0xFF445566u,
        0xFF778899u, 0x00123456u, 0x7F89ABCDu,
        0xFF102030u, 0xFE765432u, 0xFFABCDEFu
    };
    nj_image img;
    tsurf actual, expected;
    nj_gfx g, ref;
    int tr, c;

    printf("[16] source region limits: overflowing extents and extreme origins\n");
    memset(&img, 0, sizeof img);
    img.width = 3; img.height = 3; img.format = NJ_PIXFMT_ARGB8888;
    img.pixels = pixels; img.has_alpha = 1;
    ts_init(&actual, 8, 8, NJ_PIXFMT_ARGB8888, 5, C_WHITE);
    ts_init(&expected, 8, 8, NJ_PIXFMT_ARGB8888, 5, C_WHITE);
    nj_gfx_init(&g, &actual.s);
    nj_gfx_init(&ref, &expected.s);
    for (tr = 0; tr < 8; tr++) {
        for (c = 0; c < (int)(sizeof extents / sizeof extents[0]); c++) {
            ts_clear(&actual, C_WHITE);
            ts_clear(&expected, C_WHITE);
            /* Positive source origins leave exactly a 2x2 subregion.  The
             * INT_MIN/INT_MAX origin cases have no source pixels left. */
            if (c < 3) {
                nj_gfx_draw_image_rop(&ref, &img, 1, 1, 1, 1, 2, 2,
                                      NJ_ROP_SET, TRANS_CASES[tr].transform);
            }
            nj_gfx_draw_image_rop(&g, &img, 1, 1,
                                  extents[c][0], extents[c][1],
                                  extents[c][2], extents[c][3],
                                  NJ_ROP_SET, TRANS_CASES[tr].transform);
            CHECK(t, memcmp(actual.buf, expected.buf,
                             (size_t)actual.s.stride * actual.s.height) == 0);
            CHECK(t, ts_pad_ok(&actual));
        }
    }
    ts_free(&actual);
    ts_free(&expected);
}

/* Exercise all four tail lengths in destination order. Alternate rows
 * start with a mixed group and continue with opaque and clear runs. */
static void test_paint565_transformed_groups(tctx *t)
{
    enum { IW = 25, IH = 23, W = 23, H = 21, TARGET = 26 };
    nj_u4 pixels[IW * IH];
    nj_image img = {IW, IH, NJ_PIXFMT_ARGB8888, pixels, 1};

    for (int pad = 0; pad <= 1; ++pad) {
        tsurf actual, ref;
        nj_gfx g;
        ts_init(&actual, TARGET, TARGET, NJ_PIXFMT_RGB565, pad, C_WHITE);
        ts_init(&ref, TARGET, TARGET, NJ_PIXFMT_RGB565, pad, C_WHITE);
        nj_gfx_init(&g, &actual.s);
        nj_gfx_translate(&g, 1, 1);
        for (int width = 16; width <= 19; ++width)
        for (int tr = 0; tr < 8; ++tr) {
            int transform = TRANS_CASES[tr].transform;
            nj_gfx_set_clip(&g, 1, 0, width, TARGET - 1);
            ts_clear(&actual, C_WHITE);
            ts_clear(&ref, C_WHITE);
            memset(pixels, 0x5a, sizeof pixels);
            for (int y = 0; y < H; ++y) {
                for (int x = 0; x < W; ++x) {
                    int i, j;
                    ref_transform(transform, x, y, W, H, &i, &j);
                    int pos = (j & 1) ? 20 - i : i;
                    nj_u4 alpha = pos < 5 ? 0 : pos < 9 ? 255 : (nj_u4)(1 + 11 * pos);
                    nj_u4 rgb = ((nj_u4)(x + y * IW) * 2654435761u) & 0x00ffffffu;
                    nj_u4 color = (alpha << 24) | rgb;
                    pixels[(y + 1) * IW + x + 1] = color;
                    if (i >= 1 && i <= width) nj_gfx_blend_pixel(&ref.s, i + 1, j + 1, color, 255);
                }
            }
            nj_gfx_draw_region(&g, &img, 1, 1, W, H, transform,
                               0, 0, NULL, 0, 0, NJ_ROP_PAINT);
            CHECK(t, memcmp(actual.buf, ref.buf, (size_t)actual.s.stride * TARGET) == 0);
            CHECK(t, ts_pad_ok(&actual));
        }
        ts_free(&actual);
        ts_free(&ref);
    }
}

/* Source-ordered differential oracle for transformed compositing.  The
 * reference uses the public single-pixel blend and forward transform. */
static void test_transform_compositing(tctx *t)
{
    static const int formats[] = {NJ_PIXFMT_RGB565, NJ_PIXFMT_RGB888, NJ_PIXFMT_ARGB8888};
    static const int sizes[][2] = {{7, 5}, {1, 1}, {1, 5}, {5, 1}};
    static const int clips[][6] = {
        {0, 3, 0, 0, 11, 10}, {0, 3, 3, 3, 1, 1},
        {-3, 0, 0, 0, 11, 10}, {7, 8, 0, 0, 11, 10}, {0, 3, 0, 0, 0, 10}
    };
    static const nj_u4 alphas[] = {0, 1, 2, 63, 127, 128, 254, 255};
    nj_u1 source[9 * 8 * 4 + 2], maskbuf[9 * 8 * 4 + 2];
    nj_u1 saved[sizeof source], savedmask[sizeof maskbuf];
    nj_u1 actual[10 * (11 * 4 + 5) + 2], expected[sizeof actual];
    nj_surface src;
    nj_image img, mask;
    int f, z, tr, paint, masked, xm, c, x, y;

    printf("[17] transformed compositing: alpha, masks, XOR and clip\n");
    memset(source, SENTINEL, sizeof source);
    memset(maskbuf, SENTINEL, sizeof maskbuf);
    memset(&src, 0, sizeof src); memset(&img, 0, sizeof img); memset(&mask, 0, sizeof mask);
    src.pixels = source + 1; src.width = 9; src.height = 8;
    src.stride = 9 * 4; src.format = NJ_PIXFMT_ARGB8888;
    img.pixels = (nj_u4 *)(void *)(source + 1); img.width = 9; img.height = 8;
    img.format = NJ_PIXFMT_ARGB8888; img.has_alpha = 1;
    mask.pixels = (nj_u4 *)(void *)(maskbuf + 1); mask.width = 9; mask.height = 8;
    mask.format = NJ_PIXFMT_ARGB8888;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 9; x++) {
            nj_u4 mc = alphas[(x + y * 3) % 8] << 24;
            nj_surface_set(&src, x, y, (alphas[(x + y * 9) % 8] << 24)
                           | (nj_u4)(0x145321 + x * 17231 + y * 39271));
            memcpy(maskbuf + 1 + (y * 9 + x) * 4, &mc, 4);
        }
    }
    memcpy(saved, source, sizeof source); memcpy(savedmask, maskbuf, sizeof maskbuf);
    for (f = 0; f < 3; f++) {
        int bpp = fmt_bpp_of(formats[f]);
        tsurf ts, ref;
        memset(&ts, 0, sizeof ts);
        ts.buf = actual + 1; ts.bpp = bpp; ts.pad = 5;
        ts.s.pixels = ts.buf; ts.s.width = 11; ts.s.height = 10;
        ts.s.stride = 11 * bpp + 5; ts.s.format = formats[f];
        ref = ts; ref.buf = expected + 1; ref.s.pixels = ref.buf;
        for (z = 0; z < 4; z++) {
            int w = sizes[z][0], h = sizes[z][1];
            for (tr = 0; tr < 8; tr++) {
                for (paint = 0; paint < 2; paint++) {
                    for (masked = 0; masked < 2; masked++) {
                        for (xm = 0; xm < 3; xm++) {
                            for (c = 0; c < 5; c++) {
                                nj_gfx g;
                                nj_u4 xc = xm == 1 ? 0x8372A61Du : 0x4F183B97u;
                                int same;
                                memset(actual, SENTINEL, sizeof actual);
                                memset(expected, SENTINEL, sizeof expected);
                                nj_surface_fill(&ts.s, 0x65476B9Du);
                                nj_surface_fill(&ref.s, 0x65476B9Du);
                                nj_gfx_init(&g, &ts.s); nj_gfx_translate(&g, 2, -1);
                                nj_gfx_set_clip(&g, clips[c][2] - 2, clips[c][3] + 1,
                                                clips[c][4], clips[c][5]);
                                if (xm == 2) nj_gfx_set_xor(&g, xc);
                                nj_gfx_draw_region(&g, &img, 1, 1, w, h,
                                                   TRANS_CASES[tr].transform, xm == 1, xc,
                                                   masked ? &mask : NULL, clips[c][0], clips[c][1],
                                                   paint ? NJ_ROP_PAINT : NJ_ROP_SET);
                                for (y = 0; y < h; y++) {
                                    for (x = 0; x < w; x++) {
                                        int i, j, dx, dy;
                                        nj_u4 color = nj_surface_get(&src, x + 1, y + 1), mc;
                                        ref_transform(TRANS_CASES[tr].transform, x, y, w, h, &i, &j);
                                        dx = i + clips[c][0] + 2; dy = j + clips[c][1] - 1;
                                        if (dx < clips[c][2] || dy < clips[c][3]
                                            || dx >= clips[c][2] + clips[c][4]
                                            || dy >= clips[c][3] + clips[c][5]
                                            || dx < 0 || dy < 0 || dx >= 11 || dy >= 10) continue;
                                        memcpy(&mc, maskbuf + 1 + (j * 9 + i) * 4, 4);
                                        if (masked && (mc >> 24) == 0) continue;
                                        if (xm) {
                                            if (!paint || (color >> 24) != 0)
                                                nj_surface_set(&ref.s, dx, dy,
                                                    nj_surface_get(&ref.s, dx, dy) ^ color ^ xc);
                                        } else if (paint) {
                                            nj_gfx_blend_pixel(&ref.s, dx, dy, color, 255);
                                        } else {
                                            nj_surface_set(&ref.s, dx, dy, color);
                                        }
                                    }
                                }
                                same = memcmp(actual, expected, sizeof actual) == 0;
                                if (!same) printf("  fmt=%d size=%dx%d tr=%d paint=%d mask=%d xor=%d clip=%d\n",
                                                  formats[f], w, h, tr, paint, masked, xm, c);
                                CHECK(t, same);
                            }
                        }
                    }
                }
            }
        }
        /* Every source alpha, varying destination alpha and channel rounding.
         * A 1x1 region also exercises all transformed row-start directions. */
        for (tr = 0; tr < 8; tr++) {
            for (x = 0; x < 256; x++) {
                nj_gfx g;
                nj_u4 color = ((nj_u4)x << 24) | (nj_u4)(0x872143 + x * 1967);
                memset(actual, SENTINEL, sizeof actual); memset(expected, SENTINEL, sizeof expected);
                nj_surface_fill(&ts.s, ((nj_u4)(255 - x) << 24) | 0x426198u);
                nj_surface_fill(&ref.s, ((nj_u4)(255 - x) << 24) | 0x426198u);
                nj_surface_set(&src, 1, 1, color);
                nj_gfx_init(&g, &ts.s);
                nj_gfx_draw_region(&g, &img, 1, 1, 1, 1, TRANS_CASES[tr].transform,
                                   0, 0, NULL, 2, 3, NJ_ROP_PAINT);
                nj_gfx_blend_pixel(&ref.s, 2, 3, color, 255);
                CHECK(t, memcmp(actual, expected, sizeof actual) == 0);
            }
        }
        memcpy(source, saved, sizeof source);
    }
    CHECK(t, memcmp(source, saved, sizeof source) == 0);
    CHECK(t, memcmp(maskbuf, savedmask, sizeof maskbuf) == 0);
}

/* A transformed self-blit observes earlier destination writes one pixel at
 * a time. Cover both the image API and its software callback replay. */
static void test_transform_alias(tctx *t)
{
    for (int mode = 0; mode < 4; ++mode) {
        int replay = mode >= 2, rop = mode & 1 ? NJ_ROP_SET : NJ_ROP_PAINT;
        for (int shift = -1; shift <= 1; ++shift) {
            nj_u4 data[10], expected[10];
            nj_u4 *dst = data + 1 + shift, *src = data + 1;
            nj_surface s = {dst, 8, 1, 32, NJ_PIXFMT_ARGB8888, 4};
            nj_image img = {8, 1, NJ_PIXFMT_ARGB8888, src, 0};
            nj_gfx g;
            for (int i = 0; i < 10; ++i) expected[i] = data[i] = 0xff123400u + (nj_u4)i;
            for (int i = 0; i < 8; ++i) expected[1 + shift + i] = expected[1 + 7 - i];
            nj_gfx_init(&g, &s);
            if (replay) {
                nj_gfx_blit b = {.pixels = (const nj_u1 *)src, .stride = 32, .format = img.format,
                    .width = 8, .height = 1, .transform = NJ_TRANS_MIRROR, .rop = rop,
                    .alpha = 255, .clip_w = 8, .clip_h = 1};
                nj_gfx_blit_software(&g, &b);
            } else {
                nj_gfx_draw_image_rop(&g, &img, 0, 0, 0, 0, 8, 1, rop, NJ_TRANS_MIRROR);
            }
            CHECK(t, memcmp(data, expected, sizeof data) == 0);
        }
    }

    for (int shift = 0; shift <= 4; shift += 2) {
        nj_u4 data[10], expected[10];
        nj_surface dst = {(nj_u1 *)data + shift, 8, 1, 16, NJ_PIXFMT_RGB565, 2};
        nj_surface ref = dst;
        nj_image img = {8, 1, NJ_PIXFMT_ARGB8888, data + 1, 1};
        nj_gfx g;
        ref.pixels = (nj_u1 *)expected + shift;
        for (int i = 0; i < 10; ++i)
            expected[i] = data[i] = 0xff000000u | ((nj_u4)i * 2654435761u & 0x00ffffffu);
        for (int i = 0; i < 8; ++i)
            nj_gfx_blend_pixel(&ref, i, 0, expected[8 - i], 255);
        nj_gfx_init(&g, &dst);
        nj_gfx_draw_image_rop(&g, &img, 0, 0, 0, 0, 8, 1, NJ_ROP_PAINT, NJ_TRANS_MIRROR);
        CHECK(t, memcmp(data, expected, sizeof data) == 0);
    }
}

static void test_short_masks(tctx *t)
{
    static const int dimensions[][2] = {{1, 1}, {2, 3}, {5, 1}, {1, 5}};
    static const int positions[][2] = {{1, 1}, {-1, -1}, {-2, 0}, {0, -3}};
    nj_u4 pixels[5 * 3];
    nj_image img, mask;
    int d, p, tr, paint, x, y;

    printf("[18] short destination-local masks: dimensions, stride and negative positions\n");
    memset(&img, 0, sizeof img); memset(&mask, 0, sizeof mask);
    img.pixels = pixels; img.width = 5; img.height = 3; img.format = NJ_PIXFMT_ARGB8888;
    for (x = 0; x < 15; x++) pixels[x] = 0xFF123456u + (nj_u4)(x * 2137);
    mask.format = NJ_PIXFMT_ARGB8888;
    for (d = 0; d < 4; d++) {
        int mw = dimensions[d][0], mh = dimensions[d][1];
        /* Exact allocation makes both a short row and a short height visible
         * to ASan; extra guard storage would hide the old overread. */
        mask.pixels = (nj_u4 *)malloc((size_t)mw * mh * 4);
        if (!mask.pixels) { CHECK(t, 0); return; }
        mask.width = mw; mask.height = mh;
        for (x = 0; x < mw * mh; x++) mask.pixels[x] = x % 3 ? 0x01000000u : 0xFF000000u;
        for (tr = 0; tr < 8; tr++) {
            for (p = 0; p < 4; p++) {
                for (paint = 0; paint < 2; paint++) {
                    tsurf ts, ref;
                    nj_gfx g;
                    ts_init(&ts, 7, 7, NJ_PIXFMT_ARGB8888, 5, 0x73234567u);
                    ts_init(&ref, 7, 7, NJ_PIXFMT_ARGB8888, 5, 0x73234567u);
                    nj_gfx_init(&g, &ts.s);
                    nj_gfx_translate(&g, 1, -1);
                    nj_gfx_set_clip(&g, 0, 1, 5, 6);
                    nj_gfx_draw_region(&g, &img, 0, 0, 5, 3, TRANS_CASES[tr].transform,
                                       0, 0, &mask, positions[p][0] - 1, positions[p][1] + 1,
                                       paint ? NJ_ROP_PAINT : NJ_ROP_SET);
                    for (y = 0; y < 3; y++) {
                        for (x = 0; x < 5; x++) {
                            int i, j, dx, dy;
                            ref_transform(TRANS_CASES[tr].transform, x, y, 5, 3, &i, &j);
                            dx = positions[p][0] + i; dy = positions[p][1] + j;
                            if (i >= mw || j >= mh || dx < 1 || dy < 0 || dx >= 6 || dy >= 6) continue;
                            nj_surface_set(&ref.s, dx, dy, pixels[y * 5 + x]);
                        }
                    }
                    CHECK(t, memcmp(ts.buf, ref.buf, (size_t)ts.s.stride * ts.s.height) == 0);
                    CHECK(t, ts_pad_ok(&ts));
                    ts_free(&ts); ts_free(&ref);
                }
            }
        }
        free(mask.pixels);
    }
}

/* ================================================================== */
int main(void)
{
    tctx t;

    memset(&t, 0, sizeof t);
    printf("nj_gfx rasterizer test\n\n");

    test_formats(&t);
    test_fill_rect(&t);
    test_fill565_row_alignment(&t);
    test_lines(&t);
    test_rect(&t);
    test_arcs(&t);
    test_round_rect(&t);
    test_triangles(&t);
    test_transforms(&t);
    test_blend_xor(&t);
    test_images(&t);
    test_paint565(&t);
    test_paint565_groups(&t);
    test_opaque565_packing(&t);
    test_paint565_transformed_groups(&t);
    test_opaque_rop(&t);
    test_clip_isolation(&t);
    test_guard_band(&t);
    test_text_anchors(&t);
    write_ppm_demo(&t);
    test_transform_boundaries(&t);
    test_image_region_limits(&t);
    test_transform_compositing(&t);
    test_transform_alias(&t);
    test_short_masks(&t);

    printf("\ntest_gfx: %u assertions, %u failures -> %s\n",
           t.checks, t.fails, t.fails == 0u ? "PASS" : "FAIL");
    return t.fails == 0u ? 0 : 1;
}
