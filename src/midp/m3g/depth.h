/* Internal window-depth iterator. Each raster band owns a separate plane. */
#ifndef NJ_M3G_DEPTH_H
#define NJ_M3G_DEPTH_H

#include "nj2me/nj_types.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

/* Avoid soft binary64 helpers only for IEEE-754 binary32/binary64.
 * The iterator test also exercises this path on development hosts. */
#if NJ_M3G_FAST_DEPTH && \
    ((defined(__riscv) && __riscv_xlen == 32 && \
      (!defined(__riscv_flen) || __riscv_flen < 64)) || defined(NJ_M3G_TEST_SOFT_DOUBLE)) && \
    __FLT_MANT_DIG__ == 24 && __FLT_MAX_EXP__ == 128 && __SIZEOF_FLOAT__ == 4 && \
    __DBL_MANT_DIG__ == 53 && __DBL_MAX_EXP__ == 1024 && __SIZEOF_DOUBLE__ == 8
#define NJ_M3G_SOFT_DOUBLE 1
#else
#define NJ_M3G_SOFT_DOUBLE 0
#endif

/* Classify the binary64 exponent directly on RV32 without hardware
 * double precision. GCC otherwise emits two soft comparisons per
 * component inside the triangle setup. Discard either sign of infinity
 * and all quiet/signalling NaNs. */
static inline int m3g_z_finite(double z)
{
#if NJ_M3G_SOFT_DOUBLE
    uint64_t bits;
    memcpy(&bits, &z, sizeof(bits));
    return (bits & UINT64_C(0x7ff0000000000000)) != UINT64_C(0x7ff0000000000000);
#else
    return isfinite(z);
#endif
}

/* A common perspective projection places distant vertices at NDC z in
 * [1/2, 1). There z = 1/2 + m * 2^-24 for a 23-bit fraction m. The
 * default viewport maps it exactly to 3/4 + m * 2^-25. Construct that
 * binary64 mantissa directly on RV32 without hardware double arithmetic.
 * Other values retain the original arithmetic and rounding. */
static inline double m3g_z_unit(float z)
{
#if NJ_M3G_SOFT_DOUBLE
    uint32_t bits;
    memcpy(&bits, &z, sizeof(bits));
    if ((bits >> 23) == 126u) {
        uint64_t mapped = UINT64_C(0x3fe8000000000000) |
                          ((uint64_t)(bits & 0x007fffffu) << 28);
        double result;
        memcpy(&result, &mapped, sizeof(result));
        return result;
    }
#endif
    return 0.5 * ((double)z + 1.0);
}

static inline nj_s4 sw_depth_key(double key, int clamp)
{
    if (!clamp) return (nj_s4)key;
    if (key != key) return 0;
    if (key <= 1.0) return 1;
    if (key >= 16777216.0) return 16777216;
    return (nj_s4)key;
}

/* Q32 puts the key and fraction in separate RV32 registers. Convert the
 * plane once per triangle, including the vertical step. Retain a lazy
 * reference row for the uncommon cases requiring exact double rounding. */
typedef struct {
    double row, dx, dy;
    int reference_y, clamp, fast;
    int64_t fixed, step_x, step_y;
} m3g_z_plane;

typedef struct {
    m3g_z_plane *plane;
    int64_t fixed, step;
    double value;
    int skip, y, fast;
} m3g_z;

enum { M3G_Z_FIXED_ONLY = 2 }; /* No reference plane, even on ties. */

#if NJ_M3G_FAST_DEPTH
/* Scale a normalised plane by (2^24 - 1) in Q32. The power-of-two
 * multiply is exact. Apply the low-order correction and the half-key
 * rounding bias as integers so they survive even close to the camera. */
