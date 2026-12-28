/*
 * nano_j2me - src/midp/nj_m2g_anim.c
 *
 * Minimal SMIL timeline support for the JSR-226 SVG Tiny model.  JSR-226
 * requires the mobile SVG animation subset (animate, set, animateColor and
 * animateTransform); this implements a small, self-contained interpolator
 * driven by the document time owned by the SVG DOM.
 */
#include "nj_m2g.h"
#include <math.h>

static int m2g_anim_add_time(nj_vm *vm, float **arr, int *n, int *cap,
                             float t);

static int a_ws(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int a_eq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b && *a == 0;
}

static int a_eq_trim(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (a_ws(*a)) a++;
    while (*a && *a == *b) { a++; b++; }
    while (a_ws(*a)) a++;
    return *a == 0 && *b == 0;
}

static int a_prefix(const char *a, const char *b, size_t n)
{
    size_t i;
    if (!a || !b) return 0;
    for (i = 0; i < n; i++) if (a[i] != b[i] || !a[i]) return 0;
    return 1;
}

int m2g_node_is_animation(const m2g_node *n)
{
    if (!n || !n->name) return 0;
    return a_eq(n->name, "animate") || a_eq(n->name, "set") ||
           a_eq(n->name, "animateColor") ||
           a_eq(n->name, "animateTransform");
}

int m2g_subtree_has_animation(const m2g_node *n)
{
    const m2g_node *c;
    if (!n) return 0;
    if (m2g_node_is_animation(n)) return 1;
    for (c = n->first; c; c = c->next)
        if (m2g_subtree_has_animation(c)) return 1;
    return 0;
}

static int scan_num(const char **pp, float *out)
{
    const char *p = *pp;
    int neg = 0, any = 0;
    float v = 0.0f, scale = 0.1f;
    while (a_ws(*p)) p++;
    if (*p == '+' || *p == '-') { neg = (*p == '-'); p++; }
    while (*p >= '0' && *p <= '9') {
        v = v * 10.0f + (float)(*p - '0');
        p++;
        any = 1;
    }
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') {
            v += (float)(*p - '0') * scale;
            scale *= 0.1f;
            p++;
            any = 1;
        }
    }
    if (!any) return 0;
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1;
        int eneg = 0, eany = 0, exp = 0;
        if (*q == '+' || *q == '-') { eneg = (*q == '-'); q++; }
        while (*q >= '0' && *q <= '9') { eany = 1; exp = exp * 10 + (int)(*q - '0'); q++; if (exp > 100) exp = 100; }
        if (eany) {
            float mul = 1.0f;
            int i;
            for (i = 0; i < exp; i++) mul *= 10.0f;
            v = eneg ? v / mul : v * mul;
            p = q;
        }
    }
    if (neg) v = -v;
    *out = v;
    *pp = p;
    return 1;
}

static void a_trim(const char **sp, size_t *np)
{
    const char *s = *sp;
    size_t n = np ? *np : 0;
    while (n > 0 && a_ws(s[0])) { s++; n--; }
    while (n > 0 && a_ws(s[n - 1])) n--;
    *sp = s;
    if (np) *np = n;
}

static int a_parse_time(const char *s, float *out)
{
    const char *p;
    float v;
    int clock = 0;
    if (!s || !out) return 0;
    a_trim(&s, NULL);
    if (!*s) return 0;
    if (a_eq_trim(s, "indefinite") || a_eq_trim(s, "click") ||
        a_eq_trim(s, "accessKey")) return 0;
    p = s;
    if (!scan_num(&p, &v)) return 0;
    if (*p == ':') {
        /* clock syntax mm:ss or hh:mm:ss */
        float acc = v;
        int parts = 0;
        clock = 1;
        while (*p == ':') {
            float q;
            p++;
            if (!scan_num(&p, &q)) return 0;
            acc = acc * 60.0f + q;
            if (++parts > 2) return 0;
        }
        v = acc;
    }
    while (a_ws(*p)) p++;
    if (*p == 0) { *out = v; return 1; }
    if (clock) return 0;
    if (*p == 'm' && p[1] == 's' && p[2] == 0) { *out = v / 1000.0f; return 1; }
    if (*p == 's' && p[1] == 0) { *out = v; return 1; }
    if ((*p == 'm' && p[1] == 'i' && p[2] == 'n' && p[3] == 0) ||
        (*p == 'm' && p[1] == 0)) { *out = v * 60.0f; return 1; }
    if (*p == 'h' && p[1] == 0) { *out = v * 3600.0f; return 1; }
    return 0;
}

static float time_attr(m2g_node *n, const char *name, int *has, int *indef)
{
    const char *s = m2g_node_attr(n, name);
    char buf[64];
    size_t len = 0;
    float v = 0.0f;
    if (has) *has = 0;
    if (indef) *indef = 0;
    if (!s) return 0.0f;
    while (a_ws(*s)) s++;
    if (a_eq_trim(s, "indefinite") || a_eq_trim(s, "click") ||
        a_eq_trim(s, "accessKey")) {
        if (indef) *indef = 1;
        return 0.0f;
    }
    /* Use the first item of a semicolon-separated list. */
    while (s[len] && s[len] != ';' && len + 1 < sizeof(buf)) len++;
    {
        size_t j = 0;
        while (j < len && s[j] && !a_ws(s[j])) { buf[j] = s[j]; j++; }
        buf[j] = 0;
        if (!buf[0]) {
            j = len;
            memcpy(buf, s, j);
            buf[j] = 0;
        }
    }
    if (a_parse_time(buf, &v)) {
        if (has) *has = 1;
        return v;
    }
    return 0.0f;
}

