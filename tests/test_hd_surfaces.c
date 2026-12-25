/* VM integration: physical offscreen content survives a blit, SSAA resolves
 * all four channels, and a dead Java pixel buffer releases its companion. */
#include "nj2me/nj.h"
#include "nj2me/nj_port_headless.h"
#include "nj_midp.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", \
    __FILE__, __LINE__, #test); exit(1); } } while (0)

static unsigned frames;
static nj_u4 first;
static void capture(void *ud, const nj_surface *s)
{
    (void)ud;
    CHECK(s->width == 24 && s->height == 16 && s->format == NJ_PIXFMT_ARGB8888);
    first = nj_surface_get(s, 0, 0);
    ++frames;
}

/* Compare every pixel with a snapshot, including pixels outside the clip.
 * The HD grid has its own pattern, so upscaling the logical result won't pass. */
static void check_scroll(nj_vm *vm, nj_ref graphics, nj_surface *grid, int scale,
                         int sx, int sy, int dx, int dy, int anchor)
{
    nj_u4 before[48 * 32];
    nj_value a[7] = {{0}};
    const int w = 5, h = 3, tx = 1, ty = 1;
    CHECK(grid->width * grid->height <= (int)(sizeof(before) / sizeof(before[0])));
    for (int y = 0; y < grid->height; ++y) for (int x = 0; x < grid->width; ++x) {
        nj_u4 alpha = x % 3 == 0 ? 0u : x % 3 == 1 ? 0x80000000u : 0xff000000u;
        nj_surface_set(grid, x, y, alpha | (unsigned)x * 0x5020u | (unsigned)y * 7u);
        before[y * grid->width + x] = nj_surface_get(grid, x, y);
    }
    /* Coordinates here are in device space. The caller translated by (1,1). */
    a[0].i = sx - tx; a[1].i = sy - ty; a[2].i = w; a[3].i = h;
    a[4].i = dx - tx; a[5].i = dy - ty; a[6].i = anchor;
    if (anchor & NJ_ANCHOR_RIGHT) a[4].i += w;
    if (anchor & NJ_ANCHOR_HCENTER) a[4].i += w / 2;
    if (anchor & NJ_ANCHOR_BOTTOM) a[5].i += h;
    if (anchor & NJ_ANCHOR_VCENTER) a[5].i += h / 2;
    CHECK(nj_call(vm, graphics, NJ_C_GRAPHICS, "copyArea", "(IIIIIII)V", a, NULL) == NJ_OK);
    for (int y = 0; y < grid->height; ++y) for (int x = 0; x < grid->width; ++x) {
        int from = y * grid->width + x;
        int lx = x / scale, ly = y / scale;
        if (lx >= 1 && lx < 6 && ly < 4 && lx >= dx && lx < dx + w && ly >= dy && ly < dy + h)
            from += ((sy - dy) * grid->width + sx - dx) * scale;
        nj_u4 got = nj_surface_get(grid, x, y);
        if (got != before[from])
            fprintf(stderr, "copyArea scale %d at (%d,%d): got %08x expected %08x\n",
                    scale, x, y, (unsigned)got, (unsigned)before[from]);
        CHECK(got == before[from]);
    }
}

