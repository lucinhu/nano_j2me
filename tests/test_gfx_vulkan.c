/* Headless integration test. Use VK_DRIVER_FILES to pin one hardware ICD.
 * Exit 77 means this machine has no supported Vulkan device. --bench also
 * reports steady-state synchronous latency for a full 1280x720 transaction. */
#define _POSIX_C_SOURCE 200809L
#include "nj2me/nj_gfx_vulkan.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#define CHECK(x)                                                                                       \
    do {                                                                                               \
        if (!(x)) {                                                                                    \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x);                                    \
            exit(1);                                                                                   \
        }                                                                                              \
    } while (0)
enum { W = 24, H = 16, CS = W + 4, ZS = W + 5 };
typedef struct fixture {
    nj_u4 colors[H][CS];
    nj_s4 keys[H][ZS];
    nj_surface s;
    nj_gfx_triangle_cmd t[3];
    nj_gfx_triangles p;
} fixture;
static const nj_u4 background = 0x79573b83u;
static nj_gfx_triangle_cmd triangle(nj_u4 color, double z) {
    nj_gfx_triangle_cmd t = {0};
    int i;
    t.vertices[1].x = 64;
    t.vertices[2].y = 64;
    for (i = 0; i < 3; ++i) {
        t.vertices[i].inv_w = 1;
        t.vertices[i].color = color;
        t.vertices[i].depth = z;
    }
    t.blend = 68;
    t.depth_test = t.depth_write = t.alpha_write = 1;
    return t;
}
static void init(fixture *f) {
    int x, y;
    memset(f, 0, sizeof *f);
    for (y = 0; y < H; ++y) {
        for (x = 0; x < CS; ++x)
            f->colors[y][x] = background;
        for (x = 0; x < ZS; ++x)
            f->keys[y][x] = x < W ? 0 : -12345;
    }
    f->s = (nj_surface){f->colors, W, H, CS * 4, NJ_PIXFMT_ARGB8888, 4};
    f->t[0] = triangle(0xffb72d91u, 0.25);
    f->p =
        (nj_gfx_triangles){NJ_GFX_TRIANGLES_VERSION, &f->s, &f->keys[0][0], ZS, 2, 3, 19, 11, f->t, 1};
}
static void submit(nj_vk_renderer *r, fixture *f) {
    nj_u4 submitted = 0xdeadbeef;
    CHECK(nj_vk_renderer_triangles(r, &f->p, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(submitted == f->p.count);
}
static int in_roi(const fixture *f, int x, int y) {
    return x >= f->p.x && y >= f->p.y && x < f->p.x + f->p.width && y < f->p.y + f->p.height;
}
static void depth_matrix(nj_vk_renderer *r) {
    static const nj_s4 ranks[] = {0,       1,       2,       255,      256,      65535,   65536,
                                  8388607, 8388608, 8388609, 16777214, 16777215, 16777216};
    const int nr = (int)(sizeof ranks / sizeof *ranks);
    int i, test, write, x, y;
    fixture f;
    for (i = 1; i < nr; ++i)
        for (test = 0; test < 2; ++test)
            for (write = 0; write < 2; ++write) {
                init(&f);
                f.t[0] = triangle(0xffd02e17, 1.0 - (ranks[i] - 1) / 16777215.0);
                f.t[0].depth_test = test;
                f.t[0].depth_write = write;
                for (y = 0; y < H; ++y)
                    for (x = 0; x < W; ++x)
                        f.keys[y][x] = ranks[(x + y) % nr];
                submit(r, &f);
                for (y = 0; y < H; ++y)
                    for (x = 0; x < ZS; ++x) {
                        nj_s4 orig = x < W ? ranks[(x + y) % nr] : -12345;
                        int hit = in_roi(&f, x, y) && (!test || ranks[i] >= orig);
                        CHECK(f.keys[y][x] == (hit && write ? ranks[i] : orig));
                        if (x < CS)
                            CHECK(f.colors[y][x] == (hit ? 0xffd02e17 : background));
                    }
            }
}
static void near_color(nj_u4 got, nj_u4 want, int tolerance) {
    int i;
    for (i = 0; i < 32; i += 8)
        if (abs((int)((got >> i) & 255) - (int)((want >> i) & 255)) > tolerance) {
            fprintf(stderr, "color got %08x expected %08x tolerance %d\n", got, want, tolerance);
            exit(1);
        }
}
static double clamp(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }
static void textures(nj_vk_renderer *r) {
    fixture f;
    nj_u1 bytes[4 * 4];
    int bpp, filter, repeat, func, mutation, k, x, y;
    for (bpp = 3; bpp <= 4; ++bpp)
        for (filter = 208; filter <= 209; ++filter)
            for (repeat = 0; repeat <= 1; ++repeat)
                for (func = 226; func <= 228; ++func)
                    for (mutation = 0; mutation < 2; ++mutation) {
                        int i;
                        init(&f);
                        for (i = 0; i < 4; ++i)
                            for (k = 0; k < bpp; ++k)
                                bytes[i * bpp + k] = (nj_u1)(17 + i * 39 + k * 13 + mutation * 31);
                        f.t[0] = triangle(0x8090b0d0, 0.5);
                        f.t[0].texture = bytes;
                        f.t[0].filter = filter;
                        f.t[0].texture_bpp = bpp;
                        f.t[0].texture_function = func;
                        f.t[0].texture_width = f.t[0].texture_height = 2;
                        f.t[0].wrap_s = 240 + repeat;
                        f.t[0].wrap_t = 240 + (1 - repeat);
                        f.t[0].vertices[0].u = -0.32f;
                        f.t[0].vertices[1].u = 3.49f;
                        f.t[0].vertices[2].v = 6.13f;
                        f.t[0].vertices[1].inv_w = 2;
                        f.t[0].vertices[2].inv_w = 0.5f;
                        submit(r, &f);
                        for (y = 3; y < 14; ++y)
                            for (x = 2; x < 21; ++x) {
                                double b = (x + 0.5) / 64, c = (y + 0.5) / 64, a = 1 - b - c,
                                       q = a + 2 * b + 0.5 * c;
                                double u =
                                    (a * f.t[0].vertices[0].u + 2 * b * f.t[0].vertices[1].u) / q;
                                double v = c * 0.5 * f.t[0].vertices[2].v / q;
                                double tex[4] = {0};
                                nj_u4 want = 0;
                                u = repeat ? u - floor(u) : clamp(u, 0, 1);
                                v = repeat ? clamp(v, 0, 1) : v - floor(v);
                                u = u * 2 - (filter == 209 ? 0.5 : 0);
                                v = v * 2 - (filter == 209 ? 0.5 : 0);
                                for (i = 0; i < (filter == 209 ? 4 : 1); ++i) {
                                    int ix = (int)clamp(floor(u) + (i & 1), 0, 1),
                                        iy = (int)clamp(floor(v) + (i >> 1), 0, 1);
                                    double fu = u - floor(u), fv = v - floor(v);
                                    double weight = filter == 208 ? 1
                                                                  : ((i & 1) ? fu : 1 - fu) *
                                                                        ((i >> 1) ? fv : 1 - fv);
                                    for (k = 0; k < 4; ++k)
                                        tex[k] +=
                                            weight *
                                            (k == 3 && bpp == 3 ? 255 : bytes[(iy * 2 + ix) * bpp + k]);
                                }
                                for (k = 0; k < 4; ++k) {
                                    int shift = (16 - k * 8 + 32) % 32;
                                    double tint = (0x8090b0d0u >> shift) & 255;
                                    double value = func == 227 ? tint * tex[k] / 255
                                                   : k == 3 && (func == 226 || bpp == 3) ? tint
                                                                                         : tex[k];
                                    want |= (nj_u4)floor(value + 0.5) << shift;
                                }
                                near_color(f.colors[y][x], want, 1);
                            }
                    }
}
static void materials(nj_vk_renderer *r) {
    fixture f;
    const nj_u4 tint[] = {0x7e225064, 0x9068c4ee, 0xdbb89c2f};
    int blend, fog, i, y, x, k;
    for (blend = 64; blend <= 68; ++blend)
        for (fog = 0; fog < 3; ++fog) {
            init(&f);
            f.t[0].blend = blend;
            f.t[0].fog = fog == 0 ? 0 : 79 + fog;
            f.t[0].fog_color = 0x8745a9;
            f.t[0].fog_near = 0.1f;
            f.t[0].fog_far = 2;
            f.t[0].fog_density = 0.7f;
            for (i = 0; i < 3; ++i) {
                f.t[0].vertices[i].color = tint[i];
                f.t[0].vertices[i].depth = i * 0.375;
            }
            f.t[0].vertices[1].inv_w = 2;
            f.t[0].vertices[2].inv_w = 0.5f;
            submit(r, &f);
            for (y = f.p.y; y < f.p.y + f.p.height; ++y)
                for (x = f.p.x; x < f.p.x + f.p.width; ++x) {
                    double b = (x + 0.5) / 64, c = (y + 0.5) / 64, a = 1 - b - c,
                           distance = 1 / (a + 2 * b + 0.5 * c);
                    double vis = fog == 0   ? 1
                                 : fog == 1 ? exp(-f.t[0].fog_density * distance)
                                            : (2 - distance) / 1.9;
                    double src[4], dst[4];
                    nj_u4 expected = 0;
                    for (k = 0; k < 4; ++k) {
                        int shift = k * 8;
                        src[k] = (a * ((tint[0] >> shift) & 255) + b * ((tint[1] >> shift) & 255) +
                                  c * ((tint[2] >> shift) & 255)) /
                                 255;
                        dst[k] = ((background >> shift) & 255) / 255.0;
                        if (k < 3)
                            src[k] =
                                vis * src[k] + (1 - vis) * ((f.t[0].fog_color >> shift) & 255) / 255.0;
                    }
                    for (k = 0; k < 4; ++k) {
                        double out = src[k];
                        if (k == 3) {
                            if (blend == 64)
                                out = src[3] + dst[3] * (1 - src[3]);
                            if (blend >= 65 && blend <= 67)
                                out = 1;
                        } else
                            switch (blend) {
                            case 64:
                                out = src[k] * src[3] + dst[k] * (1 - src[3]);
                                break;
                            case 65:
                                out = src[k] * src[3] + dst[k];
                                break;
                            case 66:
                                out = src[k] * dst[k];
                                break;
                            case 67:
                                out = 2 * src[k] * dst[k];
                                break;
                            }
                        expected |= (nj_u4)floor(255 * clamp(out, 0, 1) + 0.5) << (k * 8);
                    }
                    near_color(f.colors[y][x], expected, 2);
                    CHECK(abs(f.keys[y][x] -
                              (16777216 - (int)floor((0.375 * b + 0.75 * c) * 16777215 + 0.5))) <= 1);
                }
        }
}
static void order_and_fallback(nj_vk_renderer *r) {
    fixture f;
    nj_u4 result = 0xabcd;
    nj_u1 texture[4] = {55, 222, 17, 127};
    nj_u4 saved_colors[H][CS];
    nj_s4 saved_keys[H][ZS];
    int i;
    init(&f);
    f.p.count = 2;
    f.t[0] = triangle(0x71aabbcc, 0.125);
    f.t[0].texture = texture;
    f.t[0].texture_width = f.t[0].texture_height = 1;
    f.t[0].texture_bpp = 4;
    f.t[0].wrap_s = f.t[0].wrap_t = 241;
    f.t[0].filter = 208;
    f.t[0].texture_function = 228;
    f.t[0].alpha_threshold = 128;
    f.t[1] = triangle(0x7aff1122, 0.75);
    submit(r, &f);
    CHECK(f.colors[4][4] == 0x7aff1122u && f.keys[4][4] == 4194305);
    texture[3] = 128;
    f.t[0].alpha_write = 0;
    submit(r, &f);
    CHECK(f.colors[4][4] == 0x7a37de11u && f.keys[4][4] == 14680064);
    memcpy(saved_colors, f.colors, sizeof saved_colors);
    memcpy(saved_keys, f.keys, sizeof saved_keys);
    f.t[1].blend = 1234;
    CHECK(nj_vk_renderer_triangles(r, &f.p, &result) == NJ_GFX_ACCEL_DECLINE);
    CHECK(result == 0xabcd && !memcmp(f.colors, saved_colors, sizeof saved_colors) &&
          !memcmp(f.keys, saved_keys, sizeof saved_keys));
    /* A valid packet whose second command is outside the supported RGB565 subset. */
    f.t[1].blend = 64;
    f.s.format = NJ_PIXFMT_RGB565;
    f.s.bpp = 2;
    CHECK(nj_gfx_triangles_validate(&f.p, &result));
    CHECK(nj_vk_renderer_triangles(r, &f.p, &result) == NJ_GFX_ACCEL_DECLINE);
    CHECK(result == 0xabcd && !memcmp(f.colors, saved_colors, sizeof saved_colors) &&
          !memcmp(f.keys, saved_keys, sizeof saved_keys));
    init(&f);
    f.p.depth = NULL;
    f.t[0].depth_test = f.t[0].depth_write = 0;
    f.t[0].vertices[1].x = 18;
    f.t[0].vertices[2].y = 13;
    for (i = 0; i < 3; ++i)
        f.t[0].vertices[i].color = 0xff5500cc;
    submit(r, &f);
    CHECK(f.colors[4][4] == 0xff5500cc && f.colors[12][18] == background);
}
/* The list callback promises exactly the same result as calling the
 * single-packet callback for every packet in order.  This scene mixes
 * overlapping and disjoint ROIs, a bilinear RGBA texture, alpha blending, fog
 * and depth writes over a varied starting depth buffer.  No two surfaces are
 * within one depth step of each other, so colour must be byte-identical and
 * depth keys may move by at most one step: the reference requantises keys
 * after every packet while a batch keeps the D32 attachment across the group. */
static void batch_equivalence(nj_vk_renderer *r) {
    enum { BW = 48, BH = 40, ZS = BW + 3, NP = 5 };
    static nj_u4 colors[BH][BW], base_colors[BH][BW], want[BH][BW], again[BH][BW];
    static nj_s4 keys[BH][ZS], base_keys[BH][ZS], want_keys[BH][ZS];
    static nj_u1 tex[4 * 4 * 4];
    nj_surface s = {(nj_u4 *)colors, BW, BH, BW * 4, NJ_PIXFMT_ARGB8888, 4};
    nj_gfx_triangle_cmd cmds[NP][2];
    nj_gfx_triangles p[NP];
    const nj_gfx_triangles *pp[NP];
    nj_gfx_triangles_list l = {NJ_GFX_TRIANGLES_LIST_VERSION, &s, &keys[0][0], ZS, pp, NP};
    nj_u4 submitted = 0, total = 0;
    int i, x, y;

    for (i = 0; i < (int)sizeof tex; ++i)
        tex[i] = (nj_u1)(13 + i * 29 + (i >> 2) * 7);
    for (y = 0; y < BH; ++y) {
        for (x = 0; x < BW; ++x)
            colors[y][x] = background;
        for (x = 0; x < ZS; ++x)
            keys[y][x] = x < BW ? (((x * 5 + y * 3) & 3) ? 9000 : 2000) : -12345;
    }
    memcpy(base_colors, colors, sizeof colors);
    memcpy(base_keys, keys, sizeof keys);
    memset(cmds, 0, sizeof cmds);
    cmds[0][0] = triangle(0xffcc4422u, 0.30);
    cmds[0][1] = triangle(0xff113355u, 0.70);
    cmds[1][0] = triangle(0xffffffffu, 0.10);
    cmds[2][0] = triangle(0x80aabbccu, 0.60);
    cmds[3][0] = triangle(0xff3355aau, 0.20);
    cmds[4][0] = triangle(0xff22dd77u, 0.05);
    for (i = 0; i < NP; ++i) {
        int j;
        for (j = 0; j < 2; ++j) {
            cmds[i][j].vertices[0].x = (float)(2 + i * 3);
            cmds[i][j].vertices[0].y = (float)(3 + i * 2);
            cmds[i][j].vertices[1].x = (float)(20 + i * 5);
            cmds[i][j].vertices[1].y = (float)(4 + i * 3);
            cmds[i][j].vertices[2].x = (float)(4 + i * 2);
            cmds[i][j].vertices[2].y = (float)(19 + i * 3);
        }
    }
    cmds[1][0].texture = tex;
    cmds[1][0].texture_width = cmds[1][0].texture_height = 4;
    cmds[1][0].texture_bpp = 4;
    cmds[1][0].filter = 209;
    cmds[1][0].wrap_s = cmds[1][0].wrap_t = 240;
    cmds[1][0].texture_function = 226;
    for (i = 0; i < 3; ++i) {
        cmds[1][0].vertices[i].u = (float)(i * 1.7);
        cmds[1][0].vertices[i].v = (float)(i * 1.3);
    }
    /* Every packet samples its own texture so the batch's global texture
     * offsets differ from zero for all but the first packet. */
    {
        static nj_u1 texs[NP][8 * 8 * 4];
        static const int side[NP] = {2, 4, 3, 5, 8};
        int i, k;
        for (i = 0; i < NP; ++i)
            for (k = 0; k < side[i] * side[i] * 4; ++k)
                texs[i][k] = (nj_u1)(11 + i * 57 + k * 13);
        for (i = 0; i < NP; ++i) {
            int j;
            cmds[i][0].texture = texs[i];
            cmds[i][0].texture_width = cmds[i][0].texture_height = side[i];
            cmds[i][0].texture_bpp = 4;
            cmds[i][0].filter = 208;
            cmds[i][0].wrap_s = cmds[i][0].wrap_t = 240;
            cmds[i][0].texture_function = 226;
            for (j = 0; j < 3; ++j) {
                cmds[i][0].vertices[j].u = (float)(j * (side[i] - 1) / 2);
                cmds[i][0].vertices[j].v = (float)(j * (side[i] - 1) / 2);
            }
        }
    }
    cmds[2][0].blend = 64;
    cmds[2][0].depth_write = 0;
    cmds[3][0].fog = 80;
    cmds[3][0].fog_color = 0x8745a9u;
    cmds[3][0].fog_near = 0.1f;
    cmds[3][0].fog_far = 2;
    cmds[3][0].fog_density = 0.7f;
    static const int rx[NP] = {1, 15, 5, 30, 20}, ry[NP] = {2, 12, 22, 3, 25};
    static const int rw[NP] = {22, 25, 30, 16, 14}, rh[NP] = {18, 20, 15, 14, 12};
    static const nj_u4 rc[NP] = {2, 1, 1, 1, 1};
    for (i = 0; i < NP; ++i) {
        p[i] = (nj_gfx_triangles){NJ_GFX_TRIANGLES_VERSION, &s, &keys[0][0], ZS, rx[i], ry[i],
                                  rw[i], rh[i],      cmds[i],          rc[i]};
        pp[i] = &p[i];
        total += rc[i];
    }
    for (i = 0; i < NP; ++i) {
        int rc;
        submitted = 0;
        if (!nj_gfx_triangles_validate(&p[i], &submitted)) {
            fprintf(stderr, "packet %d fails validate: x=%d y=%d w=%d h=%d count=%u\n", i, p[i].x,
                    p[i].y, p[i].width, p[i].height, p[i].count);
            exit(1);
        }
        rc = nj_vk_renderer_triangles(r, &p[i], &submitted);
        if (rc != NJ_GFX_ACCEL_DONE || submitted != p[i].count) {
            fprintf(stderr, "packet %d declined rc=%d submitted=%u count=%u\n", i, rc, submitted,
                    p[i].count);
            exit(1);
        }
    }
    memcpy(want, colors, sizeof colors);
    memcpy(want_keys, keys, sizeof keys);
    {
        int changed = 0, kchanged = 0;
        for (y = 0; y < BH; ++y)
            for (x = 0; x < BW; ++x) {
                if (colors[y][x] != base_colors[y][x])
                    ++changed;
                if (keys[y][x] != base_keys[y][x])
                    ++kchanged;
            }
        printf("reference touched %d colour samples, %d depth keys\n", changed, kchanged);
    }
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_list(r, &l, &submitted) == NJ_GFX_ACCEL_DONE && submitted == total);
    if (memcmp(colors, want, sizeof colors)) {
        fprintf(stderr, "batch colour differs from per-packet reference\n");
        exit(1);
    }
    {
        int maxdiff = 0, dpx = 0;
        for (y = 0; y < BH; ++y)
            for (x = 0; x < ZS; ++x) {
                int d = keys[y][x] - want_keys[y][x];
                if (d < 0)
                    d = -d;
                if (d > maxdiff)
                    maxdiff = d;
                if (d)
                    ++dpx;
            }
        printf("batch equivalence: colour identical, depth max step %d over %d samples\n", maxdiff,
               dpx);
        if (maxdiff > 1) {
            fprintf(stderr, "batch depth differs by %d steps\n", maxdiff);
            exit(1);
        }
    }
    /* A second identical transaction must not reuse staged bytes from the
     * previous one. */
    memcpy(again, colors, sizeof colors);
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_list(r, &l, &submitted) == NJ_GFX_ACCEL_DONE && submitted == total);
    CHECK(!memcmp(colors, again, sizeof colors));
}