/* Parse a semicolon-separated SMIL timing list.  The first numeric value is
 * returned through has/first; later values are added to extra.  Event/indefinite
 * tokens set special (and click for "click"), so an explicit begin list that
 * contains only unsupported event syntax does not implicitly start at 0. */
static void parse_time_list(nj_vm *vm, const char *s, int is_begin,
                            int *has, float *first, int *special, int *click,
                            float **extra, int *nextra, int *capextra)
{
    if (has) *has = 0;
    if (first) *first = 0.0f;
    if (special) *special = 0;
    if (click) *click = 0;
    while (s && *s) {
        const char *e = s;
        const char *ts, *te;
        char buf[64];
        size_t n, i;
        float v;
        while (*e && *e != ';') e++;
        ts = s;
        te = e;
        while (ts < te && a_ws(*ts)) ts++;
        while (te > ts && a_ws(te[-1])) te--;
        n = (size_t)(te - ts);
        if (n >= sizeof(buf)) n = sizeof(buf) - 1u;
        for (i = 0; i < n; i++) buf[i] = ts[i];
        buf[n] = 0;
        if (n > 0) {
            if (is_begin && a_eq_trim(buf, "click")) {
                if (click) *click = 1;
                if (special) *special = 1;
            } else if (a_eq_trim(buf, "indefinite")) {
                if (special) *special = 1;
            } else if (a_prefix(buf, "accessKey(", 10u)) {
                if (special) *special = 1;
            } else if (a_parse_time(buf, &v)) {
                if (has && !*has) {
                    *has = 1;
                    if (first) *first = v;
                } else if (extra && nextra && capextra) {
                    (void)m2g_anim_add_time(vm, extra, nextra, capextra, v);
                }
            } else if (special) {
                *special = 1;
            }
        }
        s = *e ? e + 1 : e;
    }
}

static char *ndup(nj_vm *vm, m2g_node *n, const char *name)
{
    const char *s = m2g_node_attr(n, name);
    return s ? m2g_strdup(vm, s) : NULL;
}

/* Parse a whitespace/semicolon/comma separated list of numbers. */
static int parse_num_list(const char *s, float *out, int cap)
{
    int n = 0;
    if (!s) return 0;
    while (*s) {
        float v;
        while (a_ws(*s) || *s == ';' || *s == ',') s++;
        if (!*s) break;
        if (!scan_num(&s, &v)) return -1;
        if (!isfinite(v)) return -1;
        if (n >= cap) return -1;
        out[n++] = v;
        while (a_ws(*s) || *s == ';' || *s == ',') s++;
    }
    return n;
}

static void parse_timing_attrs(m2g_node *n, m2g_anim *a)
{
    const char *cm = m2g_node_attr(n, "calcMode");
    const char *kt = m2g_node_attr(n, "keyTimes");
    const char *ks = m2g_node_attr(n, "keySplines");
    int nk, ns;
    a->calc = 0;
    if (cm) {
        while (a_ws(*cm)) cm++;
        if (a_eq_trim(cm, "discrete")) a->calc = 1;
        else if (a_eq_trim(cm, "paced")) a->calc = 2;
        else if (a_eq_trim(cm, "spline")) a->calc = 3;
    }
    a->nkeys = 0;
    a->nsp = 0;
    nk = parse_num_list(kt, a->key_times, 32);
    if (nk >= 2 && a->key_times[0] == 0.0f) {
        int i, ok = 1;
        for (i = 0; i < nk; i++) {
            if (a->key_times[i] < 0.0f || a->key_times[i] > 1.0f) ok = 0;
            if (i && a->key_times[i] < a->key_times[i - 1]) ok = 0;
        }
        if (a->calc != 1 && a->key_times[nk - 1] != 1.0f) ok = 0;
        if (ok) a->nkeys = nk;
    }
    ns = parse_num_list(ks, a->key_splines, 31 * 4);
    if (ns > 0 && ns % 4 == 0) {
        int i, ok = 1;
        for (i = 0; i < ns; i++)
            if (a->key_splines[i] < 0.0f || a->key_splines[i] > 1.0f) ok = 0;
        if (ok && a->nkeys == 0) {
            int k;
            a->nkeys = ns / 4 + 1;
            for (k = 0; k < a->nkeys; k++)
                a->key_times[k] = (float)k / (float)(a->nkeys - 1);
        }
        if (ok && a->nkeys == ns / 4 + 1) a->nsp = ns;
    }
    if (a->calc == 3 && a->nsp == 0) a->calc = 0;
}

static float bezier_ease(float x, float x1, float y1, float x2, float y2)
{
    float lo = 0.0f, hi = 1.0f, u, bx;
    int i;
    if (x <= 0.0f) return 0.0f;
    if (x >= 1.0f) return 1.0f;
    for (i = 0; i < 24; i++) {
        u = (lo + hi) * 0.5f;
        bx = 3.0f * (1.0f - u) * (1.0f - u) * u * x1 +
             3.0f * (1.0f - u) * u * u * x2 + u * u * u;
        if (bx < x) lo = u;
        else hi = u;
    }
    u = (lo + hi) * 0.5f;
    return 3.0f * (1.0f - u) * (1.0f - u) * u * y1 +
           3.0f * (1.0f - u) * u * u * y2 + u * u * u;
}

static int parse_transform_type(const char *s)
{
    if (!s) return -1;
    while (a_ws(*s)) s++;
    if (a_eq_trim(s, "translate")) return 0;
    if (a_eq_trim(s, "scale")) return 1;
    if (a_eq_trim(s, "rotate")) return 2;
    if (a_eq_trim(s, "skewX")) return 4;
    if (a_eq_trim(s, "skewY")) return 5;
    return -1;
}