static void check_copy_area(nj_vm *vm, nj_ref graphics, nj_surface *logical, nj_surface *hd)
{
    nj_value a[7] = {{0}};
    a[0].i = 1; a[1].i = 1;
    CHECK(nj_call(vm, graphics, NJ_C_GRAPHICS, "translate", "(II)V", a, NULL) == NJ_OK);
    a[0].i = 0; a[1].i = -1; a[2].i = 5; a[3].i = 4;
    CHECK(nj_call(vm, graphics, NJ_C_GRAPHICS, "setClip", "(IIII)V", a, NULL) == NJ_OK);
    for (int i = 0; i < 2; ++i) {
        nj_surface *grid = i ? hd : logical;
        int scale = i ? 4 : 1;
        check_scroll(vm, graphics, grid, scale, 0, 0, 1, 1, 0);
        check_scroll(vm, graphics, grid, scale, 1, 1, -1, -1, NJ_ANCHOR_RIGHT | NJ_ANCHOR_BOTTOM);
        check_scroll(vm, graphics, grid, scale, 0, 0, 1, 0, NJ_ANCHOR_HCENTER | NJ_ANCHOR_VCENTER);
    }
    /* Exceptions precede drawing even if part of the source is valid or the
     * destination is clipped away. Check a pixel that could be partially copied. */
    const int invalid[][4] = {
        {logical->width - 2, 0, 2, 1}, {-2, 0, 2, 1},
        {0, logical->height - 2, 1, 2}, {0, -2, 1, 2}
    };
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        for (int j = 0; j < 4; ++j) a[j].i = invalid[i][j];
        a[4].i = i == 3 ? 20 : 0; a[5].i = 0; a[6].i = 0;
        nj_u4 prev = nj_surface_get(logical, 1, 1), prev_hd = nj_surface_get(hd, 4, 4);
        CHECK(nj_call(vm, graphics, NJ_C_GRAPHICS, "copyArea", "(IIIIIII)V", a, NULL) != NJ_OK);
        nj_ref ex = nj_take_exception(vm);
        CHECK(ex && strcmp(ex->cls->name, "java/lang/IllegalArgumentException") == 0);
        CHECK(nj_surface_get(logical, 1, 1) == prev && nj_surface_get(hd, 4, 4) == prev_hd);
    }
    /* A zero-sized region right on the bottom-right boundary is legal. */
    a[0].i = logical->width - 1; a[1].i = logical->height - 1;
    a[2].i = 0; a[3].i = 0;
    CHECK(nj_call(vm, graphics, NJ_C_GRAPHICS, "copyArea", "(IIIIIII)V", a, NULL) == NJ_OK);
}

/* A scroll overlaps on both axes. Each physical sample is unique so a
 * stale mirror, a wrong row order or a nearest upscale fails the check. */
static void check_image_copies(nj_vm *vm, nj_ref image, nj_surface *logical, nj_surface *hd)
{
    nj_value a[7] = {{0}}, result;
    nj_ref graphics, rotated;
    nj_image view;
    const nj_surface *copy;
    for (int y = 0; y < hd->height; ++y) {
        for (int x = 0; x < hd->width; ++x)
            nj_surface_set(hd, x, y, 0xff000000u | (unsigned)y * 256u | (unsigned)x);
    }
    CHECK(nj_call(vm, image, NJ_C_IMAGE, "getGraphics", "()L" NJ_C_GRAPHICS ";", NULL, &result) == NJ_OK);
    graphics = nj_root(vm, result.r);
    a[2].i = 5; a[3].i = 3; a[4].i = 1; a[5].i = 1;
    a[6].i = NJ_ANCHOR_LEFT | NJ_ANCHOR_TOP;
    CHECK(nj_call(vm, graphics, NJ_C_GRAPHICS, "copyArea", "(IIIIIII)V", a, NULL) == NJ_OK);
    for (int y = 4; y < hd->height; ++y) {
        for (int x = 4; x < hd->width; ++x)
            CHECK(nj_surface_get(hd, x, y) == (0xff000000u | (unsigned)(y-4) * 256u | (unsigned)(x-4)));
    }
    a[0].r = image; a[1].i = 1; a[2].i = 1; a[3].i = 3; a[4].i = 2; a[5].i = NJ_TRANS_ROT90;
    CHECK(nj_call_static(vm, NJ_C_IMAGE, "createImage", "(L" NJ_C_IMAGE ";IIIII)L" NJ_C_IMAGE ";", a, &result) == NJ_OK);
    rotated = nj_root(vm, result.r);
    CHECK(nj_midp_image_size(vm, rotated, &view.width, &view.height));
    view.pixels = nj_midp_image_pixels(vm, rotated);
    CHECK(view.pixels && view.width == 2 && view.height == 3);
    for (int y = 0; y < 3; ++y) for (int x = 0; x < 2; ++x)
        CHECK(view.pixels[y*2+x] == nj_surface_get(logical, 1+y, 2-x));
    copy = nj_midp_hd_source(vm, &view);
    CHECK(copy && copy->width == 8 && copy->height == 12);
    for (int y = 0; y < 12; ++y) for (int x = 0; x < 8; ++x)
        CHECK(nj_surface_get(copy, x, y) == nj_surface_get(hd, 4+y, 11-x));
}

/* drawRGB addresses Java int[] samples. Even if that array backs an Image
 * with a detailed HD surface, disjoint and self-copy paths use its raw data. */
