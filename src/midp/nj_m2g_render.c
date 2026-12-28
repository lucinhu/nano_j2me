/*
 * nano_j2me - src/midp/nj_m2g_render.c
 *
 * The JSR-226 (Mobile SVG / M2G) software renderer.  The XML parser and
 * DOM/trait model live in nj_m2g_svg.c; this file turns the model into
 * javax.microedition.lcdui.Graphics primitives.  It deliberately relies only
 * on public LCDUI Graphics operations (fillPolygon via the DirectGraphics
 * extension, drawLine, setColor/setAlpha, drawString) so rendering works on
 * every port that has a working LCDUI surface.
 */
#include "nj_midp.h"
#include "nj_m2g.h"

#include <math.h>

#if NJ_USE_LIBC
#  include <string.h>
#endif

#define M2G_GCLASS "javax/microedition/lcdui/Graphics"
#define M2G_FILLPOLY "([II[IIII)V"

#define M2G_MAX_DEPTH 64
#define M2G_MAX_POINTS 1024

typedef struct m2g_style {
    int fill_on;
    int fr, fg, fb;
    float fill_op;
    int stroke_on;
    int sr, sg, sb;
    float stroke_op;
    float stroke_w;
    int cr, cg, cb;          /* currentColor */
    float group_alpha;
    int display_none;
    int invisible;
    float font_size;
    int fill_evenodd;
    int font_weight;
    int font_bold;
    int font_italic;
    int text_anchor;
} m2g_style;

typedef struct m2g_pbuf {
    float *xy;
    int n;
    int cap;
} m2g_pbuf;

typedef struct m2g_subpath {
    int start;
    int len;
    unsigned char closed;
} m2g_subpath;