static inline int64_t m3g_z_q32(float value)
{
#if NJ_M3G_SOFT_DOUBLE
    /* m3g_z_prepare_fast has proved |value| <= 4. Shifting the 24-bit
     * significand by (exponent - 127 - 23 + 56) truncates toward zero
     * exactly as the cast does, without the RV32 soft-double helpers.
     * Subnormals and values below 2^-56 have no surviving bits. */
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    int shift = (int)((bits >> 23) & 255u) - 94;
    uint32_t mantissa = (bits & 0x007fffffu) | 0x00800000u;
    if (shift <= -24) return 0;
    uint64_t q = shift < 0 ? mantissa >> -shift : (uint64_t)mantissa << shift;
    q -= q >> 24;
    return bits >> 31 ? -(int64_t)q : (int64_t)q;
#else
    int64_t q = (int64_t)(value * 0x1p56f);
    return q - q / INT64_C(16777216);
#endif
}

/* Window depths from the default viewport often have the form
 * 1/2 + n * 2^-25. When all three are on that grid, both differences
 * and 1 - depth[0] have at most 24 significant bits. Convert the signed
 * numerators directly on RV32 instead of calling six soft-double helpers.
 * A single extra fractional bit must fall back to the original arithmetic. */
static inline void m3g_z_deltas(const double depth[3], float *z0, float *a, float *b)
{
#if NJ_M3G_SOFT_DOUBLE
    uint64_t u, v, w;
    memcpy(&u, depth, sizeof(u));
    memcpy(&v, depth + 1, sizeof(v));
    memcpy(&w, depth + 2, sizeof(w));
    if ((u >> 52) == 0x3feu && (v >> 52) == 0x3feu && (w >> 52) == 0x3feu &&
        !((u | v | w) & 0x0fffffffu)) {
        int x = (int)((u >> 28) & 0xffffffu);
        int y = (int)((v >> 28) & 0xffffffu);
        int z = (int)((w >> 28) & 0xffffffu);
        *z0 = (0x1000000 - x) * 0x1p-25f;
        *a = (x - y) * 0x1p-25f;
        *b = (x - z) * 0x1p-25f;
        return;
    }
#endif
    *z0 = (float)(1.0 - depth[0]);
    *a = (float)(depth[0] - depth[1]);
    *b = (float)(depth[0] - depth[2]);
}

/* Sloped software triangles only. Keep the differences in the source
 * precision until after subtraction, especially for distant geometry.
 * The same absolute origin and Q32 slopes seed both render bands. */
static inline int m3g_z_prepare_fast(m3g_z_plane *p, const double depth[3],
                                    const float xy[6], float ia, int x, int y,
                                    int width, int height)
{
    float ax = xy[2] - xy[0], ay = xy[3] - xy[1];
    float bx = xy[4] - xy[0], by = xy[5] - xy[1];
    float ox = (float)x + 0.5f - xy[0], oy = (float)y + 0.5f - xy[1];
    if (width > 2048 || height > 2048 || !isfinite(ia) || ia == 0.f ||
        !((fabsf(ax * by) + fabsf(bx * ay)) * fabsf(ia) <= 256.f)) return 0;
    float z0, a, b;
    m3g_z_deltas(depth, &z0, &a, &b);
    float u = a * by, v = b * ay, s = ax * b, t = bx * a;
    /* A quad split diagonally must keep a single depth key all the way
     * across an axis-aligned ramp. Include near cancellation here since
     * fused multiply-add can leave a tiny nonzero gradient. */
    if (fabsf(u - v) <= 0x1p-20f * (fabsf(u) + fabsf(v)) ||
        fabsf(s - t) <= 0x1p-20f * (fabsf(s) + fabsf(t))) return 0;
    float dx = (u - v) * ia, dy = (s - t) * ia;
    float row = z0 + dx * ox + dy * oy;
    /* Bound each converted value as well as every intermediate step.
     * Also reject non-finite inputs and badly extrapolated slivers. */
    float reach = fabsf(dx) * width + fabsf(dy) * height;
    if (!(fabsf(dx) <= 4.f && fabsf(dy) <= 4.f && fabsf(row) + reach <= 4.f &&
          fabsf(dx * ox) + fabsf(dy * oy) <= 4.f)) return 0;
    p->fixed = m3g_z_q32(row) + (INT64_C(3) << 31);
    p->step_x = m3g_z_q32(dx);
    p->step_y = m3g_z_q32(dy);
    p->clamp = row - reach < 0.000001f || row + reach > 0.999999f;
    p->fast = M3G_Z_FIXED_ONLY;
    return 1;
}
#endif