static void check_raw_rgb(nj_vm *vm, nj_ref image)
{
    nj_ref other = nj_root(vm,nj_midp_image_new(vm,6,4,1));
    nj_ref data = nj_rget(vm,image,nj_field_lookup(vm,NJ_C_IMAGE,"imgPixels","[I",0));
    nj_surface logical;
    nj_u4 pattern[24];
    vm->render_quality.smooth_assets = 1;
    CHECK(other && data && nj_midp_surface(vm,image,&logical));
    nj_surface *source_hd = nj_midp_hd_target(vm,&logical)->target;
    for (int i=0; i<24; ++i) pattern[i] = i%2 ? 0xffff0000u : 0xff00ff00u;
    for (int alias=0; alias<2; ++alias) {
        nj_ref target = alias ? image : other;
        nj_ref graphics = nj_root(vm,nj_midp_image_graphics(vm,target));
        nj_value a[8] = {{0}};
        memcpy(nj_array_data(data),pattern,sizeof(pattern));
        for (int y=0; y<16; ++y) for (int x=0; x<24; ++x)
            nj_surface_set(source_hd,x,y,0xff0000ffu);
        a[0].r=data; a[2].i=6; a[5].i=6; a[6].i=4; a[7].i=1;
        CHECK(nj_call(vm,graphics,NJ_C_GRAPHICS,"drawRGB","([IIIIIIIZ)V",a,NULL)==NJ_OK);
        CHECK(nj_midp_surface(vm,target,&logical));
        nj_surface *hd = nj_midp_hd_target(vm,&logical)->target;
        for (int y=0; y<16; ++y) for (int x=0; x<24; ++x)
            CHECK(nj_surface_get(hd,x,y) == pattern[(y/4)*6 + x/4]);
    }
    vm->render_quality.smooth_assets = 0;
}

static const nj_surface *resolve_source;

static void check_resolved_frame(void *ud, const nj_surface *out)
{
    (void)ud;
    CHECK(2 * out->width == resolve_source->width && 2 * out->height == resolve_source->height);
    for (int y = 0; y < out->height; ++y) for (int x = 0; x < out->width; ++x) {
        nj_u4 expected = 0;
        for (int shift = 0; shift < 32; shift += 8) {
            unsigned sum = 0;
            for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx)
                sum += (nj_surface_get(resolve_source, 2*x+dx, 2*y+dy) >> shift) & 255u;
            expected |= (nj_u4)((sum + 2) / 4) << shift;
        }
        CHECK(nj_surface_get(out, x, y) == expected);
    }
    ++frames;
}

static void check_resolve_rows(void)
{
    nj_port port = {0};
    /* The odd output width exercises the end of a row. The first 256 output
     * rows exhaust the 65,536 pairs of byte values for the two-sample mean. */
    CHECK(nj_port_headless_ex(&port, 257, 262, 0, NULL) == NJ_OK);
    port.render_scale = 1; port.render_ssaa = 2; port.display_hd = check_resolved_frame;
    nj_vm *vm = nj_vm_create(&port, 1024u * 1024u);
    CHECK(vm);
    nj_render_mirror *mirror = nj_midp_hd_target(vm, nj_midp_screen(vm));
    CHECK(mirror);
    nj_surface *s = mirror->target;
    resolve_source = s;
    nj_u4 seed = 71;
    for (int y = 0; y < s->height; ++y) for (int x = 0; x < s->width; ++x) {
        nj_u4 v = (unsigned)((x & 1) ? y/2 : x/2) & 255u;
        nj_u4 pixel = v << 24 | (255u - v) << 16 | ((v ^ 127u) << 8) | v;
        seed = seed * 1664525u + 1013904223u;
        nj_surface_set(s, x, y, y < 512 ? pixel : seed);
    }
    /* Exercise identical row pairs, pairs differing only in the middle or at
     * the last sample, and vertical neighbors with one inner mismatch. */
    nj_u4 *rows = s->pixels;
    size_t pair_bytes = (size_t)s->stride * 2;
    int pair_width = s->width * 2;
    memcpy(rows + 257*pair_width, rows + 256*pair_width, pair_bytes);
    memcpy(rows + 258*pair_width, rows + 257*pair_width, pair_bytes);
    rows[258*pair_width + s->width/2] ^= 0xff0000ffu;
    memcpy(rows + 259*pair_width, rows + 258*pair_width, pair_bytes);
    rows[260*pair_width - 1] ^= 0x00ffff00u;
    nj_u4 *last = rows + 261*pair_width;
    memcpy(last + s->width, last, (size_t)s->stride);
    last[s->width + 1] ^= 0xff00ff00u;
    unsigned before = frames;
    CHECK(nj_midp_hd_present(vm) && frames == before + 1);
    rows[0] ^= 0xff00ffffu;
    CHECK(nj_midp_hd_present(vm) && frames == before + 2);
    resolve_source = NULL;
    nj_vm_destroy(vm);
    nj_port_shutdown(&port);
}

