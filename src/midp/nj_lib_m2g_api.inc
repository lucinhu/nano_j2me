/*
 * nano_j2me - src/midp/nj_lib_m2g_api.inc
 *
 * JSR-226 API native implementations.  Included by nj_lib_m2g.c after the
 * DOM/model helpers.  Class and native tables are in nj_lib_m2g_classes.inc.
 */

/* ------------------------------------------------------------------ */
/* Small C helpers                                                     */
/* ------------------------------------------------------------------ */
static int m2g_ceq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int m2g_cstr_arg(nj_vm *vm, nj_value *args, int idx, char *buf, int cap)
{
    nj_ref s = NJ_ARG_REF(args, idx);
    (void)vm;
    if (!s) { if (cap > 0) buf[0] = 0; return 0; }
    nj_string_to_utf8(s, buf, cap);
    return 1;
}

static void m2g_buf_ch(char *b, int cap, int *n, char c)
{
    if (*n < cap - 1) b[(*n)++] = c;
}

static void m2g_buf_s(char *b, int cap, int *n, const char *s)
{
    if (!s) return;
    while (*s) m2g_buf_ch(b, cap, n, *s++);
}

static void m2g_buf_i(char *b, int cap, int *n, int v)
{
    char t[16];
    int k = 0;
    unsigned int u;
    if (v < 0) { m2g_buf_ch(b, cap, n, '-'); u = (unsigned int)(-(v + 1)) + 1u; }
    else u = (unsigned int)v;
    if (u == 0u) { m2g_buf_ch(b, cap, n, '0'); return; }
    while (u && k < 16) { t[k++] = (char)('0' + (u % 10u)); u /= 10u; }
    while (k > 0) m2g_buf_ch(b, cap, n, t[--k]);
}

static void m2g_buf_f(char *b, int cap, int *n, float v)
{
    int neg = 0, whole, k;
    double d = (double)v;
    unsigned frac;
    if (d != d) { m2g_buf_ch(b, cap, n, '0'); return; }
    if (d < 0.0) { neg = 1; d = -d; }
    if (d > 1.0e9) d = 1.0e9;
    whole = (int)d;
    frac = (unsigned)((d - (double)whole) * 1000.0 + 0.5);
    if (frac >= 1000u) { whole++; frac -= 1000u; }
    if (neg && (whole || frac)) m2g_buf_ch(b, cap, n, '-');
    m2g_buf_i(b, cap, n, whole);
    if (frac) {
        char f[3];
        int end = 3;
        f[0] = (char)('0' + (frac / 100u));
        f[1] = (char)('0' + ((frac / 10u) % 10u));
        f[2] = (char)('0' + (frac % 10u));
        while (end > 0 && f[end - 1] == '0') end--;
        m2g_buf_ch(b, cap, n, '.');
        for (k = 0; k < end; k++) m2g_buf_ch(b, cap, n, f[k]);
    }
    b[*n < cap ? *n : cap - 1] = 0;
}

static void m2g_ftoa(float v, char *buf, int cap)
{
    int n = 0;
    if (cap <= 0) return;
    buf[0] = 0;
    m2g_buf_f(buf, cap, &n, v);
    buf[n < cap ? n : cap - 1] = 0;
}

static int m2g_float_ok(float v)
{
    return v == v && v <= 3.4028235e38f && v >= -3.4028235e38f;
}

static m2g_node *m2g_self_node(nj_vm *vm, nj_ref self)
{
    return (m2g_node *)m2g_ptr(vm, self);
}

static m2g_doc *m2g_self_doc(nj_vm *vm, nj_ref self)
{
    m2g_node *n = m2g_self_node(vm, self);
    return n ? n->doc : NULL;
}

enum {
    M2G_TR_STR = 1,
    M2G_TR_FLOAT,
    M2G_TR_RGB,
    M2G_TR_MATRIX,
    M2G_TR_RECT,
    M2G_TR_PATH,
    M2G_TR_NS
};

#define M2G_SET_STR    0x01u
#define M2G_SET_FLOAT  0x02u
#define M2G_SET_RGB    0x04u
#define M2G_SET_MATRIX 0x08u
#define M2G_SET_RECT   0x10u
#define M2G_SET_PATH   0x20u
#define M2G_SET_NS     0x40u

#define M2G_TRF_INHERIT  0x01u
#define M2G_TRF_READONLY 0x02u
#define M2G_TRF_MIN      0x04u

#define M2G_ET_SVG    (1u << 0)
#define M2G_ET_RECT   (1u << 1)
#define M2G_ET_CIRCLE (1u << 2)
#define M2G_ET_ELLIPSE (1u << 3)
#define M2G_ET_LINE   (1u << 4)
#define M2G_ET_PATH   (1u << 5)
#define M2G_ET_G      (1u << 6)
#define M2G_ET_IMAGE  (1u << 7)
#define M2G_ET_TEXT   (1u << 8)
#define M2G_ET_A      (1u << 9)
#define M2G_ET_USE    (1u << 10)
#define M2G_ET_G1 (M2G_ET_SVG | M2G_ET_RECT | M2G_ET_CIRCLE | \
                   M2G_ET_ELLIPSE | M2G_ET_LINE | M2G_ET_PATH | \
                   M2G_ET_G | M2G_ET_IMAGE | M2G_ET_TEXT | \
                   M2G_ET_A | M2G_ET_USE)
#define M2G_ET_G2 (M2G_ET_SVG | M2G_ET_TEXT | M2G_ET_G | M2G_ET_A | M2G_ET_USE)
#define M2G_ET_GT (M2G_ET_RECT | M2G_ET_CIRCLE | M2G_ET_ELLIPSE | \
                   M2G_ET_LINE | M2G_ET_PATH | M2G_ET_G | M2G_ET_IMAGE | \
                   M2G_ET_TEXT | M2G_ET_A | M2G_ET_USE)

typedef struct m2g_trait_info {
    const char *name;
    unsigned char getter;
    unsigned char setter;
    unsigned int elements;
    unsigned char flags;
    float minval;
    const char *values;
    const char *defstr;
    float deffloat;
} m2g_trait_info;