static inline void m3g_z_prepare(m3g_z_plane *p, double row, double dx, double dy,
                                 double low, double high, int width, int height, int clamp)
{
    p->row = row;
    p->dx = dx;
    p->dy = dy;
    p->reference_y = 0;
    p->clamp = clamp;
    /* The bounding-box extrema also bound every intermediate row and
     * horizontal displacement. Check slopes separately for one-pixel boxes. */
    p->fast = width <= 2048 && height <= 2048 &&
              low >= -33554432.0 && high <= 33554432.0 &&
              fabs(dx) <= 67108864.0 && fabs(dy) <= 67108864.0 && isfinite(row);
    if (p->fast) {
        p->fixed = (int64_t)(row * 4294967296.0);
        p->step_x = (int64_t)(dx * 4294967296.0);
        p->step_y = (int64_t)(dy * 4294967296.0);
    }
}

static inline double m3g_z_reference(m3g_z_plane *p, int y, int skip)
{
    while (p->reference_y < y) {
        p->row += p->dy;
        ++p->reference_y;
    }
    return p->row + p->dx * (double)skip;
}

static inline void m3g_z_begin(m3g_z *z, m3g_z_plane *p, int y, int skip)
{
    z->plane = p;
    z->y = y;
    z->skip = skip;
    z->fast = p->fast;
    if (p->fast) {
        z->fixed = p->fixed + y * p->step_y + skip * p->step_x;
        z->step = p->step_x;
    } else {
        z->value = m3g_z_reference(p, y, skip);
    }
}

/* A tie can occur repeatedly (e.g. an exactly integral slope). Replay
 * the prefix just once, then keep stepping doubles for the rest of the row. */
static nj_s4 m3g_z_slow(m3g_z *z, int index)
{
    m3g_z_plane *p = z->plane;
    if (z->fast) {
        z->value = m3g_z_reference(p, z->y, z->skip);
        for (int i = 0; i < index; ++i) z->value += p->dx;
        z->fast = 0;
    }
    nj_s4 key = sw_depth_key(z->value, p->clamp);
    z->value += p->dx;
    return key;
}

/* Reversed keys: an equal depth passes. A single hole anywhere along
 * the scanline must keep it alive. Stop at the first possible write. */
static inline int m3g_z_hidden(const nj_s4 *stored, int count, nj_s4 key)
{
    while (count >= 4) {
        if (stored[0] <= key || stored[1] <= key ||
            stored[2] <= key || stored[3] <= key) return 0;
        stored += 4;
        count -= 4;
    }
    while (count-- > 0) if (*stored++ <= key) return 0;
    return 1;
}

static inline nj_s4 m3g_z_next(m3g_z *z, int index)
{
    /* At most 4096 increments. Inside +/-2^25 each double addition
     * rounds by <= 2^-28 and Q32 truncates by < 2^-32 per step. The
     * 2^-15 guard also covers the one multiply/add at the span start. */
    const uint32_t guard = 1u << 17;
    if ((NJ_M3G_FAST_DEPTH && z->fast == M3G_Z_FIXED_ONLY) ||
        (z->fast && (uint32_t)z->fixed - guard < 0u - 2u * guard)) {
        int64_t v = z->fixed;
        z->fixed += z->step;
        if (z->plane->clamp) {
            if (v < 0) return 1;
            if (v >= (INT64_C(16777216) << 32)) return 16777216;
            if (v < (INT64_C(1) << 32)) return 1;
        }
        return (nj_s4)((uint64_t)v >> 32);
    }
    return m3g_z_slow(z, index);
}
#endif