/* The port allocator counts attempts (including failures) so that repeated
 * presents cannot hide an allocation/free cycle behind a steady live count. */
typedef struct probe {
    int attempts, live, fail_at, fail_from, width, height, hd_frames, logical_frames;
    nj_u4 first, last;
} probe;

static void *probe_alloc(void *ud, nj_size bytes)
{
    probe *p = ud;
    ++p->attempts;
    if (p->attempts == p->fail_at || (p->fail_from && p->attempts >= p->fail_from)) return NULL;
    void *mem = malloc(bytes);
    if (mem) ++p->live;
    return mem;
}

static void probe_free(void *ud, void *mem)
{
    probe *p = ud;
    if (mem) --p->live;
    free(mem);
}

static void probe_hd(void *ud, const nj_surface *s)
{
    probe *p = ud;
    CHECK(s->width == p->width && s->height == p->height);
    CHECK(nj_surface_get(s, 0, 0) == p->first);
    CHECK(nj_surface_get(s, s->width - 1, s->height - 1) == p->last);
    ++p->hd_frames;
}

static void probe_logical(void *ud, int x, int y, int w, int h)
{
    probe *p = ud;
    CHECK(x == 0 && y == 0 && w == p->width && h == p->height);
    ++p->logical_frames;
}

/* fail_at is relative to the first HD allocation (store, sample, resolve).
 * A negative value fails every allocation starting at that index. With
 * weak_first set, a screen-sized source asks for a companion first. */
static void check_mode(int w, int h, int request, int aa, int output, int actual_aa,
                       int fail_at, int weak_first, int has_display)
{
    probe p = {0};
    nj_port port = {0};
    port.ud = &p; port.alloc = probe_alloc; port.free = probe_free;
    port.width = w; port.height = h; port.render_scale = request; port.render_ssaa = aa;
    port.display_hd = has_display ? probe_hd : NULL;
    port.display_present = probe_logical;
    nj_vm *vm = nj_vm_create(&port, 2u * 1024u * 1024u);
    CHECK(vm);
    if (weak_first) {
        nj_surface surface;
        nj_ref image = nj_root(vm, nj_midp_image_new(vm, w, h, 1));
        CHECK(image && nj_midp_surface(vm, image, &surface));
        CHECK(!nj_midp_hd_target(vm, &surface)); /* remaining pool is too small */
        CHECK(vm->render_quality.scale == output && vm->render_quality.ssaa == actual_aa);
    }
    nj_surface *screen = nj_midp_screen(vm);
    CHECK(screen && screen->width == w && screen->height == h);
    nj_surface_set(screen, 0, 0, 0xff123456u);
    nj_surface_set(screen, w-1, h-1, 0xffedcba9u);
    p.first = nj_surface_get(screen, 0, 0); p.last = nj_surface_get(screen, w-1, h-1);
    p.width = w * output; p.height = h * output;
    if (fail_at > 0) p.fail_at = p.attempts + fail_at;
    if (fail_at < 0) p.fail_from = p.attempts - fail_at;
    int k = output * actual_aa;
    nj_render_mirror *m = nj_midp_hd_target(vm, screen);
    CHECK(vm->render_quality.scale == output && vm->render_quality.ssaa == actual_aa);
    CHECK(k == 1 ? m == NULL : m && m->scale == k && m->target->width == w*k && m->target->height == h*k);
    if (!has_display || (request == 1 && aa == 1)) CHECK(!vm->hd_store);
    int attempts = p.attempts;
    for (int i = 0; i < 3; ++i) {
        CHECK(nj_midp_hd_target(vm, screen) == m);
        nj_midp_present(vm);
        CHECK(p.hd_frames == (k > 1 ? i+1 : 0));
        CHECK(p.logical_frames == (k == 1 ? i+1 : 0));
        CHECK(p.attempts == attempts);
        nj_surface_set(screen, 0, 0, 0xffcc8844u >> i);
        p.first = nj_surface_get(screen, 0, 0);
        nj_midp_hd_invalidate(vm, screen);
    }
    nj_vm_destroy(vm);
    CHECK(p.live == 0);
}