static const m2g_trait_info m2g_traits[] = {
    /* Presentation traits: SVG Tiny 1.1 table on SVGElement. */
    { "color", M2G_TR_RGB, M2G_SET_STR | M2G_SET_RGB, M2G_ET_G1,
      M2G_TRF_INHERIT, 0.0f, "inherit", NULL, 0.0f },
    { "display", M2G_TR_STR, M2G_SET_STR, M2G_ET_G1, 0,
      0.0f, "inline|none|inherit", "inline", 0.0f },
    { "fill", M2G_TR_RGB, M2G_SET_STR | M2G_SET_RGB, M2G_ET_G1,
      M2G_TRF_INHERIT, 0.0f, "none|currentColor|inherit", NULL, 0.0f },
    { "fill-rule", M2G_TR_STR, M2G_SET_STR, M2G_ET_G1, M2G_TRF_INHERIT,
      0.0f, "nonzero|evenodd|inherit", "nonzero", 0.0f },
    { "stroke", M2G_TR_RGB, M2G_SET_STR | M2G_SET_RGB, M2G_ET_G1,
      M2G_TRF_INHERIT, 0.0f, "none|currentColor|inherit", NULL, 0.0f },
    { "stroke-dashoffset", M2G_TR_FLOAT, M2G_SET_STR | M2G_SET_FLOAT,
      M2G_ET_G1, M2G_TRF_INHERIT, 0.0f, "inherit", NULL, 0.0f },
    { "stroke-linecap", M2G_TR_STR, M2G_SET_STR, M2G_ET_G1,
      M2G_TRF_INHERIT, 0.0f, "butt|round|square|inherit", "butt", 0.0f },
    { "stroke-linejoin", M2G_TR_STR, M2G_SET_STR, M2G_ET_G1,
      M2G_TRF_INHERIT, 0.0f, "miter|round|bevel|inherit", "miter", 0.0f },
    { "stroke-miterlimit", M2G_TR_FLOAT, M2G_SET_STR | M2G_SET_FLOAT,
      M2G_ET_G1, M2G_TRF_INHERIT | M2G_TRF_MIN, 1.0f, "inherit", NULL, 4.0f },
    { "stroke-width", M2G_TR_FLOAT, M2G_SET_STR | M2G_SET_FLOAT,
      M2G_ET_G1, M2G_TRF_INHERIT | M2G_TRF_MIN, 0.0f, "inherit", NULL, 1.0f },
    { "visibility", M2G_TR_STR, M2G_SET_STR, M2G_ET_G1, M2G_TRF_INHERIT,
      0.0f, "visible|hidden|inherit", "visible", 0.0f },

    /* Font properties. */
    { "font-family", M2G_TR_STR, M2G_SET_STR, M2G_ET_G2, M2G_TRF_INHERIT,
      0.0f, NULL, "User-Agent", 0.0f },
    { "font-size", M2G_TR_FLOAT, M2G_SET_STR | M2G_SET_FLOAT, M2G_ET_G2,
      M2G_TRF_INHERIT | M2G_TRF_MIN, 0.0f, "inherit", NULL, 12.0f },
    { "font-style", M2G_TR_STR, M2G_SET_STR, M2G_ET_G2, M2G_TRF_INHERIT,
      0.0f, "normal|italic|oblique|inherit", "normal", 0.0f },
    { "font-weight", M2G_TR_STR, M2G_SET_STR, M2G_ET_G2, M2G_TRF_INHERIT,
      0.0f, "normal|bold|bolder|lighter|100|200|300|400|500|600|700|800|900|inherit",
      "normal", 0.0f },
    { "text-anchor", M2G_TR_STR, M2G_SET_STR, M2G_ET_G2, M2G_TRF_INHERIT,
      0.0f, "start|middle|end|inherit", "start", 0.0f },

    /* transform (geometry elements and containers, not the svg element). */
    { "transform", M2G_TR_MATRIX, M2G_SET_MATRIX, M2G_ET_GT, 0,
      0.0f, NULL, NULL, 0.0f },

    /* Geometry. */
    { "height", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_RECT | M2G_ET_IMAGE,
      M2G_TRF_MIN, 0.0f, NULL, NULL, 0.0f },
    { "width", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_RECT | M2G_ET_IMAGE,
      M2G_TRF_MIN, 0.0f, NULL, NULL, 0.0f },
    { "x", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_RECT | M2G_ET_IMAGE |
      M2G_ET_USE | M2G_ET_TEXT, 0, 0.0f, NULL, NULL, 0.0f },
    { "y", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_RECT | M2G_ET_IMAGE |
      M2G_ET_USE | M2G_ET_TEXT, 0, 0.0f, NULL, NULL, 0.0f },
    { "rx", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_RECT | M2G_ET_ELLIPSE,
      M2G_TRF_MIN, 0.0f, NULL, NULL, 0.0f },
    { "ry", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_RECT | M2G_ET_ELLIPSE,
      M2G_TRF_MIN, 0.0f, NULL, NULL, 0.0f },
    { "cx", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_CIRCLE | M2G_ET_ELLIPSE,
      0, 0.0f, NULL, NULL, 0.0f },
    { "cy", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_CIRCLE | M2G_ET_ELLIPSE,
      0, 0.0f, NULL, NULL, 0.0f },
    { "r", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_CIRCLE, M2G_TRF_MIN,
      0.0f, NULL, NULL, 0.0f },
    { "x1", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_LINE, 0,
      0.0f, NULL, NULL, 0.0f },
    { "x2", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_LINE, 0,
      0.0f, NULL, NULL, 0.0f },
    { "y1", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_LINE, 0,
      0.0f, NULL, NULL, 0.0f },
    { "y2", M2G_TR_FLOAT, M2G_SET_FLOAT, M2G_ET_LINE, 0,
      0.0f, NULL, NULL, 0.0f },
    { "d", M2G_TR_PATH, M2G_SET_PATH, M2G_ET_PATH, 0,
      0.0f, NULL, NULL, 0.0f },

    /* The animation/links and svg element traits. */
    { "target", M2G_TR_STR, M2G_SET_STR, M2G_ET_A, 0,
      0.0f, NULL, "", 0.0f },
    { "#text", M2G_TR_STR, M2G_SET_STR, M2G_ET_TEXT, 0,
      0.0f, NULL, "", 0.0f },
    { "version", M2G_TR_STR, 0, M2G_ET_SVG, M2G_TRF_READONLY,
      0.0f, NULL, "1.1", 0.0f },
    { "baseProfile", M2G_TR_STR, 0, M2G_ET_SVG, M2G_TRF_READONLY,
      0.0f, NULL, "tiny", 0.0f },
    { "viewBox", M2G_TR_RECT, M2G_SET_RECT, M2G_ET_SVG, 0,
      0.0f, NULL, NULL, 0.0f },
    { "zoomAndPan", M2G_TR_STR, M2G_SET_STR, M2G_ET_SVG, 0,
      0.0f, "disable|magnify", "magnify", 0.0f },

    /* Namespaced xlink:href.  Stored as the QName xlink:href. */
    { "href", M2G_TR_NS, M2G_SET_NS, M2G_ET_IMAGE | M2G_ET_USE | M2G_ET_A,
      0, 0.0f, NULL, "", 0.0f }
};