/* A persistent session promises the same result as the single-packet path for
 * the same packet sequence while importing and exporting the framed rectangle
 * once. Colour must match byte-for-byte and depth may move by at most one step,
 * exactly like the list contract. The caller's buffers must stay stale until
 * end(), abort() must discard, and a failed session must leave the renderer
 * usable. */
static void session_equivalence(nj_vk_renderer *r) {
    enum { BW = 40, BH = 32, ZS = BW + 3, NP = 4 };
    static nj_u4 colors[BH][BW], base_colors[BH][BW], want[BH][BW];
    static nj_s4 keys[BH][ZS], base_keys[BH][ZS], want_keys[BH][ZS];
    static nj_u1 texs[NP][8 * 8 * 4];
    nj_surface s = {(nj_u4 *)colors, BW, BH, BW * 4, NJ_PIXFMT_ARGB8888, 4};
    nj_gfx_triangle_cmd cmds[NP][2];
    nj_gfx_triangles p[NP];
    nj_gfx_triangles_session session = {NJ_GFX_TRIANGLES_SESSION_VERSION, &s, &keys[0][0], ZS,
                                        0,  0,  BW, BH};
    nj_u4 submitted = 0, total = 0;
    int i, k, x, y;

    for (i = 0; i < (int)sizeof texs; ++i)
        ((nj_u1 *)texs)[i] = (nj_u1)(17 + i * 31 + (i >> 3) * 5);
    for (y = 0; y < BH; ++y) {
        for (x = 0; x < BW; ++x)
            colors[y][x] = background;
        for (x = 0; x < ZS; ++x)
            keys[y][x] = x < BW ? (((x * 7 + y * 5) & 3) ? 9000 : 2000) : -12345;
    }
    memcpy(base_colors, colors, sizeof colors);
    memcpy(base_keys, keys, sizeof keys);
    memset(cmds, 0, sizeof cmds);
    cmds[0][0] = triangle(0xffaa33ccu, 0.20);
    cmds[0][1] = triangle(0xff22bb55u, 0.65);
    cmds[1][0] = triangle(0x80336699u, 0.45);
    cmds[2][0] = triangle(0xffffff00u, 0.15);
    cmds[3][0] = triangle(0xff773311u, 0.55);
    for (i = 0; i < NP; ++i) {
        int j;
        for (j = 0; j < 2; ++j) {
            cmds[i][j].vertices[0].x = (float)(1 + i * 2);
            cmds[i][j].vertices[0].y = (float)(2 + i);
            cmds[i][j].vertices[1].x = (float)(14 + i * 4);
            cmds[i][j].vertices[1].y = (float)(3 + i * 2);
            cmds[i][j].vertices[2].x = (float)(3 + i);
            cmds[i][j].vertices[2].y = (float)(16 + i * 3);
        }
    }
    {
        static const int side[NP] = {2, 4, 3, 5};
        for (i = 0; i < NP; ++i) {
            for (k = 0; k < side[i] * side[i] * 4; ++k)
                texs[i][k] = (nj_u1)(7 + i * 43 + k * 11);
            cmds[i][0].texture = texs[i];
            cmds[i][0].texture_width = cmds[i][0].texture_height = side[i];
            cmds[i][0].texture_bpp = 4;
            cmds[i][0].filter = 208;
            cmds[i][0].wrap_s = cmds[i][0].wrap_t = 240;
            cmds[i][0].texture_function = 226;
            for (k = 0; k < 3; ++k) {
                cmds[i][0].vertices[k].u = (float)(k * (side[i] - 1) / 2);
                cmds[i][0].vertices[k].v = (float)(k * (side[i] - 1) / 2);
            }
        }
    }
    cmds[1][0].blend = 64;
    cmds[1][0].depth_write = 0;
    cmds[2][0].fog = 81;
    cmds[2][0].fog_color = 0x336699u;
    cmds[2][0].fog_near = 0.2f;
    cmds[2][0].fog_far = 3;
    cmds[2][0].fog_density = 0.5f;
    for (i = 0; i < NP; ++i) {
        static const int rx[NP] = {1, 9, 3, 20}, ry[NP] = {1, 7, 14, 2};
        static const int rw[NP] = {20, 18, 25, 15}, rh[NP] = {16, 14, 12, 13};
        static const nj_u4 rc[NP] = {2, 1, 1, 1};
        p[i] = (nj_gfx_triangles){NJ_GFX_TRIANGLES_VERSION, &s, &keys[0][0], ZS,     rx[i], ry[i],
                                  rw[i], rh[i],          cmds[i],    rc[i]};
        total += rc[i];
    }
    /* Reference: sequential single-packet calls without a session. */
    for (i = 0; i < NP; ++i) {
        submitted = 0;
        CHECK(nj_vk_renderer_triangles(r, &p[i], &submitted) == NJ_GFX_ACCEL_DONE &&
              submitted == p[i].count);
    }
    memcpy(want, colors, sizeof colors);
    memcpy(want_keys, keys, sizeof keys);
    /* Session: one import, one submission per packet, one export. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &session) == NJ_GFX_ACCEL_DONE);
    for (i = 0; i < NP; ++i) {
        submitted = 0;
        CHECK(nj_vk_renderer_triangles(r, &p[i], &submitted) == NJ_GFX_ACCEL_DONE &&
              submitted == p[i].count);
    }
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE && submitted == total);
    if (memcmp(colors, want, sizeof colors)) {
        fprintf(stderr, "session colour differs from per-packet reference\n");
        exit(1);
    }
    {
        int maxdiff = 0, dpx = 0;
        for (y = 0; y < BH; ++y)
            for (x = 0; x < ZS; ++x) {
                int d = keys[y][x] - want_keys[y][x];
                if (d < 0)
                    d = -d;
                if (d > maxdiff)
                    maxdiff = d;
                if (d)
                    ++dpx;
            }
        printf("session equivalence: colour identical, depth max step %d over %d samples\n", maxdiff,
               dpx);
        CHECK(maxdiff <= 1);
    }
    /* The journal hands a whole group to the list callback while the session is
     * open, so cover the multi-packet submission too: the export must still
     * equal the per-packet reference and must not depend on stale attachment
     * contents between the packets. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &session) == NJ_GFX_ACCEL_DONE);
    {
        nj_gfx_triangles_list grouped = {NJ_GFX_TRIANGLES_LIST_VERSION, &s, &keys[0][0], ZS, NULL,
                                         NP};
        const nj_gfx_triangles **grouped_packets = calloc(NP, sizeof *grouped_packets);
        for (i = 0; i < NP; ++i)
            grouped_packets[i] = &p[i];
        grouped.packets = grouped_packets;
        submitted = 0;
        CHECK(nj_vk_renderer_triangles_list(r, &grouped, &submitted) == NJ_GFX_ACCEL_DONE &&
              submitted == total);
        free(grouped_packets);
    }
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE && submitted == total);
    CHECK(!memcmp(colors, want, sizeof colors));
    {
        int maxdiff = 0;
        for (y = 0; y < BH; ++y)
            for (x = 0; x < ZS; ++x) {
                int d = keys[y][x] - want_keys[y][x];
                if (d < 0)
                    d = -d;
                if (d > maxdiff)
                    maxdiff = d;
            }
        printf("session grouped batch: colour identical, depth max step %d\n", maxdiff);
        CHECK(maxdiff <= 1);
    }
    /* Re-running the same grouped session must reproduce the same pixels. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &session) == NJ_GFX_ACCEL_DONE);
    {
        nj_gfx_triangles_list grouped = {NJ_GFX_TRIANGLES_LIST_VERSION, &s, &keys[0][0], ZS, NULL,
                                         NP};
        const nj_gfx_triangles **grouped_packets = calloc(NP, sizeof *grouped_packets);
        for (i = 0; i < NP; ++i)
            grouped_packets[i] = &p[i];
        grouped.packets = grouped_packets;
        submitted = 0;
        CHECK(nj_vk_renderer_triangles_list(r, &grouped, &submitted) == NJ_GFX_ACCEL_DONE &&
              submitted == total);
        free(grouped_packets);
    }
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE && submitted == total);
    CHECK(!memcmp(colors, want, sizeof colors));
    /* Abort must discard queued packets and leave the caller's buffers alone. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &session) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p[0], &submitted) == NJ_GFX_ACCEL_DONE);
    nj_vk_renderer_triangles_abort(r);
    CHECK(!memcmp(colors, base_colors, sizeof colors) && !memcmp(keys, base_keys, sizeof keys));
    /* A packet outside the framed rectangle invalidates the whole session. */
    CHECK(nj_vk_renderer_triangles_begin(r, &session) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p[0], &submitted) == NJ_GFX_ACCEL_DONE);
    {
        nj_gfx_triangles outside = p[1];
        outside.x = BW - 4;
        outside.width = 8;
        CHECK(nj_vk_renderer_triangles(r, &outside, &submitted) == NJ_GFX_ACCEL_DECLINE);
    }
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DECLINE);
    nj_vk_renderer_triangles_abort(r);
    CHECK(!memcmp(colors, base_colors, sizeof colors) && !memcmp(keys, base_keys, sizeof keys));
    /* The renderer stays usable once the discarded session is closed. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles(r, &p[0], &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(memcmp(colors, base_colors, sizeof colors) != 0);
}

static void retained_sessions(nj_vk_renderer *r) {
    enum { BW = 32, BH = 32, ZS = BW + 3 };
    static nj_u4 colors[BH][BW], base_colors[BH][BW], want[BH][BW], mixed[BH][BW];
    static nj_s4 keys[BH][ZS], base_keys[BH][ZS], want_keys[BH][ZS];
    static const nj_u4 patch = 0xffaa7711u;
    static const nj_gfx_session_rect dirty[1] = {{6, 7, 9, 8}};
    nj_surface s = {(nj_u4 *)colors, BW, BH, BW * 4, NJ_PIXFMT_ARGB8888, 4};
    nj_gfx_triangle_cmd cmds[1];
    nj_gfx_triangles p;
    nj_gfx_triangles_session full = {NJ_GFX_TRIANGLES_SESSION_VERSION, &s, &keys[0][0], ZS,
                                     0, 0, BW, BH, NULL, 0, 0, 0};
    nj_gfx_triangles_session kept = {NJ_GFX_TRIANGLES_SESSION_VERSION, &s, &keys[0][0], ZS,
                                     0, 0, BW, BH, NULL, 0, 1, 0};
    nj_gfx_triangles_session kept_dirty = {NJ_GFX_TRIANGLES_SESSION_VERSION, &s, &keys[0][0], ZS,
                                           0, 0, BW, BH, dirty, 1, 1, 1};
    nj_gfx_triangles_session narrowed = {NJ_GFX_TRIANGLES_SESSION_VERSION, &s, &keys[0][0], ZS,
                                         0, 0, BW - 1, BH, dirty, 1, 1, 1};
    nj_u4 submitted = 0;
    int x, y, maxdiff;

    for (y = 0; y < BH; ++y) {
        for (x = 0; x < BW; ++x)
            colors[y][x] = background;
        for (x = 0; x < ZS; ++x)
            keys[y][x] = x < BW ? (((x * 3 + y * 7) & 3) ? 8000 : 2000) : -12345;
    }
    memcpy(base_colors, colors, sizeof colors);
    memcpy(base_keys, keys, sizeof keys);
    memset(cmds, 0, sizeof cmds);
    cmds[0] = triangle(0xff5577bbu, 0.30);
    p = (nj_gfx_triangles){NJ_GFX_TRIANGLES_VERSION, &s, &keys[0][0], ZS, 2, 3, 20, 18, cmds, 1};
    /* Reference: a plain full-import session. */
    CHECK(nj_vk_renderer_triangles_begin(r, &full) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE && submitted == 1);
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE && submitted == 1);
    memcpy(want, colors, sizeof colors);
    memcpy(want_keys, keys, sizeof keys);
    /* First retained session behaves like a full import. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &kept) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(!memcmp(colors, want, sizeof colors));
    /* CPU patches one small rectangle; a retained begin may import only that. */
    for (y = dirty[0].y; y < dirty[0].y + dirty[0].height; ++y)
        for (x = dirty[0].x; x < dirty[0].x + dirty[0].width; ++x)
            colors[y][x] = patch;
    /* Reference for the second frame: full import of the patched buffers. */
    CHECK(nj_vk_renderer_triangles_begin(r, &full) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE);
    memcpy(mixed, colors, sizeof colors);
    /* Rebuild the same inputs and take the retained dirty-rectangle path. */
    memcpy(colors, want, sizeof colors);
    for (y = dirty[0].y; y < dirty[0].y + dirty[0].height; ++y)
        for (x = dirty[0].x; x < dirty[0].x + dirty[0].width; ++x)
            colors[y][x] = patch;
    memcpy(keys, want_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &kept_dirty) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(!memcmp(colors, mixed, sizeof colors));
    maxdiff = 0;
    for (y = 0; y < BH; ++y)
        for (x = 0; x < ZS; ++x) {
            int d = keys[y][x] - want_keys[y][x];
            if (d < 0)
                d = -d;
            if (d > maxdiff)
                maxdiff = d;
        }
    printf("retained session: colour identical, depth max step %d\n", maxdiff);
    CHECK(maxdiff <= 1);
    /* A different session rectangle must fall back to the full import. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &narrowed) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(!memcmp(colors, want, sizeof colors));
    /* Abort discards the resident result; the next retained begin imports. */
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &kept_dirty) == NJ_GFX_ACCEL_DONE);
    nj_vk_renderer_triangles_abort(r);
    CHECK(!memcmp(colors, base_colors, sizeof colors) && !memcmp(keys, base_keys, sizeof keys));
    memcpy(colors, base_colors, sizeof colors);
    memcpy(keys, base_keys, sizeof keys);
    CHECK(nj_vk_renderer_triangles_begin(r, &kept_dirty) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_triangles_end(r, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(!memcmp(colors, want, sizeof colors));
    puts("retained session fallback and abort invalidation passed");
}

static double millis(void) {
#ifdef _WIN32
    LARGE_INTEGER t, hz;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&hz);
    return (double)t.QuadPart * 1000.0 / hz.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
#endif
}
static int compare_double(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}
static void bench(nj_vk_renderer *r) {
    enum { BW = 1280, BH = 720, COLS = 40, ROWS = 24, TRIS = 2 * COLS * ROWS, REPS = 50 };
    nj_u4 *pixels = calloc(BW * BH, 4), submitted = 0;
    nj_s4 *keys = calloc(BW * BH, 4);
    nj_gfx_triangle_cmd *t = calloc(TRIS, sizeof *t);
    nj_surface s = {pixels, BW, BH, BW * 4, NJ_PIXFMT_ARGB8888, 4};
    nj_gfx_triangles p = {NJ_GFX_TRIANGLES_VERSION, &s, keys, BW, 0, 0, BW, BH, t, TRIS};
    uint8_t texture[] = {35, 75, 219, 255, 122, 25, 1, 255, 42, 9, 5, 255, 11, 2, 3, 255};
    int i, j;
    double samples[REPS];
    CHECK(pixels && keys && t);
    for (i = 0; i < TRIS; ++i) {
        static const int tx[] = {0, 1, 0, 1, 1, 0}, ty[] = {0, 0, 1, 0, 1, 1};
        int x = (i / 2) % COLS, y = (i / 2) / COLS;
        t[i] = triangle(0xffffffff, 0.25);
        t[i].texture = texture;
        t[i].texture_width = t[i].texture_height = 2;
        t[i].texture_bpp = 4;
        t[i].texture_function = 227;
        t[i].wrap_s = t[i].wrap_t = 241;
        t[i].filter = 209;
        for (j = 0; j < 3; ++j) {
            int k = 3 * (i % 2) + j;
            t[i].vertices[j].x = (float)((x + tx[k]) * BW / COLS);
            t[i].vertices[j].y = (float)((y + ty[k]) * BH / ROWS);
            t[i].vertices[j].u = (float)tx[k];
            t[i].vertices[j].v = (float)ty[k];
        }
    }
    for (i = -5; i < REPS; ++i) {
        double start = millis();
        CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == 1 && submitted == TRIS);
        if (i >= 0)
            samples[i] = millis() - start;
    }
    CHECK(keys[BW * BH - 1] == 12582912 && pixels[BW * BH - 1] != 0);
    qsort(samples, REPS, sizeof *samples, compare_double);
    printf("%dx%d, %d textured triangles, %d synchronous calls: median %.3f ms, p95 %.3f ms\n", BW, BH,
           TRIS, REPS, samples[REPS / 2], samples[47]);
    free(pixels);
    free(keys);
    free(t);
}
/* A mutable atlas reused at the same unaligned address. Time the complete
 * synchronous packet with a small ROI so texture upload cost is visible. */