/* Reject only the weak companion. A subsequent copy to the HD screen must
 * reflect each new logical color, without asking the allocator again. */
static void check_missing_source(void)
{
    probe p = {0};
    nj_port port = {0};
    port.ud = &p; port.alloc = probe_alloc; port.free = probe_free;
    port.width = 12; port.height = 8; port.render_scale = 2; port.display_hd = probe_hd;
    nj_vm *vm = nj_vm_create(&port, 1024u * 1024u);
    CHECK(vm);
    nj_surface *screen = nj_midp_screen(vm), surface;
    nj_ref image = nj_root(vm, nj_midp_image_new(vm, 12, 8, 1));
    nj_image view;
    CHECK(screen && image && nj_midp_surface(vm, image, &surface) && nj_midp_image_view(vm, image, &view));
    CHECK(nj_midp_hd_target(vm, screen));
    p.fail_at = p.attempts + 1;
    p.width = 24; p.height = 16;
    for (int i = 0; i < 4; ++i) {
        nj_gfx g;
        nj_u4 color = 0xff000000u | (nj_u4)(i + 1) * 0x224411u;
        nj_midp_gfx_init(vm, &g, &surface);
        CHECK(!g.mirror && !nj_midp_hd_source(vm, &view));
        nj_gfx_clear(&g, color);
        nj_midp_gfx_init(vm, &g, screen);
        nj_gfx_draw_image(&g, &view, 0, 0, 0, 0, view.width, view.height);
        p.first = p.last = color;
        CHECK(nj_midp_hd_present(vm) && p.hd_frames == i + 1 && p.attempts == p.fail_at);
    }
    nj_vm_destroy(vm);
    CHECK(!p.live);
}

static void check_extremes(void)
{
    for (int i = 1; i <= NJ_RENDER_SCALE_MAX; ++i) {
        check_mode(13, 9, i, 1, i, 1, 0, 0, 1);
        check_mode(13, 9, i, 2, i, 2, 0, 0, 1);
    }
    check_mode(13, 9, 8, 2, 1, 1, 0, 0, 0); /* port has no HD sink */
    check_mode(13, 9, 9, 1, 1, 1, 0, 0, 1); /* invalid scale retains old default */
    check_mode(13, 9, 8, 2, 1, 1, 1, 0, 1); /* store allocation fails */
    check_mode(13, 9, 8, 2, 8, 1, 2, 0, 1); /* sample allocation fails */
    check_mode(13, 9, 8, 2, 8, 1, 3, 0, 1); /* sample OK, resolve fails */
    check_mode(13, 9, 8, 2, 1, 1, -2, 0, 1); /* every sample allocation fails */
    check_mode(13, 9, 8, 1, 7, 1, 2, 0, 1); /* smaller sample succeeds */
    check_mode(240, 320, 8, 2, 8, 2, 0, 1, 1); /* 93.75 MiB for display alone */
    check_mode(512, 768, 8, 2, 8, 1, 0, 0, 1); /* exactly 96 MiB */
    check_mode(513, 768, 8, 2, 7, 1, 0, 0, 1); /* one more column */
    check_mode(2048, 1, 8, 2, 8, 1, 0, 0, 1);  /* exactly 16384 physical columns */
    check_mode(2049, 1, 8, 2, 7, 1, 0, 0, 1);

    /* Impossible descriptors must decline before multiplying or touching the
     * pretend extent. Exercise both individual axes as well as their product. */
    const int invalid[][2] = {{INT_MAX, 1}, {1, INT_MAX}, {INT_MAX, INT_MAX}};
    for (unsigned i = 0; i < sizeof(invalid)/sizeof(invalid[0]); ++i) {
        probe p = {0};
        nj_port port = {0};
        port.ud = &p; port.alloc = probe_alloc; port.free = probe_free;
        port.display_hd = probe_hd; port.render_scale = 8; port.render_ssaa = 2;
        port.width = port.height = 1;
        nj_vm *vm = nj_vm_create(&port, 1024u * 1024u);
        CHECK(vm);
        nj_surface *screen = nj_midp_screen(vm);
        CHECK(screen);
        screen->width = invalid[i][0]; screen->height = invalid[i][1];
        int before = p.attempts;
        CHECK(!nj_midp_hd_target(vm, screen) && !nj_midp_hd_present(vm));
        CHECK(p.attempts <= before + 1 && !p.hd_frames);
        nj_vm_destroy(vm);
        CHECK(!p.live);
    }
}