static unsigned m2g_node_tagmask(const m2g_node *n)
{
    const char *s;
    if (!n || !n->name) return 0u;
    s = n->name;
    if (m2g_ceq(s, "svg")) return M2G_ET_SVG;
    if (m2g_ceq(s, "rect")) return M2G_ET_RECT;
    if (m2g_ceq(s, "circle")) return M2G_ET_CIRCLE;
    if (m2g_ceq(s, "ellipse")) return M2G_ET_ELLIPSE;
    if (m2g_ceq(s, "line")) return M2G_ET_LINE;
    if (m2g_ceq(s, "path")) return M2G_ET_PATH;
    if (m2g_ceq(s, "g")) return M2G_ET_G;
    if (m2g_ceq(s, "image")) return M2G_ET_IMAGE;
    if (m2g_ceq(s, "text")) return M2G_ET_TEXT;
    if (m2g_ceq(s, "a")) return M2G_ET_A;
    if (m2g_ceq(s, "use")) return M2G_ET_USE;
    return 0u;
}

static const m2g_trait_info *m2g_trait_by_plain(const char *name)
{
    unsigned i;
    if (!name) return NULL;
    for (i = 0u; i < (unsigned)(sizeof(m2g_traits) / sizeof(m2g_traits[0])); i++) {
        if (m2g_traits[i].getter == M2G_TR_NS) continue;
        if (m2g_ceq(m2g_traits[i].name, name)) return &m2g_traits[i];
    }
    return NULL;
}

static const m2g_trait_info *m2g_trait_by_ns(const char *ns, const char *name)
{
    unsigned i;
    if (!ns || !ns[0]) return m2g_trait_by_plain(name);
    if (!m2g_ceq(ns, M2G_NS_XLINK) || !name || !m2g_ceq(name, "href"))
        return NULL;
    for (i = 0u; i < (unsigned)(sizeof(m2g_traits) / sizeof(m2g_traits[0])); i++)
        if (m2g_traits[i].getter == M2G_TR_NS) return &m2g_traits[i];
    return NULL;
}

static const m2g_trait_info *m2g_trait_plain_arg(nj_vm *vm, nj_value *args,
                                                 int idx, m2g_node *n,
                                                 char *name, int cap)
{
    const m2g_trait_info *ti;
    m2g_cstr_arg(vm, args, idx, name, cap);
    ti = m2g_trait_by_plain(name);
    if (!ti || !(m2g_node_tagmask(n) & ti->elements)) return NULL;
    return ti;
}

static const m2g_trait_info *m2g_trait_ns_arg(nj_vm *vm, nj_value *args,
                                              int nsidx, int nameidx,
                                              m2g_node *n, char *ns, int nscap,
                                              char *name, int cap)
{
    const m2g_trait_info *ti;
    if (NJ_ARG_REF(args, nsidx))
        m2g_cstr_arg(vm, args, nsidx, ns, nscap);
    else if (nscap > 0)
        ns[0] = 0;
    m2g_cstr_arg(vm, args, nameidx, name, cap);
    ti = m2g_trait_by_ns(ns, name);
    if (!ti || !(m2g_node_tagmask(n) & ti->elements)) return NULL;
    return ti;
}

static int m2g_token_eq(const char *list, const char *v)
{
    while (*list && *list != '|') {
        if (*list != *v) return 0;
        list++;
        v++;
    }
    return *v == 0 && (*list == 0 || *list == '|');
}

static int m2g_trait_value_ok(const m2g_trait_info *ti, const char *v)
{
    const char *p;
    if (!ti->values) return 1;
    p = ti->values;
    while (*p) {
        if (m2g_token_eq(p, v)) return 1;
        while (*p && *p != '|') p++;
        if (*p == '|') p++;
    }
    return 0;
}

/* Presentation properties that may be supplied through the SVG style=""
 * attribute.  Limited to traits exposed by the JSR-226 SVGElement API. */
static int m2g_trait_styleable(const char *name)
{
    static const char *const names[] = {
        "color", "display", "fill", "fill-rule", "stroke",
        "stroke-dashoffset", "stroke-linecap", "stroke-linejoin",
        "stroke-miterlimit", "stroke-width", "visibility", "font-family",
        "font-size", "font-style", "font-weight", "text-anchor"
    };
    unsigned i;
    for (i = 0u; i < (unsigned)(sizeof(names) / sizeof(names[0])); i++)
        if (m2g_ceq(name, names[i])) return 1;
    return 0;
}

static int m2g_trait_style_value(const m2g_node *n, const char *name,
                                 char *out, size_t cap)
{
    const char *st;
    const char *p;
    size_t namelen;
    if (!n || !name || !out || cap == 0 || !m2g_trait_styleable(name))
        return 0;
    st = m2g_node_attr((m2g_node *)n, "style");
    if (!st) return 0;
    namelen = strlen(name);
    p = st;
    while (*p) {
        const char *ks, *ke, *vs, *ve;
        size_t len;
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
            len = (size_t)(ve - vs);
            if (len >= cap) len = cap - 1u;
            memcpy(out, vs, len);
            out[len] = 0;
            return 1;
        }
        if (*p == ';') p++;
    }
    return 0;
}

static const char *m2g_trait_value(m2g_node *n, const char *name,
                                   char *tmp, size_t cap)
{
    const char *ov = m2g_node_override(n, name);
    if (ov) return ov;
    if (m2g_trait_style_value(n, name, tmp, cap)) return tmp;
    return m2g_node_attr(n, name);
}

/* CSS/SVG font-weight computation: keywords are resolved against the parent
 * weight, and the computed getTrait form is always a numeric 100..900. */
