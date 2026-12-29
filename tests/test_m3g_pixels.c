/* Check the fixed-point sampler and packed blend against the original scalar
 * equations. Exercise unaligned pixels, clamp borders and half-weight ties. */
#include "../src/midp/m3g/pixels.h"
#include "nj2me/nj_port.h"
#define NJ_M3G_HALF_RESOLVE_ONLY
#include "../src/midp/m3g/half_world.inc"
#undef NJ_M3G_HALF_RESOLVE_ONLY
#include <stdio.h>
#include <stdlib.h>
#include <float.h>
#include <math.h>
#include <string.h>

static nj_u4 state = 918273u;
static nj_u4 rnd(void)
{
    state = 1664525u * state + 1013904223u;
    return state;
}

static nj_u4 blend(nj_u4 src, nj_u4 dst)
{
    nj_u4 a = src >> 24, inv = 255u - a;
    nj_u4 c = (a + (dst >> 24) * inv / 255u) << 24;
    for (unsigned i = 0; i < 24; i += 8)
        c |= ((((src >> i) & 255u)*a + ((dst >> i) & 255u)*inv) / 255u) << i;
    return c;
}

static int coord(float s, int n, int *weight)
{
    float x = (!(s > 0) ? 0 : s > 1 ? 1 : s) * (float)n - .5f;
    int i = (int)x;
    int f = (int)((x - (float)i)*256.0f + .5f);
    *weight = f < 0 ? 0 : f > 256 ? 256 : f;
    return i;
}

static nj_u4 linear(const nj_u1 *tex, int w, int h, float s, float t)
{
    int u, v;
    int x = coord(s, w, &u), y = coord(t, h, &v);
    const nj_u1 *p = tex + (y*w+x)*4;
    int right = x+1 < w ? 4 : 0, below = y+1 < h ? w*4 : 0;
    unsigned shifts[] = {16, 8, 0, 24};
    nj_u4 result = 0;
    for (int i = 0; i < 4; ++i) {
        int c = p[i]*(256-u)*(256-v) + p[i+right]*u*(256-v)
              + p[i+below]*(256-u)*v + p[i+right+below]*u*v;
        result |= (nj_u4)(c >> 16) << shifts[i];
    }
    return result;
}

/* Probe both axes independently. NaNs and positive overflow saturate to
 * the same RV32F integer, but sample opposite sides of an image. */
static int check_linear_extremes(const nj_u1 *pixels)
{
    const float probes[] = {
        -NAN, NAN, -INFINITY, INFINITY, -FLT_MAX, FLT_MAX,
        -0.0f, 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 0x1p24f,
    };
    for (int w = 1; w <= 3; ++w)
        for (int h = 1; h <= 3; ++h)
            for (int offset = 0; offset < 4; ++offset)
                for (unsigned x = 0; x < sizeof(probes) / sizeof(probes[0]); ++x)
                    for (unsigned y = 0; y < sizeof(probes) / sizeof(probes[0]); ++y) {
                        float s = probes[x], t = probes[y];
                        const nj_u1 *texture = pixels + offset;
                        if (sw_linear_rgba(texture, w, h, s, t) != linear(texture, w, h, s, t)) {
                            fprintf(stderr, "extreme RGBA sample %dx%d offset=%d at %a, %a\n",
                                    w, h, offset, s, t);
                            return 0;
                        }
                    }
    return 1;
}

/* Coordinates can come from a perspective divide close to the eye plane.
 * The double reference only casts to int after normalization. */
