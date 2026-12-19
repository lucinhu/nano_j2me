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

int main(void)
{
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