static int xeq(const char *a, const char *b)
{
    size_t i = 0;
    if (!a || !b) return 0;
    while (a[i] && b[i]) {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

static int clamp_int(float v, int lo, int hi)
{
    int n;
    if (!(v == v)) return lo;      /* NaN */
    if (v <= (float)lo) return lo;
    if (v >= (float)hi) return hi;
    n = (int)(v >= 0.0f ? v + 0.5f : v - 0.5f);
    return n < lo ? lo : (n > hi ? hi : n);
}

static nj_s4 coord_int(float v)
{
    if (!(v == v)) return 0;
    if (v > 1000000.0f) v = 1000000.0f;
    if (v < -1000000.0f) v = -1000000.0f;
    return (nj_s4)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

/* Read a presentation property, preferring the style="" declaration. */
static int style_prop(const m2g_node *n, const char *name, char *out, size_t cap)
{
    const char *st;
    const char *v;
    const char *ov;
    size_t namelen = 0;
    if (!n || !name || !out || cap == 0) return 0;
    while (name[namelen]) namelen++;
    out[0] = 0;
    ov = m2g_node_override(n, name);
    if (ov) {
        size_t len = strlen(ov);
        if (len >= cap) len = cap - 1u;
        memcpy(out, ov, len);
        out[len] = 0;
        return 1;
    }
    st = m2g_node_attr((m2g_node *)n, "style");
    if (st) {
        const char *p = st;
        while (*p) {
            const char *ks, *ke, *vs, *ve;
            while (*p == ';' || *p == ' ' || *p == '\t' || *p == '\n' ||
                   *p == '\r') p++;
            if (!*p) break;
            ks = p;
            while (*p && *p != ':' && *p != ';') p++;
            ke = p;
            if (*p == ':') p++;
            vs = p;
            while (*p && *p != ';') p++;
            ve = p;
            while (ke > ks && (ke[-1] == ' ' || ke[-1] == '\t' ||
                   ke[-1] == '\n' || ke[-1] == '\r')) ke--;
            while (vs < ve && (*vs == ' ' || *vs == '\t' || *vs == '\n' ||
                   *vs == '\r')) vs++;
            while (ve > vs && (ve[-1] == ' ' || ve[-1] == '\t' ||
                   ve[-1] == '\n' || ve[-1] == '\r')) ve--;
            if ((size_t)(ke - ks) == namelen &&
                (namelen == 0 || memcmp(ks, name, namelen) == 0)) {
                size_t len = (size_t)(ve - vs);
                if (len >= cap) len = cap - 1u;
                memcpy(out, vs, len);
                out[len] = 0;
                return 1;
            }
            if (*p == ';') p++;
        }
    }
    v = m2g_node_attr((m2g_node *)n, name);
    if (v) {
        size_t len = strlen(v);
        if (len >= cap) len = cap - 1u;
        memcpy(out, v, len);
        out[len] = 0;
        return 1;
    }
    return 0;
}

static void style_init(m2g_style *s)
{
    memset(s, 0, sizeof(*s));
    s->fill_on = 1;
    s->fr = 0; s->fg = 0; s->fb = 0;
    s->fill_op = 1.0f;
    s->stroke_on = 0;
    s->sr = s->sg = s->sb = 0;
    s->stroke_op = 1.0f;
    s->stroke_w = 1.0f;
    s->group_alpha = 1.0f;
    s->font_size = 12.0f;
    s->font_weight = 400;
}

static int style_weight_value(const char *v, int parent, int *out)
{
    char b[32];
    size_t n = 0;
    if (!v || xeq(v, "inherit")) {
        *out = parent;
        return 1;
    }
    while (*v == ' ' || *v == '\t' || *v == '\n' || *v == '\r') v++;
    while (*v && n + 1 < sizeof(b)) b[n++] = *v++;
    while (n > 0 && (b[n - 1] == ' ' || b[n - 1] == '\t' ||
                     b[n - 1] == '\n' || b[n - 1] == '\r')) n--;
    b[n] = 0;
    if (xeq(b, "normal")) *out = 400;
    else if (xeq(b, "bold")) *out = 700;
    else if (xeq(b, "bolder")) {
        if (parent < 400) *out = 400;
        else if (parent < 600) *out = 700;
        else *out = 900;
    } else if (xeq(b, "lighter")) {
        if (parent < 600) *out = 100;
        else if (parent < 800) *out = 400;
        else *out = 700;
    } else if (n == 3 && b[0] >= '1' && b[0] <= '9' &&
               b[1] == '0' && b[2] == '0') {
        *out = (b[0] - '0') * 100;
    } else {
        return 0;
    }
    return 1;
}

static void style_apply(const m2g_node *n, const m2g_style *base, m2g_style *out,
                        float vw, float vh)
{
    char v[256];
    float f;
    *out = *base;
    if (style_prop(n, "opacity", v, sizeof(v)) && m2g_parse_float(v, &f)) {
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        out->group_alpha *= f;
    }
    if (style_prop(n, "display", v, sizeof(v))) {
        if (xeq(v, "none")) out->display_none = 1;
    }
    if (style_prop(n, "visibility", v, sizeof(v))) {
        if (xeq(v, "hidden") || xeq(v, "collapse")) out->invisible = 1;
        else if (xeq(v, "visible")) out->invisible = 0;
    }
    if (style_prop(n, "color", v, sizeof(v))) {
        int r, g, b;
        if (m2g_color_parse(v, &r, &g, &b)) {
            out->cr = r; out->cg = g; out->cb = b;
        }
    }
    if (style_prop(n, "fill", v, sizeof(v))) {
        int r, g, b;
        if (xeq(v, "inherit")) {
            /* keep inherited */
        } else if (xeq(v, "none")) {
            out->fill_on = 0;
        } else if (m2g_color_parse(v, &r, &g, &b)) {
            out->fill_on = 1; out->fr = r; out->fg = g; out->fb = b;
        } else if (xeq(v, "currentColor")) {
            out->fill_on = 1; out->fr = out->cr; out->fg = out->cg; out->fb = out->cb;
        } else {
            /* Unsupported paint server (gradient/pattern): use black rather
             * than dropping the shape completely. */
            out->fill_on = 1; out->fr = 0; out->fg = 0; out->fb = 0;
        }
    }
    if (style_prop(n, "fill-opacity", v, sizeof(v)) && m2g_parse_float(v, &f)) {
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        out->fill_op = f;
    }
    if (style_prop(n, "fill-rule", v, sizeof(v))) {
        if (xeq(v, "evenodd")) out->fill_evenodd = 1;
        else if (xeq(v, "nonzero")) out->fill_evenodd = 0;
    }
    if (style_prop(n, "stroke", v, sizeof(v))) {
        int r, g, b;
        if (xeq(v, "inherit")) {
            /* keep inherited */
        } else if (xeq(v, "none")) {
            out->stroke_on = 0;
        } else if (m2g_color_parse(v, &r, &g, &b)) {
            out->stroke_on = 1; out->sr = r; out->sg = g; out->sb = b;
        } else if (xeq(v, "currentColor")) {
            out->stroke_on = 1; out->sr = out->cr; out->sg = out->cg; out->sb = out->cb;
        } else {
            out->stroke_on = 1; out->sr = 0; out->sg = 0; out->sb = 0;
        }
    }
    if (style_prop(n, "stroke-opacity", v, sizeof(v)) && m2g_parse_float(v, &f)) {
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        out->stroke_op = f;
    }
    if (style_prop(n, "stroke-width", v, sizeof(v))) {
        int lr = m2g_parse_length(v, &f);
        if (lr == 0) {
            float diag = sqrtf((vw * vw + vh * vh) * 0.5f);
            f = f * diag / 100.0f;
        }
        if (lr >= 0)
            out->stroke_w = f > 0.0f ? f : 0.0f;
    }
    if (style_prop(n, "font-size", v, sizeof(v))) {
        int r = m2g_parse_length(v, &f);
        if (r == 0) f = base->font_size * f / 100.0f;
        else if (r < 0) f = 0.0f;
        if (f > 0.0f) out->font_size = f;
    }
    if (style_prop(n, "font-weight", v, sizeof(v))) {
        int ww;
        if (style_weight_value(v, base->font_weight, &ww)) {
            out->font_weight = ww;
            out->font_bold = ww >= 600;
        }
    }
    if (style_prop(n, "font-style", v, sizeof(v))) {
        out->font_italic = xeq(v, "italic") || xeq(v, "oblique");
    }
    if (style_prop(n, "text-anchor", v, sizeof(v))) {
        if (xeq(v, "middle")) out->text_anchor = 1;
        else if (xeq(v, "end")) out->text_anchor = 2;
        else if (xeq(v, "start")) out->text_anchor = 0;
    }
}

/* Parse an SVG length; percentages resolve against ref. */
static float attr_len(const m2g_node *n, const char *name, float ref,
                      float def)
{
    const char *s = m2g_node_attr((m2g_node *)n, name);
    float v;
    int r;
    if (!s) return def;
    r = m2g_parse_length(s, &v);
    if (r < 0 || v < 0.0f) return def;
    return r == 0 ? ref * v / 100.0f : v;
}

/* Coordinate length: accepts negative values and percentages. */
static float attr_coord(const m2g_node *n, const char *name, float ref,
                        float def)
{
    const char *s = m2g_node_attr((m2g_node *)n, name);
    float v;
    int r;
    if (!s) return def;
    r = m2g_parse_length(s, &v);
    if (r < 0 || !isfinite(v)) return def;
    return r == 0 ? ref * v / 100.0f : v;
}

static int style_alpha_byte(const m2g_style *s, float global, float op)
{
    float a = global * s->group_alpha * op;
    return clamp_int(a * 255.0f, 0, 255);
}

static int g_set_color_alpha(nj_vm *vm, nj_ref g, int r, int gg, int b, int a)
{
    nj_value args[3];
    nj_status st;
    if (!g) return 0;
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (gg < 0) gg = 0;
    if (gg > 255) gg = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    args[0].i = r; args[1].i = gg; args[2].i = b;
    st = nj_call(vm, g, M2G_GCLASS, "setColor", "(III)V", args, NULL);
    if (st != NJ_OK || nj_has_exception(vm)) return 0;
    args[0].i = a;
    st = nj_call(vm, g, M2G_GCLASS, "setAlpha", "(I)V", args, NULL);
    return st == NJ_OK && !nj_has_exception(vm);
}

static int g_fill_polygon(nj_vm *vm, nj_ref g, const m2g_pbuf *pb,
                          nj_u4 argb)
{
    nj_ref xa, ya;
    nj_s4 *xp, *yp;
    int i;
    nj_u4 mark;
    nj_value args[6];
    nj_status st;

    if (!g || pb->n < 3) return 1;
    mark = nj_root_mark(vm);
    xa = nj_int_array_new(vm, (nj_u4)pb->n);
    if (!xa) return 0;
    xa = nj_root(vm, xa);
    ya = nj_int_array_new(vm, (nj_u4)pb->n);
    if (!ya) { nj_root_release(vm, mark); return 0; }
    ya = nj_root(vm, ya);
    xp = (nj_s4 *)nj_array_data(xa);
    yp = (nj_s4 *)nj_array_data(ya);
    for (i = 0; i < pb->n; i++) {
        xp[i] = coord_int(pb->xy[i * 2]);
        yp[i] = coord_int(pb->xy[i * 2 + 1]);
    }
    args[0].r = xa;
    args[1].i = 0;
    args[2].r = ya;
    args[3].i = 0;
    args[4].i = (nj_s4)pb->n;
    args[5].i = (nj_s4)argb;
    st = nj_call(vm, g, M2G_GCLASS, "fillPolygon", M2G_FILLPOLY, args, NULL);
    nj_root_release(vm, mark);
    return st == NJ_OK && !nj_has_exception(vm);
}

static int g_draw_line(nj_vm *vm, nj_ref g, float x0, float y0,
                       float x1, float y1)
{
    nj_value args[4];
    nj_status st;
    args[0].i = coord_int(x0);
    args[1].i = coord_int(y0);
    args[2].i = coord_int(x1);
    args[3].i = coord_int(y1);
    st = nj_call(vm, g, M2G_GCLASS, "drawLine", "(IIII)V", args, NULL);
    return st == NJ_OK && !nj_has_exception(vm);
}

static int stroke_segment(nj_vm *vm, nj_ref g, float x0, float y0,
                          float x1, float y1, float sw, nj_u4 argb)
{
    m2g_pbuf q;
    float xy[8];
    float dx, dy, len, nx, ny, hw = sw * 0.5f;
    if (sw <= 1.05f) return g_draw_line(vm, g, x0, y0, x1, y1);
    dx = x1 - x0;
    dy = y1 - y0;
    len = sqrtf(dx * dx + dy * dy);
    if (!(len > 1.0e-6f)) return 1;
    nx = -dy / len * hw;
    ny = dx / len * hw;
    xy[0] = x0 + nx; xy[1] = y0 + ny;
    xy[2] = x1 + nx; xy[3] = y1 + ny;
    xy[4] = x1 - nx; xy[5] = y1 - ny;
    xy[6] = x0 - nx; xy[7] = y0 - ny;
    memset(&q, 0, sizeof(q));
    q.xy = xy;
    q.n = 4;
    q.cap = 4;
    return g_fill_polygon(vm, g, &q, argb);
}

static int pbuf_reserve(nj_vm *vm, m2g_pbuf *b, int extra)
{
    int need = b->n + extra;
    int cap;
    float *np;
    if (need <= b->cap) return 1;
    cap = b->cap ? b->cap : 64;
    while (cap < need) cap = cap * 2;
    np = (float *)nj_host_alloc(vm, (nj_size)((size_t)cap * 2u *
                                              sizeof(float)));
    if (!np) return 0;
    if (b->xy) {
        memcpy(np, b->xy, (size_t)b->n * 2u * sizeof(float));
        nj_host_free(vm, b->xy);
    }
    b->xy = np;
    b->cap = cap;
    return 1;
}

static int pbuf_point(nj_vm *vm, m2g_pbuf *b, const m2g_matrix *m,
                      float x, float y)
{
    float ox, oy;
    if (!pbuf_reserve(vm, b, 1)) return 0;
    m2g_mat_apply(m, x, y, &ox, &oy);
    b->xy[b->n * 2] = ox;
    b->xy[b->n * 2 + 1] = oy;
    b->n++;
    return 1;
}

static int flush_subpath(nj_vm *vm, nj_ref g, m2g_pbuf *sp, int closed,
                         const m2g_style *st, float global_alpha)
{
    int ok = 1;

    if (sp->n >= 3 && st->fill_on) {
        int a = style_alpha_byte(st, global_alpha, st->fill_op);
        if (a > 0) {
            nj_u4 argb = ((nj_u4)a << 24) |
                         ((nj_u4)st->fr << 16) |
                         ((nj_u4)st->fg << 8) |
                         (nj_u4)st->fb;
            if (!g_fill_polygon(vm, g, sp, argb)) ok = 0;
        }
    }
    if (ok && sp->n >= 2 && st->stroke_on && st->stroke_w > 0.0f) {
        int i;
        int a = style_alpha_byte(st, global_alpha, st->stroke_op);
        if (a > 0) {
            nj_u4 argb = ((nj_u4)a << 24) |
                         ((nj_u4)st->sr << 16) |
                         ((nj_u4)st->sg << 8) |
                         (nj_u4)st->sb;
            if (!g_set_color_alpha(vm, g, st->sr, st->sg, st->sb, a)) {
                ok = 0;
            } else {
                for (i = 1; i < sp->n && ok; i++) {
                    ok = stroke_segment(vm, g, sp->xy[(i - 1) * 2],
                                        sp->xy[(i - 1) * 2 + 1],
                                        sp->xy[i * 2], sp->xy[i * 2 + 1],
                                        st->stroke_w, argb);
                }
                if (ok && closed && sp->n > 2) {
                    ok = stroke_segment(vm, g, sp->xy[(sp->n - 1) * 2],
                                        sp->xy[(sp->n - 1) * 2 + 1],
                                        sp->xy[0], sp->xy[1],
                                        st->stroke_w, argb);
                }
            }
        }
    }
    sp->n = 0;
    return ok;
}

static int stroke_points(nj_vm *vm, nj_ref g, const float *xy, int n,
                         int closed, const m2g_style *st, float global_alpha)
{
    int i;
    int ok = 1;
    if (n < 2 || !st->stroke_on || st->stroke_w <= 0.0f) return 1;
    {
        int a = style_alpha_byte(st, global_alpha, st->stroke_op);
        if (a <= 0) return 1;
        {
            nj_u4 argb = ((nj_u4)a << 24) |
                         ((nj_u4)st->sr << 16) |
                         ((nj_u4)st->sg << 8) |
                         (nj_u4)st->sb;
            if (!g_set_color_alpha(vm, g, st->sr, st->sg, st->sb, a)) return 0;
            for (i = 1; i < n && ok; i++) {
                ok = stroke_segment(vm, g, xy[(i - 1) * 2],
                                    xy[(i - 1) * 2 + 1],
                                    xy[i * 2], xy[i * 2 + 1],
                                    st->stroke_w, argb);
            }
            if (ok && closed && n > 2) {
                ok = stroke_segment(vm, g, xy[(n - 1) * 2],
                                    xy[(n - 1) * 2 + 1],
                                    xy[0], xy[1], st->stroke_w, argb);
            }
        }
    }
    return ok;
}

static int g_get_int_prop(nj_vm *vm, nj_ref g, const char *name, int *out)
{
    nj_value r;
    nj_status st;
    memset(&r, 0, sizeof(r));
    st = nj_call(vm, g, M2G_GCLASS, name, "()I", NULL, &r);
    if (st != NJ_OK || nj_has_exception(vm)) return 0;
    *out = r.i;
    return 1;
}

static int g_clip_box(nj_vm *vm, nj_ref g,
                      int *x, int *y, int *w, int *h)
{
    if (!g_get_int_prop(vm, g, "getClipX", x)) return 0;
    if (!g_get_int_prop(vm, g, "getClipY", y)) return 0;
    if (!g_get_int_prop(vm, g, "getClipWidth", w)) return 0;
    if (!g_get_int_prop(vm, g, "getClipHeight", h)) return 0;
    return 1;
}

static int scanline_fill(nj_vm *vm, nj_ref g, const float *xy,
                         const m2g_subpath *subs, int nsub, int evenodd,
                         nj_u4 argb, int total)
{
    int cx, cy, cw, ch;
    float minx, miny, maxx, maxy;
    int bx0, by0, bx1, by1, bw, bh, row;
    int maxc;
    float *xs = NULL;
    int *dirs = NULL;
    nj_ref arr = 0;
    nj_u4 mark = 0;
    nj_u4 *rowbuf;
    int i, s, ok = 1;

    if (nsub <= 0 || total < 3) return 1;
    if (!g_clip_box(vm, g, &cx, &cy, &cw, &ch)) return 0;
    if (cw <= 0 || ch <= 0) return 1;
    minx = maxx = xy[0];
    miny = maxy = xy[1];
    for (i = 1; i < total; i++) {
        float x = xy[i * 2], y = xy[i * 2 + 1];
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
    }
    if (!isfinite(minx) || !isfinite(miny) ||
        !isfinite(maxx) || !isfinite(maxy)) return 1;
    if (maxx < (float)cx || maxy < (float)cy ||
        minx > (float)(cx + cw) || miny > (float)(cy + ch)) return 1;
    if (minx < (float)cx) minx = (float)cx;
    if (miny < (float)cy) miny = (float)cy;
    if (maxx > (float)(cx + cw)) maxx = (float)(cx + cw);
    if (maxy > (float)(cy + ch)) maxy = (float)(cy + ch);
    bx0 = (int)floorf(minx);
    by0 = (int)floorf(miny);
    bx1 = (int)ceilf(maxx);
    by1 = (int)ceilf(maxy);
    if (bx0 < cx) bx0 = cx;
    if (by0 < cy) by0 = cy;
    if (bx1 > cx + cw) bx1 = cx + cw;
    if (by1 > cy + ch) by1 = cy + ch;
    bw = bx1 - bx0;
    bh = by1 - by0;
    if (bw <= 0 || bh <= 0) return 1;
    maxc = total;
    xs = (float *)nj_host_alloc(vm, (nj_size)((size_t)maxc * sizeof(float)));
    dirs = (int *)nj_host_alloc(vm, (nj_size)((size_t)maxc * sizeof(int)));
    if (!xs || !dirs) {
        if (xs) nj_host_free(vm, xs);
        if (dirs) nj_host_free(vm, dirs);
        return 0;
    }
    mark = nj_root_mark(vm);
    arr = nj_int_array_new(vm, (nj_u4)bw);
    if (!arr) {
        nj_root_release(vm, mark);
        nj_host_free(vm, xs);
        nj_host_free(vm, dirs);
        return 0;
    }
    arr = nj_root(vm, arr);
    rowbuf = (nj_u4 *)nj_array_data(arr);
    for (row = 0; row < bh && ok; row++) {
        float yc = (float)(by0 + row) + 0.5f;
        int nc = 0, k;
        memset(rowbuf, 0, (size_t)bw * sizeof(nj_u4));
        for (s = 0; s < nsub; s++) {
            int n = subs[s].len;
            const float *p = xy + subs[s].start * 2;
            if (n < 2) continue;
            for (i = 0; i < n; i++) {
                int j = (i + 1) % n;
                float x1 = p[i * 2], y1 = p[i * 2 + 1];
                float x2 = p[j * 2], y2 = p[j * 2 + 1];
                if ((y1 > yc) != (y2 > yc)) {
                    float x = x1 + (yc - y1) * (x2 - x1) / (y2 - y1);
                    int q;
                    for (q = nc; q > 0 && xs[q - 1] > x; q--) {
                        xs[q] = xs[q - 1];
                        dirs[q] = dirs[q - 1];
                    }
                    xs[q] = x;
                    dirs[q] = (y2 > y1) ? 1 : -1;
                    if (nc < maxc) nc++;
                }
            }
        }
        {
            int winding = 0, inside = 0;
            for (k = 0; k < nc; k++) {
                int ix0, ix1, xx;
                if (evenodd) {
                    inside = !inside;
                } else {
                    winding += dirs[k];
                    inside = winding != 0;
                }
                if (!inside || k + 1 >= nc) continue;
                ix0 = (int)ceilf(xs[k] - 0.5f);
                ix1 = (int)ceilf(xs[k + 1] - 0.5f);
                if (ix0 < bx0) ix0 = bx0;
                if (ix1 > bx1) ix1 = bx1;
                for (xx = ix0; xx < ix1; xx++) {
                    rowbuf[xx - bx0] = argb;
                }
            }
        }
        {
            nj_value av[8];
            nj_status status;
            av[0].r = arr;
            av[1].i = 0;
            av[2].i = bw;
            av[3].i = bx0;
            av[4].i = by0 + row;
            av[5].i = bw;
            av[6].i = 1;
            av[7].i = 1;
            status = nj_call(vm, g, M2G_GCLASS, "drawRGB",
                             "([IIIIIIIZ)V", av, NULL);
            if (status != NJ_OK || nj_has_exception(vm)) ok = 0;
        }
    }
    nj_root_release(vm, mark);
    nj_host_free(vm, xs);
    nj_host_free(vm, dirs);
    return ok;
}

static int append_subpath(float *all, int *alln, int cap, m2g_pbuf *sp,
                          m2g_subpath *subs, int *nsub, int maxsub, int closed)
{
    if (sp->n <= 0) return 1;
    if (*nsub >= maxsub || *alln + sp->n > cap) return 0;
    memcpy(&all[*alln * 2], sp->xy, (size_t)sp->n * 2u * sizeof(float));
    subs[*nsub].start = *alln;
    subs[*nsub].len = sp->n;
    subs[*nsub].closed = (unsigned char)(closed ? 1 : 0);
    *alln += sp->n;
    (*nsub)++;
    return 1;
}

static int draw_path(nj_vm *vm, nj_ref g, const m2g_path *p,
                     const m2g_matrix *m, const m2g_style *st,
                     float global_alpha)
{
    m2g_pbuf sp;
    m2g_style scaled;
    m2g_style draw_style;
    const m2g_style *dst;
    m2g_subpath *subs = NULL;
    float *all = NULL;
    int alln = 0, nsub = 0, maxsub = 0, usescan = 0;
    int i;
    float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f;
    int have = 0;
    int ok = 1;

    memset(&sp, 0, sizeof(sp));
    if (!p) return 1;
    scaled = *st;
    {
        float det = m->a * m->d - m->b * m->c;
        float s = sqrtf(det < 0.0f ? -det : det);
        if (isfinite(s) && s > 0.0f) scaled.stroke_w = st->stroke_w * s;
    }
    dst = &scaled;
    if (st->fill_on) {
        int multi = 0;
        for (i = 0; i < p->count; i++) {
            if (p->cmd[i].cmd == 'M' || p->cmd[i].cmd == 'm') {
                multi++;
                if (multi > 1) break;
            }
        }
        if (multi > 1 || (multi == 1 && st->fill_evenodd)) {
            int maxpts = p->count * 20 + 16;
            maxsub = p->count + 1;
            all = (float *)nj_host_alloc(vm,
                (nj_size)((size_t)maxpts * 2u * sizeof(float)));
            subs = (m2g_subpath *)nj_host_alloc(vm,
                (nj_size)((size_t)maxsub * sizeof(m2g_subpath)));
            if (all && subs) {
                usescan = 1;
                draw_style = scaled;
                draw_style.fill_on = 0;
                draw_style.stroke_on = 0;
                dst = &draw_style;
            } else {
                if (all) { nj_host_free(vm, all); all = NULL; }
                if (subs) { nj_host_free(vm, subs); subs = NULL; }
            }
        }
    }
    st = &scaled;
    for (i = 0; i < p->count; i++) {
        const m2g_path_cmd *c = &p->cmd[i];
        switch (c->cmd) {
        case 'M':
            if (sp.n > 0) {
                if (usescan &&
                    !append_subpath(all, &alln, p->count * 20 + 16, &sp,
                                    subs, &nsub, maxsub, 0)) {
                    ok = 0;
                    break;
                }
                if (!flush_subpath(vm, g, &sp, 0, dst, global_alpha)) {
                    ok = 0;
                    break;
                }
            }
            cx = c->p[0]; cy = c->p[1];
            sx = cx; sy = cy; have = 1;
            if (!pbuf_point(vm, &sp, m, cx, cy)) ok = 0;
            break;
        case 'L':
            if (!have) break;
            if (sp.n == 0 && !pbuf_point(vm, &sp, m, cx, cy)) { ok = 0; break; }
            cx = c->p[0]; cy = c->p[1];
            if (!pbuf_point(vm, &sp, m, cx, cy)) ok = 0;
            break;
        case 'Q':
            if (!have) break;
            if (sp.n == 0 && !pbuf_point(vm, &sp, m, cx, cy)) { ok = 0; break; }
            {
                float qx = c->p[0], qy = c->p[1];
                float ex = c->p[2], ey = c->p[3];
                float ox = cx, oy = cy;
                int k;
                for (k = 1; k <= 8 && ok; k++) {
                    float t = (float)k / 8.0f, mt = 1.0f - t;
                    float x = mt * mt * ox + 2.0f * mt * t * qx + t * t * ex;
                    float y = mt * mt * oy + 2.0f * mt * t * qy + t * t * ey;
                    ok = pbuf_point(vm, &sp, m, x, y);
                }
                cx = ex; cy = ey;
            }
            break;
        case 'C':
            if (!have) break;
            if (sp.n == 0 && !pbuf_point(vm, &sp, m, cx, cy)) { ok = 0; break; }
            {
                float x1 = c->p[0], y1 = c->p[1];
                float x2 = c->p[2], y2 = c->p[3];
                float ex = c->p[4], ey = c->p[5];
                float ox = cx, oy = cy;
                int k;
                for (k = 1; k <= 12 && ok; k++) {
                    float t = (float)k / 12.0f, mt = 1.0f - t;
                    float a = mt * mt * mt;
                    float b = 3.0f * mt * mt * t;
                    float cc = 3.0f * mt * t * t;
                    float d = t * t * t;
                    float x = a * ox + b * x1 + cc * x2 + d * ex;
                    float y = a * oy + b * y1 + cc * y2 + d * ey;
                    ok = pbuf_point(vm, &sp, m, x, y);
                }
                cx = ex; cy = ey;
            }
            break;
        case 'Z':
            if (!have) break;
            if (sp.n > 0) {
                if (usescan &&
                    !append_subpath(all, &alln, p->count * 20 + 16, &sp,
                                    subs, &nsub, maxsub, 1)) {
                    ok = 0;
                    break;
                }
                if (!flush_subpath(vm, g, &sp, 1, dst, global_alpha)) ok = 0;
            }
            cx = sx; cy = sy;
            break;
        default:
            break;
        }
        if (!ok) break;
    }
    if (ok && sp.n > 0) {
        if (usescan &&
            !append_subpath(all, &alln, p->count * 20 + 16, &sp,
                            subs, &nsub, maxsub, 0)) {
            ok = 0;
        }
        if (ok && !flush_subpath(vm, g, &sp, 0, dst, global_alpha)) ok = 0;
    }
    if (usescan && ok && nsub > 0) {
        int a = style_alpha_byte(st, global_alpha, st->fill_op);
        if (a > 0) {
            nj_u4 argb = ((nj_u4)a << 24) |
                         ((nj_u4)st->fr << 16) |
                         ((nj_u4)st->fg << 8) |
                         (nj_u4)st->fb;
            if (!scanline_fill(vm, g, all, subs, nsub, st->fill_evenodd,
                               argb, alln)) {
                ok = 0;
            }
        }
        for (i = 0; i < nsub && ok; i++) {
            if (!stroke_points(vm, g, all + subs[i].start * 2,
                               subs[i].len, subs[i].closed, st,
                               global_alpha)) {
                ok = 0;
            }
        }
    }
    if (sp.xy) nj_host_free(vm, sp.xy);
    if (all) nj_host_free(vm, all);
    if (subs) nj_host_free(vm, subs);
    return ok;
}

static void path_payload_free(nj_vm *vm, m2g_path *p)
{
    if (p && p->cmd) {
        nj_host_free(vm, p->cmd);
        p->cmd = NULL;
        p->count = p->cap = 0;
    }
}

static int draw_path_str(nj_vm *vm, nj_ref g, const char *d, const m2g_matrix *m,
                         const m2g_style *st, float alpha)
{
    m2g_path *p;
    int ok;
    if (!d || !*d) return 1;
    p = m2g_path_new_from_d(vm, d);
    if (!p) return 0;
    ok = draw_path(vm, g, p, m, st, alpha);
    path_payload_free(vm, p);
    nj_host_free(vm, p);
    return ok;
}

static int draw_rect_shape(nj_vm *vm, nj_ref g, const m2g_node *n,
                           const m2g_matrix *m, const m2g_style *st, float alpha,
                           float vw, float vh)
{
    float x = attr_coord(n, "x", vw, 0.0f);
    float y = attr_coord(n, "y", vh, 0.0f);
    float w = attr_len(n, "width", vw, 0.0f);
    float h = attr_len(n, "height", vh, 0.0f);
    float rx = attr_len(n, "rx", vw, 0.0f);
    float ry = attr_len(n, "ry", vh, 0.0f);
    m2g_path p;
    int ok = 1;
    if (!(w > 0.0f) || !(h > 0.0f)) return 1;
    if (rx < 0.0f) rx = 0.0f;
    if (ry < 0.0f) ry = 0.0f;
    if (rx <= 0.0f) rx = ry;
    if (ry <= 0.0f) ry = rx;
    if (rx > w * 0.5f) rx = w * 0.5f;
    if (ry > h * 0.5f) ry = h * 0.5f;
    memset(&p, 0, sizeof(p));
    if (rx <= 0.0f || ry <= 0.0f) {
        m2g_path_add(vm, &p, 'M', x, y, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'L', x + w, y, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'L', x + w, y + h, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'L', x, y + h, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'Z', 0, 0, 0, 0, 0, 0, 0);
    } else {
        m2g_path_add(vm, &p, 'M', x + rx, y, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'L', x + w - rx, y, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'Q', x + w, y, x + w, y + ry, 0, 0, 4);
        m2g_path_add(vm, &p, 'L', x + w, y + h - ry, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'Q', x + w, y + h, x + w - rx, y + h, 0, 0, 4);
        m2g_path_add(vm, &p, 'L', x + rx, y + h, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'Q', x, y + h, x, y + h - ry, 0, 0, 4);
        m2g_path_add(vm, &p, 'L', x, y + ry, 0, 0, 0, 0, 2);
        m2g_path_add(vm, &p, 'Q', x, y, x + rx, y, 0, 0, 4);
        m2g_path_add(vm, &p, 'Z', 0, 0, 0, 0, 0, 0, 0);
    }
    ok = draw_path(vm, g, &p, m, st, alpha);
    path_payload_free(vm, &p);
    return ok;
}

static int draw_ellipse_shape(nj_vm *vm, nj_ref g, const m2g_node *n,
                              int circle, const m2g_matrix *m,
                              const m2g_style *st, float alpha,
                              float vw, float vh)
{
    float cx = attr_coord(n, "cx", vw, 0.0f);
    float cy = attr_coord(n, "cy", vh, 0.0f);
    float rx = circle ? attr_len(n, "r", vw, 0.0f)
                      : attr_len(n, "rx", vw, 0.0f);
    float ry = circle ? rx : attr_len(n, "ry", vh, 0.0f);
    float k = 0.5522847498f;
    m2g_path p;
    int ok;
    if (!(rx > 0.0f) || !(ry > 0.0f)) return 1;
    memset(&p, 0, sizeof(p));
    m2g_path_add(vm, &p, 'M', cx + rx, cy, 0, 0, 0, 0, 2);
    m2g_path_add(vm, &p, 'C', cx + rx, cy + k * ry,
                 cx + k * rx, cy + ry, cx, cy + ry, 6);
    m2g_path_add(vm, &p, 'C', cx - k * rx, cy + ry,
                 cx - rx, cy + k * ry, cx - rx, cy, 6);
    m2g_path_add(vm, &p, 'C', cx - rx, cy - k * ry,
                 cx - k * rx, cy - ry, cx, cy - ry, 6);
    m2g_path_add(vm, &p, 'C', cx + k * rx, cy - ry,
                 cx + rx, cy - k * ry, cx + rx, cy, 6);
    m2g_path_add(vm, &p, 'Z', 0, 0, 0, 0, 0, 0, 0);
    ok = draw_path(vm, g, &p, m, st, alpha);
    path_payload_free(vm, &p);
    return ok;
}

static int draw_points_shape(nj_vm *vm, nj_ref g, const m2g_node *n, int close,
                             const m2g_matrix *m, const m2g_style *st, float alpha)
{
    const char *pts = m2g_node_attr((m2g_node *)n, "points");
    float vals[M2G_MAX_POINTS];
    int nv, i;
    m2g_path p;
    int ok;
    if (!pts) return 1;
    nv = m2g_parse_float_list(pts, vals, M2G_MAX_POINTS);
    if (nv < 4) return 1;
    memset(&p, 0, sizeof(p));
    m2g_path_add(vm, &p, 'M', vals[0], vals[1], 0, 0, 0, 0, 2);
    for (i = 2; i + 1 < nv; i += 2)
        m2g_path_add(vm, &p, 'L', vals[i], vals[i + 1], 0, 0, 0, 0, 2);
    if (close) m2g_path_add(vm, &p, 'Z', 0, 0, 0, 0, 0, 0, 0);
    ok = draw_path(vm, g, &p, m, st, alpha);
    path_payload_free(vm, &p);
    return ok;
}

static int draw_line_shape(nj_vm *vm, nj_ref g, const m2g_node *n,
                           const m2g_matrix *m, const m2g_style *st, float alpha,
                           float vw, float vh)
{
    float x1 = attr_coord(n, "x1", vw, 0.0f), y1 = attr_coord(n, "y1", vh, 0.0f);
    float x2 = attr_coord(n, "x2", vw, 0.0f), y2 = attr_coord(n, "y2", vh, 0.0f);
    m2g_path p;
    int ok;
    memset(&p, 0, sizeof(p));
    m2g_path_add(vm, &p, 'M', x1, y1, 0, 0, 0, 0, 2);
    m2g_path_add(vm, &p, 'L', x2, y2, 0, 0, 0, 0, 2);
    ok = draw_path(vm, g, &p, m, st, alpha);
    path_payload_free(vm, &p);
    return ok;
}

static int xstarts(const char *s, const char *prefix)
{
    while (*prefix) {
        if (!*s || *s != *prefix) return 0;
        s++; prefix++;
    }
    return 1;
}

static const char *xskipws(const char *s)
{
    while (s && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) s++;
    return s ? s : "";
}

/* Build the placement matrix mapping source image pixels to the current
 * user coordinate system, honouring preserveAspectRatio. */
static void image_place_matrix(const char *par, float x, float y,
                               float w, float h, float sw, float sh,
                               m2g_matrix *out)
{
    int ax = 1, ay = 1, slice = 0, none = 0;
    float sx, sy, dx = 0.0f, dy = 0.0f;
    const char *p = xskipws(par);
    if (!p[0]) p = "xMidYMid meet";
    if (xstarts(p, "defer")) p = xskipws(p + 5);
    if (xstarts(p, "none")) {
        none = 1;
        p += 4;
    } else {
        if (xstarts(p, "xMin")) ax = 0;
        else if (xstarts(p, "xMax")) ax = 2;
        else ax = 1;
        if (p[0] == 'x') {
            p++;
            if (xstarts(p, "Min")) { ax = 0; p += 3; }
            else if (xstarts(p, "Mid")) { ax = 1; p += 3; }
            else if (xstarts(p, "Max")) { ax = 2; p += 3; }
        }
        if (p[0] == 'Y') {
            p++;
            if (xstarts(p, "Min")) { ay = 0; p += 3; }
            else if (xstarts(p, "Mid")) { ay = 1; p += 3; }
            else if (xstarts(p, "Max")) { ay = 2; p += 3; }
        }
        p = xskipws(p);
        if (xstarts(p, "slice")) slice = 1;
    }
    if (none) {
        sx = w / sw;
        sy = h / sh;
    } else {
        float fx = w / sw, fy = h / sh;
        sx = sy = slice ? (fx > fy ? fx : fy) : (fx < fy ? fx : fy);
        dx = ax == 0 ? 0.0f : ax == 2 ? w - sw * sx : (w - sw * sx) * 0.5f;
        dy = ay == 0 ? 0.0f : ay == 2 ? h - sh * sy : (h - sh * sy) * 0.5f;
    }
    m2g_mat_ident(out);
    m2g_mat_translate(out, x + dx, y + dy);
    m2g_mat_scale(out, sx, sy);
}

static int image_decode_pixels(nj_vm *vm, m2g_res *r)
{
    nj_u4 mark;
    nj_ref bytes, image;
    nj_value av[3], rv;
    nj_status st;
    int w = 0, h = 0;
    nj_u4 *src, *dst;
    nj_size count;
    if (!vm || !r) return 0;
    if (r->decoded) return r->decode_ok;
    r->decoded = 1;
    r->decode_ok = 0;
    if (!r->complete || !r->data || r->len == 0) return 0;
    mark = nj_root_mark(vm);
    bytes = nj_byte_array_new(vm, r->len);
    if (!bytes) { nj_root_release(vm, mark); return 0; }
    memcpy(nj_array_data(bytes), r->data, r->len);
    bytes = nj_root(vm, bytes);
    av[0].r = bytes; av[1].i = 0; av[2].i = (nj_s4)r->len;
    rv.r = NULL;
    st = nj_call_static(vm, "javax/microedition/lcdui/Image", "createImage",
                        "([BII)Ljavax/microedition/lcdui/Image;", av, &rv);
    if (st != NJ_OK || !rv.r || nj_has_exception(vm)) {
        if (nj_has_exception(vm)) nj_clear_exception(vm);
        nj_root_release(vm, mark);
        return 0;
    }
    image = nj_root(vm, rv.r);
    if (nj_midp_image_size(vm, image, &w, &h) != 1 || w <= 0 || h <= 0) {
        nj_root_release(vm, mark);
        return 0;
    }
    src = nj_midp_image_pixels(vm, image);
    if (!src) { nj_root_release(vm, mark); return 0; }
    count = (nj_size)w * (nj_size)h;
    if (count > (nj_size)0x7fffffffu / sizeof(nj_u4)) {
        nj_root_release(vm, mark);
        return 0;
    }
    dst = (nj_u4 *)nj_host_alloc(vm, count * (nj_size)sizeof(nj_u4));
    if (!dst) { nj_root_release(vm, mark); return 0; }
    memcpy(dst, src, count * (nj_size)sizeof(nj_u4));
    r->pixels = dst;
    r->pw = w;
    r->ph = h;
    r->decode_ok = 1;
    nj_root_release(vm, mark);
    return 1;
}

static int get_int_method(nj_vm *vm, nj_ref g, const char *name, nj_s4 *out);

static int draw_image_shape(nj_vm *vm, nj_ref g, const m2g_image *img,
                            m2g_node *n, const m2g_matrix *m,
                            const m2g_style *st, float alpha,
                            float vw, float vh)
{
    const char *href = m2g_node_attr(n, "xlink:href");
    m2g_res *r;
    m2g_matrix local, total, inv;
    float x, y, w, h, minx, miny, maxx, maxy, det;
    nj_s4 cx = 0, cy = 0, cw = 0, ch = 0;
    int bx0, by0, bx1, by1, dw, dh, a;
    nj_u4 mark;
    nj_ref arr;
    nj_u4 *out;
    nj_value av[8];
    nj_status status;
    if (!img) return 1;
    if (!href) href = m2g_node_attr(n, "href");
    if (!href || !*href || href[0] == '#') return 1;
    r = m2g_image_lookup_res(vm, (m2g_image *)img, href);
    if (!r || !image_decode_pixels(vm, r)) return 1;
    x = attr_coord(n, "x", vw, 0.0f);
    y = attr_coord(n, "y", vh, 0.0f);
    w = attr_len(n, "width", vw, 0.0f);
    h = attr_len(n, "height", vh, 0.0f);
    if (!(w > 0.0f) || !(h > 0.0f)) return 1;
    image_place_matrix(m2g_node_attr(n, "preserveAspectRatio"),
                       x, y, w, h, (float)r->pw, (float)r->ph, &local);
    total = *m;
    m2g_mat_mul(&total, &local);
    det = total.a * total.d - total.b * total.c;
    if (det > -1e-12f && det < 1e-12f) return 1;
    m2g_mat_apply(&total, 0.0f, 0.0f, &minx, &miny);
    maxx = minx; maxy = miny;
    {
        static const float corner_x[4] = {0.0f, 1.0f, 1.0f, 0.0f};
        static const float corner_y[4] = {0.0f, 0.0f, 1.0f, 1.0f};
        int i;
        for (i = 0; i < 4; i++) {
            float fx, fy;
            m2g_mat_apply(&total, (float)r->pw * corner_x[i],
                          (float)r->ph * corner_y[i], &fx, &fy);
            if (fx < minx) minx = fx;
            if (fy < miny) miny = fy;
            if (fx > maxx) maxx = fx;
            if (fy > maxy) maxy = fy;
        }
    }
    if (get_int_method(vm, g, "getClipX", &cx) &&
        get_int_method(vm, g, "getClipY", &cy) &&
        get_int_method(vm, g, "getClipWidth", &cw) &&
        get_int_method(vm, g, "getClipHeight", &ch)) {
        bx0 = (int)floorf(minx);
        by0 = (int)floorf(miny);
        bx1 = (int)ceilf(maxx);
        by1 = (int)ceilf(maxy);
        if (bx0 < cx) bx0 = cx;
        if (by0 < cy) by0 = cy;
        if (bx1 > cx + cw) bx1 = cx + cw;
        if (by1 > cy + ch) by1 = cy + ch;
    } else {
        return 1;
    }
    if (bx1 <= bx0 || by1 <= by0) return 1;
    dw = bx1 - bx0;
    dh = by1 - by0;
    if ((nj_size)dw > 0x7fffffffu / (nj_size)dh) return 1;
    inv.a = total.d / det;
    inv.b = -total.b / det;
    inv.c = -total.c / det;
    inv.d = total.a / det;
    inv.e = (total.c * total.f - total.d * total.e) / det;
    inv.f = (total.b * total.e - total.a * total.f) / det;
    a = clamp_int(alpha * st->group_alpha * 255.0f, 0, 255);
    if (a <= 0) return 1;
    mark = nj_root_mark(vm);
    arr = nj_int_array_new(vm, (nj_u4)(dw * dh));
    if (!arr) { nj_root_release(vm, mark); return 0; }
    arr = nj_root(vm, arr);
    out = (nj_u4 *)nj_array_data(arr);
    {
        int ix, iy;
        for (iy = 0; iy < dh; iy++) {
            for (ix = 0; ix < dw; ix++) {
                float fx = (float)(bx0 + ix) + 0.5f;
                float fy = (float)(by0 + iy) + 0.5f;
                float sx = inv.a * fx + inv.c * fy + inv.e;
                float sy = inv.b * fx + inv.d * fy + inv.f;
                nj_u4 px = 0;
                if (sx >= 0.0f && sy >= 0.0f && sx < (float)r->pw && sy < (float)r->ph) {
                    nj_u4 src = r->pixels[(int)sy * r->pw + (int)sx];
                    unsigned srca = (src >> 24) & 255u;
                    unsigned oa = (srca * (unsigned)a + 127u) / 255u;
                    px = (oa << 24) | (src & 0x00ffffffu);
                }
                out[iy * dw + ix] = px;
            }
        }
    }
    av[0].r = arr; av[1].i = 0; av[2].i = dw;
    av[3].i = bx0; av[4].i = by0; av[5].i = dw; av[6].i = dh; av[7].i = 1;
    status = nj_call(vm, g, M2G_GCLASS, "drawRGB", "([IIIIIIIZ)V", av, NULL);
    nj_root_release(vm, mark);
    return status == NJ_OK && !nj_has_exception(vm);
}

static int draw_text_shape(nj_vm *vm, nj_ref g, const m2g_node *n,
                           const m2g_matrix *m, const m2g_style *st, float alpha,
                           float vw, float vh)
{
    const char *txt = n->text;
    float x, y, ox, oy, width = 0.0f, scale;
    int a;
    nj_ref js, font = 0;
    nj_u4 mark;
    nj_value args[3], rv;
    nj_status status;
    if (!txt || !*txt || !st->fill_on || st->invisible) return 1;
    a = style_alpha_byte(st, alpha, st->fill_op);
    if (a <= 0) return 1;
    x = attr_coord(n, "x", vw, 0.0f);
    y = attr_coord(n, "y", vh, 0.0f);
    if (!g_set_color_alpha(vm, g, st->fr, st->fg, st->fb, a)) return 0;
    js = nj_string_new(vm, txt);
    if (!js) return 0;
    mark = nj_root_mark(vm);
    js = nj_root(vm, js);
    {
        int size = st->font_size > 15.0f ? 16 :
                   (st->font_size > 10.0f ? 0 : 8);
        int style = (st->font_bold ? 1 : 0) | (st->font_italic ? 2 : 0);
        nj_value fa[3];
        memset(&rv, 0, sizeof(rv));
        fa[0].i = 0; fa[1].i = style; fa[2].i = size;
        if (nj_call_static(vm, "javax/microedition/lcdui/Font", "getFont",
                           "(III)Ljavax/microedition/lcdui/Font;",
                           fa, &rv) == NJ_OK && rv.r &&
            !nj_has_exception(vm)) {
            font = nj_root(vm, rv.r);
            args[0].r = font;
            if (nj_call(vm, g, M2G_GCLASS, "setFont",
                        "(Ljavax/microedition/lcdui/Font;)V", args, NULL) == NJ_OK &&
                !nj_has_exception(vm)) {
                memset(&rv, 0, sizeof(rv));
                args[0].r = js;
                if (nj_call(vm, font, "javax/microedition/lcdui/Font",
                            "stringWidth", "(Ljava/lang/String;)I",
                            args, &rv) == NJ_OK && !nj_has_exception(vm)) {
                    width = (float)rv.i;
                }
            }
        }
    }
    scale = sqrtf(m->a * m->a + m->b * m->b);
    if (font && width > 0.0f && scale > 1.0e-6f) {
        if (st->text_anchor == 1) x -= width / (2.0f * scale);
        else if (st->text_anchor == 2) x -= width / scale;
    }
    m2g_mat_apply(m, x, y, &ox, &oy);
    args[0].r = js;
    args[1].i = coord_int(ox);
    args[2].i = coord_int(oy);
    status = nj_call(vm, g, M2G_GCLASS, "drawString",
                     "(Ljava/lang/String;II)V", args, NULL);
    nj_root_release(vm, mark);
    return status == NJ_OK && !nj_has_exception(vm);
}

static int draw_node(nj_vm *vm, nj_ref g, const m2g_image *img,
                     m2g_node *n, const m2g_matrix *parent_m,
                     const m2g_style *parent_style, float alpha,
                     int depth, float vw, float vh);

static int draw_children(nj_vm *vm, nj_ref g, const m2g_image *img,
                         m2g_node *n, const m2g_matrix *m,
                         const m2g_style *st, float alpha, int depth,
                         float vw, float vh)
{
    m2g_node *c;
    for (c = n->first; c; c = c->next) {
        if (!draw_node(vm, g, img, c, m, st, alpha, depth + 1, vw, vh))
            return 0;
    }
    return 1;
}

static int draw_node(nj_vm *vm, nj_ref g, const m2g_image *img,
                     m2g_node *n, const m2g_matrix *parent_m,
                     const m2g_style *parent_style, float alpha,
                     int depth, float vw, float vh)
{
    m2g_style st;
    m2g_matrix m = *parent_m;
    const char *tr;
    const char *name;
    int ok = 1;

    if (!n || depth > M2G_MAX_DEPTH) return 1;
    name = n->name ? n->name : "";
    if (xeq(name, "#document")) return draw_children(vm, g, img, n, parent_m,
                                                      parent_style, alpha,
                                                      depth, vw, vh);
    if (xeq(name, "defs") || xeq(name, "title") || xeq(name, "desc") ||
        xeq(name, "metadata") || xeq(name, "style") ||
        xeq(name, "linearGradient") || xeq(name, "radialGradient") ||
        xeq(name, "stop") || xeq(name, "filter"))
        return 1;
    style_apply(n, parent_style, &st, vw, vh);
    if (st.display_none) return 1;
    tr = m2g_node_attr(n, "transform");
    if (tr && *tr) {
        m2g_matrix t;
        if (m2g_mat_parse(tr, &t)) m2g_mat_mul(&m, &t);
    }
    if (xeq(name, "svg") || xeq(name, "g") || xeq(name, "a") ||
        xeq(name, "switch")) {
        if (xeq(name, "svg") && n != m2g_doc_root(img->doc)) {
            float x = attr_coord(n, "x", vw, 0.0f);
            float y = attr_coord(n, "y", vh, 0.0f);
            float nvw, nvh;
            const char *vbs = m2g_node_attr(n, "viewBox");
            m2g_mat_translate(&m, x, y);
            nvw = attr_len(n, "width", vw, vw);
            nvh = attr_len(n, "height", vh, vh);
            if (!vbs) vbs = m2g_node_attr(n, "viewbox");
            if (vbs) {
                float vb[4];
                if (m2g_parse_float_list(vbs, vb, 4) == 4) {
                    m2g_matrix vm;
                    m2g_view_matrix(vb, nvw, nvh,
                                    m2g_node_attr(n, "preserveAspectRatio"),
                                    &vm);
                    m2g_mat_mul(&m, &vm);
                }
            }
            vw = nvw;
            vh = nvh;
        }
        ok = draw_children(vm, g, img, n, &m, &st, alpha, depth, vw, vh);
        return ok;
    }
    if (xeq(name, "use")) {
        const char *href = m2g_node_attr(n, "xlink:href");
        float x = attr_coord(n, "x", vw, 0.0f);
        float y = attr_coord(n, "y", vh, 0.0f);
        m2g_node *tgt;
        m2g_matrix um = m;
        if (!href) href = m2g_node_attr(n, "href");
        if (!href || href[0] != '#') return 1;
        tgt = m2g_doc_get_element_by_id(img->doc, href + 1);
        if (!tgt || tgt == n) return 1;
        m2g_mat_translate(&um, x, y);
        return draw_node(vm, g, img, tgt, &um, &st, alpha, depth + 1, vw, vh);
    }
    if (st.invisible) {
        /* visibility inherits, but a descendant may set visible; recurse. */
        if (xeq(name, "rect") || xeq(name, "circle") || xeq(name, "ellipse") ||
            xeq(name, "line") || xeq(name, "polyline") || xeq(name, "polygon") ||
            xeq(name, "path") || xeq(name, "text"))
            return 1;
        return draw_children(vm, g, img, n, &m, &st, alpha, depth, vw, vh);
    }
    if (xeq(name, "rect")) {
        ok = draw_rect_shape(vm, g, n, &m, &st, alpha, vw, vh);
    } else if (xeq(name, "circle")) {
        ok = draw_ellipse_shape(vm, g, n, 1, &m, &st, alpha, vw, vh);
    } else if (xeq(name, "ellipse")) {
        ok = draw_ellipse_shape(vm, g, n, 0, &m, &st, alpha, vw, vh);
    } else if (xeq(name, "line")) {
        ok = draw_line_shape(vm, g, n, &m, &st, alpha, vw, vh);
    } else if (xeq(name, "polyline")) {
        ok = draw_points_shape(vm, g, n, 0, &m, &st, alpha);
    } else if (xeq(name, "polygon")) {
        ok = draw_points_shape(vm, g, n, 1, &m, &st, alpha);
    } else if (xeq(name, "path")) {
        const char *d = m2g_node_attr(n, "d");
        ok = draw_path_str(vm, g, d, &m, &st, alpha);
    } else if (xeq(name, "text")) {
        ok = draw_text_shape(vm, g, n, &m, &st, alpha, vw, vh);
        if (ok) ok = draw_children(vm, g, img, n, &m, &st, alpha, depth,
                                   vw, vh);
    } else if (xeq(name, "image")) {
        ok = draw_image_shape(vm, g, img, n, &m, &st, alpha, vw, vh);
    } else {
        /* Unknown SVG container: traverse children so simple groupings still
         * draw. */
        ok = draw_children(vm, g, img, n, &m, &st, alpha, depth, vw, vh);
    }
    return ok;
}

static int get_int_method(nj_vm *vm, nj_ref g, const char *name, nj_s4 *out);

static int get_int_method(nj_vm *vm, nj_ref g, const char *name, nj_s4 *out)
{
    nj_value r;
    nj_status st;
    r.i = 0;
    st = nj_call(vm, g, M2G_GCLASS, name, "()I", NULL, &r);
    if (st != NJ_OK || nj_has_exception(vm)) return 0;
    *out = r.i;
    return 1;
}

int m2g_render_image(nj_vm *vm, m2g_image *img, nj_ref graphics,
                     int x, int y, float alpha)
{
    m2g_doc *d;
    m2g_node *root;
    m2g_matrix view, total;
    m2g_style st;
    nj_s4 clipx = 0, clipy = 0, clipw = 0, cliph = 0;
    int have_clip = 0;
    int vw, vh;
    int cx = x, cy = y, cw, ch;
    int ok;

    if (!vm || !img || !img->doc || !graphics) return 1;
    d = img->doc;
    root = d->root_elem;
    m2g_anim_update(vm, d, d->current_time);
    if (!root) return 1;
    if (alpha <= 0.0f) return 1;
    if (alpha > 1.0f) alpha = 1.0f;
    vw = img->width > 0 ? img->width : d->width;
    vh = img->height > 0 ? img->height : d->height;
    if (vw <= 0 || vh <= 0) return 1;

    have_clip = get_int_method(vm, graphics, "getClipX", &clipx) &&
                get_int_method(vm, graphics, "getClipY", &clipy) &&
                get_int_method(vm, graphics, "getClipWidth", &clipw) &&
                get_int_method(vm, graphics, "getClipHeight", &cliph);
    if (nj_has_exception(vm)) return 0;
    cx = x;
    cy = y;
    cw = vw;
    ch = vh;
    if (have_clip) {
        int x2 = x + vw, y2 = y + vh;
        int ox = clipx, oy = clipy;
        int ox2 = clipx + clipw, oy2 = clipy + cliph;
        if (ox > cx) cx = ox;
        if (oy > cy) cy = oy;
        if (ox2 < x2) x2 = ox2;
        if (oy2 < y2) y2 = oy2;
        cw = x2 - cx;
        ch = y2 - cy;
        if (cw <= 0 || ch <= 0) return 1;
    }
    {
        nj_value a[4];
        a[0].i = cx; a[1].i = cy; a[2].i = cw; a[3].i = ch;
        if (nj_call(vm, graphics, M2G_GCLASS, "setClip", "(IIII)V", a, NULL)
                != NJ_OK || nj_has_exception(vm))
            return 0;
    }

    m2g_doc_view_matrix(d, (float)vw, (float)vh, &view);
    m2g_mat_ident(&total);
    m2g_mat_translate(&total, (float)x, (float)y);
    m2g_mat_mul(&total, &view);
    style_init(&st);
    ok = draw_node(vm, graphics, img, root, &total, &st, alpha, 0,
                   (float)vw, (float)vh);
    if (have_clip) {
        nj_value a[4];
        a[0].i = clipx; a[1].i = clipy; a[2].i = clipw; a[3].i = cliph;
        (void)nj_call(vm, graphics, M2G_GCLASS, "setClip", "(IIII)V", a, NULL);
        if (nj_has_exception(vm)) ok = 0;
    }
    return ok;
}