void m2g_anim_init(nj_vm *vm, m2g_doc *d)
{
    m2g_node *root, *n;
    m2g_anim **tail;
    if (!vm || !d) return;
    if (d->anims) return;
    root = d->root_elem;
    if (!root) return;
    tail = &d->anims;
    for (n = root; n; ) {
        m2g_anim *a;
        int kind = -1;
        if (n != root && n->name) {
            if (a_eq(n->name, "animate")) kind = M2G_ANIM_ANIMATE;
            else if (a_eq(n->name, "set")) kind = M2G_ANIM_SET;
            else if (a_eq(n->name, "animateColor")) kind = M2G_ANIM_COLOR;
            else if (a_eq(n->name, "animateTransform")) kind = M2G_ANIM_TRANSFORM;
        }
        if (kind >= 0 && n->parent && n->parent != &d->root) {
            const char *an = m2g_node_attr(n, "attributeName");
            if (an && *an) {
                int hasb = 0, hasd = 0, hase = 0;
                int bspecial = 0, bclick = 0;
                const char *fill = m2g_node_attr(n, "fill");
                const char *rc = m2g_node_attr(n, "repeatCount");
                const char *cm = m2g_node_attr(n, "calcMode");
                float tv, btime = 0.0f, etime = 0.0f;
                a = (m2g_anim *)nj_host_alloc(vm, (nj_size)sizeof(*a));
                if (a) {
                    a->target = n->parent;
                    a->kind = kind;
                    a->attr = m2g_strdup(vm, an);
                    a->values = ndup(vm, n, "values");
                    a->from = ndup(vm, n, "from");
                    a->to = ndup(vm, n, "to");
                    a->by = ndup(vm, n, "by");
                    a->repeat = 1.0f;
                    parse_time_list(vm, m2g_node_attr(n, "begin"), 1,
                                    &hasb, &btime, &bspecial, &bclick,
                                    &a->manual_begins, &a->nmanual_begin,
                                    &a->capmanual_begin);
                    a->begin_click = bclick;
                    a->has_begin = hasb || bspecial;
                    a->begin = hasb ? btime : 1e30f;
                    tv = time_attr(n, "dur", &hasd, NULL);
                    a->has_dur = hasd;
                    a->dur = hasd ? tv : 0.0f;
                    if (a->dur < 0.0f) a->dur = 0.0f;
                    parse_time_list(vm, m2g_node_attr(n, "end"), 0,
                                    &hase, &etime, NULL, NULL,
                                    &a->manual_ends, &a->nmanual_end,
                                    &a->capmanual_end);
                    a->has_end = hase;
                    a->end_time = hase ? etime : 0.0f;
                    if (rc) {
                        while (a_ws(*rc)) rc++;
                        if (a_eq_trim(rc, "indefinite")) a->repeat = -1.0f;
                        else if (m2g_parse_float(rc, &tv) && tv >= 0.0f) a->repeat = tv;
                    }
                    a->fill_freeze = (fill && a_eq_trim(fill, "freeze"));
                    (void)cm;
                    parse_timing_attrs(n, a);
                    if (kind == M2G_ANIM_TRANSFORM) {
                        int tt = parse_transform_type(m2g_node_attr(n, "type"));
                        a->ttype = tt >= 0 ? tt : 0;
                    }
                    n->anim = a;
                    *tail = a;
                    tail = &a->next;
                }
            }
        }
        /* advance to next node in preorder */
        if (n->first) { n = n->first; continue; }
        while (n && n != root && !n->next) n = n->parent;
        if (!n || n == root) break;
        n = n->next;
    }
}

static void clear_tree(nj_vm *vm, m2g_node *n, m2g_node *root)
{
    m2g_node *p = n;
    while (p) {
        m2g_node_clear_overrides(vm, p);
        if (p->first) { p = p->first; continue; }
        while (p && p != root && !p->next) p = p->parent;
        if (!p || p == root) break;
        p = p->next;
    }
}

static void paste(char *out, size_t cap, const char *s, size_t n)
{
    size_t i = 0;
    if (!out || cap == 0) return;
    if (n == 0) {
        while (s[n]) n++;
    }
    while (i < n && i + 1 < cap) { out[i] = s[i]; i++; }
    out[i] = 0;
}

static int fmt_num(char *out, size_t cap, float v)
{
    size_t p = 0;
    float av;
    int ip, fr;
    if (!out || cap < 2) return 0;
    if (v != v) { return 0; }
    if (v < -1e30f || v > 1e30f) return 0;
    if (v < 0.0f) { out[p++] = '-'; v = -v; }
    av = v;
    if (av > 1e9f) return 0;
    ip = (int)av;
    fr = (int)((av - (float)ip) * 1000.0f + 0.5f);
    if (fr >= 1000) { ip++; fr -= 1000; }
    {
        char digits[16];
        int dn = 0;
        if (ip == 0) digits[dn++] = '0';
        else while (ip > 0) { digits[dn++] = (char)('0' + ip % 10); ip /= 10; }
        while (dn > 0 && p + 1 < cap) out[p++] = digits[--dn];
    }
    if (fr > 0 && p + 1 < cap) {
        out[p++] = '.';
        out[p++] = (char)('0' + (fr / 100) % 10);
        out[p++] = (char)('0' + (fr / 10) % 10);
        out[p++] = (char)('0' + fr % 10);
        while (p > 0 && out[p - 1] == '0') p--;
        if (p > 0 && out[p - 1] == '.') p--;
    }
    if (p < cap) out[p] = 0;
    return p < cap;
}

static int parse_color3(const char *s, int *r, int *g, int *b)
{
    return m2g_color_parse(s, r, g, b);
}