static int m2g_weight_value(const char *v, int parent, int *out)
{
    char b[32];
    size_t n = 0;
    if (!v || m2g_ceq(v, "inherit")) {
        *out = parent;
        return 1;
    }
    while (*v == ' ' || *v == '\t' || *v == '\n' || *v == '\r') v++;
    while (*v && n + 1 < sizeof(b)) b[n++] = *v++;
    while (n > 0 && (b[n - 1] == ' ' || b[n - 1] == '\t' ||
                     b[n - 1] == '\n' || b[n - 1] == '\r')) n--;
    b[n] = 0;
    if (m2g_ceq(b, "normal")) *out = 400;
    else if (m2g_ceq(b, "bold")) *out = 700;
    else if (m2g_ceq(b, "bolder")) {
        if (parent < 400) *out = 400;
        else if (parent < 600) *out = 700;
        else *out = 900;
    } else if (m2g_ceq(b, "lighter")) {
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

static int m2g_weight_computed(m2g_node *n, const m2g_trait_info *ti,
                               int depth)
{
    char tmp[2048];
    const char *v;
    int parent = 400, out;
    if (!n || depth > 32) return 400;
    if (n->parent && (m2g_node_tagmask(n->parent) & ti->elements))
        parent = m2g_weight_computed(n->parent, ti, depth + 1);
    v = m2g_trait_value(n, "font-weight", tmp, sizeof(tmp));
    if (!m2g_weight_value(v, parent, &out)) return parent;
    return out;
}

static void m2g_weight_str(int w, char b[4])
{
    b[0] = (char)('0' + (w / 100) % 10);
    b[1] = (char)('0' + (w / 10) % 10);
    b[2] = (char)('0' + w % 10);
    b[3] = 0;
}

static int m2g_trait_copy(char *out, size_t cap, const char *s)
{
    size_t len;
    if (!out || cap == 0) return 0;
    if (!s) s = "";
    len = strlen(s);
    if (len >= cap) len = cap - 1u;
    memcpy(out, s, len);
    out[len] = 0;
    return 1;
}

static int m2g_trait_string_rec(m2g_node *n, const m2g_trait_info *ti,
                                char *out, size_t cap, int depth)
{
    char tmp[2048];
    const char *v;
    int use_parent;
    if (!n || !ti || !out || cap == 0) return 0;
    if (ti->name[0] == '#')
        return m2g_trait_copy(out, cap, n->text ? n->text : "");
    if (m2g_ceq(ti->name, "font-weight")) {
        char b[4];
        m2g_weight_str(m2g_weight_computed(n, ti, 0), b);
        return m2g_trait_copy(out, cap, b);
    }
    v = m2g_trait_value(n, ti->name, tmp, sizeof(tmp));
    use_parent = (v && m2g_ceq(v, "inherit")) ||
                 (!v && (ti->flags & M2G_TRF_INHERIT));
    if (use_parent && depth < 32 && n->parent &&
        (m2g_node_tagmask(n->parent) & ti->elements))
        return m2g_trait_string_rec(n->parent, ti, out, cap, depth + 1);
    if (!v || m2g_ceq(v, "inherit"))
        return m2g_trait_copy(out, cap, ti->defstr ? ti->defstr : "");
    return m2g_trait_copy(out, cap, v);
}

static int m2g_trait_float_rec(m2g_node *n, const m2g_trait_info *ti,
                               float *out, int depth)
{
    char tmp[2048];
    const char *v;
    if (!n || !ti || !out) return 0;
    v = m2g_trait_value(n, ti->name, tmp, sizeof(tmp));
    if (v && !m2g_ceq(v, "inherit")) {
        int lr = m2g_parse_length(v, out);
        if (lr > 0 && isfinite(*out)) return 1;
        if (lr == 0 && isfinite(*out)) {
            if (m2g_ceq(ti->name, "font-size") && *out > 0.0f) {
                float base = ti->deffloat;
                if (depth < 32 && n->parent &&
                    (m2g_node_tagmask(n->parent) & ti->elements))
                    m2g_trait_float_rec(n->parent, ti, &base, depth + 1);
                *out = base * (*out) / 100.0f;
                return isfinite(*out) && *out > 0.0f;
            }
            {
                float vw, vh, ref = 0.0f;
                m2g_node_viewport(n, &vw, &vh);
                if (m2g_ceq(ti->name, "stroke-width") ||
                    m2g_ceq(ti->name, "stroke-dashoffset") ||
                    m2g_ceq(ti->name, "r"))
                    ref = sqrtf((vw * vw + vh * vh) * 0.5f);
                else if (m2g_ceq(ti->name, "y") ||
                         m2g_ceq(ti->name, "height") ||
                         m2g_ceq(ti->name, "cy") ||
                         m2g_ceq(ti->name, "ry") ||
                         m2g_ceq(ti->name, "y1") ||
                         m2g_ceq(ti->name, "y2"))
                    ref = vh;
                else
                    ref = vw;
                *out = ref * (*out) / 100.0f;
                return isfinite(*out) && *out >= 0.0f;
            }
        }
        return m2g_parse_float(v, out);
    }
    if ((!v && (ti->flags & M2G_TRF_INHERIT)) || (v && m2g_ceq(v, "inherit"))) {
        if (depth < 32 && n->parent &&
            (m2g_node_tagmask(n->parent) & ti->elements))
            return m2g_trait_float_rec(n->parent, ti, out, depth + 1);
    }
    *out = ti->deffloat;
    return 1;
}

static int m2g_trait_color_rec(m2g_node *n, const char *name,
                               int *r, int *g, int *b, int *has, int depth)
{
    char tmp[2048];
    const char *v;
    if (!n || depth > 32) return 0;
    v = m2g_trait_value(n, name, tmp, sizeof(tmp));
    if (!v || m2g_ceq(v, "inherit")) {
        if (depth < 32 && n->parent &&
            (m2g_node_tagmask(n->parent) & M2G_ET_G1))
            return m2g_trait_color_rec(n->parent, name, r, g, b, has,
                                       depth + 1);
        if (m2g_ceq(name, "stroke")) {
            *has = 0;
        } else {
            *r = 0; *g = 0; *b = 0; *has = 1;
        }
        return 1;
    }
    if (m2g_ceq(v, "none")) {
        if (m2g_ceq(name, "stroke") || m2g_ceq(name, "fill")) {
            *has = 0;
            return 1;
        }
        return 0;
    }
    if (m2g_ceq(v, "currentColor")) {
        if (m2g_ceq(name, "color")) return 0;
        return m2g_trait_color_rec(n, "color", r, g, b, has, depth + 1);
    }
    if (!m2g_color_parse(v, r, g, b)) return 0;
    *has = 1;
    return 1;
}

/* Current underlying (computed) trait value as a string, used as the base
 * value for SMIL animations when from/to/by leave it implicit. */
int m2g_anim_underlying(m2g_node *n, const char *name, char *out, size_t cap)
{
    const m2g_trait_info *ti;
    const char *v;
    int r, g, b, has = 0;
    float f;
    if (!n || !name || !out || cap == 0) return 0;
    out[0] = 0;
    ti = m2g_trait_by_plain(name);
    if (ti && (m2g_node_tagmask(n) & ti->elements)) {
        switch (ti->getter) {
        case M2G_TR_STR:
            return m2g_trait_string_rec(n, ti, out, cap, 0);
        case M2G_TR_FLOAT:
            if (!m2g_trait_float_rec(n, ti, &f, 0)) return 0;
            m2g_ftoa(f, out, (int)cap);
            return out[0] != 0;
        case M2G_TR_RGB:
            if (!m2g_trait_color_rec(n, name, &r, &g, &b, &has, 0))
                return 0;
            if (!has) {
                if (cap < 5) return 0;
                memcpy(out, "none", 5);
                return 1;
            }
            if (cap < 8) return 0;
            out[0] = '#';
            out[1] = "0123456789abcdef"[(r >> 4) & 15];
            out[2] = "0123456789abcdef"[r & 15];
            out[3] = "0123456789abcdef"[(g >> 4) & 15];
            out[4] = "0123456789abcdef"[g & 15];
            out[5] = "0123456789abcdef"[(b >> 4) & 15];
            out[6] = "0123456789abcdef"[b & 15];
            out[7] = 0;
            return 1;
        default:
            v = m2g_node_attr(n, name);
            if (!v) return 0;
            if (strlen(v) + 1u > cap) return 0;
            memcpy(out, v, strlen(v) + 1u);
            return 1;
        }
    }
    v = m2g_node_attr(n, name);
    if (!v) return 0;
    if (strlen(v) + 1u > cap) return 0;
    memcpy(out, v, strlen(v) + 1u);
    return 1;
}

static int m2g_path_ok_for_trait(const m2g_path *p)
{
    int i, j;
    if (!p || p->bad) return 0;
    if (p->count > 0 && p->cmd[0].cmd != 'M') return 0;
    for (i = 0; i < p->count; i++) {
        char c = p->cmd[i].cmd;
        if (c != 'M' && c != 'L' && c != 'Q' && c != 'C' && c != 'Z')
            return 0;
        if (p->cmd[i].nparam < 0 || p->cmd[i].nparam > 8) return 0;
        if (c == 'Z' && p->cmd[i].nparam != 0) return 0;
        for (j = 0; j < p->cmd[i].nparam; j++)
            if (!m2g_float_ok(p->cmd[i].p[j])) return 0;
    }
    return 1;
}

static nj_status m2g_trait_string_result(nj_vm *vm, const char *v,
                                         nj_value *ret)
{
    ret->r = nj_string_new(vm, v ? v : "");
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

static nj_status m2g_trait_store_string(nj_vm *vm, m2g_node *n,
                                        const m2g_trait_info *ti,
                                        const char *val)
{
    if (ti->flags & M2G_TRF_READONLY)
        return m2g_dom(vm, DOM_NO_MODIFICATION_ALLOWED_ERR, "readonly trait");
    if (!(ti->setter & M2G_SET_STR))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be set as a string");
    if (!val)
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "value is null");
    if (!m2g_trait_value_ok(ti, val))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "invalid trait value");
    if (ti->name[0] == '#') {
        char *copy = m2g_strdup(vm, val);
        if (!copy) return nj_throw_oom(vm);
        if (n->text) nj_host_free(vm, n->text);
        n->text = copy;
        return NJ_OK;
    }
    m2g_node_set_attr(vm, n, ti->name, val);
    return NJ_OK;
}

static int m2g_obj_is(nj_vm *vm, nj_ref r, const char *cls)
{
    nj_class *want;
    if (!r || !r->cls) return 0;
    want = nj_class_lookup(vm, cls);
    return want && nj_class_is_assignable(r->cls, want);
}

/* ------------------------------------------------------------------ */
/* EventTarget                                                         */
/* ------------------------------------------------------------------ */
NJFN(m2g_et_add)
{
    nj_ref self = NJ_THIS(args);
    nj_ref type = NJ_ARG_REF(args, 0);
    nj_ref lis = NJ_ARG_REF(args, 1);
    if (!type || !lis)
        return nj_throw(vm, "java/lang/NullPointerException", "listener argument");
    if (NJ_ARG_INT(args, 2))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "capture listeners are not supported");
    if (!m2g_listener_add(vm, self, type, lis, 1)) return NJ_ERR;
    return NJ_OK;
}