static void check_asset_filter_mapping(void)
{
    for (int filter = NJ_ASSET_NEAREST; filter <= NJ_ASSET_FSR1_STRONG; ++filter) {
        nj_port port = {0};
        CHECK(nj_port_headless_ex(&port, 12, 8, 0, NULL) == NJ_OK);
        port.display_hd = capture;
        port.render_scale = 2;
        port.render_smooth_assets = filter;
        nj_vm *vm = nj_vm_create(&port, 1024u * 1024u);
        CHECK(vm);
        CHECK(vm->render_quality.smooth_assets == filter);
        nj_surface *screen = nj_midp_screen(vm);
        nj_render_mirror *m = nj_midp_hd_target(vm, screen);
        CHECK(m && m->smooth_assets == filter);
        nj_vm_destroy(vm);
        nj_port_shutdown(&port);
    }
}

int main(void)
{
    nj_port port = {0};
    nj_vm *vm;
    nj_ref image;
    nj_surface surface, *screen;
    nj_render_mirror *src, *dst;
    nj_image view = {0};
    nj_gfx g;
    const void *key;
    nj_u4 mark;
    CHECK(nj_port_headless_ex(&port, 12, 8, 0, NULL) == NJ_OK);
    port.render_scale = 2; port.render_ssaa = 2; port.display_hd = capture;
    vm = nj_vm_create(&port, 1024u * 1024u);
    CHECK(vm);
    screen = nj_midp_screen(vm);
    CHECK(screen && screen->width == 12 && screen->height == 8);
    dst = nj_midp_hd_target(vm, screen);
    CHECK(dst && dst->scale == 4 && dst->target->width == 48);
    mark = nj_root_mark(vm);
    image = nj_root(vm, nj_midp_image_new(vm, 6, 4, 1));
    CHECK(image && nj_midp_surface(vm, image, &surface) == &surface);
    nj_midp_gfx_init(vm, &g, &surface);
    src = g.mirror;
    CHECK(src && src->scale == 4);
    nj_gfx_clear(&g, 0xff000000u);
    nj_gfx_set_color(&g, 0xffffffffu);
    nj_gfx_line(&g, 0, 0, 4, 3);
    key = surface.pixels;
    CHECK(dst->lookup(dst->ud, key, 6, 4) == src->target);
    nj_gc_collect(vm);
    CHECK(dst->lookup(dst->ud, key, 6, 4) == src->target);
    view.pixels = surface.pixels; view.width = 6; view.height = 4;
    view.format = NJ_PIXFMT_ARGB8888; view.has_alpha = 0;
    nj_midp_gfx_init(vm, &g, screen);
    nj_gfx_draw_image(&g, &view, 1, 1, 0, 0, 6, 4);
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 24; ++x)
        CHECK(nj_surface_get(dst->target, x+4, y+4) == nj_surface_get(src->target, x, y));
    /* Four distinct channels exercise byte-lane rounding independently. */
    nj_surface_set(dst->target, 0, 0, 0x0000ff04u);
    nj_surface_set(dst->target, 0, 1, 0x00ff0000u);
    nj_surface_set(dst->target, 1, 0, 0xff000000u);
    nj_surface_set(dst->target, 1, 1, 0xff000000u);
    CHECK(nj_midp_hd_present(vm) && frames == 1 && first == 0x80404001u);
    nj_surface_set(screen, 0, 0, 0xff000000u);
    nj_midp_hd_invalidate(vm, screen);
    CHECK(nj_midp_hd_present(vm) && frames == 2 && first == 0xff000000u);
    check_raw_rgb(vm, image);
    check_image_copies(vm, image, &surface, src->target);
    check_copy_area(vm, nj_root(vm, nj_midp_image_graphics(vm, image)), &surface, src->target);
    /* A null target selects the port's framebuffer in this implementation. */
    check_copy_area(vm, nj_root(vm, nj_object_new(vm, NJ_C_GRAPHICS)), screen, dst->target);
    nj_root_release(vm, mark);
    nj_gc_collect(vm);
    CHECK(dst->lookup(dst->ud, key, 6, 4) == NULL);
    nj_vm_destroy(vm);
    nj_port_shutdown(&port);
    check_resolve_rows();
    check_extremes();
    check_missing_source();
    check_asset_filter_mapping();
    return 0;
}
