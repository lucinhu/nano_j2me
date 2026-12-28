/*
 * nano_j2me - src/midp/nj_m2g_svg.c
 *
 * XML parser, DOM tree and SVG Tiny renderer for javax.microedition.m2g.
 * The Java-facing native methods are in nj_lib_m2g.c; this file deliberately
 * has no Java class table so it can be reused and tested independently.
 */
#include "nj_m2g.h"
#include <math.h>

/* ------------------------------------------------------------------ */
/* Small string / allocation helpers (no libc dependency)              */
/* ------------------------------------------------------------------ */

static size_t xslen(const char *s)
{
    size_t n = 0;
    if (s) while (s[n]) n++;
    return n;
}

static int xseq_n(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        if ((unsigned char)a[i] != (unsigned char)b[i])
            return 0;
    return 1;
}

static int xseq(const char *a, const char *b)
{
    size_t n;
    if (!a || !b) return 0;
    n = xslen(a);
    if (n != xslen(b)) return 0;
    return xseq_n(a, b, n);
}

static void xcopy(char *d, const char *s, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) d[i] = s[i];
}

static char *xdup_n(nj_vm *vm, const char *s, size_t n)
{
    char *p;
    if (!vm || !s) return NULL;
    p = (char *)nj_host_alloc(vm, (nj_size)(n + 1u));
    if (!p) return NULL;
    xcopy(p, s, n);
    p[n] = 0;
    return p;
}

char *m2g_strdup_n(nj_vm *vm, const char *s, size_t n)
{
    return xdup_n(vm, s, n);
}

char *m2g_strdup(nj_vm *vm, const char *s)
{
    return s ? xdup_n(vm, s, xslen(s)) : NULL;
}

typedef struct xbuf {
    nj_vm *vm;
    char *s;
    size_t len;
    size_t cap;
    int bad;
} xbuf;

static void xb_reset(xbuf *b, nj_vm *vm)
{
    b->vm = vm;
    b->s = NULL;
    b->len = 0;
    b->cap = 0;
    b->bad = 0;
}

static int xb_reserve(xbuf *b, size_t extra)
{
    size_t want;
    size_t cap;
    char *ns;
    if (b->bad) return 0;
    if (extra > (size_t)-1 - b->len - 1u) { b->bad = 1; return 0; }
    want = b->len + extra + 1u;
    if (want <= b->cap) return 1;
    cap = b->cap ? b->cap : 32u;
    while (cap < want) cap *= 2u;
    ns = (char *)nj_host_alloc(b->vm, (nj_size)cap);
    if (!ns) { b->bad = 1; return 0; }
    if (b->s) {
        xcopy(ns, b->s, b->len);
        nj_host_free(b->vm, b->s);
    }
    b->s = ns;
    b->cap = cap;
    return 1;
}

static void xb_putc(xbuf *b, char c)
{
    if (!xb_reserve(b, 1u)) return;
    b->s[b->len++] = c;
    b->s[b->len] = 0;
}

static void xb_putn(xbuf *b, const char *s, size_t n)
{
    if (!xb_reserve(b, n)) return;
    xcopy(b->s + b->len, s, n);
    b->len += n;
    b->s[b->len] = 0;
}

static void xb_put_cp(xbuf *b, unsigned long cp)
{
    if (cp < 0x80ul) {
        xb_putc(b, (char)cp);
    } else if (cp < 0x800ul) {
        xb_putc(b, (char)(0xC0ul | (cp >> 6)));
        xb_putc(b, (char)(0x80ul | (cp & 0x3Ful)));
    } else if (cp < 0x10000ul) {
        xb_putc(b, (char)(0xE0ul | (cp >> 12)));
        xb_putc(b, (char)(0x80ul | ((cp >> 6) & 0x3Ful)));
        xb_putc(b, (char)(0x80ul | (cp & 0x3Ful)));
    } else {
        xb_putc(b, (char)(0xF0ul | (cp >> 18)));
        xb_putc(b, (char)(0x80ul | ((cp >> 12) & 0x3Ful)));
        xb_putc(b, (char)(0x80ul | ((cp >> 6) & 0x3Ful)));
        xb_putc(b, (char)(0x80ul | (cp & 0x3Ful)));
    }
}

static char *xb_take(xbuf *b)
{
    if (b->bad) {
        if (b->s) nj_host_free(b->vm, b->s);
        b->s = NULL;
        b->len = b->cap = 0;
        return NULL;
    }
    if (!b->s) {
        if (!xb_reserve(b, 1u)) {
            if (b->s) nj_host_free(b->vm, b->s);
            b->s = NULL;
            b->len = b->cap = 0;
            return NULL;
        }
        b->s[0] = 0;
    }
    b->len = b->cap = 0;
    return b->s;
}

static int xml_char_ok(unsigned long cp)
{
    return cp == 0x9ul || cp == 0xAul || cp == 0xDul ||
           (cp >= 0x20ul && cp <= 0xD7FFul) ||
           (cp >= 0xE000ul && cp <= 0xFFFDul) ||
           (cp >= 0x10000ul && cp <= 0x10FFFFul);
}

/* Strict UTF-8 plus the XML 1.0 Char production (sans BOM). */
static int utf8_valid(const unsigned char *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        unsigned char c = s[i];
        unsigned long cp;
        size_t need;
        if (c < 0x80) {
            cp = c;
            need = 0;
        } else if (c >= 0xC2 && c <= 0xDF) {
            cp = (unsigned long)(c & 0x1Fu);
            need = 1;
        } else if (c >= 0xE0 && c <= 0xEF) {
            cp = (unsigned long)(c & 0x0Fu);
            need = 2;
        } else if (c >= 0xF0 && c <= 0xF4) {
            cp = (unsigned long)(c & 0x07u);
            need = 3;
        } else {
            return 0;
        }
        if (i + need >= n) return 0;
        {
            size_t k;
            for (k = 1; k <= need; k++) {
                if ((s[i + k] & 0xC0u) != 0x80u) return 0;
                cp = (cp << 6) | (unsigned long)(s[i + k] & 0x3Fu);
            }
        }
        if (need == 2 && (cp < 0x800ul ||
                          (cp >= 0xD800ul && cp <= 0xDFFFul)))
            return 0;
        if (need == 3 && (cp < 0x10000ul || cp > 0x10FFFFul))
            return 0;
        if (!xml_char_ok(cp)) return 0;
        i += need + 1;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Numeric parsing                                                     */
/* ------------------------------------------------------------------ */

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f';
}

static int is_digit(char c) { return c >= '0' && c <= '9'; }

static int is_alpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* Parse a float at *s, accepting the numeric part of SVG lengths and
 * units.  Returns 1 and advances past the number and any unit suffix. */
static int parse_f_advance(const char **ps, float *out, int allow_unit)
{
    const char *s = *ps;
    int neg = 0, digits = 0;
    double v = 0.0, frac = 1.0;
    int exp = 0, eneg = 0;

    while (is_space(*s)) s++;
    if (*s == '+' || *s == '-') {
        neg = (*s == '-');
        s++;
    }
    while (is_digit(*s)) {
        v = v * 10.0 + (double)(*s - '0');
        digits = 1;
        s++;
    }
    if (*s == '.') {
        s++;
        while (is_digit(*s)) {
            frac *= 0.1;
            v += (double)(*s - '0') * frac;
            digits = 1;
            s++;
        }
    }
    if (!digits) return 0;
    if (*s == 'e' || *s == 'E') {
        const char *save = s;
        s++;
        if (*s == '+' || *s == '-') {
            eneg = (*s == '-');
            s++;
        }
        if (!is_digit(*s)) {
            s = save;
        } else {
            while (is_digit(*s)) {
                if (exp > 400) return 0;
                exp = exp * 10 + (*s - '0');
                s++;
            }
            if (eneg) exp = -exp;
            {
                int i;
                if (exp > 308 || exp < -308) return 0;
                for (i = 0; i < exp; i++) v *= 10.0;
                for (i = 0; i > exp; i--) v *= 0.1;
            }
        }
    }
    if (allow_unit) {
        if (*s == '%' || is_alpha(*s)) {
            while (is_alpha(*s) || *s == '%') s++;
        }
    }
    if (neg) v = -v;
    if (!isfinite(v)) return 0;
    *out = (float)v;
    if (!isfinite(*out)) return 0;
    *ps = s;
    return 1;
}

int m2g_parse_float(const char *s, float *out)
{
    const char *p = s;
    float v;
    if (!s || !out) return 0;
    if (!parse_f_advance(&p, &v, 1)) return 0;
    while (is_space(*p)) p++;
    if (*p) return 0;
    *out = v;
    return 1;
}

/* Parse a numeric length with an optional absolute CSS/SVG unit.  Returns
 * 0 for a percentage (the numeric value is stored in *out), 1 for a
 * user-unit length and -1 for a malformed value. */
int m2g_parse_length(const char *s, float *out)
{
    char buf[64];
    int i = 0;
    float v, k = 1.0f;
    if (!s || !out) return -1;
    while (*s == ' ' || *s == '\t') s++;
    while (*s && i < 63) {
        char c = *s;
        if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' ||
            c == 'e' || c == 'E') {
            buf[i++] = c;
            s++;
        } else {
            break;
        }
    }
    if (!i) return -1;
    buf[i] = 0;
    if (!m2g_parse_float(buf, &v)) return -1;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s || xseq(s, "px")) k = 1.0f;
    else if (xseq(s, "pt")) k = 1.25f;
    else if (xseq(s, "pc")) k = 15.0f;
    else if (xseq(s, "mm")) k = 3.543307f;
    else if (xseq(s, "cm")) k = 35.43307f;
    else if (xseq(s, "in")) k = 90.0f;
    else if (xseq(s, "%")) { *out = v; return 0; }
    else return -1;
    *out = v * k;
    return 1;
}