static int interp_color(char *out, size_t cap, const char *a, const char *b, float t)
{
    int ar, ag, ab, br, bg, bb, r, g, bl;
    if (!parse_color3(a, &ar, &ag, &ab) || !parse_color3(b, &br, &bg, &bb)) return 0;
    r = ar + (int)(((float)(br - ar)) * t + (t >= 0.0f ? 0.5f : -0.5f));
    g = ag + (int)(((float)(bg - ag)) * t + (t >= 0.0f ? 0.5f : -0.5f));
    bl = ab + (int)(((float)(bb - ab)) * t + (t >= 0.0f ? 0.5f : -0.5f));
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (bl < 0) bl = 0;
    if (bl > 255) bl = 255;
    {
        static const char hex[] = "0123456789abcdef";
        if (cap < 8) return 0;
        out[0] = '#'; out[1] = hex[(r >> 4) & 15]; out[2] = hex[r & 15];
        out[3] = hex[(g >> 4) & 15]; out[4] = hex[g & 15];
        out[5] = hex[(bl >> 4) & 15]; out[6] = hex[bl & 15]; out[7] = 0;
    }
    return 1;
}

typedef struct tf {
    int type;
    float a[4];
    int n;
} tf;

static int parse_tf(const char *s, int hint, tf *o)
{
    const char *p = s;
    int type = hint;
    while (a_ws(*p)) p++;
    if (a_prefix(p, "translate(", 10)) { type = 0; p += 10; }
    else if (a_prefix(p, "scale(", 6)) { type = 1; p += 6; }
    else if (a_prefix(p, "rotate(", 7)) { type = 2; p += 7; }
    else if (a_prefix(p, "matrix(", 7)) { type = 3; p += 7; }
    else if (a_prefix(p, "skewX(", 6)) { type = 4; p += 6; }
    else if (a_prefix(p, "skewY(", 6)) { type = 5; p += 6; }
    o->n = 0;
    if (type < 0 || type == 3) { o->type = type; return 0; }
    while (o->n < 4) {
        float v;
        while (a_ws(*p)) p++;
        if (*p == 0 || *p == ')') break;
        if (!scan_num(&p, &v)) return 0;
        o->a[o->n++] = v;
        while (a_ws(*p)) p++;
        if (*p == ',') p++;
    }
    if (o->n == 0) return 0;
    if (type == 0) {
        if (o->n > 2) return 0;
        if (o->n == 1) o->a[1] = 0.0f;
        o->n = 2;
    } else if (type == 1) {
        if (o->n > 2) return 0;
        if (o->n == 1) o->a[1] = o->a[0];
        o->n = 2;
    } else if (type == 2) {
        if (o->n > 3) return 0;
        if (o->n == 1) { o->a[1] = 0.0f; o->a[2] = 0.0f; }
        else if (o->n == 2) { o->a[2] = 0.0f; }
        o->n = 3;
    } else if (type == 4 || type == 5) {
        if (o->n != 1) return 0;
    }
    o->type = type;
    return 1;
}

static int add_tf(char *out, size_t cap, const char *a, const char *b, float *tignored)
{
    tf x, y;
    int i;
    (void)tignored;
    if (!parse_tf(a, -1, &x)) return 0;
    if (!parse_tf(b, x.type, &y)) return 0;
    if (x.type != y.type || x.type == 3) return 0;
    if (x.n != y.n) return 0;
    for (i = 0; i < x.n; i++) x.a[i] += y.a[i];
    if (x.type == 0) {
        char n1[40], n2[40];
        size_t l = 10, k;
        if (!fmt_num(n1, sizeof(n1), x.a[0])) return 0;
        if (!fmt_num(n2, sizeof(n2), x.a[1])) return 0;
        if (cap < 32) return 0;
        paste(out, cap, "translate(", 10);
        for (k = 0; n1[k] && l + 1 < cap; k++) out[l++] = n1[k];
        if (l + 1 < cap) out[l++] = ',';
        for (k = 0; n2[k] && l + 1 < cap; k++) out[l++] = n2[k];
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0;
        return 1;
    }
    if (x.type == 1) {
        char n1[40], n2[40];
        size_t l = 6, k;
        if (!fmt_num(n1, sizeof(n1), x.a[0])) return 0;
        if (!fmt_num(n2, sizeof(n2), x.a[1])) return 0;
        if (cap < 32) return 0;
        paste(out, cap, "scale(", 6);
        for (k = 0; n1[k] && l + 1 < cap; k++) out[l++] = n1[k];
        if (l + 1 < cap) out[l++] = ',';
        for (k = 0; n2[k] && l + 1 < cap; k++) out[l++] = n2[k];
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0;
        return 1;
    }
    if (x.type == 4 || x.type == 5) {
        char n1[40];
        size_t l = 6, k;
        if (!fmt_num(n1, sizeof(n1), x.a[0])) return 0;
        if (cap < 24) return 0;
        paste(out, cap, x.type == 4 ? "skewX(" : "skewY(", 6);
        for (k = 0; n1[k] && l + 1 < cap; k++) out[l++] = n1[k];
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0;
        return 1;
    }
    {
        char n[3][40];
        size_t l = 7, k;
        if (!fmt_num(n[0], sizeof(n[0]), x.a[0])) return 0;
        for (i = 1; i < x.n && i < 3; i++)
            if (!fmt_num(n[i], sizeof(n[i]), x.a[i])) return 0;
        if (cap < 40) return 0;
        paste(out, cap, "rotate(", 7);
        for (i = 0; i < x.n && i < 3; i++) {
            if (i && l + 1 < cap) out[l++] = ',';
            for (k = 0; n[i][k] && l + 1 < cap; k++) out[l++] = n[i][k];
        }
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0;
        return 1;
    }
}