NJFN(m2g_et_remove)
{
    nj_ref self = NJ_THIS(args);
    nj_ref type = NJ_ARG_REF(args, 0);
    nj_ref lis = NJ_ARG_REF(args, 1);
    if (!type || !lis)
        return nj_throw(vm, "java/lang/NullPointerException", "listener argument");
    if (NJ_ARG_INT(args, 2))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "capture listeners are not supported");
    if (!m2g_listener_add(vm, self, type, lis, 0)) return NJ_ERR;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* SVGElement traits                                                   */
/* ------------------------------------------------------------------ */
NJFN(m2g_el_get_id)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    const char *v = n ? m2g_node_attr(n, "id") : NULL;
    ret->r = v ? nj_string_new(vm, v) : NULL;
    return (v && !ret->r) ? NJ_ERR : NJ_OK;
}

NJFN(m2g_el_set_id)
{
    nj_ref self = NJ_THIS(args);
    nj_ref s = NJ_ARG_REF(args, 0);
    m2g_node *n = m2g_self_node(vm, self);
    const char *old;
    char id[512];
    if (!s) return nj_throw(vm, "java/lang/NullPointerException", "id is null");
    if (!n || !n->doc) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "bad element");
    m2g_cstr_arg(vm, args, 0, id, (int)sizeof(id));
    old = m2g_node_attr(n, "id");
    if (old && !m2g_ceq(old, id))
        return m2g_dom(vm, DOM_NO_MODIFICATION_ALLOWED_ERR, "id is already set");
    if (id[0]) {
        m2g_node *found = m2g_doc_get_element_by_id(n->doc, id);
        if (found && found != n)
            return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "id is not unique");
    }
    m2g_set_id(vm, n, id);
    return NJ_OK;
}

NJFN(m2g_el_first_element_child)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    m2g_node *c = n ? n->first : NULL;
    while (c && c->name && c->name[0] == '#') c = c->next;
    ret->r = c ? m2g_wrap_node(vm, m2g_owner(vm, NJ_THIS(args)), c) : NULL;
    return (c && !ret->r) ? NJ_ERR : NJ_OK;
}

NJFN(m2g_el_next_element_sibling)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    m2g_node *c = n ? n->next : NULL;
    while (c && c->name && c->name[0] == '#') c = c->next;
    ret->r = c ? m2g_wrap_node(vm, m2g_owner(vm, NJ_THIS(args)), c) : NULL;
    return (c && !ret->r) ? NJ_ERR : NJ_OK;
}