static int check_repeat(void)
{
    const float probes[] = {
        0.f, 1.f, -1.f, 0.375f, -0.125f, 7.125f, -7.125f,
        -0x1p-32f, 0x1.fffffep-1f, -0x1.fffffep-1f,
        -0x1.000002p-8f, -0x1p-149f, -0.f, 0x1p-149f,
        65535.5f, 65536.f, 65536.5f, 131072.5f, 4194304.5f,
        8388607.5f, -8388607.5f, 8388608.f, -8388608.f,
        1e24f, -1e24f, INFINITY, -INFINITY, NAN
    };
    const int sizes[] = {1, 3, 31, 32, 256, 1024, 4096, 32768};
    for (unsigned i = 0; i < sizeof(probes)/sizeof(probes[0]); ++i) {
        double s = probes[i];
        float f = isfinite(s) ? (float)(s - floor(s)) : 0.0f;
        if (f >= 1.f) f = 0x1.fffffep-1f;
        for (unsigned j = 0; j < sizeof(sizes)/sizeof(sizes[0]); ++j) {
            int n = sizes[j];
            int expected = (int)(f * (float)n);
            if (sw_repeat_coord(probes[i], n) != expected) return 0;
            if ((n & (n - 1)) == 0 && sw_repeat_pow2_coord(probes[i], n) != expected)
                return 0;
        }
    }
    /* Compare the RV32F floor conversion with the portable definition.
     * Check binary32 rounding before scaling, especially for negative
     * values close to a seam. Leave the other samplers' seed unchanged. */
    nj_u4 seed = 1234567u;
    for (unsigned i = 0; i < 200000u; ++i) {
        float s, fraction;
        int size = (int)(i % 32768u) + 1;
        int pow2_size = 1 << (i % 16u);
        seed = seed * 1664525u + 1013904223u;
        memcpy(&s, &seed, sizeof(s));
        fraction = isfinite(s) ? s - floorf(s) : 0.f;
        if (fraction >= 1.f) fraction = 0x1.fffffep-1f;
        if (sw_repeat_unit(s) != fraction ||
            sw_repeat_coord(s, size) != (int)(fraction * (float)size) ||
            sw_repeat_pow2_coord(s, pow2_size) != (int)(fraction * (float)pow2_size))
            return 0;
    }
    return sw_clamp_unit(NAN) == 0.f && sw_clamp_unit(INFINITY) == 1.f &&
           sw_clamp_unit(-INFINITY) == 0.f;
}

static void reverse_planes(void *ud, void (*work)(void *, nj_u4),
                           void *ctx, nj_u4 count)
{
    if (count != 2u) abort();
    ++*(unsigned *)ud;
    work(ctx, 1);
    work(ctx, 0);
}

/* The reduced pass lives in the upper left of its own output. Derive
 * expected bytes from the untouched input and check both row paddings. */
static int check_half_resolve(void)
{
    enum { W = 67, H = 63, BYTES = 16 + 2 * H * (8 * W + 3),
           KEYS = 2 + 2 * H * (2 * W + 3) };
    nj_u1 buf[BYTES], ref[BYTES];
    nj_s4 z[KEYS], ref_z[KEYS];
    const int widths[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, W - 2, W - 1, W};
    unsigned jobs = 0;
    nj_port port = {0};
    port.ud = &jobs;
    port.parallel_for = reverse_planes;
    for (int bpp = 2; bpp <= 4; bpp += 2)
        for (unsigned wi = 0; wi < sizeof(widths) / sizeof(*widths); ++wi)
            for (int off = 0; off < 4; ++off)
                for (int pad = 0; pad < 4; ++pad) {
                    int w = widths[wi];
                    int base = 4 + off, stride = 2 * w * bpp + pad;
                    int pitch = 2 * w + pad;
                    for (int i = 0; i < BYTES; ++i) buf[i] = (nj_u1)(i * 73 + 47);
                    for (int i = 0; i < KEYS; ++i) z[i] = (i - KEYS/2) * 10101;
                    memcpy(ref, buf, sizeof(buf));
                    memcpy(ref_z, z, sizeof(z));
                    for (int y = 0; y < 2 * H; ++y)
                        for (int x = 0; x < 2 * w; ++x) {
                            memcpy(ref + base + y * stride + x * bpp,
                                   buf + base + (y/2) * stride + (x/2) * bpp, bpp);
                            ref_z[1 + y * pitch + x] = z[1 + (y/2) * pitch + x/2];
                        }
                    m3g_half_pass p = {buf + base, z + 1, stride, pitch, w, H, bpp == 2};
                    unsigned before = jobs;
                    const nj_port *worker = (pad & 1) ? &port : NULL;
                    m3g_half_finish(&p, worker);
                    if (p.pixels) return 0;
                    m3g_half_finish(&p, worker);
                    if (jobs - before != (unsigned)(worker && w * H >= 4096)) return 0;
                    if (memcmp(buf, ref, sizeof(buf)) || memcmp(z, ref_z, sizeof(z))) {
                        fprintf(stderr, "half resolve bpp=%d w=%d off=%d pad=%d\n",
                                bpp, w, off, pad);
                        return 0;
                    }
                }
    return 1;
}