static void bench_atlas(nj_vk_renderer *r, int side) {
    enum { REPS = 50 };
    fixture f;
    size_t bytes = (size_t)side * side * 4;
    uint8_t *storage = malloc(bytes + 1);
    double samples[REPS];
    CHECK(storage);
    uint8_t *rgba = storage + 1;
    memset(rgba, 0x6a, bytes);
    init(&f);
    f.t[0].depth_test = f.t[0].depth_write = 0;
    f.t[0].texture = rgba;
    f.t[0].texture_width = f.t[0].texture_height = side;
    f.t[0].texture_bpp = 4;
    f.t[0].texture_function = 228;
    f.t[0].wrap_s = f.t[0].wrap_t = 240;
    f.t[0].filter = 208;
    for (int i = 0; i < REPS + 5; ++i) {
        int x = (29 * i) % side, y = (103 * i) % side;
        uint8_t *texel = rgba + ((size_t)y * side + x) * 4;
        texel[0] = (uint8_t)i;
        for (int j = 0; j < 3; ++j) {
            f.t[0].vertices[j].u = ((float)x + 0.5f) / side;
            f.t[0].vertices[j].v = ((float)y + 0.5f) / side;
        }
        double start = millis();
        submit(r, &f);
        if (i >= 5) samples[i - 5] = millis() - start;
        CHECK(f.colors[4][4] == (0x6a006a6au | ((nj_u4)i << 16)));
    }
    qsort(samples, REPS, sizeof *samples, compare_double);
    printf("%dx%d mutable RGBA atlas, %d synchronous calls: median %.3f ms, p95 %.3f ms\n",
           side, side, REPS, samples[REPS / 2], samples[47]);
    free(storage);
}

