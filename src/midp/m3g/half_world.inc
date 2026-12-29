/* A reduced World pass borrows the top-left quarter of the viewport.
 * Keep the physical strides so the normal span shaders and worker bands
 * need no special cases. Resolve from bottom right to top left: each
 * sample is consumed before either of its destination rows overwrites it.
 * Depth must be restored too, for immediate geometry drawn after a World. */
typedef struct {
    nj_u1 *pixels;
    nj_s4 *depth;
    int stride, pitch, width, height, rgb565;
} m3g_half_pass;

/* Native-endian duplication works for either byte order. The viewport and
 * its stride need not be word-aligned, so keep colour accesses as memcpy. */
static inline nj_u4 m3g_double565(const nj_u1 *src)
{
    nj_u2 c;
    memcpy(&c, src, sizeof(c));
#if defined(__riscv_mul) && __riscv_xlen == 32 && defined(__GNUC__)
    /* RV32 GCC strength-reduces the constant multiply to a shift and add. */
    nj_u4 pair;
    __asm__("mul %0, %1, %2" : "=r"(pair) : "r"((nj_u4)c), "r"(0x10001u));
    return pair;
#else
    return (nj_u4)c * 0x10001u;
#endif
}

static void m3g_half_colour(const m3g_half_pass *p)
{
    for (int y = p->height - 1; y >= 0; --y) {
        const nj_u1 *src = p->pixels + (nj_size)y * p->stride;
        nj_u1 *dst = p->pixels + (nj_size)(2 * y) * p->stride;
        nj_u1 *next = dst + p->stride;
        /* Row zero overlaps itself. Read the whole group before writing
         * either row, for both pixels and depth. Handle the left tail last. */
        if (p->rgb565) {
            int x = p->width;
            /* RV32 can pipeline two groups without spilling the next
             * row's pointers. Keep the original reverse traversal so
             * aliased samples on the first row are read before stores. */
#if defined(__riscv) && __riscv_xlen == 32 && defined(__GNUC__) && __GNUC__ >= 8
#pragma GCC unroll 2
#endif
            while (x >= 4) {
                x -= 4;
                nj_u4 a = m3g_double565(src + 2 * x + 0);
                nj_u4 b = m3g_double565(src + 2 * x + 2);
                nj_u4 c = m3g_double565(src + 2 * x + 4);
                nj_u4 d = m3g_double565(src + 2 * x + 6);
                memcpy(dst + 4 * x, &a, sizeof(a));
                memcpy(dst + 4 * x + 4, &b, sizeof(b));
                memcpy(dst + 4 * x + 8, &c, sizeof(c));
                memcpy(dst + 4 * x + 12, &d, sizeof(d));
                memcpy(next + 4 * x, &a, sizeof(a));
                memcpy(next + 4 * x + 4, &b, sizeof(b));
                memcpy(next + 4 * x + 8, &c, sizeof(c));
                memcpy(next + 4 * x + 12, &d, sizeof(d));
            }
            while (x-- > 0) {
                nj_u4 pair = m3g_double565(src + 2 * x);
                memcpy(dst + 4 * x, &pair, sizeof(pair));
                memcpy(next + 4 * x, &pair, sizeof(pair));
            }
        } else {
#if defined(__riscv) && __riscv_xlen == 32 && defined(__GNUC__) && __GNUC__ >= 8
#pragma GCC unroll 4
#endif
            for (int x = p->width - 1; x >= 0; --x) {
                nj_u4 c;
                memcpy(&c, src + 4 * x, sizeof(c));
                memcpy(dst + 8 * x, &c, sizeof(c));
                memcpy(dst + 8 * x + 4, &c, sizeof(c));
                memcpy(next + 8 * x, &c, sizeof(c));
                memcpy(next + 8 * x + 4, &c, sizeof(c));
            }
        }
    }
}

