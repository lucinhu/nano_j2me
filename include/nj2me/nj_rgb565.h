/* nano_j2me - exact ARGB8888 to RGB565 operations for software and port blitters. */
#ifndef NJ_RGB565_H
#define NJ_RGB565_H

#include "nj_types.h"

static inline nj_u2 nj_argb_to_565(nj_u4 c)
{
    /* The red and blue fields are 16 bits apart. Multiplication by
     * 1 + 2^5 leaves red in bits 19..23 and a copy of blue in 8..12.
     * The other two copies fall outside the selected 16-bit window.
     * Green occupies 13..18, so a shift-add can insert it exactly. */
    nj_u4 rb = c & 0x00f800f8u, g = c & 0x0000fc00u;
#if defined(__riscv_zba) && defined(__riscv_mul)
    /* RV32 GCC expands the multiply and shifts green before masking it,
     * missing both the single multiply and the fused shift-add. */
    __asm__("mul %0, %1, %2" : "=r"(rb) : "r"(rb), "r"(33u));
    __asm__("sh3add %0, %1, %2" : "=r"(rb) : "r"(g), "r"(rb));
    return (nj_u2)(rb >> 8);
#else
    return (nj_u2)((rb * 33u + (g << 3)) >> 8);
#endif
}

/* Two 8-bit channels in separate 16-bit lanes. Each weighted sum is at
 * most 255*255. Adding the rounding bias and the high byte in each lane
 * gives exactly (sum + 127) / 255, without carries between channels. */
static inline nj_u4 nj_blend_pair(nj_u4 dst, nj_u4 src, nj_u4 a)
{
    const nj_u4 lanes = 0x00ff00ffu;
    nj_u4 sum = src * a + dst * (255u - a) + 0x00800080u;
    return ((sum + ((sum >> 8) & lanes)) >> 8) & lanes;
}

static inline nj_u2 nj_rgb565_blend(nj_u2 v, nj_u4 argb)
{
    /* A half-black mask rounds to exactly half of each original 5/6-bit
     * channel after expansion, blending and quantisation. */
    if (argb == 0x80000000u)
        return (nj_u2)((v & 0xf7deu) >> 1);
    nj_u4 a = argb >> 24;
    /* Expand 5-bit red and blue in separate lanes by replicating their
     * three high bits. Green needs two replicated bits. */
    nj_u4 rb = ((v & 0xf800u) << 8) | ((v & 31u) << 3);
    nj_u4 g = (v >> 3) & 0xfcu;
    rb |= (rb >> 5) & 0x00070007u;
    g |= g >> 6;
    rb = nj_blend_pair(rb, argb & 0x00ff00ffu, a);
    g = nj_blend_pair(g, (argb >> 8) & 255u, a);
    return (nj_u2)(((rb >> 8) & 0xf800u) | ((g & 0xfcu) << 3) | ((rb >> 3) & 31u));
}

static inline void nj_rgb565_paint_pixel(nj_u2 *d, nj_u4 c)
{
    if ((c >> 24) == 255u) *d = nj_argb_to_565(c);
    else if (c >> 24) *d = nj_rgb565_blend(*d, c);
}

/* Naturally aligned, non-overlapping rows. Keep the four samples in
 * registers while checking alpha. Fully transparent blocks touch no
 * destination memory, including on a write-allocate framebuffer. */
#if defined(__riscv) && __riscv_xlen == 32 && defined(__GNUC__)
/* Keep this loop out of the much larger region dispatcher on RV32.
 * A separate register allocation avoids spilling the row end pointer. */
static __attribute__((noinline, unused))
#else
static inline
#endif
void nj_rgb565_paint_row(nj_u2 *d, const nj_u4 *s, int n)
{
#if defined(__riscv) && __riscv_xlen == 32
    /* Check fully opaque groups first on RV32. Large background blits
     * can then skip the four-pixel transparency test entirely. */
    enum { compact = 1 };
#else
    enum { compact = 0 };
#endif
    for (; n >= 4; n -= 4, d += 4, s += 4) {
        nj_u4 a = s[0], b = s[1], c = s[2], e = s[3];
        /* Transparent borders frequently retain nonzero RGB values. */
        if (!compact && (a >> 24) == 0 && ((b | c | e) >> 24) == 0) {
            continue;
        }
        if ((a & b & c & e) >= 0xff000000u) {
            d[0] = nj_argb_to_565(a);
            if (!compact && a == b && a == c && a == e) {
                d[1] = d[2] = d[3] = d[0];
            } else {
                d[1] = nj_argb_to_565(b);
                d[2] = nj_argb_to_565(c);
                d[3] = nj_argb_to_565(e);
            }
        } else if (compact && ((a | b | c | e) >> 24) == 0) {
            continue;
        } else if (a == 0x80000000u && a == b && a == c && a == e) {
            for (int i = 0; i < 4; ++i)
                d[i] = (nj_u2)((d[i] & 0xf7deu) >> 1);
        } else {
            nj_rgb565_paint_pixel(d, a);
            nj_rgb565_paint_pixel(d + 1, b);
            nj_rgb565_paint_pixel(d + 2, c);
            nj_rgb565_paint_pixel(d + 3, e);
        }
    }
    while (n-- > 0) nj_rgb565_paint_pixel(d++, *s++);
}

#endif /* NJ_RGB565_H */