static int interp_tf(char *out, size_t cap, const char *a, const char *b, float t, int hint)
{
    tf x, y;
    int i;
    if (!parse_tf(a, hint, &x) || !parse_tf(b, x.type, &y)) return 0;
    if (x.type != y.type || x.n != y.n || x.type == 3) return 0;
    for (i = 0; i < x.n; i++) x.a[i] += (y.a[i] - x.a[i]) * t;
    if (x.type == 0) {
        char n1[40], n2[40];
        size_t l = 10, k;
        if (!fmt_num(n1, sizeof(n1), x.a[0])) return 0;
        if (!fmt_num(n2, sizeof(n2), x.a[1])) return 0;
        if (cap < 32) return 0;
        paste(out, cap, "translate(", 10);
        for (k = 0; n1[k] && l + 1 < cap; k++) out[l++] = n1[k];
        if (l + 1 < cap) out[l++] = ',';
        for (k = 0; n2[k] && l + 1 < cap; k++) out[l++] = n2[k];
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0; return 1;
    }
    if (x.type == 1) {
        char n1[40], n2[40];
        size_t l = 6, k;
        if (!fmt_num(n1, sizeof(n1), x.a[0])) return 0;
        if (!fmt_num(n2, sizeof(n2), x.a[1])) return 0;
        if (cap < 32) return 0;
        paste(out, cap, "scale(", 6);
        for (k = 0; n1[k] && l + 1 < cap; k++) out[l++] = n1[k];
        if (l + 1 < cap) out[l++] = ',';
        for (k = 0; n2[k] && l + 1 < cap; k++) out[l++] = n2[k];
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0; return 1;
    }
    if (x.type == 4 || x.type == 5) {
        char n1[40];
        size_t l = 6, k;
        if (!fmt_num(n1, sizeof(n1), x.a[0])) return 0;
        if (cap < 24) return 0;
        paste(out, cap, x.type == 4 ? "skewX(" : "skewY(", 6);
        for (k = 0; n1[k] && l + 1 < cap; k++) out[l++] = n1[k];
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0; return 1;
    }
    {
        char n[3][40];
        size_t l = 7, k;
        if (!fmt_num(n[0], sizeof(n[0]), x.a[0])) return 0;
        for (i = 1; i < x.n && i < 3; i++)
            if (!fmt_num(n[i], sizeof(n[i]), x.a[i])) return 0;
        if (cap < 40) return 0;
        paste(out, cap, "rotate(", 7);
        for (i = 0; i < x.n && i < 3; i++) {
            if (i && l + 1 < cap) out[l++] = ',';
            for (k = 0; n[i][k] && l + 1 < cap; k++) out[l++] = n[i][k];
        }
        if (l + 1 < cap) out[l++] = ')';
        out[l] = 0; return 1;
    }
}

static int add_numeric_lists(char *out, size_t cap, const char *a, const char *b, int sign)
{
    float x[8], y[8];
    int nx, ny, i;
    char buf[256];
    nx = m2g_parse_float_list(a, x, 8);
    ny = m2g_parse_float_list(b, y, 8);
    if (nx <= 0 || nx != ny) return 0;
    for (i = 0; i < nx; i++) {
        char n[40];
        if (!fmt_num(n, sizeof(n), x[i] + sign * y[i])) return 0;
        if (i) {
            size_t l = 0, k;
            while (buf[l]) l++;
            if (l + 1 < sizeof(buf)) buf[l++] = ' ';
            for (k = 0; n[k] && l + 1 < sizeof(buf); k++) buf[l++] = n[k];
            buf[l] = 0;
        } else {
            paste(buf, sizeof(buf), n, 0);
            {
                size_t l = 0;
                while (n[l] && l + 1 < sizeof(buf)) { buf[l] = n[l]; l++; }
                buf[l] = 0;
            }
        }
    }
    paste(out, cap, buf, 0);
    return 1;
}

static int add_color_value(char *out, size_t cap, const char *a, const char *b)
{
    int ar, ag, ab, br, bg, bb;
    static const char hex[] = "0123456789abcdef";
    if (!parse_color3(a, &ar, &ag, &ab) || !parse_color3(b, &br, &bg, &bb))
        return 0;
    ar += br; ag += bg; ab += bb;
    if (ar > 255) ar = 255;
    if (ar < 0) ar = 0;
    if (ag > 255) ag = 255;
    if (ag < 0) ag = 0;
    if (ab > 255) ab = 255;
    if (ab < 0) ab = 0;
    if (cap < 8) return 0;
    out[0] = '#'; out[1] = hex[(ar >> 4) & 15]; out[2] = hex[ar & 15];
    out[3] = hex[(ag >> 4) & 15]; out[4] = hex[ag & 15];
    out[5] = hex[(ab >> 4) & 15]; out[6] = hex[ab & 15]; out[7] = 0;
    return 1;
}

static int add_by_value(char *out, size_t cap, const char *a, const char *by)
{
    float x, y;
    if (m2g_parse_float(a, &x) && m2g_parse_float(by, &y))
        return fmt_num(out, cap, x + y);
    if (add_numeric_lists(out, cap, a, by, 1)) return 1;
    if (add_color_value(out, cap, a, by)) return 1;
    {
        tf t;
        if (parse_tf(a, -1, &t) && t.type != 3) return add_tf(out, cap, a, by, 0);
    }
    return 0;
}

static int collect_slices(const char *s, const char **pp, size_t *np, int max)
{
    const char *p = s;
    int n = 0;
    while (p && n < max) {
        const char *e = p;
        while (*e && *e != ';') e++;
        *pp++ = p;
        *np++ = (size_t)(e - p);
        n++;
        if (!*e) break;
        p = e + 1;
    }
    return n;
}