NJFN(m2g_el_get_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256], val[2048];
    const m2g_trait_info *ti;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->getter != M2G_TR_STR)
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be returned as a string");
    if (!m2g_trait_string_rec(n, ti, val, sizeof(val), 0))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait value unavailable");
    return m2g_trait_string_result(vm, val, ret);
}

NJFN(m2g_el_get_trait_ns)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char ns[128], name[256], val[2048];
    const m2g_trait_info *ti;
    const char *v;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_ns_arg(vm, args, 0, 1, n, ns, (int)sizeof(ns),
                          name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->getter == M2G_TR_NS) {
        v = m2g_node_attr(n, "xlink:href");
        if (!v) v = m2g_node_attr(n, "href");
        if (!v) v = ti->defstr ? ti->defstr : "";
        if (v[0] && n->doc && n->doc->image) {
            m2g_uri_resolve(n->doc->image->base, v, val,
                            (size_t)sizeof(val));
            v = val;
        }
    } else if (ti->getter == M2G_TR_STR) {
        if (!m2g_trait_string_rec(n, ti, val, sizeof(val), 0))
            return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR,
                           "trait value unavailable");
        v = val;
    } else {
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be returned as a string");
    }
    return m2g_trait_string_result(vm, v, ret);
}

NJFN(m2g_el_set_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256], val[2048];
    const m2g_trait_info *ti;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->flags & M2G_TRF_READONLY)
        return m2g_dom(vm, DOM_NO_MODIFICATION_ALLOWED_ERR, "readonly trait");
    if (!(ti->setter & M2G_SET_STR))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be set as a string");
    if (!NJ_ARG_REF(args, 1))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "value is null");
    m2g_cstr_arg(vm, args, 1, val, (int)sizeof(val));
    return m2g_trait_store_string(vm, n, ti, val);
}

NJFN(m2g_el_set_trait_ns)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char ns[128], name[256], val[2048];
    const m2g_trait_info *ti;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_ns_arg(vm, args, 0, 1, n, ns, (int)sizeof(ns),
                          name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (!NJ_ARG_REF(args, 2))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "value is null");
    m2g_cstr_arg(vm, args, 2, val, (int)sizeof(val));
    if (ti->getter != M2G_TR_NS)
        return m2g_trait_store_string(vm, n, ti, val);
    if (m2g_ceq(n->name, "image")) {
        if (!val[0] || val[0] == '#')
            return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "invalid image URI");
    } else if (m2g_ceq(n->name, "use")) {
        m2g_node *root = n->doc ? n->doc->root_elem : NULL;
        if (root && (root == n || m2g_node_is_ancestor(root, n))) {
            m2g_node *target;
            if (!val[0])
                return m2g_dom(vm, DOM_INVALID_ACCESS_ERR,
                               "empty use reference");
            if (val[0] == '#') {
                if (!val[1])
                    return m2g_dom(vm, DOM_INVALID_ACCESS_ERR,
                                   "empty use reference");
                target = m2g_doc_get_element_by_id(n->doc, val + 1);
                if (!target || target == n ||
                    m2g_node_is_ancestor(target, n))
                    return m2g_dom(vm, DOM_INVALID_ACCESS_ERR,
                                   "invalid use reference");
            }
        }
    }
    m2g_node_set_attr(vm, n, "xlink:href", val);
    return NJ_OK;
}

NJFN(m2g_el_get_float_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256];
    const m2g_trait_info *ti;
    float v;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->getter != M2G_TR_FLOAT)
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be returned as a float");
    if (!m2g_trait_float_rec(n, ti, &v, 0))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait value is not a float");
    ret->f = v;
    return NJ_OK;
}

NJFN(m2g_el_set_float_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256], val[64];
    const m2g_trait_info *ti;
    float fv;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (!(ti->setter & M2G_SET_FLOAT))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be set as a float");
    fv = NJ_ARG_FLOAT(args, 1);
    if (!m2g_float_ok(fv) ||
        ((ti->flags & M2G_TRF_MIN) && fv < ti->minval))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "invalid float trait value");
    m2g_ftoa(fv, val, (int)sizeof(val));
    m2g_node_set_attr(vm, n, ti->name, val);
    return NJ_OK;
}

NJFN(m2g_el_get_matrix_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256];
    const m2g_trait_info *ti;
    const char *v;
    m2g_matrix m;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->getter != M2G_TR_MATRIX)
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be returned as a matrix");
    m2g_mat_ident(&m);
    v = m2g_node_attr(n, ti->name);
    if (v && v[0] && !m2g_ceq(v, "none")) {
        if (!m2g_mat_parse(v, &m) || !m2g_float_ok(m.a) ||
            !m2g_float_ok(m.b) || !m2g_float_ok(m.c) ||
            !m2g_float_ok(m.d) || !m2g_float_ok(m.e) ||
            !m2g_float_ok(m.f))
            return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                           "trait is not a matrix");
    }
    ret->r = m2g_new_matrix_from(vm, &m);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_el_set_matrix_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256], val[512];
    int k = 0;
    const m2g_trait_info *ti;
    m2g_matrix *m;
    nj_ref mo = NJ_ARG_REF(args, 1);
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (!(ti->setter & M2G_SET_MATRIX))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be set as a matrix");
    if (!mo || !m2g_obj_is(vm, mo, CN_SVGMATRIX))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "matrix is null");
    m = (m2g_matrix *)m2g_ptr(vm, mo);
    if (!m) return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "matrix is null");
    if (!m2g_float_ok(m->a) || !m2g_float_ok(m->b) || !m2g_float_ok(m->c) ||
        !m2g_float_ok(m->d) || !m2g_float_ok(m->e) || !m2g_float_ok(m->f))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "invalid matrix");
    val[0] = 0;
    m2g_buf_s(val, (int)sizeof(val), &k, "matrix(");
    m2g_buf_f(val, (int)sizeof(val), &k, m->a); m2g_buf_ch(val, (int)sizeof(val), &k, ',');
    m2g_buf_f(val, (int)sizeof(val), &k, m->b); m2g_buf_ch(val, (int)sizeof(val), &k, ',');
    m2g_buf_f(val, (int)sizeof(val), &k, m->c); m2g_buf_ch(val, (int)sizeof(val), &k, ',');
    m2g_buf_f(val, (int)sizeof(val), &k, m->d); m2g_buf_ch(val, (int)sizeof(val), &k, ',');
    m2g_buf_f(val, (int)sizeof(val), &k, m->e); m2g_buf_ch(val, (int)sizeof(val), &k, ',');
    m2g_buf_f(val, (int)sizeof(val), &k, m->f); m2g_buf_ch(val, (int)sizeof(val), &k, ')');
    val[k] = 0;
    m2g_node_set_attr(vm, n, ti->name, val);
    return NJ_OK;
}

