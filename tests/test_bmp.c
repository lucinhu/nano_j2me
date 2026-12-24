/*
 * nano_j2me - tests/test_bmp.c
 *
 * The built-in BMP decoder.  BMP is not a MIDP format, but corpus games ship
 * Windows artwork under .png/.bmp names, so the decoder's contract is pinned:
 *
 *   - bottom-up and top-down rows, 24-bit BGR, 32-bit BI_RGB opacity, palette
 *     images, 16-bit BI_BITFIELDS, V4 alpha masks, RLE8/RLE4 including absolute
 *     runs and deltas;
 *   - output is always ARGB8888, row-major, with opaque alpha unless a mask is
 *     present;
 *   - malformed and truncated input returns NULL with a message, never a
 *     partial image, crash or leaked allocation;
 *   - the provider claims "BM" only, reports dimensions in info(), and a
 *     header over the 4096x4096 canvas limit is refused before allocation.
 *
 * Usage: test_bmp
 */
#include "nj2me/nj.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
static int failures;

#define CHECK(cond, what)                                                    \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            failures++;                                                      \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, (what));        \
        }                                                                    \
    } while (0)

#define CHECK_EQ(a, b, what)                                                 \
    do {                                                                     \
        long va_ = (long)(a);                                                \
        long vb_ = (long)(b);                                                \
        checks++;                                                            \
        if (va_ != vb_) {                                                    \
            failures++;                                                      \
            printf("  FAIL %s:%d  %s (%ld != %ld)\n",                        \
                   __FILE__, __LINE__, (what), va_, vb_);                    \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------------ */
/* Counting allocator                                                  */
/* ------------------------------------------------------------------ */
static int live_blocks;

static void *count_alloc(void *ud, nj_size n)
{
    void *p;
    (void)ud;
    p = malloc((size_t)n);
    if (p) {
        live_blocks++;
    }
    return p;
}

static void count_free(void *ud, void *p)
{
    (void)ud;
    if (p) {
        live_blocks--;
    }
    free(p);
}

static void release_image(nj_image *img)
{
    if (!img) {
        return;
    }
    count_free(NULL, img->pixels);
    count_free(NULL, img);
}

/* ------------------------------------------------------------------ */
/* Fixtures                                                            */
/* ------------------------------------------------------------------ */
static const unsigned char k_bmp_1x1[] = {
    0x42u, 0x4Du, 0x3Au, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x36u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x18u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0xFFu, 0xFFu, 0x00u,
};

static const unsigned char k_bmp_24[] = {
    0x42u, 0x4Du, 0x46u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x36u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x18u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0xFFu, 0xFFu, 0xFFu, 0x00u, 0x00u,
};

static const unsigned char k_bmp_32_topdown[] = {
    0x42u, 0x4Du, 0x3Eu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x36u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0xFFu, 0xFFu,
    0xFFu, 0xFFu, 0x01u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x11u, 0x22u, 0x33u, 0x44u, 0xFFu, 0xFFu,
    0xFFu, 0x00u,
};

static const unsigned char k_bmp_8[] = {
    0x42u, 0x4Du, 0x4Eu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x46u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x08u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x04u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0xFFu,
    0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0x00u, 0xFFu, 0xFFu, 0xFFu, 0x00u, 0x00u, 0x01u,
    0x00u, 0x00u, 0x02u, 0x03u, 0x00u, 0x00u,
};

static const unsigned char k_bmp_rle8[] = {
    0x42u, 0x4Du, 0x4Cu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x42u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x08u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x03u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0xFFu,
    0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0x00u, 0x02u, 0x01u, 0x00u, 0x00u, 0x02u, 0x02u,
    0x00u, 0x00u, 0x00u, 0x01u,
};

static const unsigned char k_bmp_rle4[] = {
    0x42u, 0x4Du, 0x48u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x42u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x04u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x04u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x03u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0xFFu,
    0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0x00u, 0x04u, 0x12u, 0x00u, 0x00u, 0x00u, 0x01u,
};

static const unsigned char k_bmp_rle8_abs[] = {
    0x42u, 0x4Du, 0x56u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x42u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x03u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x08u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x03u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0xFFu,
    0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x03u, 0x02u, 0x00u, 0x01u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x02u, 0x00u, 0x02u, 0x01u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x01u,
};

static const unsigned char k_bmp_16_565[] = {
    0x42u, 0x4Du, 0x46u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x42u, 0x00u,
    0x00u, 0x00u, 0x28u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x10u, 0x00u, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xF8u, 0x00u, 0x00u, 0xE0u, 0x07u,
    0x00u, 0x00u, 0x1Fu, 0x00u, 0x00u, 0x00u, 0x00u, 0xF8u, 0xE0u, 0x07u,
};

static const unsigned char k_bmp_v4_alpha[] = {
    0x42u, 0x4Du, 0x7Eu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x7Au, 0x00u,
    0x00u, 0x00u, 0x6Cu, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u,
    0x00u, 0x00u, 0x01u, 0x00u, 0x20u, 0x00u, 0x03u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0xFFu,
    0x00u, 0x00u, 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x00u, 0x00u, 0x00u, 0x00u, 0xFFu, 0x80u,
};

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */
static void expect_image(const void *data, nj_u4 size, int w, int h,
                         int has_alpha, const nj_u4 *px, const char *what)
{
    const char *err = "untouched";
    nj_image *img;
    int i;

    img = nj_bmp_decode(data, size, count_alloc, NULL, count_free, &err);
    CHECK(img != NULL, what);
    if (!img) {
        return;
    }
    CHECK_EQ(img->width, w, what);
    CHECK_EQ(img->height, h, what);
    CHECK_EQ(img->format, NJ_PIXFMT_ARGB8888, what);
    CHECK_EQ(img->has_alpha, has_alpha, what);
    for (i = 0; i < w * h; i++) {
        CHECK_EQ(img->pixels[i], px[i], what);
    }
    release_image(img);
    CHECK_EQ(live_blocks, 0, "a successful decode releases everything");
}

static void expect_fail(const void *data, nj_u4 size, const char *what)
{
    const char *err = "untouched";
    int before = live_blocks;

    CHECK(nj_bmp_decode(data, size, count_alloc, NULL, count_free, &err) == NULL,
          what);
    CHECK(err != NULL && strcmp(err, "untouched") != 0,
          "a refused BMP explains itself");
    CHECK_EQ(live_blocks, before, "a failed decode leaks nothing");
}

/* ------------------------------------------------------------------ */
/* Tests                                                               */
/* ------------------------------------------------------------------ */
static void test_pixels(void)
{
    static const nj_u4 p1x1[] = { 0xFFFFFFFFu };
    static const nj_u4 p24[] = {
        0xFFFF0000u, 0xFFFFFFFFu,
        0xFF0000FFu, 0xFF00FF00u
    };
    static const nj_u4 p32[] = { 0xFF332211u, 0xFFFFFFFFu };
    static const nj_u4 p8[] = {
        0xFF0000FFu, 0xFFFFFFFFu,
        0xFFFF0000u, 0xFF00FF00u
    };
    static const nj_u4 prle8[] = {
        0xFF0000FFu, 0xFF0000FFu,
        0xFF00FF00u, 0xFF00FF00u
    };
    static const nj_u4 prle4[] = {
        0xFF00FF00u, 0xFF0000FFu, 0xFF00FF00u, 0xFF0000FFu
    };
    static const nj_u4 prleabs[] = {
        0xFF0000FFu, 0xFF000000u, 0xFFFF0000u,
        0xFF0000FFu, 0xFFFF0000u, 0xFF00FF00u
    };
    static const nj_u4 p16[] = { 0xFFFF0000u, 0xFF00FF00u };
    static const nj_u4 pv4[] = { 0x80FF0000u };

    expect_image(k_bmp_1x1, (nj_u4)sizeof(k_bmp_1x1), 1, 1, 0, p1x1,
                 "the corpus 1x1 24-bit BMP decodes");
    expect_image(k_bmp_24, (nj_u4)sizeof(k_bmp_24), 2, 2, 0, p24,
                 "bottom-up 24-bit rows and padding are handled");
    expect_image(k_bmp_32_topdown, (nj_u4)sizeof(k_bmp_32_topdown), 2, 1, 0, p32,
                 "top-down 32-bit BI_RGB is opaque");
    expect_image(k_bmp_8, (nj_u4)sizeof(k_bmp_8), 2, 2, 0, p8,
                 "8-bit palette indexes decode");
    expect_image(k_bmp_rle8, (nj_u4)sizeof(k_bmp_rle8), 2, 2, 0, prle8,
                 "RLE8 runs decode");
    expect_image(k_bmp_rle4, (nj_u4)sizeof(k_bmp_rle4), 4, 1, 0, prle4,
                 "RLE4 nibbles decode");
    expect_image(k_bmp_rle8_abs, (nj_u4)sizeof(k_bmp_rle8_abs), 3, 2, 0, prleabs,
                 "RLE8 absolute runs, deltas and skipped pixels decode");
    expect_image(k_bmp_16_565, (nj_u4)sizeof(k_bmp_16_565), 2, 1, 0, p16,
                 "16-bit BI_BITFIELDS 565 decodes");
    expect_image(k_bmp_v4_alpha, (nj_u4)sizeof(k_bmp_v4_alpha), 1, 1, 1, pv4,
                 "a V4 alpha mask produces alpha");
}

static void test_provider(void)
{
    static const unsigned char png[] = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au
    };
    nj_image_info info;
    nj_codec_req req;
    nj_image *img;

    CHECK(nj_codec_bmp_software.accepts != NULL &&
              nj_codec_bmp_software.accepts(k_bmp_1x1,
                                            (nj_u4)sizeof(k_bmp_1x1)),
          "the provider accepts BM");
    CHECK(!nj_codec_bmp_software.accepts(png, (nj_u4)sizeof(png)),
          "the provider refuses PNG");
    CHECK(!nj_codec_bmp_software.accepts(NULL, 0u),
          "the provider refuses empty input");
    memset(&info, 0, sizeof(info));
    CHECK(nj_codec_bmp_software.info != NULL &&
              nj_codec_bmp_software.info(k_bmp_1x1,
                                         (nj_u4)sizeof(k_bmp_1x1),
                                         &info) == NJ_OK,
          "info probes the dimensions");
    CHECK_EQ(info.width, 1, "info width");
    CHECK_EQ(info.height, 1, "info height");
    CHECK_EQ(info.bits_per_pixel, 24, "info bpp");
    CHECK_EQ(info.has_alpha, 0, "info alpha");
    CHECK_EQ(info.format, NJ_CODEC_FMT_BMP, "info format");

    memset(&req, 0, sizeof(req));
    req.data = k_bmp_1x1;
    req.size = (nj_u4)sizeof(k_bmp_1x1);
    req.alloc = count_alloc;
    req.dealloc = count_free;
    img = nj_codec_bmp_software.decode(&req);
    CHECK(img != NULL, "the descriptor decode hook works");
    release_image(img);
    CHECK_EQ(live_blocks, 0, "descriptor decode leaks nothing");
}

static void test_malformed(void)
{
    static const unsigned char png[] = {
        0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au
    };
    nj_u4 cut;
    const char *err;

    expect_fail(NULL, 0u, "NULL input is refused");
    expect_fail(png, (nj_u4)sizeof(png), "a PNG is refused");
    expect_fail(k_bmp_1x1, 0u, "an empty buffer is refused");
    for (cut = 0u; cut < (nj_u4)sizeof(k_bmp_24); cut++) {
        err = "untouched";
        if (nj_bmp_decode(k_bmp_24, cut, count_alloc, NULL, count_free,
                          &err) != NULL) {
            CHECK(0, "a truncated 24-bit BMP must not decode");
        }
    }
    for (cut = 0u; cut < (nj_u4)sizeof(k_bmp_rle8_abs); cut++) {
        nj_image *img;
        err = "untouched";
        img = nj_bmp_decode(k_bmp_rle8_abs, cut, count_alloc, NULL,
                            count_free, &err);
        if (img) {
            CHECK_EQ(img->width, 3, "a partial RLE image is constant");
            release_image(img);
        }
    }
    CHECK_EQ(live_blocks, 0, "all truncation paths release everything");

    /* One flipped byte at a time: never a crash or a leaked block. */
    {
        unsigned char buf[sizeof(k_bmp_24)];
        nj_u4 i;
        for (i = 2u; i < (nj_u4)sizeof(k_bmp_24); i++) {
            nj_image *img;
            memcpy(buf, k_bmp_24, sizeof(buf));
            buf[i] ^= 0x5Au;
            err = "untouched";
            img = nj_bmp_decode(buf, (nj_u4)sizeof(buf), count_alloc, NULL,
                                count_free, &err);
            if (img) {
                CHECK_EQ(img->width, 2, "a corrupted BMP keeps its geometry");
                CHECK_EQ(img->height, 2, "a corrupted BMP keeps its geometry");
                release_image(img);
            }
        }
    }
    CHECK_EQ(live_blocks, 0, "corrupted decodes release everything");
    CHECK(nj_bmp_decode(k_bmp_1x1, (nj_u4)sizeof(k_bmp_1x1),
                        NULL, NULL, count_free, &err) == NULL,
          "missing allocation hooks are refused");
}

static void test_oversized(void)
{
    unsigned char buf[sizeof(k_bmp_24)];
    const char *err = "untouched";
    nj_image_info info;
    int before = live_blocks;
    nj_u4 w = 5000u;
    nj_u4 h = 5000u;

    memcpy(buf, k_bmp_24, sizeof(buf));
    buf[18] = (unsigned char)(w & 0xFFu);
    buf[19] = (unsigned char)((w >> 8) & 0xFFu);
    buf[20] = (unsigned char)((w >> 16) & 0xFFu);
    buf[21] = (unsigned char)((w >> 24) & 0xFFu);
    buf[22] = (unsigned char)(h & 0xFFu);
    buf[23] = (unsigned char)((h >> 8) & 0xFFu);
    buf[24] = (unsigned char)((h >> 16) & 0xFFu);
    buf[25] = (unsigned char)((h >> 24) & 0xFFu);
    CHECK(nj_bmp_decode(buf, (nj_u4)sizeof(buf), count_alloc, NULL,
                        count_free, &err) == NULL,
          "an oversized BMP is refused");
    CHECK(err != NULL && strstr(err, "larger than") != NULL,
          "the refusal names the size limit");
    CHECK_EQ(live_blocks, before, "an oversized BMP allocates nothing");
    memset(&info, 0, sizeof(info));
    CHECK(nj_codec_bmp_software.info != NULL &&
              nj_codec_bmp_software.info(buf, (nj_u4)sizeof(buf),
                                         &info) != NJ_OK,
          "info also refuses the oversized header");
}

int main(void)
{
    test_pixels();
    test_provider();
    test_malformed();
    test_oversized();

    printf("test_bmp: %d checks, %d failures\n", checks, failures);
    printf("%s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