static void sample_at(char *out, size_t cap, const char *s, size_t n)
{
    while (n > 0 && a_ws(*s)) { s++; n--; }
    while (n > 0 && a_ws(s[n - 1])) n--;
    paste(out, cap, s, n);
}

static int interp_length_pair(char *out, size_t cap, const char *a,
                              const char *b, float t)
{
    float x, y, v;
    int ra = m2g_parse_length(a, &x);
    int rb = m2g_parse_length(b, &y);
    char buf[40];
    if (ra < 0 || rb < 0 || ra != rb) return 0;
    v = x + (y - x) * t;
    if (!fmt_num(buf, sizeof(buf), v)) return 0;
    if (ra == 0) {
        size_t l;
        for (l = 0; buf[l] && l + 2 < cap; l++) out[l] = buf[l];
        if (l + 1 >= cap) return 0;
        out[l++] = '%';
        out[l] = 0;
        return 1;
    }
    paste(out, cap, buf, 0);
    return 1;
}

static int interp_pair(char *out, size_t cap, const char *a, const char *b,
                       float t, int kind, int ttype)
{
    float x, y;
    if (kind == M2G_ANIM_COLOR || (kind == M2G_ANIM_ANIMATE && a[0] == '#'))
        if (interp_color(out, cap, a, b, t)) return 1;
    if (kind == M2G_ANIM_TRANSFORM) {
        if (interp_tf(out, cap, a, b, t, ttype)) return 1;
    }
    if (interp_length_pair(out, cap, a, b, t)) return 1;
    if (m2g_parse_float(a, &x) && m2g_parse_float(b, &y)) {
        if (fmt_num(out, cap, x + (y - x) * t)) return 1;
    }
    if (interp_color(out, cap, a, b, t)) return 1;
    {
        float xl[8], yl[8];
        int nx = m2g_parse_float_list(a, xl, 8);
        int ny = m2g_parse_float_list(b, yl, 8);
        if (nx > 0 && nx == ny) {
            int i;
            size_t l = 0;
            char n[40];
            for (i = 0; i < nx; i++) {
                if (!fmt_num(n, sizeof(n), xl[i] + (yl[i] - xl[i]) * t)) return 0;
                if (i && l + 1 < cap) out[l++] = ' ';
                {
                    size_t k;
                    for (k = 0; n[k] && l + 1 < cap; k++) out[l++] = n[k];
                }
            }
            out[l] = 0;
            return 1;
        }
    }
    if (t >= 0.5f) paste(out, cap, b, 0);
    else paste(out, cap, a, 0);
    return 1;
}

static float paced_distance(const char *a, const char *b, int kind, int ttype)
{
    int r1, g1, b1, r2, g2, b2;
    float x[8], y[8];
    int nx, ny, i;
    tf p, q;
    double d = 0.0;
    if (m2g_color_parse(a, &r1, &g1, &b1) &&
        m2g_color_parse(b, &r2, &g2, &b2)) {
        d = (double)(r1 - r2) * (r1 - r2) +
            (double)(g1 - g2) * (g1 - g2) + (double)(b1 - b2) * (b1 - b2);
        return (float)sqrt(d);
    }
    if (kind == M2G_ANIM_TRANSFORM &&
        parse_tf(a, ttype, &p) && parse_tf(b, p.type, &q) &&
        p.type == q.type && p.n == q.n && p.type != 3) {
        for (i = 0; i < p.n; i++) d += (double)(p.a[i] - q.a[i]) * (p.a[i] - q.a[i]);
        return (float)sqrt(d);
    }
    nx = m2g_parse_float_list(a, x, 8);
    ny = m2g_parse_float_list(b, y, 8);
    if (nx > 0 && nx == ny) {
        for (i = 0; i < nx; i++) d += (double)(x[i] - y[i]) * (x[i] - y[i]);
        return (float)sqrt(d);
    }
    return -1.0f;
}

