/* Optional lower-quality sampler for two existing RGBA material classes.
 * Reproject every eight pixels. Interpolate unwrapped Q16 coordinates, then
 * wrap or clamp at the sample, so crossing a seam never reverses the ramp. */
typedef struct { nj_s4 u, v; } m3g_uv16;

static int sw_project_uv16(const m3g_span *p, int x, m3g_uv16 *out)
{
    float g = p->pg + p->dxg * x;
    if (!(g > 0.f || g < 0.f) || (g < 0.f) != (p->pg < 0.f)) return 0;
    float inv = 65536.f / g;
    float u = (p->ph + p->dxh * x) * inv;
    float v = (p->pk + p->dxk * x) * inv;
    /* Keep differences representable even on a badly conditioned plane. */
    if (!(u >= -0x1p29f && u <= 0x1p29f && v >= -0x1p29f && v <= 0x1p29f)) return 0;
    out->u = (nj_s4)u;
    out->v = (nj_s4)v;
    return 1;
}

static inline int sw_uv16_coord(nj_s4 q, int size, int repeat)
{
    if (!repeat) {
        if (q <= 0) return 0;
        if (q >= 65536) return size - 1;
    }
    return (int)(((nj_u4)q & 65535u) * (nj_u4)size >> 16);
}

/* Q16 colours need only two bounded endpoints per span. */
static nj_s4 sw_fast_channel(float value, float ia)
{
    float c = value * ia;
    return !(c > 0.f) ? 0 : c >= 255.f ? 255 << 16 : (nj_s4)(c * 65536.f);
}

static void sw_color_line(float v, float dx, float ia, int last, nj_s4 *c, nj_s4 *dc)
{
    nj_s4 start = sw_fast_channel(v, ia);
    *c = start + 32768;
    *dc = (sw_fast_channel(v + last * dx, ia) - start) / last;
}

/* Return -1 before writing anything if the exact sampler is needed. */
/* Only the untinted repeat shader targets RGB565 unconditionally.
 * Specialize its inner loop without checking the destination format
 * or advancing unused Gouraud accumulators for every sample. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((always_inline))
#endif
static inline int sw_fast_texture_impl(const m3g_span *p, int repeat)
{
    const m3g_sw *sw = p->sw;
    int last = p->xr - p->xl, w = sw->tex_w, h = sw->tex_h;
    m3g_uv16 start, end;
    if (last < 8 || sw->athresh || w > 32768 || h > 32768 ||
        !sw_project_uv16(p, 0, &start) || !sw_project_uv16(p, last, &end))
        return -1;

    int drawn = 0;
    nj_s4 r = 0, g = 0, b = 0, a = (nj_s4)(p->flat >> 24) << 16;
    nj_s4 dr = 0, dg = 0, db = 0, da = 0;
    if (!repeat) {
        sw_color_line(p->rr, p->dxr, p->ia, last, &r, &dr);
        sw_color_line(p->rgc, p->dxgc, p->ia, last, &g, &dg);
        sw_color_line(p->rbc, p->dxb, p->ia, last, &b, &db);
        if (p->alpha_ramp) sw_color_line(p->ra, p->dxa, p->ia, last, &a, &da);
    }

    int format = repeat ? NJ_PIXFMT_RGB565 : p->format;
    int stride = repeat ? 2 : p->bpp;
    m3g_z zi = p->zi;
    nj_u1 *dst = p->drow;
    for (int left = 0; left <= last; left += 8) {
        int n = last - left < 8 ? last - left : 8;
        m3g_uv16 next = end;
        /* A rejected intermediate projection can only occur at numerical
         * extremes. Keep the preceding finite sample for this block. */
        if (left + n < last && !sw_project_uv16(p, left + n, &next)) next = start;
        nj_s4 u = start.u, v = start.v;
        nj_s4 du = n ? (next.u - u) / n : 0;
        nj_s4 dv = n ? (next.v - v) / n : 0;
        int stop = n == 8 ? left + 8 : last + 1;
        for (int i = left; i < stop; ++i, dst += stride, u += du, v += dv,
             r += dr, g += dg, b += db, a += da) {
            nj_s4 key = p->depth_constant ? p->constant_key : m3g_z_next(&zi, i);
            if (key <= 0 || (p->dtest && key < p->z[p->o + i])) continue;
            int x = sw_uv16_coord(u, w, repeat);
            int y = sw_uv16_coord(v, h, repeat);
            const nj_u1 *t = sw->tex + ((nj_size)y * w + x) * 4u;
            nj_u4 c;
            if (repeat) {
                c = ((nj_u4)t[3] << 24) | ((nj_u4)t[0] << 16) |
                    ((nj_u4)t[1] << 8) | t[2];
            } else {
                c = (sw_div255(t[3] * (nj_u4)(a >> 16) + 127u) << 24) |
                    (sw_div255(t[0] * (nj_u4)(r >> 16)) << 16) |
                    (sw_div255(t[1] * (nj_u4)(g >> 16)) << 8) |
                     sw_div255(t[2] * (nj_u4)(b >> 16));
            }
            if (p->dwrite) p->z[p->o + i] = key;
            if ((c >> 24) != 255u)
                c = sw_blend_alpha_argb(c, m3g_pixel_read(dst, format));
            m3g_pixel_write(dst, format, c);
            drawn = 1;
        }
        start = next;
    }
    return drawn;
}

static int sw_fast_repeat565(const m3g_span *p)
{
    return sw_fast_texture_impl(p, 1);
}

static int sw_span_fast_texture(const m3g_span *p, int repeat)
{
    if (repeat) return sw_fast_repeat565(p);
    return sw_fast_texture_impl(p, 0);
}