int m2g_parse_float_list(const char *s, float *out, int max)
{
    const char *p = s;
    int n = 0;
    if (!s) return 0;
    while (p && *p && n < max) {
        while (is_space(*p) || *p == ',') p++;
        if (!*p) break;
        if (!parse_f_advance(&p, &out[n], 0)) break;
        n++;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* Matrix arithmetic                                                   */
/* ------------------------------------------------------------------ */

void m2g_mat_ident(m2g_matrix *m)
{
    if (!m) return;
    m->a = 1.0f; m->b = 0.0f; m->c = 0.0f;
    m->d = 1.0f; m->e = 0.0f; m->f = 0.0f;
}

void m2g_mat_mul(m2g_matrix *m, const m2g_matrix *n)
{
    float a, b, c, d, e, f;
    if (!m || !n) return;
    a = m->a * n->a + m->c * n->b;
    b = m->b * n->a + m->d * n->b;
    c = m->a * n->c + m->c * n->d;
    d = m->b * n->c + m->d * n->d;
    e = m->a * n->e + m->c * n->f + m->e;
    f = m->b * n->e + m->d * n->f + m->f;
    m->a = a; m->b = b; m->c = c; m->d = d; m->e = e; m->f = f;
}

void m2g_mat_translate(m2g_matrix *m, float tx, float ty)
{
    m2g_matrix n;
    m2g_mat_ident(&n);
    n.e = tx; n.f = ty;
    m2g_mat_mul(m, &n);
}

void m2g_mat_scale(m2g_matrix *m, float sx, float sy)
{
    m2g_matrix n;
    m2g_mat_ident(&n);
    n.a = sx; n.d = sy;
    m2g_mat_mul(m, &n);
}

void m2g_mat_rotate(m2g_matrix *m, float degrees)
{
    m2g_matrix n;
    double r = (double)degrees * 3.14159265358979323846 / 180.0;
    m2g_mat_ident(&n);
    n.a = (float)cos(r); n.b = (float)sin(r);
    n.c = -(float)sin(r); n.d = (float)cos(r);
    m2g_mat_mul(m, &n);
}

void m2g_mat_skewx(m2g_matrix *m, float degrees)
{
    m2g_matrix n;
    double r = (double)degrees * 3.14159265358979323846 / 180.0;
    m2g_mat_ident(&n);
    n.c = (float)tan(r);
    m2g_mat_mul(m, &n);
}

void m2g_mat_skewy(m2g_matrix *m, float degrees)
{
    m2g_matrix n;
    double r = (double)degrees * 3.14159265358979323846 / 180.0;
    m2g_mat_ident(&n);
    n.b = (float)tan(r);
    m2g_mat_mul(m, &n);
}

void m2g_mat_apply(const m2g_matrix *m, float x, float y, float *ox, float *oy)
{
    float rx = m->a * x + m->c * y + m->e;
    float ry = m->b * x + m->d * y + m->f;
    if (ox) *ox = rx;
    if (oy) *oy = ry;
}

static void mat_rotate_at(m2g_matrix *m, float deg, float cx, float cy)
{
    m2g_mat_translate(m, cx, cy);
    m2g_mat_rotate(m, deg);
    m2g_mat_translate(m, -cx, -cy);
}

/* Parse an SVG transform list into `out`, left-to-right. */
int m2g_mat_parse(const char *s, m2g_matrix *out)
{
    const char *p = s;
    m2g_matrix m;
    m2g_mat_ident(&m);
    if (!s) { if (out) m2g_mat_ident(out); return 0; }
    while (p && *p) {
        const char *start;
        char name[20];
        int nl = 0;
        float v[8];
        int n = 0;
        while (is_space(*p) || *p == ',') p++;
        if (!*p) break;
        start = p;
        while (is_alpha(*p) && nl < 19) name[nl++] = *p++;
        name[nl] = 0;
        if (!nl) return 0;
        while (is_space(*p)) p++;
        if (*p != '(') return 0;
        p++;
        while (p && *p && *p != ')') {
            while (is_space(*p) || *p == ',') p++;
            if (*p == ')') break;
            if (n >= 8) return 0;
            if (!parse_f_advance(&p, &v[n], 0)) return 0;
            n++;
        }
        if (*p != ')') return 0;
        p++;
        if (xseq(name, "matrix")) {
            m2g_matrix t;
            if (n != 6) return 0;
            t.a = v[0]; t.b = v[1]; t.c = v[2];
            t.d = v[3]; t.e = v[4]; t.f = v[5];
            m2g_mat_mul(&m, &t);
        } else if (xseq(name, "translate")) {
            if (n < 1 || n > 2) return 0;
            m2g_mat_translate(&m, v[0], n > 1 ? v[1] : 0.0f);
        } else if (xseq(name, "scale")) {
            if (n < 1 || n > 2) return 0;
            m2g_mat_scale(&m, v[0], n > 1 ? v[1] : v[0]);
        } else if (xseq(name, "rotate")) {
            if (n != 1 && n != 3) return 0;
            if (n >= 3) mat_rotate_at(&m, v[0], v[1], v[2]);
            else m2g_mat_rotate(&m, v[0]);
        } else if (xseq(name, "skewX")) {
            if (n != 1) return 0;
            m2g_mat_skewx(&m, v[0]);
        } else if (xseq(name, "skewY")) {
            if (n != 1) return 0;
            m2g_mat_skewy(&m, v[0]);
        } else {
            (void)start;
            return 0;
        }
    }
    if (!isfinite(m.a) || !isfinite(m.b) || !isfinite(m.c) ||
        !isfinite(m.d) || !isfinite(m.e) || !isfinite(m.f))
        return 0;
    if (out) *out = m;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Viewport, CTM and bounding boxes                                    */
/* ------------------------------------------------------------------ */

static int xspace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
           c == '\f';
}

static int xtoken_is(const char *s, size_t n, const char *lit)
{
    size_t m = xslen(lit);
    return n == m && xseq_n(s, lit, n);
}

/* Map a viewBox into a viewport, honouring preserveAspectRatio. */
void m2g_view_matrix(const float vb[4], float vw, float vh, const char *par,
                     m2g_matrix *out)
{
    int none = 0, slice = 0, ax = 1, ay = 1;
    float sx, sy, s, tx, ty;
    const char *p = par;

    m2g_mat_ident(out);
    if (!out || !vb || !isfinite(vb[0]) || !isfinite(vb[1]) ||
        !isfinite(vb[2]) || !isfinite(vb[3]) || !(vb[2] > 0.0f) ||
        !(vb[3] > 0.0f) || !(vw > 0.0f) || !(vh > 0.0f))
        return;
    if (p) {
        size_t n;
        while (xspace(*p)) p++;
        {
            const char *q = p;
            while (*q && !xspace(*q)) q++;
            n = (size_t)(q - p);
        }
        if (xtoken_is(p, n, "defer")) {
            p += n;
            while (xspace(*p)) p++;
            {
                const char *q = p;
                while (*q && !xspace(*q)) q++;
                n = (size_t)(q - p);
            }
        }
        if (xtoken_is(p, n, "none")) {
            none = 1;
        } else if (n >= 8) {
            if (xseq_n(p, "xMin", 4)) ax = 0;
            else if (xseq_n(p, "xMid", 4)) ax = 1;
            else if (xseq_n(p, "xMax", 4)) ax = 2;
            if (xseq_n(p + n - 4, "YMin", 4)) ay = 0;
            else if (xseq_n(p + n - 4, "YMid", 4)) ay = 1;
            else if (xseq_n(p + n - 4, "YMax", 4)) ay = 2;
        }
        p += n;
        while (xspace(*p)) p++;
        if (xseq_n(p, "slice", 5) && !(p[5] && !xspace(p[5])))
            slice = 1;
    }
    sx = vw / vb[2];
    sy = vh / vb[3];
    if (none) {
        m2g_mat_translate(out, -vb[0] * sx, -vb[1] * sy);
        m2g_mat_scale(out, sx, sy);
        return;
    }
    s = slice ? (sx > sy ? sx : sy) : (sx < sy ? sx : sy);
    tx = -vb[0] * s + (vw - vb[2] * s) * ((float)ax * 0.5f);
    ty = -vb[1] * s + (vh - vb[3] * s) * ((float)ay * 0.5f);
    m2g_mat_ident(out);
    out->a = s;
    out->d = s;
    out->e = tx;
    out->f = ty;
}

static float xsvg_len(const m2g_node *n, const char *name, float ref,
                      float def)
{
    const char *s = m2g_node_attr((m2g_node *)n, name);
    float v = 0.0f;
    int r;
    if (!s || !*s) return def;
    r = m2g_parse_length(s, &v);
    if (r < 0 || !isfinite(v) || v < 0.0f)
        return def;
    return r == 0 ? ref * v / 100.0f : v;
}

static int xnode_display_none(const m2g_node *n)
{
    const char *v = m2g_node_attr((m2g_node *)n, "display");
    const char *s;
    if (v) {
        while (xspace(*v)) v++;
        if (v[0] == 'n' && v[1] == 'o' && v[2] == 'n' && v[3] == 'e') {
            const char *q = v + 4;
            while (xspace(*q)) q++;
            if (!*q) return 1;
        }
    }
    s = m2g_node_attr((m2g_node *)n, "style");
    if (!s) return 0;
    while (*s) {
        const char *k = s;
        const char *e;
        while (*s && *s != ';') s++;
        e = s;
        while (k < e && xspace(*k)) k++;
        if (e - k >= 7 && xseq_n(k, "display", 7)) {
            const char *q = k + 7;
            while (q < e && xspace(*q)) q++;
            if (q < e && *q == ':') {
                q++;
                while (q < e && xspace(*q)) q++;
                while (e > q && xspace(e[-1])) e--;
                if (e - q == 4 && xseq_n(q, "none", 4)) return 1;
            }
        }
        if (*s == ';') s++;
    }
    return 0;
}

void m2g_doc_view_matrix(const m2g_doc *d, float vw, float vh,
                         m2g_matrix *out)
{
    const char *vbs = NULL;
    float vb[4];
    m2g_matrix ua;

    m2g_mat_ident(out);
    if (!d) return;
    if (!(vw > 0.0f)) vw = (float)(d->width > 0 ? d->width : 1);
    if (!(vh > 0.0f)) vh = (float)(d->height > 0 ? d->height : 1);
    m2g_mat_ident(&ua);
    {
        const char *zap = d->root_elem
            ? m2g_node_attr((m2g_node *)d->root_elem, "zoomAndPan") : NULL;
        if (!zap) zap = d->root_elem
            ? m2g_node_attr((m2g_node *)d->root_elem, "zoomandpan") : NULL;
        if (!zap || !xseq(zap, "disable")) {
            /* JSR-226 SVGSVGElement "User Agent Transforms":
             * T(currentTranslate) * S(currentScale) * R(currentRotate),
             * with the origin (0,0) as the pivot. */
            m2g_mat_translate(&ua, d->current_tx, d->current_ty);
            if (d->current_scale != 1.0f)
                m2g_mat_scale(&ua, d->current_scale, d->current_scale);
            if (d->current_rotate != 0.0f)
                m2g_mat_rotate(&ua, d->current_rotate);
        }
    }
    *out = ua;
    if (!d->root_elem) return;
    vbs = m2g_node_attr((m2g_node *)d->root_elem, "viewBox");
    if (!vbs) vbs = m2g_node_attr((m2g_node *)d->root_elem, "viewbox");
    if (vbs && m2g_parse_float_list(vbs, vb, 4) == 4) {
        m2g_matrix vm;
        const char *par = m2g_node_attr((m2g_node *)d->root_elem,
                                        "preserveAspectRatio");
        m2g_view_matrix(vb, vw, vh, par, &vm);
        m2g_mat_mul(out, &vm);
    }
}

static void xnode_matrix(m2g_node *n, m2g_matrix *m)
{
    const char *tr = m2g_node_attr(n, "transform");
    m2g_matrix t;
    if (tr && *tr && m2g_mat_parse(tr, &t)) m2g_mat_mul(m, &t);
}

static float xnode_coord(m2g_node *n, const char *name, float ref, float def);

static int xnode_in_tree(const m2g_doc *d, const m2g_node *n)
{
    const m2g_node *p;
    if (!d || !d->root_elem || !n) return 0;
    for (p = n; p; p = p->parent) {
        if (p == d->root_elem) return 1;
        if (p == &d->root) return 0;
    }
    return 0;
}

static int xnode_ctm_walk(const m2g_doc *d, const m2g_node *n,
                          m2g_matrix *m, float *vw, float *vh)
{
    const char *name;
    if (!n) return 0;
    if (n != d->root_elem) {
        if (!n->parent) return 0;
        if (!xnode_ctm_walk(d, n->parent, m, vw, vh)) return 0;
    }
    xnode_matrix((m2g_node *)n, m);
    name = n->name ? n->name : "";
    if (n != d->root_elem && xseq(name, "svg")) {
        const char *vbs = m2g_node_attr((m2g_node *)n, "viewBox");
        float nw = xsvg_len(n, "width", *vw, *vw);
        float nh = xsvg_len(n, "height", *vh, *vh);
        float xx = xnode_coord((m2g_node *)n, "x", *vw, 0.0f);
        float yy = xnode_coord((m2g_node *)n, "y", *vh, 0.0f);
        m2g_mat_translate(m, xx, yy);
        if (!vbs) vbs = m2g_node_attr((m2g_node *)n, "viewbox");
        if (vbs) {
            float vb[4];
            if (m2g_parse_float_list(vbs, vb, 4) == 4) {
                m2g_matrix vm;
                m2g_view_matrix(vb, nw, nh,
                                m2g_node_attr((m2g_node *)n,
                                              "preserveAspectRatio"),
                                &vm);
                m2g_mat_mul(m, &vm);
            }
        }
        *vw = nw;
        *vh = nh;
    }
    return 1;
}

int m2g_node_screen_ctm(const m2g_doc *d, const m2g_node *n,
                        float vw, float vh, m2g_matrix *out)
{
    m2g_matrix m;
    if (!out || !d || !xnode_in_tree(d, n)) return 0;
    if (!(vw > 0.0f)) vw = (float)(d->width > 0 ? d->width : 1);
    if (!(vh > 0.0f)) vh = (float)(d->height > 0 ? d->height : 1);
    m2g_doc_view_matrix(d, vw, vh, &m);
    if (!xnode_ctm_walk(d, n, &m, &vw, &vh)) return 0;
    *out = m;
    return 1;
}

static void xnode_parent_viewport(const m2g_doc *d, const m2g_node *n,
                                  float *vw, float *vh)
{
    float w = (float)(d && d->width > 0 ? d->width : 1);
    float h = (float)(d && d->height > 0 ? d->height : 1);
    /* The root svg's width/height already produced d->width/d->height.
     * Applying them again here would resolve a root percentage against
     * itself (width="50%" would turn a 50px viewport into 25px). */
    if (n && n != &d->root && n != d->root_elem) {
        if (n->parent) xnode_parent_viewport(d, n->parent, &w, &h);
        if (xseq(n->name ? n->name : "", "svg")) {
            w = xsvg_len(n, "width", w, w);
            h = xsvg_len(n, "height", h, h);
        }
    }
    *vw = w;
    *vh = h;
}

void m2g_node_viewport(const m2g_node *n, float *vw, float *vh)
{
    float w = 1.0f, h = 1.0f;
    if (n && n->doc) {
        xnode_parent_viewport(n->doc, n->parent, &w, &h);
    }
    if (vw) *vw = w;
    if (vh) *vh = h;
}

static void xbb_point(float b[4], int *has, float x, float y)
{
    if (!isfinite(x) || !isfinite(y)) return;
    if (!*has) {
        b[0] = b[2] = x;
        b[1] = b[3] = y;
        *has = 1;
        return;
    }
    if (x < b[0]) b[0] = x;
    if (x > b[2]) b[2] = x;
    if (y < b[1]) b[1] = y;
    if (y > b[3]) b[3] = y;
}

static void xbb_rect(float b[4], int *has, const m2g_matrix *m,
                     float x0, float y0, float x1, float y1)
{
    float ox, oy;
    m2g_mat_apply(m, x0, y0, &ox, &oy); xbb_point(b, has, ox, oy);
    m2g_mat_apply(m, x1, y0, &ox, &oy); xbb_point(b, has, ox, oy);
    m2g_mat_apply(m, x1, y1, &ox, &oy); xbb_point(b, has, ox, oy);
    m2g_mat_apply(m, x0, y1, &ox, &oy); xbb_point(b, has, ox, oy);
}

static float xnode_f(m2g_node *n, const char *name, float def)
{
    const char *v = m2g_node_attr(n, name);
    float f = def;
    if (v) (void)m2g_parse_length(v, &f);
    return f;
}

static float xnode_coord(m2g_node *n, const char *name, float ref, float def)
{
    const char *v = m2g_node_attr(n, name);
    float f;
    int r;
    if (!v) return def;
    r = m2g_parse_length(v, &f);
    if (r < 0 || !isfinite(f)) return def;
    return r == 0 ? ref * f / 100.0f : f;
}

static float xnode_len(m2g_node *n, const char *name, float ref, float def)
{
    const char *v = m2g_node_attr(n, name);
    float f;
    int r;
    if (!v) return def;
    r = m2g_parse_length(v, &f);
    if (r < 0 || f < 0.0f || !isfinite(f)) return def;
    return r == 0 ? ref * f / 100.0f : f;
}

static void xbb_path(nj_vm *vm, const char *ds, float b[4], int *has)
{
    m2g_path *p = m2g_path_new_from_d(vm, ds);
    int i;
    float cx = 0.0f, cy = 0.0f;
    if (!p) return;
    for (i = 0; i < p->count; i++) {
        const m2g_path_cmd *c = &p->cmd[i];
        int k;
        if (c->cmd == 'M' || c->cmd == 'L') {
            cx = c->p[0]; cy = c->p[1];
            xbb_point(b, has, cx, cy);
        } else if ((c->cmd == 'Q' && c->nparam >= 4) ||
                   (c->cmd == 'C' && c->nparam >= 6)) {
            float ox = cx, oy = cy;
            for (k = 1; k <= 24; k++) {
                float t = (float)k / 24.0f, mt = 1.0f - t;
                float x, y;
                if (c->cmd == 'Q') {
                    x = mt * mt * ox + 2.0f * mt * t * c->p[0] + t * t * c->p[2];
                    y = mt * mt * oy + 2.0f * mt * t * c->p[1] + t * t * c->p[3];
                } else {
                    x = mt * mt * mt * ox + 3.0f * mt * mt * t * c->p[0] +
                        3.0f * mt * t * t * c->p[2] + t * t * t * c->p[4];
                    y = mt * mt * mt * oy + 3.0f * mt * mt * t * c->p[1] +
                        3.0f * mt * t * t * c->p[3] + t * t * t * c->p[5];
                }
                xbb_point(b, has, x, y);
            }
            if (c->cmd == 'Q') { cx = c->p[2]; cy = c->p[3]; }
            else { cx = c->p[4]; cy = c->p[5]; }
        }
    }
    if (p->cmd) nj_host_free(vm, p->cmd);
    nj_host_free(vm, p);
}

static void xbb_node(nj_vm *vm, m2g_node *n, float b[4], int *has,
                     float vw, float vh, int depth)
{
    const char *name;
    m2g_node *c;
    float x, y, w, h, r;
    if (!n || depth > 64) return;
    name = n->name ? n->name : "";
    if (xseq(name, "svg")) {
        vw = xsvg_len(n, "width", vw, vw);
        vh = xsvg_len(n, "height", vh, vh);
    }
    if (xseq(name, "rect")) {
        w = xnode_len(n, "width", vw, 0.0f);
        h = xnode_len(n, "height", vh, 0.0f);
        x = xnode_coord(n, "x", vw, 0.0f);
        y = xnode_coord(n, "y", vh, 0.0f);
        xbb_point(b, has, x, y);
        xbb_point(b, has, x + w, y + h);
    } else if (xseq(name, "circle")) {
        r = xnode_len(n, "r", vw, 0.0f);
        x = xnode_coord(n, "cx", vw, 0.0f);
        y = xnode_coord(n, "cy", vh, 0.0f);
        xbb_point(b, has, x - r, y - r);
        xbb_point(b, has, x + r, y + r);
    } else if (xseq(name, "ellipse")) {
        float rx = xnode_len(n, "rx", vw, 0.0f);
        float ry = xnode_len(n, "ry", vh, 0.0f);
        x = xnode_coord(n, "cx", vw, 0.0f);
        y = xnode_coord(n, "cy", vh, 0.0f);
        xbb_point(b, has, x - rx, y - ry);
        xbb_point(b, has, x + rx, y + ry);
    } else if (xseq(name, "line")) {
        x = xnode_coord(n, "x1", vw, 0.0f);
        y = xnode_coord(n, "y1", vh, 0.0f);
        xbb_point(b, has, x, y);
        x = xnode_coord(n, "x2", vw, 0.0f);
        y = xnode_coord(n, "y2", vh, 0.0f);
        xbb_point(b, has, x, y);
    } else if (xseq(name, "polyline") || xseq(name, "polygon")) {
        const char *pts = m2g_node_attr(n, "points");
        const char *q = pts;
        while (q && *q) {
            float px, py;
            while (*q == ' ' || *q == '\t' || *q == '\r' ||
                   *q == '\n' || *q == ',') q++;
            if (!*q) break;
            if (!parse_f_advance(&q, &px, 0)) break;
            while (*q == ' ' || *q == '\t' || *q == '\r' ||
                   *q == '\n' || *q == ',') q++;
            if (!parse_f_advance(&q, &py, 0)) break;
            xbb_point(b, has, px, py);
        }
    } else if (xseq(name, "path")) {
        const char *d = m2g_node_attr(n, "d");
        if (d) xbb_path(vm, d, b, has);
    } else if (xseq(name, "image")) {
        x = xnode_coord(n, "x", vw, 0.0f);
        y = xnode_coord(n, "y", vh, 0.0f);
        w = xnode_len(n, "width", vw, 0.0f);
        h = xnode_len(n, "height", vh, 0.0f);
        if (w > 0.0f && h > 0.0f) {
            xbb_point(b, has, x, y);
            xbb_point(b, has, x + w, y + h);
        }
    } else if (xseq(name, "text")) {
        x = xnode_coord(n, "x", vw, 0.0f);
        y = xnode_coord(n, "y", vh, 0.0f);
        xbb_point(b, has, x, y);
        if (n->text && n->text[0]) {
            const char *q = n->text;
            float sz = xnode_f(n, "font-size", 12.0f);
            float adv = 0.0f;
            unsigned char ch;
            while ((ch = (unsigned char)*q) != 0) {
                if (ch < 0x80) { adv += sz * 0.6f; q++; }
                else if ((ch & 0xE0) == 0xC0) { adv += sz; q += 2; }
                else if ((ch & 0xF0) == 0xE0) { adv += sz; q += 3; }
                else { adv += sz; q += 4; }
            }
            xbb_point(b, has, x + adv, y + sz);
        }
    } else if (xseq(name, "use")) {
        const char *href = m2g_node_attr(n, "xlink:href");
        if (!href) href = m2g_node_attr(n, "href");
        if (href && href[0] == '#') {
            m2g_node *t = m2g_doc_get_element_by_id(n->doc, href + 1);
            float ub[4], ux = 0.0f, uy = 0.0f;
            int uh = 0;
            const char *tr;
            if (t && t != n) {
                ux = xnode_coord(n, "x", vw, 0.0f);
                uy = xnode_coord(n, "y", vh, 0.0f);
                xbb_node(vm, t, ub, &uh, vw, vh, depth + 1);
                if (uh) {
                    m2g_matrix um;
                    m2g_mat_ident(&um);
                    tr = m2g_node_attr(t, "transform");
                    if (tr && *tr) {
                        m2g_matrix tm;
                        if (m2g_mat_parse(tr, &tm)) m2g_mat_mul(&um, &tm);
                    }
                    m2g_mat_translate(&um, ux, uy);
                    xbb_rect(b, has, &um, ub[0], ub[1], ub[2], ub[3]);
                }
            }
        }
    }
    for (c = n->first; c; c = c->next) {
        float cb[4], nvw = vw, nvh = vh;
        int ch = 0;
        m2g_matrix cm;
        const char *cn = c->name ? c->name : "";
        const char *tr = m2g_node_attr(c, "transform");
        if (xnode_display_none(c)) continue;
        xbb_node(vm, c, cb, &ch, vw, vh, depth + 1);
        if (!ch) continue;
        m2g_mat_ident(&cm);
        if (tr && *tr) {
            m2g_matrix tm;
            if (m2g_mat_parse(tr, &tm)) m2g_mat_mul(&cm, &tm);
        }
        if (xseq(cn, "svg")) {
            float xx = xnode_coord(c, "x", vw, 0.0f);
            float yy = xnode_coord(c, "y", vh, 0.0f);
            const char *vbs = m2g_node_attr(c, "viewBox");
            if (!vbs) vbs = m2g_node_attr(c, "viewbox");
            m2g_mat_translate(&cm, xx, yy);
            nvw = xsvg_len(c, "width", vw, vw);
            nvh = xsvg_len(c, "height", vh, vh);
            if (vbs) {
                float vb[4];
                if (m2g_parse_float_list(vbs, vb, 4) == 4) {
                    m2g_matrix vm;
                    m2g_view_matrix(vb, nvw, nvh,
                                    m2g_node_attr(c, "preserveAspectRatio"),
                                    &vm);
                    m2g_mat_mul(&cm, &vm);
                }
            }
        }
        xbb_rect(b, has, &cm, cb[0], cb[1], cb[2], cb[3]);
    }
}

void m2g_node_local_bbox(nj_vm *vm, m2g_node *n, float b[4], int *has)
{
    float vw, vh;
    *has = 0;
    if (!n) return;
    if (n->doc) {
        xnode_parent_viewport(n->doc, n->parent, &vw, &vh);
    } else {
        vw = 1.0f;
        vh = 1.0f;
    }
    xbb_node(vm, n, b, has, vw, vh, 0);
}

/* ------------------------------------------------------------------ */
/* Colors                                                              */
/* ------------------------------------------------------------------ */

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Decode a known XML entity/numeric reference at s[i] == '&'.  Returns 1
 * with *pi advanced past ';' and *cp set; returns 0 for a literal '&'. */
static int parse_entity(const char *s, size_t n, size_t *pi,
                        unsigned long *cp)
{
    size_t i = *pi, j = i + 1, k;
    unsigned long v = 0;
    int ok = 0, digits = 0;
    if (i >= n || s[i] != '&') return 0;
    while (j < n && s[j] != ';' && j - i < 24) j++;
    if (j >= n || s[j] != ';' || j == i + 1) return 0;
    if (s[i + 1] == '#') {
        if (i + 2 < j && (s[i + 2] == 'x' || s[i + 2] == 'X')) {
            k = i + 3;
            while (k < j) {
                int h = hexval(s[k]);
                if (h < 0) return 0;
                digits++;
                if (v <= 0x10FFFFul) v = v * 16ul + (unsigned long)h;
                if (v > 0x10FFFFul) v = 0xFFFDul;
                k++;
            }
            ok = (k == j && digits > 0);
        } else {
            k = i + 2;
            while (k < j) {
                if (!is_digit(s[k])) return 0;
                digits++;
                if (v <= 0x10FFFFul)
                    v = v * 10ul + (unsigned long)(s[k] - '0');
                if (v > 0x10FFFFul) v = 0xFFFDul;
                k++;
            }
            ok = (k == j && digits > 0);
        }
        if (!ok) return 0;
        if (!xml_char_ok(v)) v = 0xFFFDul;
        *cp = v ? v : 0xFFFDul;
        *pi = j + 1;
        return 1;
    }
    {
        size_t en = j - (i + 1);
        if (en == 3 && xseq_n(s + i + 1, "amp", 3)) v = '&';
        else if (en == 2 && xseq_n(s + i + 1, "lt", 2)) v = '<';
        else if (en == 2 && xseq_n(s + i + 1, "gt", 2)) v = '>';
        else if (en == 4 && xseq_n(s + i + 1, "quot", 4)) v = '"';
        else if (en == 4 && xseq_n(s + i + 1, "apos", 4)) v = '\'';
        else if (en == 4 && xseq_n(s + i + 1, "nbsp", 4)) v = 160ul;
        else return 0;
        *cp = v;
        *pi = j + 1;
        return 1;
    }
}

static const struct { const char *name; int r, g, b; } named_colors[] = {
    { "black", 0, 0, 0 }, { "silver", 192, 192, 192 },
    { "gray", 128, 128, 128 }, { "grey", 128, 128, 128 },
    { "white", 255, 255, 255 }, { "maroon", 128, 0, 0 },
    { "red", 255, 0, 0 }, { "purple", 128, 0, 128 },
    { "fuchsia", 255, 0, 255 }, { "green", 0, 128, 0 },
    { "lime", 0, 255, 0 }, { "olive", 128, 128, 0 },
    { "yellow", 255, 255, 0 }, { "navy", 0, 0, 128 },
    { "blue", 0, 0, 255 }, { "teal", 0, 128, 128 },
    { "aqua", 0, 255, 255 }, { "cyan", 0, 255, 255 },
    { "orange", 255, 165, 0 }, { "brown", 165, 42, 42 },
    { "pink", 255, 192, 203 }, { "magenta", 255, 0, 255 },
    { "darkgray", 169, 169, 169 }, { "lightgray", 211, 211, 211 },
    { "darkgrey", 169, 169, 169 }, { "lightgrey", 211, 211, 211 }
};

int m2g_color_parse(const char *s, int *r, int *g, int *b)
{
    const char *p = s;
    size_t n;
    int i;
    if (!s || !r || !g || !b) return 0;
    while (is_space(*p)) p++;
    /* trim trailing spaces by measuring */
    n = xslen(p);
    while (n > 0 && is_space(p[n - 1])) n--;
    if (n == 0) return 0;
    if (n == 4 && p[0] == '#' ) {
        int h0 = hexval(p[1]), h1 = hexval(p[2]), h2 = hexval(p[3]);
        if (h0 < 0 || h1 < 0 || h2 < 0) return 0;
        *r = h0 * 17; *g = h1 * 17; *b = h2 * 17;
        return 1;
    }
    if (n == 7 && p[0] == '#') {
        int a0 = hexval(p[1]), a1 = hexval(p[2]);
        int b0 = hexval(p[3]), b1 = hexval(p[4]);
        int c0 = hexval(p[5]), c1 = hexval(p[6]);
        if (a0 < 0 || a1 < 0 || b0 < 0 || b1 < 0 || c0 < 0 || c1 < 0)
            return 0;
        *r = a0 * 16 + a1; *g = b0 * 16 + b1; *b = c0 * 16 + c1;
        return 1;
    }
    if (n > 4 && p[0] == 'r' && p[1] == 'g' && p[2] == 'b' && p[3] == '(') {
        const char *q = p + 4;
        int comp[3];
        int ci;
        for (ci = 0; ci < 3; ci++) {
            double v = 0.0;
            int is_pct = 0, any = 0;
            while (is_space(*q)) q++;
            while (is_digit(*q)) { v = v * 10.0 + (*q - '0'); q++; any = 1; }
            if (*q == '.') {
                double fr = 0.1;
                q++;
                while (is_digit(*q)) { v += (*q - '0') * fr; fr *= 0.1; q++; any = 1; }
            }
            if (any && *q == '%') { is_pct = 1; q++; }
            if (!any) return 0;
            if (is_pct) v = v * 255.0 / 100.0;
            if (v < 0.0) v = 0.0;
            if (v > 255.0) v = 255.0;
            comp[ci] = (int)(v + 0.5);
            while (is_space(*q)) q++;
            if (ci < 2) {
                if (*q != ',') return 0;
                q++;
            } else if (*q != ')') {
                return 0;
            }
        }
        *r = comp[0]; *g = comp[1]; *b = comp[2];
        return 1;
    }
    for (i = 0; i < (int)(sizeof(named_colors) / sizeof(named_colors[0])); i++) {
        const char *nm = named_colors[i].name;
        size_t j = 0;
        if (xslen(nm) != n) continue;
        while (j < n) {
            char c = p[j];
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            if (c != nm[j]) break;
            j++;
        }
        if (j == n) {
            *r = named_colors[i].r;
            *g = named_colors[i].g;
            *b = named_colors[i].b;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Paths                                                               */
/* ------------------------------------------------------------------ */

void m2g_path_add(nj_vm *vm, m2g_path *p, char cmd, float a, float b,
                  float c, float d, float e, float f, int n)
{
    m2g_path_cmd *s;
    if (!p || !vm) return;
    if (p->count == p->cap) {
        int nc = p->cap ? p->cap * 2 : 16;
        m2g_path_cmd *na = (m2g_path_cmd *)nj_host_alloc(
            vm, (nj_size)((size_t)nc * sizeof(*na)));
        if (!na) return;
        if (p->cmd) {
            int i;
            for (i = 0; i < p->count; i++) na[i] = p->cmd[i];
            nj_host_free(vm, p->cmd);
        }
        p->cmd = na;
        p->cap = nc;
    }
    s = &p->cmd[p->count++];
    s->cmd = cmd;
    s->nparam = 0;
    if (n > 8) n = 8;
    if (n > 0) s->p[0] = a;
    if (n > 1) s->p[1] = b;
    if (n > 2) s->p[2] = c;
    if (n > 3) s->p[3] = d;
    if (n > 4) s->p[4] = e;
    if (n > 5) s->p[5] = f;
    if (n > 6) s->p[6] = 0.0f;
    if (n > 7) s->p[7] = 0.0f;
    s->nparam = n;
}

void m2g_path_clear(m2g_path *p)
{
    if (p) p->count = 0;
}

m2g_path *m2g_path_new(nj_vm *vm)
{
    m2g_path *p = (m2g_path *)nj_host_alloc(vm, (nj_size)sizeof(*p));
    if (p) { p->count = 0; p->cap = 0; p->bad = 0; p->cmd = NULL; }
    return p;
}

static int is_path_sep(char c)
{
    return is_space(c) || c == ',';
}

static int is_path_cmd(char c)
{
    return c == 'M' || c == 'm' || c == 'L' || c == 'l' ||
           c == 'H' || c == 'h' || c == 'V' || c == 'v' ||
           c == 'C' || c == 'c' || c == 'S' || c == 's' ||
           c == 'Q' || c == 'q' || c == 'T' || c == 't' ||
           c == 'A' || c == 'a' || c == 'Z' || c == 'z';
}

static int path_bad(m2g_path *p)
{
    p->bad = 1;
    p->count = 0;
    return 0;
}

/* Convert one SVG elliptical arc to cubic Bezier commands.  The
 * computation follows the endpoint-to-center parameterisation from the
 * SVG specification and avoids a dependency on libm beyond sin/cos. */
static int path_arc(nj_vm *vm, m2g_path *p, float x1, float y1, float rx,
                    float ry, float rotation, int large, int sweep,
                    float x2, float y2)
{
    double phi, cp, sp, dx, dy, x1p, y1p, lambda, sign, coef;
    double cxp, cyp, cx, cy, ux, uy, vx, vy, theta1, dtheta, segs;
    double t1, t2, alpha, cos1, sin1, cos2, sin2, ax, ay, bx, by;
    double rx2, ry2, num, den;
    int i, n;

    if (x1 == x2 && y1 == y2) return 1;
    rx = (float)fabs((double)rx);
    ry = (float)fabs((double)ry);
    if (!(rx > 0.0f) || !(ry > 0.0f)) {
        m2g_path_add(vm, p, 'L', x2, y2, 0, 0, 0, 0, 2);
        return 1;
    }
    phi = (double)rotation * 3.14159265358979323846 / 180.0;
    cp = cos(phi);
    sp = sin(phi);
    dx = ((double)x1 - (double)x2) * 0.5;
    dy = ((double)y1 - (double)y2) * 0.5;
    x1p = cp * dx + sp * dy;
    y1p = -sp * dx + cp * dy;
    rx2 = (double)rx * (double)rx;
    ry2 = (double)ry * (double)ry;
    lambda = (x1p * x1p) / rx2 + (y1p * y1p) / ry2;
    if (lambda > 1.0) {
        double scale = sqrt(lambda);
        rx = (float)((double)rx * scale);
        ry = (float)((double)ry * scale);
        if (!isfinite(rx) || !isfinite(ry)) return 0;
        rx2 = (double)rx * (double)rx;
        ry2 = (double)ry * (double)ry;
    }
    sign = (large != sweep) ? 1.0 : -1.0;
    num = rx2 * ry2 - rx2 * y1p * y1p - ry2 * x1p * x1p;
    if (num < 0.0) num = 0.0;
    den = rx2 * y1p * y1p + ry2 * x1p * x1p;
    if (den <= 0.0) return 1;
    coef = sign * sqrt(num / den);
    cxp = coef * ((double)rx * y1p / (double)ry);
    cyp = coef * (-(double)ry * x1p / (double)rx);
    cx = cp * cxp - sp * cyp + ((double)x1 + (double)x2) * 0.5;
    cy = sp * cxp + cp * cyp + ((double)y1 + (double)y2) * 0.5;
    ux = (x1p - cxp) / (double)rx;
    uy = (y1p - cyp) / (double)ry;
    vx = (-x1p - cxp) / (double)rx;
    vy = (-y1p - cyp) / (double)ry;
    theta1 = atan2(uy, ux);
    dtheta = atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    if (!sweep && dtheta > 0.0) dtheta -= 2.0 * 3.14159265358979323846;
    else if (sweep && dtheta < 0.0) dtheta += 2.0 * 3.14159265358979323846;
    n = (int)ceil(fabs(dtheta) / (3.14159265358979323846 * 0.5));
    if (n < 1) n = 1;
    if (n > 4) n = 4;
    segs = (double)n;
    t1 = theta1;
    for (i = 0; i < n; i++) {
        t2 = theta1 + dtheta * (double)(i + 1) / segs;
        alpha = sin(t2 - t1) * (sqrt(4.0 + 3.0 * tan((t2 - t1) * 0.5) *
                                    tan((t2 - t1) * 0.5)) - 1.0) / 3.0;
        cos1 = cos(t1); sin1 = sin(t1);
        cos2 = cos(t2); sin2 = sin(t2);
        ax = cos1 - alpha * sin1;
        ay = sin1 + alpha * cos1;
        bx = cos2 + alpha * sin2;
        by = sin2 - alpha * cos2;
        {
            float px1 = (float)(cp * (double)rx * ax - sp * (double)ry * ay + cx);
            float py1 = (float)(sp * (double)rx * ax + cp * (double)ry * ay + cy);
            float px2 = (float)(cp * (double)rx * bx - sp * (double)ry * by + cx);
            float py2 = (float)(sp * (double)rx * bx + cp * (double)ry * by + cy);
            float ex = (float)(cp * (double)rx * cos2 - sp * (double)ry * sin2 + cx);
            float ey = (float)(sp * (double)rx * cos2 + cp * (double)ry * sin2 + cy);
            m2g_path_add(vm, p, 'C', px1, py1, px2, py2, ex, ey, 6);
            if (!isfinite(px1) || !isfinite(py1) || !isfinite(px2) ||
                !isfinite(py2) || !isfinite(ex) || !isfinite(ey))
                return 0;
        }
        t1 = t2;
    }
    return 1;
}

/* Parse a whole `d` attribute into normalized absolute M/L/Q/C/Z commands. */
m2g_path *m2g_path_new_from_d(nj_vm *vm, const char *d)
{
    m2g_path *p = m2g_path_new(vm);
    const char *s = d;
    char cmd = 0, prev = 0;
    float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f;
    float last_c1x = 0.0f, last_c1y = 0.0f;
    float last_qx = 0.0f, last_qy = 0.0f;
    int started = 0;

    if (!p) return NULL;
    if (!d) return p;
    while (s && *s) {
        float v[7];
        int need = 0, i;
        while (is_path_sep(*s)) s++;
        if (!*s) break;
        if (is_path_cmd(*s)) {
            cmd = *s++;
            while (is_space(*s)) s++;
            if (!started && cmd != 'M' && cmd != 'm') {
                path_bad(p);
                return p;
            }
        } else if (!cmd || cmd == 'Z' || cmd == 'z') {
            path_bad(p);
            return p;
        }
        if (cmd == 'Z' || cmd == 'z') {
            m2g_path_add(vm, p, 'Z', 0, 0, 0, 0, 0, 0, 0);
            cx = sx; cy = sy;
            prev = 'Z';
            cmd = 0;
            last_c1x = last_qx = cx;
            last_c1y = last_qy = cy;
            continue;
        }
        switch (cmd) {
        case 'M': case 'm': case 'L': case 'l': case 'T': case 't': need = 2; break;
        case 'H': case 'h': case 'V': case 'v': need = 1; break;
        case 'C': case 'c': need = 6; break;
        case 'S': case 's': case 'Q': case 'q': need = 4; break;
        case 'A': case 'a': need = 7; break;
        default: return p;
        }
        for (i = 0; i < need; i++) {
            while (is_path_sep(*s)) s++;
            if (!parse_f_advance(&s, &v[i], 0)) {
                path_bad(p);
                return p;
            }
        }
        switch (cmd) {
        case 'M': case 'm': {
            float nx = v[0], ny = v[1];
            if (cmd == 'm') { nx += cx; ny += cy; }
            m2g_path_add(vm, p, 'M', nx, ny, 0, 0, 0, 0, 2);
            cx = sx = nx; cy = sy = ny;
            started = 1;
            cmd = (cmd == 'm') ? 'l' : 'L';
            prev = 'M';
            break;
        }
        case 'L': case 'l': {
            float nx = v[0], ny = v[1];
            if (cmd == 'l') { nx += cx; ny += cy; }
            m2g_path_add(vm, p, 'L', nx, ny, 0, 0, 0, 0, 2);
            cx = nx; cy = ny;
            break;
        }
        case 'H': case 'h': {
            float nx = (cmd == 'h') ? cx + v[0] : v[0];
            m2g_path_add(vm, p, 'L', nx, cy, 0, 0, 0, 0, 2);
            cx = nx;
            break;
        }
        case 'V': case 'v': {
            float ny = (cmd == 'v') ? cy + v[0] : v[0];
            m2g_path_add(vm, p, 'L', cx, ny, 0, 0, 0, 0, 2);
            cy = ny;
            break;
        }
        case 'C': case 'c': {
            float x1 = v[0], y1 = v[1], x2 = v[2], y2 = v[3], x = v[4], y = v[5];
            if (cmd == 'c') {
                x1 += cx; y1 += cy; x2 += cx; y2 += cy; x += cx; y += cy;
            }
            m2g_path_add(vm, p, 'C', x1, y1, x2, y2, x, y, 6);
            last_c1x = x2; last_c1y = y2;
            cx = x; cy = y;
            prev = 'C';
            break;
        }
        case 'S': case 's': {
            float x1 = (prev == 'C' || prev == 'S') ?
                       2.0f * cx - last_c1x : cx;
            float y1 = (prev == 'C' || prev == 'S') ?
                       2.0f * cy - last_c1y : cy;
            float x2 = v[0], y2 = v[1], x = v[2], y = v[3];
            if (cmd == 's') { x2 += cx; y2 += cy; x += cx; y += cy; }
            m2g_path_add(vm, p, 'C', x1, y1, x2, y2, x, y, 6);
            last_c1x = x2; last_c1y = y2;
            cx = x; cy = y;
            prev = 'S';
            break;
        }
        case 'Q': case 'q': {
            float qx = v[0], qy = v[1], x = v[2], y = v[3];
            if (cmd == 'q') { qx += cx; qy += cy; x += cx; y += cy; }
            m2g_path_add(vm, p, 'Q', qx, qy, x, y, 0, 0, 4);
            last_qx = qx; last_qy = qy;
            cx = x; cy = y;
            prev = 'Q';
            break;
        }
        case 'T': case 't': {
            float qx = (prev == 'Q' || prev == 'T') ?
                       2.0f * cx - last_qx : cx;
            float qy = (prev == 'Q' || prev == 'T') ?
                       2.0f * cy - last_qy : cy;
            float x = v[0], y = v[1];
            if (cmd == 't') { x += cx; y += cy; }
            m2g_path_add(vm, p, 'Q', qx, qy, x, y, 0, 0, 4);
            last_qx = qx; last_qy = qy;
            cx = x; cy = y;
            prev = 'T';
            break;
        }
        case 'A': case 'a': {
            float x = v[5], y = v[6];
            if (cmd == 'a') { x += cx; y += cy; }
            if (!(v[3] == 0.0f || v[3] == 1.0f) ||
                !(v[4] == 0.0f || v[4] == 1.0f) ||
                !path_arc(vm, p, cx, cy, v[0], v[1], v[2],
                          v[3] != 0.0f, v[4] != 0.0f, x, y)) {
                path_bad(p);
                return p;
            }
            cx = x; cy = y;
            prev = 'A';
            break;
        }
        default:
            path_bad(p);
            return p;
        }
        if (cmd != 'M' && cmd != 'm')
            prev = (cmd >= 'a' && cmd <= 'z') ? (char)(cmd - 32) : cmd;
    }
    return p;
}

/* ------------------------------------------------------------------ */
/* Node / document model                                               */
/* ------------------------------------------------------------------ */

static m2g_node *node_alloc(nj_vm *vm, m2g_doc *doc)
{
    m2g_node *n = (m2g_node *)nj_host_alloc(vm, (nj_size)sizeof(*n));
    if (!n) return NULL;
    n->doc = doc;
    return n;
}

static void node_set_name(nj_vm *vm, m2g_node *n, const char *s, size_t len)
{
    if (n->name) nj_host_free(vm, n->name);
    n->name = xdup_n(vm, s, len);
}

static void node_set_ns(nj_vm *vm, m2g_node *n, const char *s)
{
    if (n->ns) nj_host_free(vm, n->ns);
    n->ns = s ? m2g_strdup(vm, s) : NULL;
}

const char *m2g_node_attr(m2g_node *n, const char *name)
{
    int i;
    if (!n || !name) return NULL;
    for (i = 0; i < n->novr; i++)
        if (xseq(n->ovr[i].name, name))
            return n->ovr[i].value;
    for (i = 0; i < n->nattrs; i++)
        if (xseq(n->attrs[i].name, name))
            return n->attrs[i].value;
    return NULL;
}

const char *m2g_node_override(const m2g_node *n, const char *name)
{
    int i;
    if (!n || !name) return NULL;
    for (i = 0; i < n->novr; i++)
        if (xseq(n->ovr[i].name, name)) return n->ovr[i].value;
    return NULL;
}

void m2g_node_clear_overrides(nj_vm *vm, m2g_node *n)
{
    int i;
    if (!vm || !n) return;
    for (i = 0; i < n->novr; i++) {
        if (n->ovr[i].name) nj_host_free(vm, n->ovr[i].name);
        if (n->ovr[i].value) nj_host_free(vm, n->ovr[i].value);
    }
    if (n->ovr) nj_host_free(vm, n->ovr);
    n->ovr = NULL;
    n->novr = 0;
    n->capovr = 0;
}

void m2g_node_set_override(nj_vm *vm, m2g_node *n, const char *name,
                           const char *value)
{
    int i;
    if (!vm || !n || !name) return;
    for (i = 0; i < n->novr; i++) {
        if (xseq(n->ovr[i].name, name)) {
            if (n->ovr[i].value) nj_host_free(vm, n->ovr[i].value);
            n->ovr[i].value = value ? m2g_strdup(vm, value) : NULL;
            return;
        }
    }
    if (!value) return;
    if (n->novr == n->capovr) {
        int cap = n->capovr ? n->capovr * 2 : 4;
        m2g_attr *a = (m2g_attr *)nj_host_alloc(vm, (nj_size)cap * sizeof(*a));
        if (!a) return;
        if (n->ovr) {
            memcpy(a, n->ovr, (size_t)n->novr * sizeof(*a));
            nj_host_free(vm, n->ovr);
        }
        n->ovr = a;
        n->capovr = cap;
    }
    n->ovr[n->novr].name = m2g_strdup(vm, name);
    n->ovr[n->novr].value = m2g_strdup(vm, value);
    if (n->ovr[n->novr].name && n->ovr[n->novr].value) n->novr++;
}

static void xnotify_attr_changed(nj_vm *vm, m2g_node *n)
{
    if (!n || !n->doc || !n->doc->image) return;
    m2g_image_on_href_change(vm, n);
    if (m2g_node_is_animation(n)) m2g_anim_rebuild(vm, n->doc);
    m2g_image_changed(vm, n->doc->image);
}

void m2g_node_set_attr(nj_vm *vm, m2g_node *n, const char *name,
                       const char *value)
{
    int i;
    if (!n || !name) return;
    for (i = 0; i < n->nattrs; i++) {
        if (xseq(n->attrs[i].name, name)) {
            if (!value) {
                int j;
                nj_host_free(vm, n->attrs[i].name);
                nj_host_free(vm, n->attrs[i].value);
                for (j = i + 1; j < n->nattrs; j++)
                    n->attrs[j - 1] = n->attrs[j];
                n->nattrs--;
                xnotify_attr_changed(vm, n);
                return;
            }
            if (n->attrs[i].value) nj_host_free(vm, n->attrs[i].value);
            n->attrs[i].value = m2g_strdup(vm, value);
            xnotify_attr_changed(vm, n);
            return;
        }
    }
    if (!value) return;
    if (n->nattrs == n->capattrs) {
        int nc = n->capattrs ? n->capattrs * 2 : 8;
        m2g_attr *na = (m2g_attr *)nj_host_alloc(
            vm, (nj_size)((size_t)nc * sizeof(*na)));
        if (!na) return;
        if (n->attrs) {
            for (i = 0; i < n->nattrs; i++) na[i] = n->attrs[i];
            nj_host_free(vm, n->attrs);
        }
        n->attrs = na;
        n->capattrs = nc;
    }
    n->attrs[n->nattrs].name = m2g_strdup(vm, name);
    n->attrs[n->nattrs].value = m2g_strdup(vm, value);
    n->nattrs++;
    xnotify_attr_changed(vm, n);
}

void m2g_node_remove_attr(nj_vm *vm, m2g_node *n, const char *name)
{
    m2g_node_set_attr(vm, n, name, NULL);
}

void m2g_set_id(nj_vm *vm, m2g_node *n, const char *id)
{
    m2g_node_set_attr(vm, n, "id", id);
}

void m2g_node_detach(m2g_node *n)
{
    m2g_node *p, *prev = NULL, *cur;
    if (!n || !n->parent) return;
    p = n->parent;
    cur = p->first;
    while (cur && cur != n) { prev = cur; cur = cur->next; }
    if (cur != n) { n->parent = NULL; n->next = NULL; return; }
    if (prev) prev->next = n->next;
    else p->first = n->next;
    if (p->last == n) p->last = prev;
    n->parent = NULL;
    n->next = NULL;
    if (n->doc && n->doc->root_elem == n)
        n->doc->root_elem = NULL;
}

void m2g_node_append(m2g_doc *d, m2g_node *parent, m2g_node *child)
{
    if (!parent || !child) return;
    if (child->parent) m2g_node_detach(child);
    child->parent = parent;
    child->next = NULL;
    if (parent->last) parent->last->next = child;
    else parent->first = child;
    parent->last = child;
    if (d && parent == &d->root) d->root_elem = child;
}

void m2g_node_insert_before(m2g_doc *d, m2g_node *parent, m2g_node *child,
                            m2g_node *ref)
{
    m2g_node *prev = NULL, *cur;
    if (!parent || !child) return;
    if (!ref) { m2g_node_append(d, parent, child); return; }
    if (child == ref) return;
    cur = parent->first;
    while (cur && cur != ref) { prev = cur; cur = cur->next; }
    if (cur != ref) return;
    if (child->parent) m2g_node_detach(child);
    prev = NULL;
    cur = parent->first;
    while (cur && cur != ref) { prev = cur; cur = cur->next; }
    if (cur != ref) return;
    child->parent = parent;
    child->next = ref;
    if (prev) prev->next = child;
    else parent->first = child;
    if (!parent->last) parent->last = child;
    if (d && parent == &d->root) d->root_elem = parent->first;
}

int m2g_node_is_ancestor(m2g_node *anc, m2g_node *node)
{
    m2g_node *p = node;
    while (p) {
        if (p == anc) return 1;
        p = p->parent;
    }
    return 0;
}

m2g_doc *m2g_doc_new_empty(nj_vm *vm)
{
    m2g_doc *d = (m2g_doc *)nj_host_alloc(vm, (nj_size)sizeof(*d));
    m2g_node *svg;
    if (!d) return NULL;
    d->root.doc = d;
    node_set_name(vm, &d->root, "#document", 9);
    d->width = 100;
    d->height = 100;
    d->current_scale = 1.0f;
    d->current_rotate = 0.0f;
    d->current_time = 0.0f;
    d->current_tx = 0.0f;
    d->current_ty = 0.0f;
    d->focus = NULL;
    d->current_translate.x = 0.0f;
    d->current_translate.y = 0.0f;
    d->current_translate.live = d;
    svg = m2g_doc_create_element(vm, d, M2G_NS_SVG, "svg");
    if (!svg) {
        m2g_doc_destroy(vm, d);
        return NULL;
    }
    d->root_elem = svg;
    m2g_node_append(d, &d->root, svg);
    return d;
}

m2g_node *m2g_doc_create_element(nj_vm *vm, m2g_doc *d, const char *ns,
                                 const char *qname)
{
    m2g_node *n;
    const char *colon;
    if (!vm || !d || !qname) return NULL;
    n = node_alloc(vm, d);
    if (!n) return NULL;
    colon = qname;
    {
        const char *p = qname;
        while (*p) { if (*p == ':') { colon = p + 1; break; } p++; }
    }
    node_set_name(vm, n, colon, xslen(colon));
    node_set_ns(vm, n, ns ? ns : M2G_NS_SVG);
    return n;
}

int m2g_elem_supported(const char *name)
{
    static const char *const names[] = {
        "rect", "circle", "ellipse", "line", "path", "use", "image",
        "text", "a", "g", "polyline", "polygon", "svg", "defs",
        "switch", "title", "desc", "metadata", "style", "animate",
        "animateColor", "animateTransform", "animateMotion", "set",
        "stop", "linearGradient", "radialGradient", "tspan"
    };
    unsigned i;
    if (!name) return 0;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (xseq(name, names[i])) return 1;
    return 0;
}

static int xelem_is_anim(const char *name)
{
    return name && (xseq(name, "animate") || xseq(name, "animateColor") ||
                    xseq(name, "animateTransform") ||
                    xseq(name, "animateMotion") || xseq(name, "set"));
}

static int xelem_is_desc(const char *name)
{
    return name && (xseq(name, "title") || xseq(name, "desc") ||
                    xseq(name, "metadata"));
}

static int xelem_is_leaf(const char *name)
{
    return name && (xseq(name, "rect") || xseq(name, "circle") ||
                    xseq(name, "ellipse") || xseq(name, "line") ||
                    xseq(name, "path") || xseq(name, "polyline") ||
                    xseq(name, "polygon") || xseq(name, "image") ||
                    xseq(name, "use") || xseq(name, "stop"));
}

int m2g_child_allowed(const m2g_node *parent, const char *child)
{
    const char *pn = parent && parent->name ? parent->name : "#document";
    if (!child || !m2g_elem_supported(child)) return 0;
    if (xseq(pn, "#document")) return xseq(child, "svg");
    if (xseq(pn, "title") || xseq(pn, "desc")) return 0;
    if (xelem_is_desc(child)) return 1;
    if (xelem_is_anim(child)) {
        if (xseq(pn, "stop") || xelem_is_anim(pn)) return 0;
        return 1;
    }
    if (xelem_is_anim(pn) || xseq(pn, "stop")) return 0;
    if (xelem_is_leaf(pn)) return 0;
    if (xseq(pn, "text") || xseq(pn, "tspan"))
        return xseq(child, "tspan") || xseq(child, "a");
    if (xseq(pn, "linearGradient") || xseq(pn, "radialGradient"))
        return xseq(child, "stop");
    return 1;
}

m2g_node *m2g_doc_root(m2g_doc *d) { return d ? &d->root : NULL; }
m2g_node *m2g_doc_root_element(m2g_doc *d) { return d ? d->root_elem : NULL; }

static m2g_node *node_next_preorder(m2g_node *n, m2g_node *root)
{
    if (!n || !root) return NULL;
    if (n->first) return n->first;
    while (n && n != root && !n->next) n = n->parent;
    if (!n || n == root) return NULL;
    return n->next;
}

static void node_free_single(nj_vm *vm, m2g_node *n)
{
    int i;
    if (!vm || !n) return;
    if (n->name) nj_host_free(vm, n->name);
    if (n->ns) nj_host_free(vm, n->ns);
    if (n->text) nj_host_free(vm, n->text);
    for (i = 0; i < n->nattrs; i++) {
        if (n->attrs[i].name) nj_host_free(vm, n->attrs[i].name);
        if (n->attrs[i].value) nj_host_free(vm, n->attrs[i].value);
    }
    if (n->attrs) nj_host_free(vm, n->attrs);
    m2g_node_clear_overrides(vm, n);
    nj_host_free(vm, n);
}

m2g_node *m2g_doc_get_element_by_id(m2g_doc *d, const char *id)
{
    m2g_node *root, *n;
    if (!d || !id) return NULL;
    root = d->root_elem;
    for (n = root; n; n = node_next_preorder(n, root)) {
        const char *v = m2g_node_attr(n, "id");
        if (v && xseq(v, id)) return n;
    }
    return NULL;
}

void m2g_doc_destroy_children(nj_vm *vm, m2g_node *n)
{
    m2g_node *c;
    if (!vm || !n) return;
    c = n->first;
    while (c) {
        if (c->first) { c = c->first; continue; }
        while (c) {
            m2g_node *next = c->next;
            m2g_node *parent = c->parent;
            node_free_single(vm, c);
            if (parent == n) {
                if (!next) {
                    n->first = n->last = NULL;
                    c = NULL;
                    break;
                }
                c = next;
                break;
            }
            if (next) { c = next; break; }
            c = parent;
        }
    }
    if (n->doc && n == &n->doc->root)
        n->doc->root_elem = NULL;
}

void m2g_doc_destroy(nj_vm *vm, m2g_doc *d)
{
    m2g_node *root;
    if (!vm || !d) return;
    m2g_anim_free(vm, d);
    m2g_doc_destroy_children(vm, &d->root);
    root = &d->root;
    if (root->name) nj_host_free(vm, root->name);
    if (root->ns) nj_host_free(vm, root->ns);
    if (root->text) nj_host_free(vm, root->text);
    if (root->attrs) {
        int i;
        for (i = 0; i < root->nattrs; i++) {
            if (root->attrs[i].name) nj_host_free(vm, root->attrs[i].name);
            if (root->attrs[i].value) nj_host_free(vm, root->attrs[i].value);
        }
        nj_host_free(vm, root->attrs);
    }
    m2g_node_clear_overrides(vm, root);
    nj_host_free(vm, d);
}

/* ------------------------------------------------------------------ */
/* XML parser                                                          */
/* ------------------------------------------------------------------ */

typedef struct parser {
    nj_vm *vm;
    m2g_doc *doc;
    const unsigned char *s;
    size_t len;
    size_t pos;
    char *err;
    size_t errcap;
    int failed;
} parser;

static void perr(parser *p, const char *msg)
{
    size_t i, n;
    if (p->failed) return;
    p->failed = 1;
    if (!p->err || p->errcap == 0) return;
    n = xslen(msg);
    if (n + 1 > p->errcap) n = p->errcap - 1;
    for (i = 0; i < n; i++) p->err[i] = msg[i];
    p->err[n] = 0;
}

static int p_eof(parser *p) { return p->pos >= p->len; }
static char p_peek(parser *p) { return p_eof(p) ? 0 : (char)p->s[p->pos]; }
static int p_starts(parser *p, const char *lit)
{
    size_t n = xslen(lit);
    if (p->pos + n > p->len) return 0;
    return xseq_n((const char *)(p->s + p->pos), lit, n);
}

static void p_skip_ws(parser *p)
{
    while (!p_eof(p) && is_space((char)p->s[p->pos])) p->pos++;
}

static int p_skip_until(parser *p, const char *end)
{
    size_t n = xslen(end);
    while (p->pos + n <= p->len) {
        if (xseq_n((const char *)(p->s + p->pos), end, n)) {
            p->pos += n;
            return 1;
        }
        p->pos++;
    }
    p->pos = p->len;
    return 0;
}

static void p_skip_decl(parser *p)
{
    int in_quote = 0, bracket = 0;
    while (!p_eof(p)) {
        char c = (char)p->s[p->pos++];
        if (in_quote) {
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') { in_quote = c; continue; }
        if (c == '[') { bracket++; continue; }
        if (c == ']') { if (bracket > 0) bracket--; continue; }
        if (c == '>' && bracket == 0) return;
    }
}

static int p_name(parser *p, char *out, size_t cap)
{
    size_t n = 0;
    int overflow = 0;
    while (!p_eof(p)) {
        char c = (char)p->s[p->pos];
        if (is_alpha(c) || is_digit(c) || c == '_' || c == '-' ||
            c == ':' || c == '.') {
            if (n + 1 < cap) out[n++] = c;
            else overflow = 1;
            p->pos++;
        } else {
            break;
        }
    }
    out[n] = 0;
    if (overflow) {
        perr(p, "XML name too long");
        return 0;
    }
    return 1;
}

static char *p_parse_attr_value(parser *p)
{
    xbuf b;
    char q;
    size_t start, i, rn;
    const unsigned char *raw;
    if (p->pos >= p->len) { perr(p, "missing attribute value"); return NULL; }
    q = (char)p->s[p->pos];
    if (q != '"' && q != '\'') { perr(p, "unquoted attribute"); return NULL; }
    p->pos++;
    start = p->pos;
    while (p->pos < p->len && (char)p->s[p->pos] != q) p->pos++;
    if (p->pos >= p->len) { perr(p, "unterminated attribute"); return NULL; }
    xb_reset(&b, p->vm);
    raw = p->s + start;
    rn = p->pos - start;
    i = 0;
    while (i < rn) {
        if (raw[i] == '&') {
            size_t ni = i;
            unsigned long cp;
            if (parse_entity((const char *)raw, rn, &ni, &cp)) {
                xb_put_cp(&b, cp);
                i = ni;
                continue;
            }
            if (b.s) nj_host_free(p->vm, b.s);
            perr(p, "invalid XML entity in attribute");
            return NULL;
        }
        if (raw[i] == '<') {
            if (b.s) nj_host_free(p->vm, b.s);
            perr(p, "unescaped '<' in attribute");
            return NULL;
        }
        xb_putc(&b, (char)raw[i++]);
    }
    p->pos++;
    if (b.bad) {
        if (b.s) nj_host_free(p->vm, b.s);
        perr(p, "out of memory");
        return NULL;
    }
    return xb_take(&b);
}

static void p_text_append(parser *p, m2g_node *n, const char *s, size_t len,
                          int decode)
{
    xbuf b;
    m2g_node *textnode;
    if (!n || !len) return;
    xb_reset(&b, p->vm);
    if (decode) {
        size_t i = 0;
        while (i < len) {
            if (s[i] == '&') {
                size_t ni = i;
                unsigned long cp;
                if (parse_entity(s, len, &ni, &cp)) {
                    xb_put_cp(&b, cp);
                    i = ni;
                    continue;
                }
                if (b.s) nj_host_free(p->vm, b.s);
                perr(p, "invalid XML entity in character data");
                return;
            }
            if (s[i] == ']' && i + 2 < len && s[i + 1] == ']' &&
                s[i + 2] == '>') {
                if (b.s) nj_host_free(p->vm, b.s);
                perr(p, "']]>' in character data");
                return;
            }
            xb_putc(&b, s[i++]);
        }
    } else {
        xb_putn(&b, s, len);
    }
    if (b.bad) {
        if (b.s) nj_host_free(p->vm, b.s);
        perr(p, "out of memory");
        return;
    }
    /* Descriptive elements carry text but are not drawn. */
    if (b.len > 0 && n && n->name &&
        (xseq(n->name, "title") || xseq(n->name, "desc"))) {
        textnode = n;
    } else {
        /* Text inside <tspan> belongs to the enclosing <text>; the renderer
         * draws one string per text element. */
        textnode = n;
        while (textnode && textnode->name && xseq(textnode->name, "tspan"))
            textnode = textnode->parent;
    }
    if (b.len > 0 && (!textnode || !textnode->name ||
                      (!xseq(textnode->name, "text") &&
                       !xseq(textnode->name, "title") &&
                       !xseq(textnode->name, "desc")))) {
        size_t k;
        for (k = 0; k < b.len; k++) {
            if (!is_space(b.s[k])) {
                if (b.s) nj_host_free(p->vm, b.s);
                perr(p, "character data outside text element");
                return;
            }
        }
        if (b.s) nj_host_free(p->vm, b.s);
        return;
    }
    if (textnode) n = textnode;
    if (b.len > 0) {
        size_t old = xslen(n->text);
        char *nt = (char *)nj_host_alloc(p->vm, (nj_size)(old + b.len + 1u));
        if (nt) {
            if (n->text) {
                xcopy(nt, n->text, old);
                nj_host_free(p->vm, n->text);
            }
            xcopy(nt + old, b.s, b.len);
            nt[old + b.len] = 0;
            n->text = nt;
        } else {
            perr(p, "out of memory");
        }
    }
    if (b.s) nj_host_free(p->vm, b.s);
}

static const char *ns_lookup(m2g_node *n, const char *prefix, size_t plen)
{
    m2g_node *cur = n;
    while (cur) {
        int i;
        for (i = 0; i < cur->nattrs; i++) {
            const char *nm = cur->attrs[i].name;
            if (plen == 0) {
                if (xseq(nm, "xmlns")) return cur->attrs[i].value;
            } else {
                if (nm[0] == 'x' && xseq_n(nm, "xmlns:", 6) &&
                    xseq_n(nm + 6, prefix, plen) && nm[6 + plen] == 0)
                    return cur->attrs[i].value;
            }
        }
        cur = cur->parent;
    }
    return NULL;
}

static int xval_in_list(const char *v, const char *const *vals, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (xseq(v, vals[i])) return 1;
    }
    return 0;
}

static int xval_par_ok(const char *v)
{
    static const char *const align[] = {
        "none", "xMinYMin", "xMinYMid", "xMinYMax",
        "xMidYMin", "xMidYMid", "xMidYMax",
        "xMaxYMin", "xMaxYMid", "xMaxYMax"
    };
    const char *p = v;
    size_t n;
    int i;

    while (xspace(*p)) p++;
    n = 0;
    while (p[n] && !xspace(p[n])) n++;
    if (xtoken_is(p, n, "defer")) {
        p += n;
        while (xspace(*p)) p++;
        n = 0;
        while (p[n] && !xspace(p[n])) n++;
    }
    for (i = 0; i < (int)(sizeof(align) / sizeof(align[0])); i++) {
        if (xtoken_is(p, n, align[i])) break;
    }
    if (i == (int)(sizeof(align) / sizeof(align[0]))) return 0;
    p += n;
    while (xspace(*p)) p++;
    if (!*p) return 1;
    n = 0;
    while (p[n] && !xspace(p[n])) n++;
    if (!xtoken_is(p, n, "meet") && !xtoken_is(p, n, "slice")) return 0;
    p += n;
    while (xspace(*p)) p++;
    return *p == 0;
}

static int xval_viewbox_ok(const char *v)
{
    const char *p = v;
    float vb[4];
    int i;

    for (i = 0; i < 4; i++) {
        if (i > 0) {
            int sep = 0;
            while (xspace(*p)) {
                p++;
                sep = 1;
            }
            if (*p == ',') {
                p++;
                sep = 1;
                while (xspace(*p)) p++;
            }
            if (!sep) return 0;
        }
        if (!parse_f_advance(&p, &vb[i], 0) || !isfinite(vb[i])) return 0;
    }
    while (xspace(*p)) p++;
    if (*p) return 0;
    return vb[2] >= 0.0f && vb[3] >= 0.0f;
}

/* Validate a single SVG presentation/geometry attribute value.  Attributes
 * outside SVG Tiny's supported trait table are intentionally left alone:
 * they may be namespace declarations, animation timing, or uDOM-only data. */
static int xval_trait_ok(const char *name, const char *v, nj_vm *vm)
{
    static const char *const display[] = { "inline", "none", "inherit" };
    static const char *const visibility[] = { "visible", "hidden", "inherit" };
    static const char *const fill_rule[] = { "nonzero", "evenodd", "inherit" };
    static const char *const linecap[] = { "butt", "round", "square", "inherit" };
    static const char *const linejoin[] = { "miter", "round", "bevel", "inherit" };
    static const char *const anchor[] = { "start", "middle", "end", "inherit" };
    static const char *const fstyle[] = { "normal", "italic", "oblique", "inherit" };
    static const char *const pe[] = {
        "visiblePainted", "visibleFill", "visibleStroke", "visible",
        "painted", "fill", "stroke", "all", "none", "inherit"
    };
    static const char *const fsize[] = {
        "xx-small", "x-small", "small", "medium", "large", "x-large",
        "xx-large", "smaller", "larger", "inherit"
    };
    float f;
    int r;

    if (!name || !v) return 0;
    if (xseq(name, "display")) return xval_in_list(v, display, 3);
    if (xseq(name, "visibility")) return xval_in_list(v, visibility, 3);
    if (xseq(name, "fill-rule")) return xval_in_list(v, fill_rule, 3);
    if (xseq(name, "stroke-linecap")) return xval_in_list(v, linecap, 4);
    if (xseq(name, "stroke-linejoin")) return xval_in_list(v, linejoin, 4);
    if (xseq(name, "text-anchor")) return xval_in_list(v, anchor, 4);
    if (xseq(name, "font-style")) return xval_in_list(v, fstyle, 4);
    if (xseq(name, "pointer-events")) return xval_in_list(v, pe, 10);
    if (xseq(name, "font-size")) {
        if (xval_in_list(v, fsize, 10)) return 1;
        r = m2g_parse_length(v, &f);
        return r >= 0 && isfinite(f) && f >= 0.0f;
    }
    if (xseq(name, "font-weight")) {
        if (xseq(v, "normal") || xseq(v, "bold") || xseq(v, "bolder") ||
            xseq(v, "lighter") || xseq(v, "inherit")) return 1;
        if (!m2g_parse_float(v, &f)) return 0;
        return f >= 100.0f && f <= 900.0f &&
               f == (float)(int)f && ((int)f % 100) == 0;
    }
    if (xseq(name, "fill") || xseq(name, "stroke") ||
        xseq(name, "color") || xseq(name, "stop-color")) {
        int cr, cg, cb;
        if (xseq(v, "none") || xseq(v, "currentColor") || xseq(v, "inherit"))
            return 1;
        return m2g_color_parse(v, &cr, &cg, &cb);
    }
    if (xseq(name, "opacity") || xseq(name, "fill-opacity") ||
        xseq(name, "stroke-opacity") || xseq(name, "stop-opacity")) {
        r = m2g_parse_length(v, &f);
        if (r < 0 || !isfinite(f)) return 0;
        if (r == 0) f /= 100.0f;
        return f >= 0.0f && f <= 1.0f;
    }
    if (xseq(name, "stroke-miterlimit")) {
        r = m2g_parse_length(v, &f);
        return r >= 0 && isfinite(f) && f >= 1.0f;
    }
    if (xseq(name, "x") || xseq(name, "y") || xseq(name, "cx") ||
        xseq(name, "cy") || xseq(name, "x1") || xseq(name, "y1") ||
        xseq(name, "x2") || xseq(name, "y2") ||
        xseq(name, "stroke-dashoffset")) {
        r = m2g_parse_length(v, &f);
        return r >= 0 && isfinite(f);
    }
    if (xseq(name, "width") || xseq(name, "height") || xseq(name, "r") ||
        xseq(name, "rx") || xseq(name, "ry") ||
        xseq(name, "stroke-width")) {
        r = m2g_parse_length(v, &f);
        return r >= 0 && isfinite(f) && f >= 0.0f;
    }
    if (xseq(name, "transform")) {
        m2g_matrix tm;
        return m2g_mat_parse(v, &tm) && isfinite(tm.a) && isfinite(tm.b) &&
               isfinite(tm.c) && isfinite(tm.d) &&
               isfinite(tm.e) && isfinite(tm.f);
    }
    if (xseq(name, "viewBox")) return xval_viewbox_ok(v);
    if (xseq(name, "preserveAspectRatio")) return xval_par_ok(v);
    if (xseq(name, "d")) {
        m2g_path *p = m2g_path_new_from_d(vm, v);
        int ok = p && !p->bad;
        if (p) {
            if (p->cmd) nj_host_free(vm, p->cmd);
            nj_host_free(vm, p);
        }
        return ok;
    }
    return 1;
}

static int xval_element_ok(parser *p, m2g_node *n, const char *name)
{
    int i, r;
    const char *v;

    /* SMIL animation attributes share names with presentation traits (for
     * example fill="freeze"); their values follow SMIL, not SVG paint. */
    if (xelem_is_anim(name)) return 1;

    if (xseq(name, "rect")) {
        r = m2g_node_attr(n, "width") != NULL &&
            m2g_node_attr(n, "height") != NULL;
    } else if (xseq(name, "circle")) {
        r = m2g_node_attr(n, "r") != NULL;
    } else if (xseq(name, "ellipse")) {
        r = m2g_node_attr(n, "rx") != NULL &&
            m2g_node_attr(n, "ry") != NULL;
    } else if (xseq(name, "path")) {
        r = m2g_node_attr(n, "d") != NULL;
    } else if (xseq(name, "image")) {
        v = m2g_node_attr(n, "xlink:href");
        if (!v) v = m2g_node_attr(n, "href");
        r = v != NULL && v[0] != 0 && v[0] != '#' &&
            m2g_node_attr(n, "width") != NULL &&
            m2g_node_attr(n, "height") != NULL;
    } else {
        r = 1;
    }
    if (!r) {
        perr(p, "required attribute missing or invalid");
        return 0;
    }
    for (i = 0; i < n->nattrs; i++) {
        const char *nm = n->attrs[i].name;
        v = n->attrs[i].value;
        if (!nm || !v) continue;
        if (xseq(nm, "xmlns") || xseq_n(nm, "xmlns:", 6)) continue;
        if (strchr(nm, ':') != NULL) continue;
        if (!xval_trait_ok(nm, v, p->vm)) {
            perr(p, "attribute value is not permissible");
            return 0;
        }
    }
    return 1;
}

static m2g_node *parse_element(parser *p, m2g_node *parent, int depth)
{
    char qname[160];
    m2g_node *n;
    int selfclose = 0;
    const char *colon;

    if (depth > 128) { perr(p, "XML nesting too deep"); return NULL; }
    if (p_peek(p) != '<') { perr(p, "expected '<'"); return NULL; }
    p->pos++;
    if (!p_name(p, qname, sizeof(qname))) return NULL;
    if (!qname[0]) { perr(p, "empty element name"); return NULL; }
    colon = qname;
    {
        const char *q = qname;
        while (*q) { if (*q == ':') { colon = q + 1; break; } q++; }
    }
    if (!m2g_elem_supported(colon)) {
        perr(p, "unsupported element");
        return NULL;
    }
    if (parent && !m2g_child_allowed(parent, colon)) {
        perr(p, "element not allowed in this context");
        return NULL;
    }
    n = node_alloc(p->vm, p->doc);
    if (!n) { perr(p, "out of memory"); return NULL; }
    node_set_name(p->vm, n, colon, xslen(colon));
    n->parent = parent;

    /* attributes */
    for (;;) {
        char an[160];
        char *av;
        p_skip_ws(p);
        if (p_eof(p)) { perr(p, "unexpected end of tag"); goto fail_node; }
        if (p_peek(p) == '>') { p->pos++; break; }
        if (p_starts(p, "/>")) { p->pos += 2; selfclose = 1; break; }
        if (!p_name(p, an, sizeof(an))) goto fail_node;
        if (!an[0]) { perr(p, "bad attribute name"); goto fail_node; }
        if (m2g_node_attr(n, an)) {
            perr(p, "duplicate attribute");
            goto fail_node;
        }
        p_skip_ws(p);
        if (p_peek(p) != '=') { perr(p, "expected '='"); goto fail_node; }
        p->pos++;
        p_skip_ws(p);
        av = p_parse_attr_value(p);
        if (!av) goto fail_node;
        m2g_node_set_attr(p->vm, n, an, av);
        nj_host_free(p->vm, av);
    }

    if (!xval_element_ok(p, n, colon)) goto fail_node;

    /* namespace: prefixed element uses xmlns:prefix; unprefixed uses default
     * (falling back to the SVG namespace for lenient SVG Tiny files). */
    {
        const char *q = qname;
        int prefixed = 0;
        while (*q) { if (*q == ':') { prefixed = 1; break; } q++; }
        if (prefixed) {
            char pre[176];
            size_t pl = 0;
            while (qname[pl] && qname[pl] != ':' && pl + 1 < sizeof(pre))
                pre[pl] = qname[pl], pl++;
            pre[pl] = 0;
            {
                const char *nsv = ns_lookup(n, pre, pl);
                if (!nsv) { perr(p, "undeclared namespace prefix"); goto fail_node; }
                if (!xseq(nsv, M2G_NS_SVG)) {
                    perr(p, "unsupported element namespace");
                    goto fail_node;
                }
                node_set_ns(p->vm, n, nsv);
            }
        } else {
            const char *ns = ns_lookup(n, "", 0);
            if (ns && !xseq(ns, M2G_NS_SVG)) {
                perr(p, "unsupported element namespace");
                goto fail_node;
            }
            node_set_ns(p->vm, n, ns ? ns : M2G_NS_SVG);
        }
    }

    if (parent) m2g_node_append(p->doc, parent, n);

    if (selfclose) return n;
    for (;;) {
        size_t textstart;
        textstart = p->pos;
        while (!p_eof(p) && p_peek(p) != '<') p->pos++;
        if (p->pos > textstart) {
            p_text_append(p, n, (const char *)(p->s + textstart),
                          p->pos - textstart, 1);
        }
        if (p_eof(p)) { perr(p, "unclosed element"); return NULL; }
        if (p_starts(p, "</")) {
            char en[160];
            p->pos += 2;
            p_skip_ws(p);
            if (!p_name(p, en, sizeof(en))) return NULL;
            p_skip_ws(p);
            if (p_peek(p) != '>') { perr(p, "bad end tag"); return NULL; }
            p->pos++;
            if (!xseq(en, qname)) { perr(p, "mismatched end tag"); return NULL; }
            return n;
        }
        if (p_starts(p, "<!--")) {
            p->pos += 4;
            if (!p_skip_until(p, "-->")) {
                perr(p, "unterminated comment");
                return NULL;
            }
        } else if (p_starts(p, "<![CDATA[")) {
            size_t start;
            p->pos += 9;
            start = p->pos;
            while (!p_eof(p) && !p_starts(p, "]]>")) p->pos++;
            if (p_eof(p)) {
                perr(p, "unterminated CDATA");
                return NULL;
            }
            p_text_append(p, n, (const char *)(p->s + start),
                          p->pos - start, 0);
            p->pos += 3;
        } else if (p_starts(p, "<?")) {
            p->pos += 2;
            if (!p_skip_until(p, "?>")) {
                perr(p, "unterminated processing instruction");
                return NULL;
            }
        } else if (p_starts(p, "<!")) {
            p->pos += 2;
            p_skip_decl(p);
        } else {
            if (!parse_element(p, n, depth + 1)) return NULL;
        }
    }

fail_node:
    node_free_single(p->vm, n);
    return NULL;
}

static void parse_err_set(char *err, size_t errcap, const char *msg)
{
    size_t i;
    if (!err || errcap == 0) return;
    for (i = 0; msg && msg[i] && i + 1 < errcap; i++) err[i] = msg[i];
    err[i] = 0;
}

static unsigned long id_hash(const char *s)
{
    unsigned long h = 2166136261ul;
    while (s && *s) {
        h ^= (unsigned char)*s++;
        h *= 16777619ul;
    }
    return h;
}

/* Returns 1 if a duplicate id exists, 0 if unique, -1 on allocation failure. */
static int doc_has_duplicate_id(nj_vm *vm, m2g_doc *d)
{
    m2g_node *n;
    size_t count = 0, slots = 2, i;
    const char **table;
    if (!d || !d->root_elem) return 0;
    for (n = d->root_elem; n; n = node_next_preorder(n, d->root_elem)) {
        const char *id = m2g_node_attr(n, "id");
        if (id && id[0]) count++;
    }
    if (count < 2) return 0;
    while (slots < count * 2u) slots <<= 1;
    table = (const char **)nj_host_alloc(
        vm, (nj_size)(slots * sizeof(*table)));
    if (!table) return -1;
    for (i = 0; i < slots; i++) table[i] = NULL;
    for (n = d->root_elem; n; n = node_next_preorder(n, d->root_elem)) {
        const char *id = m2g_node_attr(n, "id");
        size_t pos;
        if (!id || !id[0]) continue;
        pos = (size_t)id_hash(id) & (slots - 1u);
        while (table[pos]) {
            if (xseq(table[pos], id)) {
                nj_host_free(vm, table);
                return 1;
            }
            pos = (pos + 1u) & (slots - 1u);
        }
        table[pos] = id;
    }
    nj_host_free(vm, table);
    return 0;
}

static int use_ref_valid(m2g_doc *d, m2g_node *use, m2g_node *extra,
                         int depth)
{
    m2g_node *target, *u;
    const char *href;
    if (!use || depth > 128) return 0;
    href = m2g_node_attr(use, "xlink:href");
    if (!href) href = m2g_node_attr(use, "href");
    if (!href || href[0] != '#' || !href[1]) return 0;
    target = m2g_doc_get_element_by_id(d, href + 1);
    if (!target && extra) {
        for (u = extra; u; u = node_next_preorder(u, extra)) {
            const char *v = m2g_node_attr(u, "id");
            if (v && xseq(v, href + 1)) {
                target = u;
                break;
            }
        }
    }
    if (!target) return 0;
    if (target == use || m2g_node_is_ancestor(target, use)) return 0;
    for (u = target; u; u = node_next_preorder(u, target)) {
        if (!u->name || !xseq(u->name, "use")) continue;
        if (!use_ref_valid(d, u, extra, depth + 1)) return 0;
    }
    return 1;
}

static int doc_uses_valid(m2g_doc *d)
{
    m2g_node *n, *root;
    if (!d || !d->root_elem) return 1;
    root = d->root_elem;
    for (n = root; n; n = node_next_preorder(n, root)) {
        if (n->name && xseq(n->name, "use") && !use_ref_valid(d, n, NULL, 0))
            return 0;
    }
    return 1;
}

int m2g_use_subtree_valid(m2g_doc *d, m2g_node *subtree)
{
    m2g_node *n;
    if (!d || !subtree) return 0;
    for (n = subtree; n; n = node_next_preorder(n, subtree)) {
        if (n->name && xseq(n->name, "use") &&
            !use_ref_valid(d, n, subtree, 0))
            return 0;
    }
    return 1;
}

m2g_doc *m2g_doc_parse(nj_vm *vm, const unsigned char *data, size_t len,
                       char *err, size_t errcap)
{
    parser p;
    m2g_doc *d;
    m2g_node *root_el;
    const char *wv, *hv;
    float w = 100.0f, h = 100.0f;

    if (err && errcap) err[0] = 0;
    if (!vm || !data || len == 0) {
        parse_err_set(err, errcap, "empty SVG stream");
        return NULL;
    }
    if (!utf8_valid(data, len)) {
        parse_err_set(err, errcap, "SVG is not valid UTF-8/XML text");
        return NULL;
    }
    d = (m2g_doc *)nj_host_alloc(vm, (nj_size)sizeof(*d));
    if (!d) {
        parse_err_set(err, errcap, "out of memory");
        return NULL;
    }
    d->root.doc = d;
    d->root_elem = NULL;
    node_set_name(vm, &d->root, "#document", 9);
    d->width = 100; d->height = 100;
    d->current_scale = 1.0f; d->current_rotate = 0.0f; d->current_time = 0.0f;
    d->current_tx = 0.0f; d->current_ty = 0.0f; d->focus = NULL;
    d->current_translate.x = 0.0f; d->current_translate.y = 0.0f;
    d->current_translate.live = d;

    p.vm = vm; p.doc = d; p.s = data; p.len = len; p.pos = 0;
    p.err = err; p.errcap = errcap; p.failed = 0;

    /* skip UTF-8 BOM */
    if (len >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF)
        p.pos = 3;
    root_el = NULL;
    while (!p_eof(&p)) {
        p_skip_ws(&p);
        if (p_eof(&p)) break;
        if (p_starts(&p, "<?")) {
            p.pos += 2;
            if (!p_skip_until(&p, "?>")) {
                perr(&p, "unterminated processing instruction");
                break;
            }
            continue;
        }
        if (p_starts(&p, "<!--")) {
            p.pos += 4;
            if (!p_skip_until(&p, "-->")) {
                perr(&p, "unterminated comment");
                break;
            }
            continue;
        }
        if (p_starts(&p, "<!")) { p.pos += 2; p_skip_decl(&p); continue; }
        if (p_starts(&p, "</")) { perr(&p, "unexpected end tag"); break; }
        if (p_peek(&p) != '<') { perr(&p, "content before root element"); break; }
        if (root_el) { perr(&p, "multiple root elements"); break; }
        root_el = parse_element(&p, &d->root, 0);
        if (!root_el || p.failed) break;
        /* parse_element already consumed the whole element tree */
    }
    if (p.failed || !root_el) {
        if (!p.failed) perr(&p, "no root element");
        m2g_doc_destroy(vm, d);
        return NULL;
    }
    d->root_elem = root_el;
    if (!root_el->name || !xseq(root_el->name, "svg")) {
        perr(&p, "root element is not svg");
        m2g_doc_destroy(vm, d);
        return NULL;
    }
    if (!root_el->ns || !xseq(root_el->ns, M2G_NS_SVG)) {
        perr(&p, "root element is not in the SVG namespace");
        m2g_doc_destroy(vm, d);
        return NULL;
    }
    {
        int dup = doc_has_duplicate_id(vm, d);
        if (dup < 0) {
            perr(&p, "out of memory");
            m2g_doc_destroy(vm, d);
            return NULL;
        }
        if (dup) {
            perr(&p, "duplicate element id");
            m2g_doc_destroy(vm, d);
            return NULL;
        }
    }
    if (!doc_uses_valid(d)) {
        perr(&p, "invalid or cyclic use reference");
        m2g_doc_destroy(vm, d);
        return NULL;
    }
    /* root viewport */
    wv = m2g_node_attr(root_el, "width");
    hv = m2g_node_attr(root_el, "height");
    if (wv) {
        int wr = m2g_parse_length(wv, &w);
        if (wr < 0 || !isfinite(w) || !(w > 0.0f)) w = 100.0f;
        else if (wr == 0) w = 100.0f * w / 100.0f;
    }
    if (hv) {
        int hr = m2g_parse_length(hv, &h);
        if (hr < 0 || !isfinite(h) || !(h > 0.0f)) h = 100.0f;
        else if (hr == 0) h = 100.0f * h / 100.0f;
    }
    if (w > 1000000.0f) w = 1000000.0f;
    if (h > 1000000.0f) h = 1000000.0f;
    d->width = (int)(w + 0.5f);
    d->height = (int)(h + 0.5f);
    if (d->width < 1) d->width = 1;
    if (d->height < 1) d->height = 1;
    return d;
}

m2g_image *m2g_image_new(nj_vm *vm, m2g_doc *doc, int width, int height)
{
    m2g_image *im = (m2g_image *)nj_host_alloc(vm, (nj_size)sizeof(*im));
    if (!im) return NULL;
    im->doc = doc;
    im->width = width > 0 ? width : 100;
    im->height = height > 0 ? height : 100;
    im->activated = 0;
    im->base = NULL;
    im->res = NULL;
    im->owner = NULL;
    im->time_inc = 0.1f;
    im->playing = 0;
    im->paused = 0;
    doc->image = im;
    m2g_anim_init(vm, doc);
    m2g_anim_update(vm, doc, doc->current_time);
    return im;
}