static int build_pair(nj_vm *vm, m2g_anim *a, float frac, char *left, char *right,
                      size_t cap, int *active, float *local_t)
{
    const char *vals = a->values;
    *active = 1;
    *local_t = frac;
    if (vals && *vals) {
        const char **ps;
        size_t *ns;
        float *cum = NULL;
        const char *vp;
        int maxv = 1, n, ret = 0;
        int i, j;
        float t = frac;
        for (vp = vals; *vp; vp++)
            if (*vp == ';') maxv++;
        ps = (const char **)nj_host_alloc(
            vm, (nj_size)((size_t)maxv * sizeof(*ps)));
        ns = (size_t *)nj_host_alloc(
            vm, (nj_size)((size_t)maxv * sizeof(*ns)));
        if (!ps || !ns) goto done;
        n = collect_slices(vals, ps, ns, maxv);
        if (n <= 0) goto done;
        if (a->calc == 2 && n > 1) {
            float total = 0.0f;
            int ok = 1;
            cum = (float *)nj_host_alloc(
                vm, (nj_size)((size_t)maxv * sizeof(*cum)));
            if (!cum) goto done;
            cum[0] = 0.0f;
            for (i = 0; i + 1 < n; i++) {
                char sa[64], sb[64];
                float d;
                sample_at(sa, sizeof(sa), ps[i], ns[i]);
                sample_at(sb, sizeof(sb), ps[i + 1], ns[i + 1]);
                d = paced_distance(sa, sb, a->kind, a->ttype);
                if (d < 0.0f) { ok = 0; break; }
                total += d;
                cum[i + 1] = total;
            }
            if (ok && total > 0.0f) {
                float target = frac * total;
                float d;
                i = 0;
                while (i + 2 < n && target > cum[i + 1]) i++;
                if (i >= n - 1) i = n - 2;
                d = cum[i + 1] - cum[i];
                t = d > 0.0f ? (target - cum[i]) / d : 0.0f;
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                sample_at(left, cap, ps[i], ns[i]);
                sample_at(right, cap, ps[i + 1], ns[i + 1]);
                *local_t = t;
                ret = 1;
                goto done;
            }
        }
        if (a->nkeys == n && n > 1) {
            if (a->calc == 1) {
                i = 0;
                while (i + 1 < n && frac >= a->key_times[i + 1]) i++;
                j = i;
                t = 0.0f;
            } else {
                i = 0;
                while (i + 2 < n && frac >= a->key_times[i + 1]) i++;
                {
                    float k0 = a->key_times[i], k1 = a->key_times[i + 1];
                    t = (k1 > k0) ? (frac - k0) / (k1 - k0) : 1.0f;
                }
                if (t < 0.0f) t = 0.0f;
                if (t > 1.0f) t = 1.0f;
                if (a->calc == 3 && i < a->nsp / 4) {
                    const float *sp = &a->key_splines[i * 4];
                    t = bezier_ease(t, sp[0], sp[1], sp[2], sp[3]);
                }
                j = i + 1;
            }
        } else if (a->calc == 1) {
            i = (int)(frac * (float)n);
            if (i < 0) i = 0;
            if (i >= n) i = n - 1;
            j = i;
            t = 0.0f;
        } else {
            float pos = frac * (float)(n - 1);
            i = (int)pos;
            if (i < 0) i = 0;
            if (i >= n - 1) { i = n - 1; j = i; t = 0.0f; }
            else { j = i + 1; t = pos - (float)i; }
        }
        sample_at(left, cap, ps[i], ns[i]);
        sample_at(right, cap, ps[j], ns[j]);
        *local_t = t;
        ret = 1;
done:
        if (ps) nj_host_free(vm, ps);
        if (ns) nj_host_free(vm, ns);
        if (cum) nj_host_free(vm, cum);
        return ret;
    }
    if (a->kind == M2G_ANIM_SET) {
        const char *to = a->to ? a->to : a->from;
        if (!to) return 0;
        paste(left, cap, to, 0);
        paste(right, cap, to, 0);
        return 1;
    }
    {
        char basebuf[256], idbuf[32], tmp[256];
        const char *base = NULL;
        const char *from = a->from;
        const char *to = a->to;
        const char *by = a->by;
        if (m2g_anim_underlying(a->target, a->attr, basebuf, sizeof(basebuf)))
            base = basebuf;
        if (!base && a->kind == M2G_ANIM_TRANSFORM) {
            if (a->ttype == 1) paste(idbuf, sizeof(idbuf), "scale(1)", 0);
            else if (a->ttype == 2) paste(idbuf, sizeof(idbuf), "rotate(0)", 0);
            else if (a->ttype == 4) paste(idbuf, sizeof(idbuf), "skewX(0)", 0);
            else if (a->ttype == 5) paste(idbuf, sizeof(idbuf), "skewY(0)", 0);
            else paste(idbuf, sizeof(idbuf), "translate(0)", 0);
            base = idbuf;
        }
        if (from && to) {
            paste(left, cap, from, 0);
            paste(right, cap, to, 0);
        } else if (to) {
            paste(left, cap, base ? base : to, 0);
            paste(right, cap, to, 0);
        } else if (from && by) {
            paste(left, cap, from, 0);
            if (!add_by_value(tmp, sizeof(tmp), from, by))
                paste(right, cap, from, 0);
            else
                paste(right, cap, tmp, 0);
        } else if (from) {
            paste(left, cap, from, 0);
            paste(right, cap, base ? base : from, 0);
        } else if (by) {
            if (!base) {
                paste(left, cap, by, 0);
                paste(right, cap, by, 0);
            } else {
                paste(left, cap, base, 0);
                if (!add_by_value(tmp, sizeof(tmp), base, by))
                    paste(right, cap, base, 0);
                else
                    paste(right, cap, tmp, 0);
            }
        } else {
            *active = 0;
            return 0;
        }
        if (a->calc == 1) {
            *local_t = frac >= 1.0f ? 1.0f : 0.0f;
        } else if (a->calc == 3 && a->nsp >= 4 && a->nkeys == 2) {
            float k0 = a->key_times[0], k1 = a->key_times[1];
            float t = (k1 > k0) ? (frac - k0) / (k1 - k0) : 1.0f;
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            *local_t = bezier_ease(t, a->key_splines[0], a->key_splines[1],
                                   a->key_splines[2], a->key_splines[3]);
        }
        return 1;
    }
}

