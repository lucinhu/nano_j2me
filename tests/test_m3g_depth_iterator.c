/* Compare the integer iterator to the original sequential double renderer,
 * including skipped rows in the second band and ties in the middle of a row. */
#include "../src/midp/m3g/depth.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned checks, fast_planes;
static void check_plane(double start, double dx, double dy, int w, int h)
{
    m3g_z_plane plane = {0};
    double low = start + fmin(0.0, dx*w) + fmin(0.0, dy*h);
    double high = start + fmax(0.0, dx*w) + fmax(0.0, dy*h);
    int clamp = !isfinite(low) || !isfinite(high) || low < 2 || high >= 16777216;
    m3g_z_prepare(&plane, start, dx, dy, low, high, w, h, clamp);
    fast_planes += plane.fast;
    double row = start;
    for (int y = 0; y <= h; ++y, row += dy) {
        if (y < h / 3 || (y != h && y % 7)) continue;
        int skip = (y * 31) % (w + 1);
        m3g_z z = {0};
        m3g_z_begin(&z, &plane, y, skip);
        double ref = row + dx * skip;
        for (int x = skip; x <= w; ++x, ref += dx) {
            nj_s4 got = m3g_z_next(&z, x - skip);
            nj_s4 want = sw_depth_key(ref, clamp);
            if (got != want) {
                fprintf(stderr, "depth (%d,%d) got %d expected %d at %.17g\n", x,y,got,want,ref);
                exit(1);
            }
            ++checks;
        }
    }
}

#if NJ_M3G_FAST_DEPTH
static int check_fixed_only(void)
{
    const float xy[] = {0.5f,0.5f, 64.5f,0.5f, 0.5f,64.5f};
    const double depth[] = {0.5, 0.25, 1.0};
    const double ramp[] = {0.5, 0.5, 0.25};
    const double invalid[] = {0.5, NAN, 0.25};
    const float ia = 1.f / 4096.f;
    m3g_z_plane p = {0};
    if (m3g_z_prepare_fast(&p, ramp, xy, ia, 0, 0, 64, 64) ||
        m3g_z_prepare_fast(&p, invalid, xy, ia, 0, 0, 64, 64) ||
        m3g_z_prepare_fast(&p, depth, xy, ia, 0, 0, 2049, 64) ||
        m3g_z_prepare_fast(&p, depth, xy, INFINITY, 0, 0, 64, 64) ||
        m3g_z_prepare_fast(&p, depth, xy, ia, 5000, 0, 64, 64)) return 0;
    if (!m3g_z_prepare_fast(&p, depth, xy, ia, 0, 0, 144, 80)) return 0;
    /* Binary-exact gradients with an integer tie at the origin. Both
     * clamp boundaries are reached by extrapolating beyond the triangle. */
    for (int y = 0; y <= 80; ++y) {
        m3g_z full, tail;
        int skip = y % 13;
        m3g_z_begin(&full, &p, y, 0);
        m3g_z_begin(&tail, &p, y, skip);
        for (int x = 0; x <= 144; ++x) {
            double value = 0.5 + x / 256.0 - y / 128.0;
            nj_s4 key = sw_depth_key(1.5 + 16777215.0 * value, 1);
            if (m3g_z_next(&full, x) != key || full.fast != M3G_Z_FIXED_ONLY ||
                (x >= skip && m3g_z_next(&tail, x - skip) != key)) return 0;
        }
    }
    return 1;
}
#endif

int main(void)
{
#if NJ_M3G_FAST_DEPTH
    if (!check_fixed_only()) {
        fprintf(stderr, "fixed-only depth plane failed\n");
        return 1;
    }
#endif
    nj_s4 row[257];
    for (int n = 1; n <= 257; ++n) {
        row[n - 1] = 4001;
        if (!m3g_z_hidden(row, n, 4000)) return 1;
        for (int hole = 0; hole < n; ++hole) {
            row[hole] = 4000;
            if (m3g_z_hidden(row, n, 4000)) return 1;
            row[hole] = 0;
            if (m3g_z_hidden(row, n, 4000)) return 1;
            row[hole] = 4001;
        }
    }
    check_plane(16777214.875, -0.125, 0.0625, 2048, 2048);
    check_plane(1234567.0, 1.0, 0.0, 2048, 5);
    check_plane(16384.99, 0.01, -0.1, 2049, 15);
    check_plane(-70000000.0, 1000000.0, 0.0, 240, 320);
    check_plane(NAN, 1.0, 0.0, 23, 23);
    check_plane(1.0, INFINITY, 0.0, 23, 23);
    for (int i = 1; i <= 192; ++i) {
        double dx = 3101.0 / i, dy = (i - 64) / 27.0;
        check_plane(16777215.0 - i * dx + 1e-9, dx, dy, 320, 240);
        check_plane(i * dx - 1e-9, -dx, dy, 240, 320);
    }
    printf("PASS %u depth keys, %u fast planes\n", checks, fast_planes);
    return fast_planes < 386;
}