static void m3g_half_depth(const m3g_half_pass *p)
{
    for (int y = p->height - 1; y >= 0; --y) {
        const nj_s4 *z = p->depth + (nj_size)y * p->pitch;
        nj_s4 *out = p->depth + (nj_size)(2 * y) * p->pitch;
        nj_s4 *next_z = out + p->pitch;
        int x = p->width;
#if defined(__riscv) && __riscv_xlen == 32 && defined(__GNUC__) && __GNUC__ >= 8
#pragma GCC unroll 2
#endif
        while (x >= 4) {
            x -= 4;
            nj_s4 a = z[x];
            nj_s4 b = z[x + 1];
            nj_s4 c = z[x + 2];
            nj_s4 d = z[x + 3];
            out[2 * x] = out[2 * x + 1] = a;
            out[2 * x + 2] = out[2 * x + 3] = b;
            out[2 * x + 4] = out[2 * x + 5] = c;
            out[2 * x + 6] = out[2 * x + 7] = d;
            next_z[2 * x] = next_z[2 * x + 1] = a;
            next_z[2 * x + 2] = next_z[2 * x + 3] = b;
            next_z[2 * x + 4] = next_z[2 * x + 5] = c;
            next_z[2 * x + 6] = next_z[2 * x + 7] = d;
        }
        while (x-- > 0) {
            nj_s4 key = z[x];
            out[2 * x] = out[2 * x + 1] = key;
            next_z[2 * x] = next_z[2 * x + 1] = key;
        }
    }
}

/* The source overlaps the destination, so splitting at a row boundary
 * would race. Each plane is independent and walks backwards in full. */
static void m3g_half_work(void *ctx, nj_u4 plane)
{
    const m3g_half_pass *p = (const m3g_half_pass *)ctx;
    if (plane == 0) m3g_half_colour(p);
    else m3g_half_depth(p);
}

static void m3g_half_finish(m3g_half_pass *p, const nj_port *port)
{
    if (!p->pixels) return;
    if (port && port->parallel_for && (nj_size)p->width * p->height >= 4096u) {
        port->parallel_for(port->ud, m3g_half_work, p, 2u);
    } else {
        m3g_half_colour(p);
        m3g_half_depth(p);
    }
    p->pixels = NULL;
}

#ifndef NJ_M3G_HALF_RESOLVE_ONLY
/* Sample the result of clear(), including any BORDER gaps, crop and
 * repeat. Pick the lower-right pixel of each 2x2 cell. Reading rows
 * 1, 3, ... while writing rows 0, 1, ... never overwrites a future input.
 * The clear has already initialized all depth samples uniformly. */
static void m3g_half_background(const m3g_half_pass *p)
{
    for (int y = 0; y < p->height; ++y) {
        const nj_u1 *row = p->pixels + (nj_size)(2 * y + 1) * p->stride;
        nj_u1 *out = p->pixels + (nj_size)y * p->stride;
        if (p->rgb565) {
            for (int x = 0; x < p->width; ++x)
                memcpy(out + 2 * x, row + 4 * x + 2, 2);
        } else {
            for (int x = 0; x < p->width; ++x)
                memcpy(out + 4 * x, row + 8 * x + 4, 4);
        }
    }
}

/* Partial viewports and mixed CPU/GPU passes keep the original framebuffer.
 * A fresh setup gets full dimensions from the frame cache. Consecutive
 * instances reuse the already scaled setup. */
static int m3g_half_setup(m3g_half_pass *p, m3g_jr *r, int image)
{
    const nj_surface *s = r->sw.surf;
    if (!s || !r->sw.z || sw_texture_aliases_target(&r->sw)) return 0;
    if (!p->pixels) {
        if (r->vx || r->vy || r->sw.vx || r->sw.vy ||
            r->vw != s->width || r->vh != s->height ||
            r->sw.vw != r->vw || r->sw.vh != r->vh ||
            r->vw < 64 || r->vh < 64 || ((r->vw | r->vh) & 1) ||
            (s->format != NJ_PIXFMT_RGB565 && s->format != NJ_PIXFMT_ARGB8888) ||
            s->stride / (s->format == NJ_PIXFMT_RGB565 ? 2 : 4) < s->width ||
            (nj_u8)s->height * (nj_u8)s->stride > (nj_u8)PTRDIFF_MAX) return 0;
        p->pixels = (nj_u1 *)s->pixels;
        p->depth = r->sw.z;
        p->width = r->vw / 2;
        p->height = r->vh / 2;
        p->stride = s->stride;
        p->pitch = s->width;
        p->rgb565 = s->format == NJ_PIXFMT_RGB565;
        if (image) m3g_half_background(p);
    }
    r->vw = r->sw.vw = p->width;
    r->vh = r->sw.vh = p->height;
    r->sw.sample_pairs = 0;  /* The reduced viewport already halves both axes. */
    r->hw *= 0.5f;
    r->hh *= 0.5f;
    return 1;
}
#endif