static void eval_anim(nj_vm *vm, m2g_anim *a, float now)
{
    float start, end = 0.0f, elapsed, frac = 0.0f;
    float active_end = 1e30f;
    int has_start = 0, has_end = 0, have_end_event = 0, ended = 0, i;
    char l[256], r[256], out[512];
    int active = 1;
    float local_t = 0.0f;
    if (!a || !a->target) return;
    start = 0.0f;
    if (!a->has_begin) { has_start = 1; }
    else if (a->begin <= now) { start = a->begin; has_start = 1; }
    for (i = 0; i < a->nmanual_begin; i++) {
        if (a->manual_begins[i] <= now &&
            (!has_start || a->manual_begins[i] > start)) {
            start = a->manual_begins[i];
            has_start = 1;
        }
    }
    if (!has_start) return;
    if (a->has_end) {
        have_end_event = 1;
        if (a->end_time >= start) { end = a->end_time; has_end = 1; }
    }
    for (i = 0; i < a->nmanual_end; i++) {
        float te = a->manual_ends[i];
        have_end_event = 1;
        if (te >= start && (!has_end || te < end)) { end = te; has_end = 1; }
    }
    /* SMIL's getFirstInterval fails when every end precedes the begin;
     * such an animation has no interval and must not affect the target. */
    if (have_end_event && !has_end) return;
    elapsed = now - start;
    if (a->kind == M2G_ANIM_SET) {
        float set_end = 1e30f;
        if (a->has_dur) {
            float dur = a->dur;
            if (dur <= 0.0f) return;
            if (a->repeat >= 0.0f) set_end = start + dur * a->repeat;
        }
        if (has_end && end < set_end) set_end = end;
        if (now >= set_end) {
            if (!a->fill_freeze) return;
        }
        l[0] = 0; r[0] = 0;
        if (!build_pair(vm, a, 1.0f, l, r, sizeof(l), &active, &local_t) || !active)
            return;
        paste(out, sizeof(out), r, 0);
        if (out[0]) m2g_node_set_override(vm, a->target, a->attr, out);
        return;
    }
    if (a->has_dur) {
        float dur = a->dur;
        if (dur <= 0.0f) return;
        if (a->repeat >= 0.0f) active_end = start + dur * a->repeat;
    }
    if (has_end && end < active_end) active_end = end;
    if (now >= active_end) {
        if (!a->fill_freeze) return;
        ended = 1;
        elapsed = active_end - start;
        if (elapsed < 0.0f) elapsed = 0.0f;
    }
    if (a->has_dur) {
        float dur = a->dur;
        if (a->repeat >= 0.0f) {
            float total = dur * a->repeat;
            if (elapsed >= total) {
                frac = (total - floorf(total / dur) * dur) / dur;
                if (frac <= 0.0f) frac = 1.0f;
            } else {
                float rem = elapsed - floorf(elapsed / dur) * dur;
                frac = rem / dur;
                if (ended && frac <= 0.0f) frac = 1.0f;
            }
        } else {
            float rem = elapsed - floorf(elapsed / dur) * dur;
            frac = rem / dur;
            if (ended && frac <= 0.0f) frac = 1.0f;
        }
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
    } else {
        frac = ended ? 1.0f : 0.0f;
    }
    l[0] = 0; r[0] = 0;
    if (!build_pair(vm, a, frac, l, r, sizeof(l), &active, &local_t) || !active)
        return;
    if (!interp_pair(out, sizeof(out), l, r, local_t, a->kind, a->ttype)) return;
    if (out[0]) m2g_node_set_override(vm, a->target, a->attr, out);
}

void m2g_anim_update(nj_vm *vm, m2g_doc *d, float time)
{
    m2g_node *root;
    m2g_anim *a;
    if (!vm || !d) return;
    root = d->root_elem ? d->root_elem : &d->root;
    clear_tree(vm, root, root);
    for (a = d->anims; a; a = a->next) {
        if (a->target) eval_anim(vm, a, time);
    }
}

static int m2g_anim_add_time(nj_vm *vm, float **arr, int *n, int *cap,
                             float t)
{
    if (*n >= *cap) {
        int next = *cap > 0 ? *cap * 2 : 4;
        float *na = (float *)nj_host_alloc(vm,
                        (nj_size)((size_t)next * sizeof(float)));
        int i;
        if (!na) return 1;
        for (i = 0; i < *n; i++) na[i] = (*arr)[i];
        if (*arr) nj_host_free(vm, *arr);
        *arr = na;
        *cap = next;
    }
    (*arr)[(*n)++] = t;
    return 0;
}

void m2g_anim_begin(nj_vm *vm, m2g_node *n, float offset)
{
    m2g_anim *a;
    if (!n || !(a = n->anim)) return;
    if (m2g_anim_add_time(vm, &a->manual_begins, &a->nmanual_begin,
                          &a->capmanual_begin,
                          (n->doc ? n->doc->current_time : 0.0f) + offset))
        return;
    if (n->doc) m2g_anim_update(vm, n->doc, n->doc->current_time);
}

void m2g_anim_end(nj_vm *vm, m2g_node *n, float offset)
{
    m2g_anim *a;
    if (!n || !(a = n->anim)) return;
    if (m2g_anim_add_time(vm, &a->manual_ends, &a->nmanual_end,
                          &a->capmanual_end,
                          (n->doc ? n->doc->current_time : 0.0f) + offset))
        return;
    if (n->doc) m2g_anim_update(vm, n->doc, n->doc->current_time);
}

void m2g_anim_free(nj_vm *vm, m2g_doc *d)
{
    m2g_anim *a;
    m2g_node *root, *n;
    if (!vm || !d) return;
    root = d->root_elem ? d->root_elem : &d->root;
    for (n = root; n; ) {
        n->anim = NULL;
        if (n->first) { n = n->first; continue; }
        while (n && n != root && !n->next) n = n->parent;
        if (!n || n == root) break;
        n = n->next;
    }
    a = d->anims;
    d->anims = NULL;
    while (a) {
        m2g_anim *next = a->next;
        if (a->attr) nj_host_free(vm, a->attr);
        if (a->values) nj_host_free(vm, a->values);
        if (a->from) nj_host_free(vm, a->from);
        if (a->to) nj_host_free(vm, a->to);
        if (a->by) nj_host_free(vm, a->by);
        if (a->manual_begins) nj_host_free(vm, a->manual_begins);
        if (a->manual_ends) nj_host_free(vm, a->manual_ends);
        nj_host_free(vm, a);
        a = next;
    }
}

void m2g_anim_rebuild(nj_vm *vm, m2g_doc *d)
{
    if (!vm || !d) return;
    m2g_anim_free(vm, d);
    m2g_anim_init(vm, d);
    m2g_anim_update(vm, d, d->current_time);
}