NJFN(m2g_el_get_rect_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256];
    const m2g_trait_info *ti;
    const char *v;
    float a[5];
    int cnt;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->getter != M2G_TR_RECT)
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be returned as a rectangle");
    v = m2g_node_attr(n, ti->name);
    if (!v) { ret->r = NULL; return NJ_OK; }
    cnt = m2g_parse_float_list(v, a, 5);
    if (cnt != 4 || !m2g_float_ok(a[0]) || !m2g_float_ok(a[1]) ||
        !m2g_float_ok(a[2]) || !m2g_float_ok(a[3]) ||
        a[2] < 0.0f || a[3] < 0.0f)
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait is not a rectangle");
    ret->r = m2g_new_rect_obj(vm, &(m2g_rect){a[0], a[1], a[2], a[3]});
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_el_set_rect_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256], val[200];
    int k = 0;
    const m2g_trait_info *ti;
    m2g_rect *r;
    nj_ref ro = NJ_ARG_REF(args, 1);
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (!(ti->setter & M2G_SET_RECT))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be set as a rectangle");
    if (!ro || !m2g_obj_is(vm, ro, CN_SVGRECT))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "rect is null");
    r = (m2g_rect *)m2g_ptr(vm, ro);
    if (!r) return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "rect is null");
    if (!m2g_float_ok(r->x) || !m2g_float_ok(r->y) ||
        !m2g_float_ok(r->w) || !m2g_float_ok(r->h) ||
        r->w < 0.0f || r->h < 0.0f)
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "invalid rect trait value");
    val[0] = 0;
    m2g_buf_f(val, (int)sizeof(val), &k, r->x); m2g_buf_ch(val, (int)sizeof(val), &k, ' ');
    m2g_buf_f(val, (int)sizeof(val), &k, r->y); m2g_buf_ch(val, (int)sizeof(val), &k, ' ');
    m2g_buf_f(val, (int)sizeof(val), &k, r->w); m2g_buf_ch(val, (int)sizeof(val), &k, ' ');
    m2g_buf_f(val, (int)sizeof(val), &k, r->h);
    val[k] = 0;
    m2g_node_set_attr(vm, n, ti->name, val);
    return NJ_OK;
}

static void m2g_path_append_buf(const m2g_path *p, char *b, int cap)
{
    int i, j, n = 0;
    b[0] = 0;
    if (!p) return;
    for (i = 0; i < p->count; i++) {
        char c = p->cmd[i].cmd;
        if (n) m2g_buf_ch(b, cap, &n, ' ');
        m2g_buf_ch(b, cap, &n, c);
        for (j = 0; j < p->cmd[i].nparam && j < 8; j++) {
            m2g_buf_ch(b, cap, &n, ' ');
            m2g_buf_f(b, cap, &n, p->cmd[i].p[j]);
        }
    }
    b[n < cap ? n : cap - 1] = 0;
}

NJFN(m2g_el_get_path_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256];
    const m2g_trait_info *ti;
    const char *v;
    m2g_path *p;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->getter != M2G_TR_PATH)
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be returned as a path");
    v = m2g_node_attr(n, ti->name);
    p = m2g_path_new_from_d(vm, v);
    if (!p) return nj_throw_oom(vm);
    if (p->bad) {
        if (p->cmd) nj_host_free(vm, p->cmd);
        nj_host_free(vm, p);
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR, "trait is not a path");
    }
    ret->r = m2g_new_path_obj(vm, p);
    if (!ret->r) {
        if (p->cmd) nj_host_free(vm, p->cmd);
        nj_host_free(vm, p);
        return nj_throw_oom(vm);
    }
    return NJ_OK;
}

NJFN(m2g_el_set_path_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256], val[8192];
    const m2g_trait_info *ti;
    m2g_path *p;
    nj_ref po = NJ_ARG_REF(args, 1);
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (!(ti->setter & M2G_SET_PATH))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be set as a path");
    if (!po || !m2g_obj_is(vm, po, CN_SVGPATH))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "path is null");
    p = (m2g_path *)m2g_ptr(vm, po);
    if (!p) return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "path is null");
    if (!m2g_path_ok_for_trait(p))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "invalid path trait value");
    m2g_path_append_buf(p, val, (int)sizeof(val));
    m2g_node_set_attr(vm, n, ti->name, val);
    return NJ_OK;
}

NJFN(m2g_el_get_rgb_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256];
    const m2g_trait_info *ti;
    int r = 0, g = 0, b = 0, has = 0;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (ti->getter != M2G_TR_RGB)
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be returned as a color");
    if (!m2g_trait_color_rec(n, ti->name, &r, &g, &b, &has, 0))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait is not a color");
    if (!has) { ret->r = NULL; return NJ_OK; }
    ret->r = m2g_new_color_obj(vm, r, g, b);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_el_set_rgb_trait)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_self_node(vm, self);
    char name[256], val[80];
    int k = 0, r = 0, g = 0, b = 0;
    const m2g_trait_info *ti;
    nj_ref co = NJ_ARG_REF(args, 1);
    nj_field *f;
    if (!n) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "no element");
    ti = m2g_trait_plain_arg(vm, args, 0, n, name, (int)sizeof(name));
    if (!ti) return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "trait not supported");
    if (!(ti->setter & M2G_SET_RGB))
        return m2g_dom(vm, DOM_TYPE_MISMATCH_ERR,
                       "trait cannot be set as a color");
    if (!co || !m2g_obj_is(vm, co, CN_SVGRGB))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "color is null");
    f = m2g_ofld(vm, co, "r", "I"); if (f) r = nj_iget(vm, co, f);
    f = m2g_ofld(vm, co, "g", "I"); if (f) g = nj_iget(vm, co, f);
    f = m2g_ofld(vm, co, "b", "I"); if (f) b = nj_iget(vm, co, f);
    if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "invalid color value");
    val[0] = 0;
    m2g_buf_s(val, (int)sizeof(val), &k, "rgb(");
    m2g_buf_i(val, (int)sizeof(val), &k, r); m2g_buf_ch(val, (int)sizeof(val), &k, ',');
    m2g_buf_i(val, (int)sizeof(val), &k, g); m2g_buf_ch(val, (int)sizeof(val), &k, ',');
    m2g_buf_i(val, (int)sizeof(val), &k, b); m2g_buf_ch(val, (int)sizeof(val), &k, ')');
    val[k] = 0;
    m2g_node_set_attr(vm, n, ti->name, val);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* SVGLocatableElement and SVGSVGElement                               */
