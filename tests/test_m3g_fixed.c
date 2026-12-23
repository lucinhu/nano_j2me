/* Compare the fixed span helpers to separate binary32 scalar operations. */
#include "../src/midp/m3g/fixed.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static nj_u4 random_state = 0x7d05bc43u;
static unsigned checks;

static nj_u4 sample(void)
{
    random_state = 1664525u * random_state + 1013904223u;
    return random_state;
}

static void check_ramp(float start, float step, int count)
{
    m3g_ramp ramp = m3g_ramp_start(start, step);
    volatile float reference = start;

    for (int i = 0; i <= count; ++i) {
        float actual = m3g_float(ramp.bits);
        if (ramp.bits != m3g_bits(reference) &&
            !(isnan(actual) && isnan(reference))) {
            fprintf(stderr, "ramp %a step %a at %d: got %a, want %a\n",
                    start, step, i, actual, (double)reference);
            exit(1);
        }
        ++checks;
        m3g_ramp_next(&ramp);
        reference += step;
    }
}

static void check_ramps(void)
{
    const float edges[] = {0.0f, -0.0f, 0x1p-149f, -0x1p-149f, FLT_MIN,
                           -FLT_MIN, FLT_MAX, -FLT_MAX, INFINITY, -INFINITY, NAN};
    for (unsigned i = 0; i < sizeof(edges) / sizeof(*edges); ++i)
        for (unsigned j = 0; j < sizeof(edges) / sizeof(*edges); ++j)
            check_ramp(edges[i], edges[j], 8);

    for (int e = -125; e <= 127; e += 2) {
        float boundary = ldexpf(1.0f, e);
        float ulp = ldexpf(1.0f, e - 23);
        for (int sign = -1; sign <= 1; sign += 2) {
            float centre = (float)sign * boundary;
            float below = nextafterf(centre, -INFINITY);
            float above = nextafterf(centre, INFINITY);
            for (int half_steps = -5; half_steps <= 5; ++half_steps) {
                float step = (float)half_steps * (0.5f * ulp);
                check_ramp(below, step, 13);
                check_ramp(centre, step, 13);
                check_ramp(above, step, 13);
                check_ramp(centre + 8.0f * ulp, step, 13);
                check_ramp(centre - 8.0f * ulp, step, 13);
            }
        }
    }
    for (int i = 0; i < 8000; ++i) {
        nj_u4 u = sample(), v = sample();
        float start = m3g_float(u);
        check_ramp(start, m3g_float(v), 45);
        /* Nearby exponents make long sequences with observable rounding. */
        if (isfinite(start)) {
            int e = (int)((u >> 23) & 255u) - 127;
            float step = ldexpf((float)((int)(v & 255u) - 128), e - 25);
            check_ramp(start, step, 68);
        }
    }
}

static void check_repeat(float s, float g, int log_size)
{
    int size = 1 << log_size;
    volatile float uv = s / g;
    int expected = 0;
    int actual = m3g_ramp_repeat(m3g_bits(s), m3g_bits(g), size, log_size);

    if (isfinite(uv)) {
        volatile float fraction = uv - floorf(uv);
        if (fraction >= 1.0f) fraction = nextafterf(1.0f, 0.0f);
        expected = (int)(fraction * (float)size);
    }
    if (actual != expected) {
        fprintf(stderr, "repeat %a / %a, size %d: got %d, want %d (UV %a)\n",
                s, g, size, actual, expected, (double)uv);
        exit(1);
    }
    ++checks;
}

static void check_texels(void)
{
    const float values[] = {0.0f, -0.0f, 1.0f, -1.0f, 0x1p-149f, -0x1p-32f,
                            FLT_MIN, FLT_MAX, -FLT_MAX, INFINITY, -INFINITY, NAN};
    const int seams[] = {0, 1, 2, 3, 7, 8, 9, 31, 32, 127, 128, 255, 256, 511};

    for (int log_size = 0; log_size <= 15; ++log_size) {
        for (unsigned i = 0; i < sizeof(values) / sizeof(*values); ++i)
            for (unsigned j = 0; j < sizeof(values) / sizeof(*values); ++j)
                check_repeat(values[i], values[j], log_size);
        for (int i = 0; i < 180; ++i) {
            float g = m3g_float(0x3f000000u | (sample() & 0x7fffffu));
            g = ldexpf(g, i % 151 - 75);
            for (unsigned j = 0; j < sizeof(seams) / sizeof(*seams); ++j) {
                float s = (float)((double)g * seams[j] / (1 << log_size));
                float below = nextafterf(s, -INFINITY);
                float above = nextafterf(s, INFINITY);
                check_repeat(below, g, log_size);
                check_repeat(s, g, log_size);
                check_repeat(above, g, log_size);
                check_repeat(-below, g, log_size);
                check_repeat(-s, g, log_size);
                check_repeat(-above, g, log_size);
                check_repeat(-s, -g, log_size);
            }
        }
    }
    for (int i = 0; i < 120000; ++i) {
        nj_u4 s = sample(), g = sample();
        int log_size = (int)((s >> 12) & 15u);
        check_repeat(m3g_float(s), m3g_float(g), log_size);
        /* Keep many scaled exponents near the fast division range. */
        int e = (int)((g >> 27) & 15u) - 4;
        float close_s = m3g_float(0x3f800000u | (s & 0x7fffffu));
        float close_g = m3g_float(0x3f800000u | (g & 0x7fffffu));
        check_repeat(ldexpf(close_s, e - log_size), close_g, log_size);
    }
}

static void check_channel(float value, float inverse)
{
    volatile float scaled = value * inverse;
    volatile float rounded = scaled + 0.5f;
    nj_u4 expected = (nj_u4)rounded;
    nj_u4 actual = m3g_ramp_channel(m3g_bits(value), m3g_bits(inverse));

    if (actual != expected) {
        fprintf(stderr, "channel %a * %a: got %u, want %u (product %a)\n",
                value, inverse, actual, expected, (double)scaled);
        exit(1);
    }
    ++checks;
}

static void check_colors(void)
{
    /* Rounding the product before adding 0.5 gives 1; a fused operation
     * rounds below 1. The soft-float path uses the two scalar operations. */
    check_channel(0x1.2e15d2p-2f, 0x1.b1e408p+0f);
    for (int i = 0; i < 160; ++i) {
        float inverse = m3g_float(0x3f800000u | (sample() & 0x7fffffu));
        inverse = ldexpf(inverse, i % 151 - 75);
        check_channel(0.0f, inverse);
        check_channel(0x1p-149f, inverse);
        check_channel(255.0f / inverse, inverse);
        for (int channel = 0; channel < 255; ++channel) {
            float middle = (float)(((double)channel + 0.5) / inverse);
            float below = nextafterf(middle, 0.0f);
            float above = nextafterf(middle, INFINITY);
            check_channel(nextafterf(below, 0.0f), inverse);
            check_channel(below, inverse);
            check_channel(middle, inverse);
            check_channel(above, inverse);
            check_channel(nextafterf(above, INFINITY), inverse);
            check_channel(-middle, -inverse);
        }
    }
    for (int i = 0; i < 80000; ++i) {
        nj_u4 n = sample(), u = sample();
        float inverse = m3g_float(0x3f800000u | (u & 0x7fffffu));
        inverse = ldexpf(inverse, (int)(u >> 25) - 64);
        float channel = (float)(n >> 16) * (255.0f / 65535.0f);
        check_channel(channel / inverse, inverse);
    }
}

int main(void)
{
    check_ramps();
    check_texels();
    check_colors();
    printf("PASS %u fixed span comparisons\n", checks);
    return 0;
}