/* Non-native surfaces can start unaligned and include unrelated row padding.
 * Refill the same storage for each packet; compare the entire allocation and
 * the separate depth stride against a known rectangular draw. */
static void rgb565_packets(nj_vk_renderer *r, int w, int h, int measure) {
    enum { REPS = 51 };
    int stride = w * 2 + 5, zs = w + 2;
    size_t bytes = (size_t)stride * h + 2, nz = (size_t)zs * h;
    uint8_t *storage = malloc(bytes), *expected = malloc(bytes);
    nj_s4 *z = malloc(nz * sizeof *z), *want_z = malloc(nz * sizeof *z);
    CHECK(storage && expected && z && want_z);
    nj_surface s = {storage + 1, w, h, stride, NJ_PIXFMT_RGB565, 2};
    nj_gfx_triangle_cmd t[2];
    nj_gfx_triangles p = {NJ_GFX_TRIANGLES_VERSION, &s, z, zs, 1, 1, w - 3, h - 2, t, 2};
    double samples[REPS];
    int right = w / 2, bottom = h / 2;
    for (int i = 0; i < (measure ? REPS + 5 : 3); ++i) {
        nj_u4 color = 0x7a000000u | ((0x315731u * (i + 1u)) & 0xffffffu);
        uint16_t packed = (uint16_t)((((color >> 16) & 255) >> 3 << 11) |
                                     (((color >> 8) & 255) >> 2 << 5) | ((color & 255) >> 3));
        /* The timing workload isolates color transfer. The smaller regression
         * also tests a checkerboard depth mask, including untouched keys. */
        for (int j = 0; j < 2; ++j) {
            t[j] = triangle(color, 0.25);
            t[j].depth_test = t[j].depth_write = !measure;
        }
        t[0].vertices[1].x = t[1].vertices[0].x = t[1].vertices[1].x = (float)right;
        t[0].vertices[2].y = t[1].vertices[1].y = t[1].vertices[2].y = (float)bottom;
        for (size_t k = 0; k < bytes; ++k)
            storage[k] = (uint8_t)(k * 71u + (k >> 4) + 19u * i);
        memcpy(expected, storage, bytes);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < zs; ++x) {
                size_t k = (size_t)y * zs + x;
                want_z[k] = z[k] = ((x + y + i) & 1) ? 16777216 : i;
                if (x >= p.x && x < right && y >= p.y && y < bottom && (measure || z[k] <= 12582912)) {
                    memcpy(expected + 1 + (size_t)y * stride + 2 * x, &packed, 2);
                    if (!measure) want_z[k] = 12582912;
                }
            }
        nj_u4 submitted = 0;
        double start = millis();
        CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE && submitted == 2);
        if (measure && i >= 5) samples[i - 5] = millis() - start;
        CHECK(!memcmp(storage, expected, bytes) && !memcmp(z, want_z, nz * sizeof *z));
    }
    if (measure) {
        qsort(samples, REPS, sizeof *samples, compare_double);
        printf("%dx%d RGB565 ROI, %d synchronous calls: median %.3f ms, p95 %.3f ms\n",
               p.width, p.height, REPS, samples[REPS / 2], samples[48]);
    }
    free(want_z);
    free(z);
    free(expected);
    free(storage);
}