/* ------------------------------------------------------------------ */
NJFN(m2g_loc_bbox)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    float b[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int has = 0;
    m2g_node_local_bbox(vm, n, b, &has);
    if (!has) { ret->r = 0; return NJ_OK; }
    ret->r = m2g_new_rect_obj(vm, &(m2g_rect){b[0], b[1], b[2] - b[0], b[3] - b[1]});
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_loc_screen_ctm)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    m2g_doc *d = n ? n->doc : NULL;
    m2g_matrix m;
    float vw = d && d->width > 0 ? (float)d->width : 1.0f;
    float vh = d && d->height > 0 ? (float)d->height : 1.0f;
    if (!n || !m2g_node_screen_ctm(d, n, vw, vh, &m)) {
        ret->r = 0;
        return NJ_OK;
    }
    ret->r = m2g_new_matrix_from(vm, &m);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_loc_screen_bbox)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    m2g_doc *d = n ? n->doc : NULL;
    float b[4] = {0.0f, 0.0f, 0.0f, 0.0f}, ox, oy;
    float vw = d && d->width > 0 ? (float)d->width : 1.0f;
    float vh = d && d->height > 0 ? (float)d->height : 1.0f;
    int has = 0;
    m2g_matrix m;
    if (!n || !m2g_node_screen_ctm(d, n, vw, vh, &m)) {
        ret->r = 0;
        return NJ_OK;
    }
    m2g_node_local_bbox(vm, n, b, &has);
    if (!has) { ret->r = 0; return NJ_OK; }
    {
        float minx, miny, maxx, maxy;
        m2g_mat_apply(&m, b[0], b[1], &ox, &oy); minx = maxx = ox; miny = maxy = oy;
        m2g_mat_apply(&m, b[0], b[3], &ox, &oy);
        if (ox < minx) minx = ox;
        if (ox > maxx) maxx = ox;
        if (oy < miny) miny = oy;
        if (oy > maxy) maxy = oy;
        m2g_mat_apply(&m, b[2], b[3], &ox, &oy);
        if (ox < minx) minx = ox;
        if (ox > maxx) maxx = ox;
        if (oy < miny) miny = oy;
        if (oy > maxy) maxy = oy;
        m2g_mat_apply(&m, b[2], b[1], &ox, &oy);
        if (ox < minx) minx = ox;
        if (ox > maxx) maxx = ox;
        if (oy < miny) miny = oy;
        if (oy > maxy) maxy = oy;
        ret->r = m2g_new_rect_obj(vm, &(m2g_rect){minx, miny, maxx - minx, maxy - miny});
        return ret->r ? NJ_OK : nj_throw_oom(vm);
    }
}

NJFN(m2g_svg_get_scale)
{
    m2g_doc *d = m2g_self_doc(vm, NJ_THIS(args));
    ret->f = d ? d->current_scale : 1.0f;
    return NJ_OK;
}

NJFN(m2g_svg_set_scale)
{
    m2g_doc *d = m2g_self_doc(vm, NJ_THIS(args));
    float v = NJ_ARG_FLOAT(args, 0);
    if (v == 0.0f) return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "scale must not be zero");
    if (d) {
        d->current_scale = v;
        if (d->image) m2g_image_changed(vm, d->image);
    }
    return NJ_OK;
}

NJFN(m2g_svg_get_rotate)
{
    m2g_doc *d = m2g_self_doc(vm, NJ_THIS(args));
    ret->f = d ? d->current_rotate : 0.0f;
    return NJ_OK;
}

NJFN(m2g_svg_set_rotate)
{
    m2g_doc *d = m2g_self_doc(vm, NJ_THIS(args));
    if (d) {
        d->current_rotate = NJ_ARG_FLOAT(args, 0);
        if (d->image) m2g_image_changed(vm, d->image);
    }
    return NJ_OK;
}

NJFN(m2g_svg_get_translate)
{
    m2g_doc *d = m2g_self_doc(vm, NJ_THIS(args));
    if (!d) { ret->r = NULL; return NJ_OK; }
    ret->r = m2g_new_point_obj(vm, &d->current_translate);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_svg_get_time)
{
    m2g_doc *d = m2g_self_doc(vm, NJ_THIS(args));
    ret->f = d ? d->current_time : 0.0f;
    return NJ_OK;
}

NJFN(m2g_svg_set_time)
{
    m2g_doc *d = m2g_self_doc(vm, NJ_THIS(args));
    if (d) {
        d->current_time = NJ_ARG_FLOAT(args, 0);
        m2g_anim_update(vm, d, d->current_time);
        if (d->image) m2g_image_changed(vm, d->image);
    }
    return NJ_OK;
}

NJFN(m2g_svg_create_matrix)
{
    m2g_matrix m;
    m.a = NJ_ARG_FLOAT(args, 0); m.b = NJ_ARG_FLOAT(args, 1);
    m.c = NJ_ARG_FLOAT(args, 2); m.d = NJ_ARG_FLOAT(args, 3);
    m.e = NJ_ARG_FLOAT(args, 4); m.f = NJ_ARG_FLOAT(args, 5);
    ret->r = m2g_new_matrix_from(vm, &m);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_svg_create_rect)
{
    ret->r = m2g_new_rect_obj(vm, NULL);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_svg_create_path)
{
    m2g_path *p = m2g_path_new(vm);
    if (!p) return nj_throw(vm, "java/lang/OutOfMemoryError", "SVGPath");
    ret->r = m2g_new_path_obj(vm, p);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_svg_create_rgb)
{
    int r = NJ_ARG_INT(args, 0), g = NJ_ARG_INT(args, 1), b = NJ_ARG_INT(args, 2);
    if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
        return m2g_svgex(vm, SVG_INVALID_VALUE_ERR, "RGB component out of range");
    ret->r = m2g_new_color_obj(vm, r, g, b);
    return ret->r ? NJ_OK : nj_throw_oom(vm);
}

NJFN(m2g_anim_element_begin)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    m2g_anim_begin(vm, n, NJ_ARG_FLOAT(args, 0));
    return NJ_OK;
}

NJFN(m2g_anim_element_end)
{
    m2g_node *n = m2g_self_node(vm, NJ_THIS(args));
    m2g_anim_end(vm, n, NJ_ARG_FLOAT(args, 0));
    return NJ_OK;
}
