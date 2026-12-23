#ifndef NJ_M3G_FIXED_H
#define NJ_M3G_FIXED_H

#include "pixels.h"
#include <float.h>

#if FLT_RADIX != 2 || FLT_MANT_DIG != 24 || FLT_MAX_EXP != 128
#  error "NJ_M3G_FIXED_SPANS requires binary32 float"
#endif
typedef char m3g_binary32_size[sizeof(float) == sizeof(nj_u4) ? 1 : -1];

static inline nj_u4 m3g_bits(float x)
{
    nj_u4 u;
    memcpy(&u, &x, sizeof(u));
    return u;
}

static inline float m3g_float(nj_u4 u)
{
    float x;
    memcpy(&x, &u, sizeof(x));
    return x;
}

/* Within one exponent the binary32 significand is a fixed-point integer.
 * Derive the rounded step from two consecutive additions. After the first
 * one, even a half-unit tie has an even significand and repeats the same
 * rounded step. Rebase at either boundary (the lower neighbour can have
 * half the spacing), after a sign change or on an exceptional input. */
typedef struct {
    nj_u4 bits, step;
    float dx;
} m3g_ramp;

static inline m3g_ramp m3g_ramp_start(float value, float dx)
{
    m3g_ramp r = {m3g_bits(value), 0x80000000u, dx};
    return r;
}

static void m3g_ramp_rebase(m3g_ramp *r)
{
    float value = m3g_float(r->bits) + r->dx;
    nj_u4 next = m3g_bits(value);
    if (next == r->bits) r->step = 0;
    else if ((next ^ r->bits) < 0x800000u && (next & 0x7fffffu) &&
             (next & 0x7f800000u) != 0x7f800000u)
        r->step = m3g_bits(value + r->dx) - next;
    else r->step = 0x80000000u;
    r->bits = next;
}

static inline void m3g_ramp_next(m3g_ramp *r)
{
    nj_u4 next = r->bits + r->step;
    if ((next ^ r->bits) < 0x800000u && (next & 0x7fffffu))
        r->bits = next;
    else if (r->step) m3g_ramp_rebase(r);
}

static inline nj_u4 m3g_significand(nj_u4 u)
{
    return (u & 0x7fffffu) | 0x800000u;
}

/* Round the Q23 x Q23 product exactly as (float)(v * ia) + 0.5f.
 * Each n + 0.5 threshold is even. Include half an ulp of the product
 * before discarding the fractional bits. At 0.5 the preceding float
 * also rounds to 1 when added to 0.5, with a strict lower tie. */
static inline nj_u4 m3g_ramp_channel(nj_u4 v, nj_u4 ia)
{
    int ev = (int)((v >> 23) & 255u), ei = (int)((ia >> 23) & 255u);
    int shift = 300 - ev - ei;
    if (!((v ^ ia) >> 31) && ev > 0 && ev < 255 && ei > 0 && ei < 255 &&
        shift >= 39) {
        nj_u8 p = (nj_u8)m3g_significand(v) * m3g_significand(ia);
        if (shift > 48) return 0;
        if (shift == 48) return p > ((1ULL << 47) - (3u << 22));
        nj_u4 hi = (nj_u4)(p >> 16);
        hi += hi >> 31 ? 128u : 64u;
        nj_u4 c = ((hi >> (shift - 17)) + 1u) >> 1;
        return c < 255u ? c : 255u;
    }
    if (!(v << 1)) return 0;
    float c = m3g_float(v) * m3g_float(ia) + 0.5f;
    return !(c > 0.f) ? 0u : c >= 256.f ? 255u : (nj_u4)c;
}

/* Positive projected coordinates on power-of-two repeat textures.
 * For an exponent difference of 0..8 the scaled numerator and half-ulp
 * bias both fit in 32 bits. Bias BEFORE division so a quotient just below
 * an integer rounds to the same texel as binary32 division. */
static inline int m3g_ramp_repeat(nj_u4 s, nj_u4 g, int size, int log_size)
{
    int es = (int)((s >> 23) & 255u), eg = (int)((g >> 23) & 255u);
    int e = es - eg + log_size;
    if (size == 1 || !(s << 1)) return 0;
    if (!((s ^ g) >> 31) && es > 0 && es < 255 && eg > 0 && eg < 255 && e <= 8) {
        if (e < 0) return 0;
        nj_u4 a = m3g_significand(s), b = m3g_significand(g);
        nj_u4 bias = b >> (24 - e + (a < b));
        return (int)((((a << e) + bias) / b) & ((nj_u4)size - 1u));
    }
    return sw_repeat_pow2_coord(m3g_float(s) / m3g_float(g), size);
}

static inline int m3g_log_size(int size)
{
    int n = 0;
    while (size > 1) { size >>= 1; ++n; }
    return n;
}
#endif