/* Per-frame cost of the residency model: one full-screen colour+depth pass
 * through the single-packet transaction (CPU import, GPU draw, CPU export).
 * This is the floor a GPU-resident mirror can reach once 2D composition also
 * happens on the GPU. */
static void bench_resident(nj_vk_renderer *r) {
    enum { W = 1920, H = 2560, REPS = 30 };
    nj_u4 *colors = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_s4 *keys = (nj_s4 *)malloc((size_t)W * H * sizeof *keys);
    nj_surface s;
    nj_gfx_triangle_cmd cmds[2];
    nj_gfx_triangles p;
    double best = -1, total = 0, median;
    double times[REPS];
    nj_u4 submitted;
    int i, k, c;
    if (!colors || !keys) {
        fprintf(stderr, "resident bench: out of memory\n");
        exit(1);
    }
    for (i = 0; i < W * H; ++i) {
        colors[i] = 0xff204060u;
        keys[i] = 12000;
    }
    s = (nj_surface){colors, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    memset(cmds, 0, sizeof cmds);
    for (k = 0; k < 2; ++k) {
        cmds[k].blend = 68;
        cmds[k].depth_test = cmds[k].depth_write = cmds[k].alpha_write = 1;
        for (i = 0; i < 3; ++i) {
            cmds[k].vertices[i].inv_w = 1;
            cmds[k].vertices[i].color = 0xff5070a0u;
            cmds[k].vertices[i].depth = 0.5;
        }
    }
    cmds[0].vertices[0].x = 0;
    cmds[0].vertices[0].y = 0;
    cmds[0].vertices[1].x = (float)W;
    cmds[0].vertices[1].y = 0;
    cmds[0].vertices[2].x = 0;
    cmds[0].vertices[2].y = (float)H;
    cmds[1].vertices[0].x = (float)W;
    cmds[1].vertices[0].y = (float)H;
    cmds[1].vertices[1].x = (float)W;
    cmds[1].vertices[1].y = 0;
    cmds[1].vertices[2].x = 0;
    cmds[1].vertices[2].y = (float)H;
    p = (nj_gfx_triangles){NJ_GFX_TRIANGLES_VERSION, &s, keys, W, 0, 0, W, H, cmds, 2};
    for (c = 0; c < REPS; ++c) {
        double t;
        submitted = 0;
        t = millis();
        CHECK(nj_vk_renderer_triangles(r, &p, &submitted) == NJ_GFX_ACCEL_DONE && submitted == 2);
        t = millis() - t;
        times[c] = t;
        total += t;
        if (best < 0 || t < best)
            best = t;
    }
    for (i = 1; i < REPS; ++i) {
        double v = times[i];
        for (k = i; k > 0 && times[k - 1] > v; --k)
            times[k] = times[k - 1];
        times[k] = v;
    }
    median = times[REPS / 2];
    printf("resident bench: %dx%d full colour+depth pass min %.2f ms median %.2f ms "
           "(mean %.2f ms over %d reps)\n",
           W, H, best, median, total / REPS, (int)REPS);
    free(colors);
    free(keys);
}


/* Solid 2D composition on a resident colour mirror. */
static void mirror_basics(nj_vk_renderer *r) {
    enum { W = 320, H = 240 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 *got = (nj_u4 *)malloc((size_t)W * H * 4);
    const nj_u4 background = 0xa0804020u;
    const nj_u4 first = 0xcc112233u;
    const nj_u4 second = 0xff556677u;
    nj_surface dst;
    int x, y, mismatches = 0;
    if (!m || !got) {
        fprintf(stderr, "resident mirror: create failed\n");
        exit(1);
    }
    dst = (nj_surface){got, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    CHECK(nj_vk_renderer_mirror_clear(m, background));
    CHECK(nj_vk_renderer_mirror_export(m, &dst));
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x)
            if (got[y * W + x] != background)
                ++mismatches;
    CHECK(nj_vk_renderer_mirror_fill(m, 10, 20, 60, 40, first));
    CHECK(nj_vk_renderer_mirror_fill(m, 40, 40, 80, 60, second));
    CHECK(nj_vk_renderer_mirror_export(m, &dst));
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            nj_u4 want = background;
            if (x >= 40 && x < 120 && y >= 40 && y < 100)
                want = second;
            else if (x >= 10 && x < 70 && y >= 20 && y < 60)
                want = first;
            if (got[y * W + x] != want)
                ++mismatches;
        }
    CHECK(nj_vk_renderer_mirror_fill(m, -5, -5, 20, 20, 0xff00ff00u));
    printf("resident mirror: %d mismatched pixels\n", mismatches);
    CHECK(mismatches == 0);
    nj_vk_renderer_mirror_destroy(m);
    free(got);
}

/* One clear, eight rectangle fills and one export: the per-frame floor of a
 * GPU-composed 8x frame once textured 2D also moves to the GPU. */
static void bench_mirror(nj_vk_renderer *r) {
    enum { W = 1920, H = 2560, REPS = 30, FILLS = 8 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 *got = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_surface dst;
    double times[REPS], best = -1, total = 0, median;
    int c, i;
    if (!m || !got) {
        fprintf(stderr, "mirror bench: create failed\n");
        exit(1);
    }
    dst = (nj_surface){got, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    CHECK(nj_vk_renderer_mirror_clear(m, 0xff101010u));
    for (c = 0; c < REPS; ++c) {
        double t = millis();
        CHECK(nj_vk_renderer_mirror_clear(m, 0xff101010u));
        for (i = 0; i < FILLS; ++i)
            CHECK(nj_vk_renderer_mirror_fill(m, 40 + i * 200, 60 + i * 240, 320, 200,
                                             0xff3060a0u + (nj_u4)i * 0x0a0a0au));
        CHECK(nj_vk_renderer_mirror_export(m, &dst));
        t = millis() - t;
        times[c] = t;
        total += t;
        if (best < 0 || t < best)
            best = t;
    }
    for (i = 1; i < REPS; ++i) {
        double v = times[i];
        for (c = i; c > 0 && times[c - 1] > v; --c)
            times[c] = times[c - 1];
        times[c] = v;
    }
    median = times[REPS / 2];
    printf("mirror bench: %dx%d clear+%d fills+export min %.2f ms median %.2f ms "
           "(mean %.2f ms over %d reps)\n",
           W, H, (int)FILLS, best, median, total / REPS, (int)REPS);
    nj_vk_renderer_mirror_destroy(m);
    free(got);
}


/* Textured quad on the resident mirror: nearest-neighbour upscale must be
 * pixel exact, and an alpha blended draw must land near the CPU expectation. */
/* Region imports/exports must agree with full-frame ones: sub-rectangle
 * seeding keeps the rest of the mirror, partial export leaves `dst` elsewhere
 * untouched, and a fresh mirror still seeds the whole frame. */
static void mirror_regions(nj_vk_renderer *r) {
    enum { W = 64, H = 48, RX = 7, RY = 5, RW = 20, RH = 10 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 *src = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_u4 *got = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_u4 *got2 = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_s4 *keys = (nj_s4 *)malloc((size_t)W * H * sizeof(nj_s4));
    const nj_u4 marker = 0xdeadbeefu;
    nj_surface logical, dst;
    int x, y, mismatches = 0;
    if (!m || !src || !got || !got2 || !keys) {
        fprintf(stderr, "mirror regions: allocation failed\n");
        exit(1);
    }
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            src[y * W + x] = 0xff000000u | ((nj_u4)(x * 5 + y * 3) << 16) | ((nj_u4)x << 8) | (nj_u4)y;
            keys[y * W + x] = (nj_s4)((x * 7 + y * 11) & 0xffff);
        }
    logical = (nj_surface){src, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    dst = (nj_surface){got, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    /* Seed the whole frame, then replace one rectangle in the source and merge
     * it with a rectangle import (multiple imports must stack). */
    CHECK(nj_vk_renderer_mirror_import_rect(m, &logical, keys, W, 0, 0, W, H,
                                            NJ_VK_MIRROR_IMPORT_COLOUR | NJ_VK_MIRROR_IMPORT_DEPTH));
    for (y = RY; y < RY + RH; ++y)
        for (x = RX; x < RX + RW; ++x)
            src[y * W + x] = 0xff000000u | ((nj_u4)(x * 3) << 16) | ((nj_u4)(y * 5) << 8) | 0x40u;
    CHECK(nj_vk_renderer_mirror_import_rect(m, &logical, keys, W, RX, RY, RW, RH,
                                            NJ_VK_MIRROR_IMPORT_COLOUR));
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x)
            got2[y * W + x] = marker;
    dst.pixels = got2;
    CHECK(nj_vk_renderer_mirror_export_rect(m, &dst, RX, RY, RW, RH));
    dst.pixels = got;
    {
        int phase1 = 0;
        for (y = 0; y < H; ++y)
            for (x = 0; x < W; ++x) {
                nj_u4 want = marker;
                if (x >= RX && x < RX + RW && y >= RY && y < RY + RH)
                    want = src[y * W + x];
                if (got2[y * W + x] != want)
                    ++phase1;
            }
        (void)phase1;
        mismatches += phase1;
    }
    CHECK(nj_vk_renderer_mirror_export(m, &dst));
    {
        int phase2 = 0;
        for (y = 0; y < H; ++y)
            for (x = 0; x < W; ++x)
                if (got[y * W + x] != src[y * W + x])
                    ++phase2;
        (void)phase2;
        mismatches += phase2;
    }
    /* Touching the source again and importing the same rectangle must update
     * the mirror (the import is not cached). */
    for (y = RY; y < RY + RH; ++y)
        for (x = RX; x < RX + RW; ++x)
            src[y * W + x] = 0xff112233u + (nj_u4)(x + y);
    CHECK(nj_vk_renderer_mirror_import_rect(m, &logical, keys, W, RX, RY, RW, RH,
                                            NJ_VK_MIRROR_IMPORT_COLOUR));
    CHECK(nj_vk_renderer_mirror_export(m, &dst));
    {
        int phase3 = 0;
        for (y = 0; y < H; ++y)
            for (x = 0; x < W; ++x)
                if (got[y * W + x] != src[y * W + x])
                    ++phase3;
        (void)phase3;
        mismatches += phase3;
    }
    /* A fresh mirror cannot trust a partial seed: the import must define the
     * whole frame even when asked for a rectangle. */
    nj_vk_renderer_mirror_destroy(m);
    m = nj_vk_renderer_mirror_create(r, W, H);
    if (!m) {
        fprintf(stderr, "mirror regions: recreate failed\n");
        exit(1);
    }
    CHECK(nj_vk_renderer_mirror_import_rect(m, &logical, keys, W, RX, RY, RW, RH,
                                            NJ_VK_MIRROR_IMPORT_COLOUR));
    CHECK(nj_vk_renderer_mirror_export(m, &dst));
    {
        int phase4 = 0;
        for (y = 0; y < H; ++y)
            for (x = 0; x < W; ++x)
                if (got[y * W + x] != src[y * W + x])
                    ++phase4;
        (void)phase4;
        mismatches += phase4;
    }
    /* Out-of-range rectangles are rejected instead of clamping. */
    CHECK(!nj_vk_renderer_mirror_import_rect(m, &logical, keys, W, W - 1, 0, 4, 4,
                                             NJ_VK_MIRROR_IMPORT_COLOUR));
    CHECK(!nj_vk_renderer_mirror_export_rect(m, &dst, 0, H - 1, 4, 4));
    printf("mirror regions: %d mismatched pixels\n", mismatches);
    CHECK(mismatches == 0);
    nj_vk_renderer_mirror_destroy(m);
    free(src);
    free(got);
    free(got2);
    free(keys);
}

static void mirror_textures(nj_vk_renderer *r) {
    enum { W = 64, H = 64 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 source[2 * 2];
    nj_u4 alpha_source[2 * 2];
    nj_u4 *got = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_surface src, alpha, dst;
    int x, y, mismatches = 0, near = 0;
    const nj_u4 background = 0xff102030u;
    if (!m || !got) {
        fprintf(stderr, "mirror textures: create failed\n");
        exit(1);
    }
    /* ARGB8888 memory bytes are B,G,R,A: 0xAARRGGBB. */
    source[0] = 0xffff0000u; /* red */
    source[1] = 0xff00ff00u; /* green */
    source[2] = 0xff0000ffu; /* blue */
    source[3] = 0xffffffffu; /* white */
    src = (nj_surface){source, 2, 2, 2 * 4, NJ_PIXFMT_ARGB8888, 4};
    dst = (nj_surface){got, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    CHECK(nj_vk_renderer_mirror_clear(m, background));
    CHECK(nj_vk_renderer_mirror_texture(m, &src, 0, 0, 2, 2, 0, 0, 32, 32, 208, 68));
    CHECK(nj_vk_renderer_mirror_export(m, &dst));
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            nj_u4 want = background;
            if (x < 32 && y < 32)
                want = source[(y / 16) * 2 + (x / 16)];
            if (got[y * W + x] != want)
                ++mismatches;
        }
    CHECK(mismatches == 0);
    /* Half-transparent black over the background: expect bg * (1 - 0.5). */
    alpha_source[0] = alpha_source[1] = alpha_source[2] = alpha_source[3] = 0x80000000u;
    alpha = (nj_surface){alpha_source, 2, 2, 2 * 4, NJ_PIXFMT_ARGB8888, 4};
    CHECK(nj_vk_renderer_mirror_clear(m, background));
    CHECK(nj_vk_renderer_mirror_texture(m, &alpha, 0, 0, 2, 2, 0, 0, 64, 64, 208, 64));
    CHECK(nj_vk_renderer_mirror_export(m, &dst));
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x) {
            nj_u4 v = got[y * W + x];
            int dr = (int)((v >> 16) & 0xffu) - 8;
            int dg = (int)((v >> 8) & 0xffu) - 16;
            int db = (int)(v & 0xffu) - 24;
            if (dr < -2 || dr > 2 || dg < -2 || dg > 2 || db < -2 || db > 2)
                ++near;
        }
    /* A sub-rectangle upload stages exactly sw x sh texels, so the material is
     * the rectangle itself and the quad spans it whole.  Indexing it with the
     * full source dimensions reads past the block for every sub-rectangle. */
    {
        enum { SW = 4, SH = 4, CX = 1, CY = 1, CW = 2, CH = 2 };
        nj_u4 cells[SW * SH];
        nj_surface subsrc;
        int i, bad = 0;
        for (i = 0; i < SW * SH; ++i)
            cells[i] = 0xff000000u | ((nj_u4)(0x11u * (unsigned)i) << 16) |
                       ((nj_u4)(0x23u * (unsigned)i) << 8) | (nj_u4)(0x37u * (unsigned)i);
        subsrc = (nj_surface){cells, SW, SH, SW * 4, NJ_PIXFMT_ARGB8888, 4};
        CHECK(nj_vk_renderer_mirror_clear(m, background));
        CHECK(nj_vk_renderer_mirror_texture(m, &subsrc, CX, CY, CW, CH, 0, 0, W, H, 208, 68));
        CHECK(nj_vk_renderer_mirror_export(m, &dst));
        for (y = 0; y < H; ++y)
            for (x = 0; x < W; ++x) {
                nj_u4 want = cells[(CY + y * CH / H) * SW + CX + x * CW / W];
                if (got[y * W + x] != want)
                    ++bad;
            }
        printf("mirror sub-rectangle texture: %d mismatched pixels\n", bad);
        CHECK(bad == 0);
    }
    printf("mirror textures: %d nearest mismatches, %d blend outliers\n", mismatches, near);
    CHECK(mismatches == 0 && near == 0);
    nj_vk_renderer_mirror_destroy(m);
    free(got);
}

/* Textured 2D on the resident mirror: per frame one clear, eight fills, one
 * scaled image quad and one export. */
/* Region imports/exports are the M3 building blocks: measure how much they
 * save against the whole-frame 1920x2560 transfer (19.66 MB each way). */
static void bench_mirror_regions(nj_vk_renderer *r) {
    enum { W = 1920, H = 2560, RX = 300, RY = 400, RW = 256, RH = 192, REPS = 20 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 *src = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_u4 *dst = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_surface logical, target;
    double rect_import = 0, rect_export = 0, full_import = 0, full_export = 0;
    int x, y, i;
    if (!m || !src || !dst) {
        fprintf(stderr, "mirror regions bench: create failed\n");
        exit(1);
    }
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x)
            src[y * W + x] = 0xff000000u | ((nj_u4)(x * 7) << 16) | ((nj_u4)(y * 13) << 8) | 0x22u;
    logical = (nj_surface){src, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    target = (nj_surface){dst, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    CHECK(nj_vk_renderer_mirror_import_rect(m, &logical, NULL, 0, 0, 0, W, H, NJ_VK_MIRROR_IMPORT_COLOUR));
    for (i = 0; i < REPS; ++i) {
        double t = millis();
        CHECK(nj_vk_renderer_mirror_import_rect(m, &logical, NULL, 0, RX, RY, RW, RH,
                                                NJ_VK_MIRROR_IMPORT_COLOUR));
        rect_import += millis() - t;
        t = millis();
        CHECK(nj_vk_renderer_mirror_export_rect(m, &target, RX, RY, RW, RH));
        rect_export += millis() - t;
        t = millis();
        CHECK(nj_vk_renderer_mirror_import_rect(m, &logical, NULL, 0, 0, 0, W, H, NJ_VK_MIRROR_IMPORT_COLOUR));
        full_import += millis() - t;
        t = millis();
        CHECK(nj_vk_renderer_mirror_export(m, &target));
        full_export += millis() - t;
    }
    printf("mirror regions: %dx%d frame, %dx%d rect  import rect %.2f ms  export rect %.2f ms  "
           "import full %.2f ms  export full %.2f ms\n",
           W, H, RW, RH, rect_import / REPS, rect_export / REPS, full_import / REPS,
           full_export / REPS);
    nj_vk_renderer_mirror_destroy(m);
    free(src);
    free(dst);
}

static void bench_mirror_texture(nj_vk_renderer *r) {
    enum { W = 1920, H = 2560, REPS = 30, FILLS = 8, IMG = 240 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 *image = (nj_u4 *)malloc((size_t)IMG * IMG * 4);
    nj_u4 *got = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_surface src, dst;
    double times[REPS], best = -1, total = 0, median;
    int c, i;
    if (!m || !image || !got) {
        fprintf(stderr, "mirror texture bench: create failed\n");
        exit(1);
    }
    for (i = 0; i < IMG * IMG; ++i)
        image[i] = 0xff000000u | (nj_u4)((i * 2654435761u) >> 8);
    src = (nj_surface){image, IMG, IMG, IMG * 4, NJ_PIXFMT_ARGB8888, 4};
    dst = (nj_surface){got, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    CHECK(nj_vk_renderer_mirror_clear(m, 0xff101010u));
    for (c = 0; c < REPS; ++c) {
        double t = millis();
        CHECK(nj_vk_renderer_mirror_clear(m, 0xff101010u));
        for (i = 0; i < FILLS; ++i)
            CHECK(nj_vk_renderer_mirror_fill(m, 40 + i * 200, 60 + i * 240, 320, 200,
                                             0xff3060a0u + (nj_u4)i * 0x0a0a0au));
        CHECK(nj_vk_renderer_mirror_texture(m, &src, 0, 0, IMG, IMG, 0, 0, W, H, 208, 64));
        CHECK(nj_vk_renderer_mirror_export(m, &dst));
        t = millis() - t;
        times[c] = t;
        total += t;
        if (best < 0 || t < best)
            best = t;
    }
    for (i = 1; i < REPS; ++i) {
        double v = times[i];
        for (c = i; c > 0 && times[c - 1] > v; --c)
            times[c] = times[c - 1];
        times[c] = v;
    }
    median = times[REPS / 2];
    printf("mirror texture bench: %dx%d clear+%d fills+textured quad+export min %.2f ms "
           "median %.2f ms (mean %.2f ms over %d reps)\n",
           W, H, (int)FILLS, best, median, total / REPS, (int)REPS);
    nj_vk_renderer_mirror_destroy(m);
    free(image);
    free(got);
}


/* A packet list drawn into the resident mirror must match the same packets
 * drawn one call at a time (same import/export boundaries, same order). */
static void mirror_triangle_lists(nj_vk_renderer *r) {
    enum { W = 128, H = 96, NP = 3, PX = 32 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 *colors = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_u4 *batch = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_u4 *sequential = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_s4 *keys = (nj_s4 *)malloc((size_t)W * H * sizeof *keys);
    nj_u1 texture[4 * 4 * 3];
    nj_gfx_triangle_cmd cmds[NP][2];
    nj_gfx_triangles packets[NP];
    const nj_gfx_triangles *list_packets[NP];
    nj_gfx_triangles_list list;
    nj_surface surface;
    nj_u4 submitted;
    int i, k, x, y, mismatches = 0;
    const nj_u4 background = 0xff102030u;
    if (!m || !colors || !batch || !sequential || !keys) {
        fprintf(stderr, "mirror triangle lists: setup failed\n");
        exit(1);
    }
    for (i = 0; i < (int)sizeof texture; i += 3) {
        texture[i] = 0x20;
        texture[i + 1] = 0xc0;
        texture[i + 2] = 0x50;
    }
    surface = (nj_surface){colors, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    memset(cmds, 0, sizeof cmds);
    for (i = 0; i < NP; ++i) {
        nj_gfx_triangle_cmd *q = cmds[i];
        int px = i * 40, py = i * 10;
        for (k = 0; k < 2; ++k) {
            q[k].blend = 68;
            q[k].alpha_write = 1;
            q[k].depth_test = 1;
            q[k].depth_write = 1;
            q[k].texture = texture;
            q[k].texture_width = 4;
            q[k].texture_height = 4;
            q[k].texture_bpp = 3;
            q[k].texture_no_alpha = 1;
            q[k].wrap_s = q[k].wrap_t = 240;
            q[k].filter = 208;
            q[k].texture_function = 228;
            q[k].vertices[0].inv_w = q[k].vertices[1].inv_w = q[k].vertices[2].inv_w = 1.0f;
            q[k].vertices[0].depth = q[k].vertices[1].depth = q[k].vertices[2].depth = 0.5;
            q[k].vertices[0].u = q[k].vertices[0].v = 0.0f;
            q[k].vertices[1].u = 1.0f;
            q[k].vertices[1].v = 0.0f;
            q[k].vertices[2].u = 0.0f;
            q[k].vertices[2].v = 1.0f;
            q[k].vertices[0].color = q[k].vertices[1].color = q[k].vertices[2].color = 0xffffffffu;
        }
        /* Two triangles cover the packet rectangle [px, py, PX, PX]. */
        cmds[i][0].vertices[0].x = (float)px;
        cmds[i][0].vertices[0].y = (float)py;
        cmds[i][0].vertices[1].x = (float)(px + PX);
        cmds[i][0].vertices[1].y = (float)py;
        cmds[i][0].vertices[2].x = (float)px;
        cmds[i][0].vertices[2].y = (float)(py + PX);
        cmds[i][1].vertices[0].x = (float)(px + PX);
        cmds[i][1].vertices[0].y = (float)(py + PX);
        cmds[i][1].vertices[1].x = (float)(px + PX);
        cmds[i][1].vertices[1].y = (float)py;
        cmds[i][1].vertices[2].x = (float)px;
        cmds[i][1].vertices[2].y = (float)(py + PX);
        packets[i] = (nj_gfx_triangles){NJ_GFX_TRIANGLES_VERSION, &surface, keys, W, px, py, PX, PX,
                                        q, 2};
        list_packets[i] = &packets[i];
    }
    list = (nj_gfx_triangles_list){NJ_GFX_TRIANGLES_LIST_VERSION, &surface, keys, W, list_packets, NP};
    for (i = 0; i < W * H; ++i) {
        colors[i] = background;
        keys[i] = 1; /* far depth rank: depth 0.5 passes and writes */
    }
    /* Sequential: every packet is its own import/export transaction. */
    for (i = 0; i < NP; ++i) {
        nj_gfx_triangles_list one = list;
        one.count = 1;
        one.packets = &list_packets[i];
        CHECK(nj_vk_renderer_mirror_triangles(m, &one, 3, 1, &submitted) == NJ_GFX_ACCEL_DONE);
        CHECK(submitted == 2);
    }
    memcpy(sequential, colors, (size_t)W * H * 4);
    /* Batched: one import, all packets, one export. */
    for (i = 0; i < W * H; ++i) {
        colors[i] = background;
        keys[i] = 1;
    }
    CHECK(nj_vk_renderer_mirror_triangles(m, &list, 3, 1, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(submitted == 2 * NP);
    memcpy(batch, colors, (size_t)W * H * 4);
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x)
            if (batch[y * W + x] != sequential[y * W + x])
                ++mismatches;
    CHECK(mismatches == 0);
    CHECK(colors[10 * W + 10] != background);
    /* Deferred export: draw a fresh batch without copying colour back, then
     * export explicitly. Must match the sequential result too. */
    for (i = 0; i < W * H; ++i) {
        colors[i] = background;
        keys[i] = 1;
    }
    CHECK(nj_vk_renderer_mirror_triangles(m, &list, 3, 0, &submitted) == NJ_GFX_ACCEL_DONE);
    CHECK(nj_vk_renderer_mirror_export(m, &surface));
    mismatches = 0;
    for (y = 0; y < H; ++y)
        for (x = 0; x < W; ++x)
            if (colors[y * W + x] != sequential[y * W + x])
                ++mismatches;
    CHECK(mismatches == 0);
    printf("mirror triangle lists: %d mismatched pixels against sequential draws\n", mismatches);
    nj_vk_renderer_mirror_destroy(m);
    free(colors);
    free(batch);
    free(sequential);
    free(keys);
}

/* Per-frame cost of 3D into the resident mirror: one import, 62 packet draws
 * and one export against 62 separate import/export transactions. */
static void bench_mirror_triangles(nj_vk_renderer *r) {
    enum { W = 1920, H = 2560, NP = 62, PX = 64, REPS = 10 };
    nj_vk_mirror *m = nj_vk_renderer_mirror_create(r, W, H);
    nj_u4 *colors = (nj_u4 *)malloc((size_t)W * H * 4);
    nj_u4 *keys = (nj_s4 *)malloc((size_t)W * H * sizeof(nj_s4));
    nj_u1 texture[2 * 2 * 3];
    nj_gfx_triangle_cmd cmds[NP][2];
    nj_gfx_triangles packets[NP];
    const nj_gfx_triangles *list_packets[NP];
    nj_gfx_triangles_list list, one;
    nj_surface surface;
    nj_u4 submitted;
    double batch_ms = 0, single_ms = 0, best_batch = -1, best_single = -1;
    int i, k, c;
    if (!m || !colors || !keys) {
        fprintf(stderr, "mirror triangle bench: setup failed\n");
        exit(1);
    }
    for (i = 0; i < (int)sizeof texture; i += 3) {
        texture[i] = 0x40;
        texture[i + 1] = 0x80;
        texture[i + 2] = 0xc0;
    }
    surface = (nj_surface){colors, W, H, W * 4, NJ_PIXFMT_ARGB8888, 4};
    memset(cmds, 0, sizeof cmds);
    for (i = 0; i < NP; ++i) {
        int px = (i % 8) * 200 + 40, py = (i / 8) * 280 + 60;
        for (k = 0; k < 2; ++k) {
            nj_gfx_triangle_cmd *q = &cmds[i][k];
            q->blend = 68;
            q->alpha_write = 1;
            q->depth_test = 1;
            q->depth_write = 1;
            q->texture = texture;
            q->texture_width = q->texture_height = 2;
            q->texture_bpp = 3;
            q->texture_no_alpha = 1;
            q->wrap_s = q->wrap_t = 240;
            q->filter = 208;
            q->texture_function = 228;
            q->vertices[0].inv_w = q->vertices[1].inv_w = q->vertices[2].inv_w = 1.0f;
            q->vertices[0].depth = q->vertices[1].depth = q->vertices[2].depth = 0.5;
            q->vertices[0].u = q->vertices[0].v = 0.0f;
            q->vertices[1].u = 1.0f;
            q->vertices[1].v = 0.0f;
            q->vertices[2].u = 0.0f;
            q->vertices[2].v = 1.0f;
            q->vertices[0].color = q->vertices[1].color = q->vertices[2].color = 0xffffffffu;
        }
        cmds[i][0].vertices[0].x = (float)px;
        cmds[i][0].vertices[0].y = (float)py;
        cmds[i][0].vertices[1].x = (float)(px + PX);
        cmds[i][0].vertices[1].y = (float)py;
        cmds[i][0].vertices[2].x = (float)px;
        cmds[i][0].vertices[2].y = (float)(py + PX);
        cmds[i][1].vertices[0].x = (float)(px + PX);
        cmds[i][1].vertices[0].y = (float)(py + PX);
        cmds[i][1].vertices[1].x = (float)(px + PX);
        cmds[i][1].vertices[1].y = (float)py;
        cmds[i][1].vertices[2].x = (float)px;
        cmds[i][1].vertices[2].y = (float)(py + PX);
        packets[i] = (nj_gfx_triangles){NJ_GFX_TRIANGLES_VERSION, &surface, keys, W, px, py, PX, PX,
                                        cmds[i], 2};
    }
    list = (nj_gfx_triangles_list){NJ_GFX_TRIANGLES_LIST_VERSION, &surface, keys, W, list_packets, NP};
    for (i = 0; i < NP; ++i)
        list_packets[i] = &packets[i];
    for (i = 0; i < W * H; ++i) {
        colors[i] = 0xff101010u;
        keys[i] = 1;
    }
    for (c = 0; c < REPS; ++c) {
        double t = millis();
        CHECK(nj_vk_renderer_mirror_triangles(m, &list, 3, 1, &submitted) == NJ_GFX_ACCEL_DONE);
        t = millis() - t;
        batch_ms += t;
        if (best_batch < 0 || t < best_batch)
            best_batch = t;
        t = millis();
        one = list;
        one.count = 1;
        for (i = 0; i < NP; ++i) {
            one.packets = &list_packets[i];
            CHECK(nj_vk_renderer_mirror_triangles(m, &one, 3, 1, &submitted) == NJ_GFX_ACCEL_DONE);
        }
        t = millis() - t;
        single_ms += t;
        if (best_single < 0 || t < best_single)
            best_single = t;
    }
    printf("mirror triangle bench: %dx%d, %d packets: batch min %.2f ms mean %.2f ms; "
           "per-packet min %.2f ms mean %.2f ms\n",
           W, H, (int)NP, best_batch, batch_ms / REPS, best_single, single_ms / REPS);
    nj_vk_renderer_mirror_destroy(m);
    free(colors);
    free(keys);
}

int main(int argc, char **argv) {
    nj_vk_renderer *r = nj_vk_renderer_create();
    /* Opt-in texture sharpening must stay off by default on every platform.
     * The old Android-only implicit default is what coloured the red edges. */
    CHECK(nj_vk_tex_sharp_setting(0, NULL, NULL) == 0);
    CHECK(nj_vk_tex_sharp_setting(1, NULL, NULL) == 0);
    CHECK(nj_vk_tex_sharp_setting(0, "1", NULL) == 1);
    CHECK(nj_vk_tex_sharp_setting(0, NULL, "1") == 0);
    CHECK(nj_vk_tex_sharp_setting(1, NULL, "1") == 1);
    CHECK(nj_vk_tex_sharp_setting(1, "1", "0") == 0);
    if (!r) {
#if NJ_ENABLE_GFX_ACCEL
        nj_port port = {0}, saved;
        port.gfx_triangles_auto = 1;
        port.gfx_triangles_session_ud = &port;
        port.gfx_triangles_list_ud = &port;
        memcpy(&saved, &port, sizeof saved);
        CHECK(!nj_vk_renderer_attach(&port) && !memcmp(&saved, &port, sizeof port));
#endif
        puts("No supported Vulkan graphics device, original port preserved");
        return 77;
    }
    depth_matrix(r);
    textures(r);
    materials(r);
    rgb565_packets(r, 24, 16, 0);
    batch_equivalence(r);
    session_equivalence(r);
    retained_sessions(r);
    mirror_basics(r);
    mirror_textures(r);
    mirror_regions(r);
    mirror_triangle_lists(r);
    if (argc > 1 && !strcmp(argv[1], "--bench-rgb565")) {
        rgb565_packets(r, 243, 322, 1);
        rgb565_packets(r, 1283, 722, 1);
    }
    order_and_fallback(r);
    puts("Vulkan color/depth, guarded ROI, perspective textures, blends, fog, cutouts, ordering and "
         "atomic declines passed");
    if (argc > 1 && !strcmp(argv[1], "--bench-mirror-regions"))
        return bench_mirror_regions(r), 0;
    if (argc > 1 && !strcmp(argv[1], "--bench-mirror"))
        bench_mirror(r);
    if (argc > 1 && !strcmp(argv[1], "--bench-mirror-texture"))
        bench_mirror_texture(r);
    if (argc > 1 && !strcmp(argv[1], "--bench-mirror-triangles"))
        bench_mirror_triangles(r);
    if (argc > 1 && !strcmp(argv[1], "--bench-resident"))
        bench_resident(r);
    if (argc > 1 && !strcmp(argv[1], "--bench"))
        bench(r);
    if (argc > 1 && !strcmp(argv[1], "--bench-atlas")) {
        bench_atlas(r, 256);
        bench_atlas(r, 1024);
    }
    nj_vk_renderer_destroy(r);
#if NJ_ENABLE_GFX_ACCEL
    {
        nj_port port = {0}, saved;
        port.gfx_triangles_auto = 1;
        port.gfx_triangles_session_ud = &port;
        port.gfx_triangles_list_ud = &port;
        CHECK(nj_vk_renderer_attach(&port));
        CHECK(port.gfx_triangles == nj_vk_renderer_triangles &&
              port.gfx_hd_triangles == nj_vk_renderer_triangles &&
              port.gfx_triangles_ud == port.gfx_hd_triangles_ud && port.gfx_hd_destroy &&
              port.gfx_triangles_list == NULL && port.gfx_triangles_list_ud == NULL &&
              port.gfx_triangles_begin == NULL && port.gfx_triangles_end == NULL &&
              port.gfx_triangles_abort == NULL && !port.gfx_hd_journal && !port.gfx_triangles_auto &&
              !port.gfx_triangles_session_ud);
        memcpy(&saved, &port, sizeof saved);
        CHECK(!nj_vk_renderer_attach(&port) && !memcmp(&saved, &port, sizeof port));
        port.gfx_hd_destroy(port.gfx_hd_triangles_ud);
    }
#endif
    return 0;
}
