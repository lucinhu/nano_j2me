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

static void m3g_half_finish(m3g_half_pass *p)
{
    if (!p->pixels) return;
    for (int y = p->height - 1; y >= 0; --y) {
        const nj_u1 *src = p->pixels + (nj_size)y * p->stride;
        nj_u1 *dst = p->pixels + (nj_size)(2 * y) * p->stride;
        nj_u1 *next = dst + p->stride;
        const nj_s4 *z = p->depth + (nj_size)y * p->pitch;
        nj_s4 *out = p->depth + (nj_size)(2 * y) * p->pitch;
        nj_s4 *next_z = out + p->pitch;
        if (p->rgb565) {
            for (int x = p->width - 1; x >= 0; --x) {
                nj_u2 c;
                memcpy(&c, src + 2 * x, sizeof(c));
                nj_u4 pair = (nj_u4)c | ((nj_u4)c << 16);
                memcpy(dst + 4 * x, &pair, sizeof(pair));
                memcpy(next + 4 * x, &pair, sizeof(pair));
            }
        } else {
            for (int x = p->width - 1; x >= 0; --x) {
                nj_u4 c;
                memcpy(&c, src + 4 * x, sizeof(c));
                memcpy(dst + 8 * x, &c, sizeof(c));
                memcpy(dst + 8 * x + 4, &c, sizeof(c));
                memcpy(next + 8 * x, &c, sizeof(c));
                memcpy(next + 8 * x + 4, &c, sizeof(c));
            }
        }
        for (int x = p->width - 1; x >= 0; --x) {
            nj_s4 key = z[x];
            out[2 * x] = out[2 * x + 1] = key;
            next_z[2 * x] = next_z[2 * x + 1] = key;
        }
    }
    p->pixels = NULL;
}

/* Only a solid colour and depth clear makes the quarter an exact seed.
 * Partial viewports, image backgrounds and mixed CPU/GPU passes keep the
 * original framebuffer. A fresh setup gets full dimensions from the
 * frame cache. Consecutive instances reuse the already scaled setup. */
static int m3g_half_setup(m3g_half_pass *p, m3g_jr *r)
{
    const nj_surface *s = r->sw.surf;
    if (!s || !r->sw.z || sw_texture_aliases_target(&r->sw)) return 0;
    if (!p->pixels) {
        if (r->vx || r->vy || r->sw.vx || r->sw.vy ||
            r->vw != s->width || r->vh != s->height ||
            r->sw.vw != r->vw || r->sw.vh != r->vh ||
            r->vw < 64 || r->vh < 64 || ((r->vw | r->vh) & 1) ||
            (s->format != NJ_PIXFMT_RGB565 && s->format != NJ_PIXFMT_ARGB8888) ||
            (nj_u8)s->height * (nj_u8)s->stride > (nj_u8)PTRDIFF_MAX) return 0;
        p->pixels = (nj_u1 *)s->pixels;
        p->depth = r->sw.z;
        p->width = r->vw / 2;
        p->height = r->vh / 2;
        p->stride = s->stride;
        p->pitch = s->width;
        p->rgb565 = s->format == NJ_PIXFMT_RGB565;
    }
    r->vw = r->sw.vw = p->width;
    r->vh = r->sw.vh = p->height;
    r->sw.sample_pairs = 0;  /* The reduced viewport already halves both axes. */
    r->hw *= 0.5f;
    r->hh *= 0.5f;
    return 1;
}