int main(void)
{
    if (!check_half_resolve()) return 10;
    if (!check_repeat()) return 8;
    nj_u1 pixels[64*64*4 + 4];
    for (unsigned i = 0; i < sizeof(pixels); ++i) pixels[i] = (nj_u1)(rnd() >> 24);
    if (!check_linear_extremes(pixels)) return 9;
    /* At the largest supported coordinate the float still has enough
     * precision for the Q8 rounding bias. Include
     * both neighbours of texel centres and half-weight boundaries. */
    const int sizes[] = {1, 2, 31, 32, 257, 4096, 32767, 32768};
    for (unsigned i = 0; i < sizeof(sizes)/sizeof(*sizes); ++i) {
        int n = sizes[i];
        for (int k = 0; k < n; ++k) {
            float s = ((float)k + (k % 2 ? 0.5f : 0.501953125f)) / (float)n;
            float probes[] = {nextafterf(s, 0.0f), s, nextafterf(s, 1.0f)};
            for (int j = 0; j < 3; ++j) {
                int weight;
                int texel = coord(probes[j], n, &weight);
                nj_u4 expected = (nj_u4)(texel * 256 + weight);
                if (expected > (nj_u4)(n - 1) * 256u) expected = (nj_u4)(n - 1) * 256u;
                if (sw_clamp_q8(probes[j], n) != expected) return 5;
            }
        }
    }
    if (sw_clamp_q8(NAN, 32) || sw_clamp_q8(-INFINITY, 32) ||
        sw_clamp_q8(INFINITY, 32) != (31u << 8)) return 6;
    for (nj_u4 i = 0; i <= 65152; ++i) {
        if (sw_div255(i) != i/255u) return 1;
        if (i <= 65025) {
            nj_u4 j = 65025u-i;
            if (sw_pair_div255((j<<16)|i) != ((j/255u)<<16 | (i/255u))) return 2;
        }
    }
    for (unsigned i = 0; i < 500000; ++i) {
        nj_u4 a = rnd(), b = rnd();
        if (sw_blend_alpha_argb(a,b) != blend(a,b)) return 3;
        int w = 1 + (int)(rnd() >> 26), h = 1 + (int)(rnd() >> 26);
        float s = (float)(rnd() >> 8) / 8388608.0f - .5f;
        float t = (float)(rnd() >> 8) / 8388608.0f - .5f;
        if (i & 1u) {
            s = ((float)(i%8192u) + 128.5f) / 8192.0f;
            w = 32;
            if (i & 2u) s = nextafterf(s, i & 4u ? 0.0f : 2.0f);
        }
        int u = (int)((s < 0 ? 0 : s > 1 ? 1 : s)*w);
        if (sw_nearest_coord(s,w) != (u < w ? u : w-1)) return 7;
        const nj_u1 *p = pixels + i%4;
        nj_u4 got = sw_linear_rgba(p,w,h,s,t), expected = linear(p,w,h,s,t);
        if (got != expected) {
            fprintf(stderr, "%dx%d %.9g %.9g: %08x vs %08x\n",w,h,s,t,got,expected);
            return 4;
        }
    }
    puts("PASS 500000 RGBA samples and blends, all channel quotients");
    return 0;
}
