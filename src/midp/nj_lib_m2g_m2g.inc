/*
 * nano_j2me - src/midp/nj_lib_m2g_m2g.inc
 *
 * javax.microedition.m2g classes (ScalableGraphics, ScalableImage, SVGImage,
 * SVGAnimator, SVGEventListener, ExternalResourceHandler) and the Canvas
 * component that SVGAnimator renders into.
 */

static void m2g_iput(nj_vm *vm, nj_ref o, const char *cls, const char *name, int v)
{
    nj_field *f = m2g_fld(vm, cls, name, "I");
    if (f) nj_iput(vm, o, f, v);
}

static int m2g_iget(nj_vm *vm, nj_ref o, const char *cls, const char *name)
{
    nj_field *f = m2g_fld(vm, cls, name, "I");
    return (o && f) ? nj_iget(vm, o, f) : 0;
}

static void m2g_rput(nj_vm *vm, nj_ref o, const char *cls, const char *name,
                     const char *desc, nj_ref v)
{
    nj_field *f = m2g_fld(vm, cls, name, desc);
    if (f) nj_rput(vm, o, f, v);
}

static nj_ref m2g_rget(nj_vm *vm, nj_ref o, const char *cls, const char *name,
                       const char *desc)
{
    nj_field *f = m2g_fld(vm, cls, name, desc);
    return (o && f) ? nj_rget(vm, o, f) : NULL;
}

static void m2g_put_translate(nj_vm *vm, nj_ref o, const char *cls,
                              const char *name, float v)
{
    nj_field *f = m2g_fld(vm, cls, name, "F");
    if (f) nj_field_write_bits32(vm, o, f, m2g_f2bits(v));
}

/* ------------------------------------------------------------------ */
/* External resources                                                  */
/* ------------------------------------------------------------------ */
static int m2g_str_prefix(const char *s, const char *prefix)
{
    if (!s || !prefix) return 0;
    while (*prefix) {
        if (*s != *prefix) return 0;
        s++; prefix++;
    }
    return 1;
}

static int m2g_uri_has_scheme(const char *s)
{
    const char *p = s;
    while (p && *p) {
        if (*p == ':') return 1;
        if (*p == '/' || *p == '?' || *p == '#') return 0;
        p++;
    }
    return 0;
}

static void m2g_copy_c(char *dst, size_t cap, const char *src)
{
    size_t n = 0;
    if (!dst || cap == 0) return;
    if (src) while (src[n] && n + 1 < cap) { dst[n] = src[n]; n++; }
    dst[n] = 0;
}

/* RFC 3986 remove_dot_segments, for hierarchical URI paths. */
static void m2g_uri_dot_segments(char *path)
{
    char *ip = path;
    char *op = path;
    while (*ip) {
        if (ip[0] == '.' && ip[1] == '.' && ip[2] == '/') {
            ip += 3;
            continue;
        }
        if (ip[0] == '.' && ip[1] == '/') {
            ip += 2;
            continue;
        }
        if (ip[0] == '/' && ip[1] == '.' && ip[2] == '/') {
            ip += 2;
            continue;
        }
        if (ip[0] == '/' && ip[1] == '.' && ip[2] == '\0') {
            *op++ = '/';
            *op = '\0';
            return;
        }
        if (ip[0] == '/' && ip[1] == '.' && ip[2] == '.' &&
            (ip[3] == '/' || ip[3] == '\0')) {
            int at_end = ip[3] == '\0';
            ip += 3;
            while (op > path && op[-1] != '/') op--;
            if (op > path) op--;
            if (at_end) {
                *op++ = '/';
                *op = '\0';
                return;
            }
            continue;
        }
        if (ip[0] == '.' && ip[1] == '\0') return;
        if (ip[0] == '.' && ip[1] == '.' && ip[2] == '\0') return;
        if (*ip == '/') *op++ = *ip++;
        while (*ip && *ip != '/') *op++ = *ip++;
    }
    *op = '\0';
}

static void m2g_uri_normalize(char *out, size_t cap)
{
    char path[2048];
    size_t i = 0, start, end, plen, nlen, tail;
    (void)cap;
    if (!out || !out[0]) return;
    if (m2g_uri_has_scheme(out)) {
        while (out[i] && out[i] != ':') i++;
        i++;
        if (out[i] == '/' && out[i + 1] == '/') {
            i += 2;
            while (out[i] && out[i] != '/' && out[i] != '?' && out[i] != '#') i++;
        }
        if (out[i] != '/') return;
        start = i;
    } else {
        if (out[0] != '/') return;
        start = 0;
    }
    end = start;
    while (out[end] && out[end] != '?' && out[end] != '#') end++;
    plen = end - start;
    if (plen == 0 || plen >= sizeof(path)) return;
    memcpy(path, out + start, plen);
    path[plen] = 0;
    m2g_uri_dot_segments(path);
    nlen = strlen(path);
    tail = strlen(out + end);
    memmove(out + start + nlen, out + end, tail + 1);
    memcpy(out + start, path, nlen);
}

void m2g_uri_resolve(const char *base, const char *href,
                     char *out, size_t cap)
{
    const char *slash = NULL;
    size_t n = 0, i, end = 0;
    if (!out || cap == 0) return;
    out[0] = 0;
    if (!href) return;
    if (m2g_uri_has_scheme(href) || !base || !base[0]) {
        m2g_copy_c(out, cap, href);
        goto done;
    }
    if (href[0] == '\0' || href[0] == '?') {
        while (base[end] && base[end] != '#' &&
               (href[0] == '\0' || base[end] != '?')) end++;
        if (end >= cap) end = cap - 1u;
        for (i = 0u; i < end; i++) out[i] = base[i];
        out[end] = 0;
        for (i = 0u; href[i] && end + 1u < cap; i++) out[end++] = href[i];
        out[end] = 0;
        goto done;
    }
    if (href[0] == '#') {
        while (base[end] && base[end] != '#') end++;
        if (end > cap - 1u) end = cap - 1u;
        for (i = 0u; i < end; i++) out[i] = base[i];
        out[end] = 0;
        for (i = 0u; href[i] && end + 1u < cap; i++) out[end++] = href[i];
        out[end] = 0;
        goto done;
    }
    if (href[0] == '/' && href[1] == '/') {
        const char *colon = NULL;
        for (i = 0u; base[i]; i++) if (base[i] == ':') { colon = base + i; break; }
        if (colon) {
            for (i = 0u; base + i <= colon && i + 1u < cap; i++) out[i] = base[i];
            out[i] = 0;
            n = i;
            for (i = 0u; href[i] && n + 1u < cap; i++) out[n++] = href[i];
            out[n] = 0;
        } else {
            m2g_copy_c(out, cap, href);
        }
        goto done;
    }
    if (href[0] == '/') {
        const char *colon = NULL;
        for (i = 0u; base[i]; i++) if (base[i] == ':') { colon = base + i; break; }
        if (colon) {
            const char *p = colon + 1;
            size_t prefix;
            if (p[0] == '/' && p[1] == '/') {
                p += 2;
                while (*p && *p != '/' && *p != '?' && *p != '#') p++;
            }
            prefix = (size_t)(p - base);
            if (prefix > cap - 1u) prefix = cap - 1u;
            for (i = 0u; i < prefix; i++) out[i] = base[i];
            out[prefix] = 0;
            n = prefix;
            for (i = 0u; href[i] && n + 1u < cap; i++) out[n++] = href[i];
            out[n] = 0;
        } else {
            m2g_copy_c(out, cap, href);
        }
        goto done;
    }
    while (base[end] && base[end] != '?' && base[end] != '#') end++;
    for (i = 0u; i < end; i++) if (base[i] == '/') slash = base + i;
    if (slash) {
        n = (size_t)(slash - base) + 1u;
        if (n >= cap) n = cap - 1u;
        for (i = 0; i < n; i++) out[i] = base[i];
        out[n] = 0;
    }
    for (i = 0; href[i] && n + 1 < cap; i++) out[n++] = href[i];
    out[n] = 0;
done:
    m2g_uri_normalize(out, cap);
}

static m2g_res *m2g_res_find(m2g_image *im, const char *uri)
{
    m2g_res *r = im ? im->res : NULL;
    while (r) {
        if (m2g_ceq(r->uri, uri)) return r;
        r = r->next;
    }
    return NULL;
}

static m2g_res *m2g_res_add(nj_vm *vm, m2g_image *im, const char *uri)
{
    m2g_res *r;
    char *u;
    size_t n = 0;
    if (!im || !uri) return NULL;
    r = m2g_res_find(im, uri);
    if (r) return r;
    r = (m2g_res *)nj_host_alloc(vm, (nj_size)sizeof(*r));
    if (!r) return NULL;
    while (uri[n]) n++;
    u = (char *)nj_host_alloc(vm, (nj_size)(n + 1u));
    if (!u) { nj_host_free(vm, r); return NULL; }
    m2g_copy_c(u, n + 1u, uri);
    r->uri = u;
    r->data = NULL;
    r->len = 0;
    r->pixels = NULL;
    r->pw = 0;
    r->ph = 0;
    r->decoded = 0;
    r->decode_ok = 0;
    r->requested = 0;
    r->complete = 0;
    r->next = im->res;
    im->res = r;
    return r;
}

static int m2g_ci_eq_n(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb) return 0;
        if (!ca) return 1;
    }
    return 1;
}

static int m2g_b64_val(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

/* Decode a data: URI into r->data.  The M2G API requires embedded data URIs
 * to be loaded without going through the application's resource handler. */
static void m2g_decode_data_uri(nj_vm *vm, m2g_res *r)
{
    const char *p, *comma, *meta, *data;
    size_t mlen, dlen, cap, n = 0;
    int b64 = 0;
    unsigned char *out;
    if (!r || !r->uri) return;
    p = r->uri;
    if (!m2g_str_prefix(p, "data:")) return;
    meta = p + 5;
    comma = meta;
    while (*comma && *comma != ',') comma++;
    if (*comma != ',') return;
    data = comma + 1;
    mlen = (size_t)(comma - meta);
    {
        size_t i = 0;
        while (i < mlen) {
            size_t start = i;
            while (i < mlen && meta[i] != ';') i++;
            if (i - start == 6 && m2g_ci_eq_n(meta + start, "base64", 6)) b64 = 1;
            if (i < mlen) i++;
        }
    }
    dlen = 0;
    while (data[dlen]) dlen++;
    if (b64) {
        cap = (dlen / 4u + 1u) * 3u + 4u;
    } else {
        cap = dlen + 1u;
    }
    out = (unsigned char *)nj_host_alloc(vm, (nj_size)cap);
    if (!out) return;
    if (b64) {
        int vals[4];
        int nv = 0, pad = 0;
        size_t i = 0;
        for (; i < dlen; i++) {
            char c = data[i];
            int v;
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
            if (c == '=') {
                if (nv < 2) { pad = 1; break; }
                vals[nv++] = 0;
                pad++;
                if (nv == 4) {
                    out[n++] = (unsigned char)((vals[0] << 2) | (vals[1] >> 4));
                    if (pad < 2) out[n++] = (unsigned char)(((vals[1] & 15) << 4) | (vals[2] >> 2));
                    if (pad < 1) out[n++] = (unsigned char)(((vals[2] & 3) << 6) | vals[3]);
                    nv = 0;
                    if (pad) break;
                }
                if (pad >= 2) break;
                continue;
            }
            v = m2g_b64_val(c);
            if (v < 0) { pad = 1; break; }
            vals[nv++] = v;
            if (nv == 4) {
                out[n++] = (unsigned char)((vals[0] << 2) | (vals[1] >> 4));
                out[n++] = (unsigned char)(((vals[1] & 15) << 4) | (vals[2] >> 2));
                out[n++] = (unsigned char)(((vals[2] & 3) << 6) | vals[3]);
                nv = 0;
            }
        }
        if (nv && !pad) {
            out[n++] = (unsigned char)((vals[0] << 2) | (vals[1] >> 4));
            if (nv >= 3) out[n++] = (unsigned char)(((vals[1] & 15) << 4) | (vals[2] >> 2));
        }
        (void)pad;
    } else {
        size_t i = 0;
        while (i < dlen) {
            char c = data[i++];
            if (c == '%' && i + 1u < dlen) {
                int h1 = -1, h2 = -1;
                unsigned char c1 = (unsigned char)data[i], c2 = (unsigned char)data[i + 1];
                if (c1 >= '0' && c1 <= '9') h1 = c1 - '0';
                else if (c1 >= 'a' && c1 <= 'f') h1 = c1 - 'a' + 10;
                else if (c1 >= 'A' && c1 <= 'F') h1 = c1 - 'A' + 10;
                if (c2 >= '0' && c2 <= '9') h2 = c2 - '0';
                else if (c2 >= 'a' && c2 <= 'f') h2 = c2 - 'a' + 10;
                else if (c2 >= 'A' && c2 <= 'F') h2 = c2 - 'A' + 10;
                if (h1 >= 0 && h2 >= 0) {
                    out[n++] = (unsigned char)((h1 << 4) | h2);
                    i += 2u;
                    continue;
                }
            }
            out[n++] = (unsigned char)c;
        }
    }
    r->data = out;
    r->len = (nj_u4)n;
    r->complete = 1;
}

static nj_status m2g_resource_request_call(nj_vm *vm, nj_ref image,
                                            nj_ref handler, const char *uri)
{
    nj_ref us;
    nj_value a[3];
    nj_u4 mark;
    nj_status st;
    us = nj_string_new(vm, uri);
    if (!us) return vm->exception ? NJ_ERR : nj_throw_oom(vm);
    mark = nj_root_mark(vm);
    image = nj_root(vm, image);
    handler = nj_root(vm, handler);
    us = nj_root(vm, us);
    a[0].r = image;
    a[1].r = us;
    st = nj_call(vm, handler, CN_EXT, "requestResource",
                 "(Ljavax/microedition/m2g/ScalableImage;Ljava/lang/String;)V",
                 a, NULL);
    nj_root_release(vm, mark);
    return st;
}

static nj_status m2g_request_one(nj_vm *vm, nj_ref image, m2g_image *im,
                                 nj_ref handler, const char *uri)
{
    m2g_res *r;
    if (!uri || !uri[0]) return NJ_OK;
    r = m2g_res_add(vm, im, uri);
    if (!r) return vm->exception ? NJ_ERR : nj_throw_oom(vm);
    if (r->requested) return NJ_OK;
    r->requested = 1;
    if (m2g_str_prefix(uri, "data:")) {
        m2g_decode_data_uri(vm, r);
        return NJ_OK;
    }
    if (!handler) return NJ_OK;
    return m2g_resource_request_call(vm, image, handler, uri);
}

m2g_res *m2g_image_lookup_res(nj_vm *vm, m2g_image *im, const char *href)
{
    char uri[2048];
    m2g_res *r;
    if (!im || !href) return NULL;
    m2g_uri_resolve(im->base, href, uri, sizeof(uri));
    r = m2g_res_find(im, uri);
    if (r) return r;
    if (im->owner) {
        nj_ref self = im->owner;
        nj_ref handler = m2g_rget(vm, self, CN_SVGIMAGE, "_handler", D_EXT);
        (void)m2g_request_one(vm, self, im, handler, uri);
        r = m2g_res_find(im, uri);
    }
    return r;
}

static nj_status m2g_request_walk(nj_vm *vm, nj_ref image, m2g_image *im,
                                  nj_ref handler, m2g_node *n)
{
    nj_status st;
    if (!n) return NJ_OK;
    if (m2g_ceq(n->name, "image")) {
        const char *href = NULL;
        int i;
        for (i = 0; i < n->nattrs; i++) {
            if (m2g_ceq(n->attrs[i].name, "xlink:href") ||
                m2g_ceq(n->attrs[i].name, "href")) {
                href = n->attrs[i].value;
            }
        }
        if (href && href[0] && href[0] != '#') {
            char uri[1024];
            m2g_uri_resolve(im->base, href, uri, sizeof(uri));
            st = m2g_request_one(vm, image, im, handler, uri);
            if (st != NJ_OK) return st;
        }
    }
    for (n = n->first; n; n = n->next) {
        st = m2g_request_walk(vm, image, im, handler, n);
        if (st != NJ_OK) return st;
    }
    return NJ_OK;
}

static nj_status m2g_image_request_all(nj_vm *vm, nj_ref image,
                                       m2g_image *im)
{
    nj_ref handler;
    if (!image || !im || !im->doc) return NJ_OK;
    handler = m2g_rget(vm, image, CN_SVGIMAGE, "_handler", D_EXT);
    return m2g_request_walk(vm, image, im, handler, im->doc->root_elem);
}

void m2g_image_reconcile(nj_vm *vm, m2g_image *img, nj_ref image_obj)
{
    if (vm && img && image_obj) (void)m2g_image_request_all(vm, image_obj, img);
}

void m2g_image_on_href_change(nj_vm *vm, m2g_node *n)
{
    m2g_image *im;
    m2g_node *p;
    nj_ref self, handler;
    const char *href = NULL;
    int i;
    if (!vm || !n || !n->doc || !m2g_ceq(n->name, "image")) return;
    im = n->doc->image;
    if (!im || !im->owner) return;
    p = n;
    while (p->parent) p = p->parent;
    if (p != &n->doc->root) return;
    for (i = 0; i < n->nattrs; i++)
        if (m2g_ceq(n->attrs[i].name, "xlink:href") ||
            m2g_ceq(n->attrs[i].name, "href"))
            href = n->attrs[i].value;
    if (!href || !href[0] || href[0] == '#') return;
    {
        char uri[1024];
        m2g_uri_resolve(im->base, href, uri, sizeof(uri));
        self = im->owner;
        handler = m2g_rget(vm, self, CN_SVGIMAGE, "_handler", D_EXT);
        (void)m2g_request_one(vm, self, im, handler, uri);
    }
}

/* ------------------------------------------------------------------ */
/* Stream / file loading                                               */
/* ------------------------------------------------------------------ */
static nj_status m2g_read_stream_all(nj_vm *vm, nj_ref in,
                                     unsigned char **out, nj_u4 *outlen)
{
    nj_ref bytes;
    nj_u4 cap = 8192u, len = 0u, i, mark;
    nj_status st;
    nj_value r;

    if (!in) return nj_throw(vm, "java/lang/NullPointerException", "stream is null");
    bytes = nj_byte_array_new(vm, cap);
    if (!bytes) return vm->exception ? NJ_ERR : nj_throw_oom(vm);
    mark = nj_root_mark(vm);
    bytes = nj_root(vm, bytes);
    for (;;) {
        r.i = 0;
        st = nj_call(vm, in, "java/io/InputStream", "read", "()I", NULL, &r);
        if (st != NJ_OK) { nj_root_release(vm, mark); return st; }
        if (r.i < 0) break;
        if (len == cap) {
            nj_ref nb = nj_byte_array_new(vm, cap * 2u);
            if (!nb) { nj_root_release(vm, mark); return vm->exception ? NJ_ERR : nj_throw_oom(vm); }
            for (i = 0u; i < len; i++)
                ((unsigned char *)nb->u.bytes)[i] = ((unsigned char *)bytes->u.bytes)[i];
            bytes = nj_root(vm, nb);
            cap *= 2u;
        }
        ((unsigned char *)bytes->u.bytes)[len++] = (unsigned char)(nj_u4)r.i;
    }
    {
        unsigned char *buf = (unsigned char *)nj_host_alloc(vm, (nj_size)(len + 1u));
        if (!buf) { nj_root_release(vm, mark); return nj_throw_oom(vm); }
        for (i = 0u; i < len; i++) buf[i] = ((unsigned char *)bytes->u.bytes)[i];
        buf[len] = 0;
        *out = buf;
        *outlen = len;
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

static nj_status m2g_read_string_file(nj_vm *vm, nj_ref s,
                                      unsigned char **out, nj_u4 *outlen)
{
    char path[1024];
    unsigned char *buf = NULL;
    nj_u4 len = 0u, cap = 4096u;
#if NJ_USE_LIBC
    FILE *fp;
    int c;
#else
    (void)path; (void)buf; (void)len; (void)cap;
#endif
    if (!s) return nj_throw(vm, "java/lang/NullPointerException", "name is null");
    m2g_jstr(vm, s, path, (int)sizeof(path));
    if (m2g_str_prefix(path, "resource:") ||
        m2g_str_prefix(path, "file:") ||
        m2g_str_prefix(path, "http:") ||
        m2g_str_prefix(path, "https:") ||
        m2g_str_prefix(path, "jar:")) {
        nj_value a[2], rv;
        nj_u4 mark;
        nj_status st;
        nj_ref conn = NULL, stream = NULL;
        mark = nj_root_mark(vm);
        s = nj_root(vm, s);
        a[0].r = s;
        a[1].i = 1;             /* Connector.READ */
        st = nj_call_static(vm, "javax/microedition/io/Connector",
                            "open",
                            "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                            a, &rv);
        if (st != NJ_OK) { nj_root_release(vm, mark); return st; }
        conn = rv.r;
        if (!conn) {
            nj_root_release(vm, mark);
            return nj_throw(vm, "java/io/IOException", "cannot open SVG resource");
        }
        conn = nj_root(vm, conn);
        rv.r = NULL;
        st = nj_call(vm, conn, nj_ref_class_name(conn), "openInputStream",
                     "()Ljava/io/InputStream;", NULL, &rv);
        if (st != NJ_OK) {
            (void)nj_call(vm, conn, nj_ref_class_name(conn), "close", "()V",
                          NULL, NULL);
            nj_root_release(vm, mark);
            return st;
        }
        stream = rv.r;
        if (!stream) {
            (void)nj_call(vm, conn, nj_ref_class_name(conn), "close", "()V",
                          NULL, NULL);
            nj_root_release(vm, mark);
            return nj_throw(vm, "java/io/IOException", "cannot open SVG resource");
        }
        stream = nj_root(vm, stream);
        st = m2g_read_stream_all(vm, stream, out, outlen);
        (void)nj_call(vm, stream, "java/io/InputStream", "close", "()V",
                      NULL, NULL);
        (void)nj_call(vm, conn, nj_ref_class_name(conn), "close", "()V",
                      NULL, NULL);
        nj_root_release(vm, mark);
        return st;
    }
    {
        const char *q = path;
        while (*q && *q != ':' && *q != '/' && *q != '\\') q++;
        if (*q == ':' && !(q == path + 1 && (q[1] == '\\' || q[1] == '/'))) {
            return nj_throw(vm, "java/lang/IllegalArgumentException",
                            "unsupported URL type");
        }
    }
#if NJ_USE_LIBC
    fp = fopen(path, "rb");
    if (!fp) return nj_throw(vm, "java/io/IOException", "cannot open SVG file");
    buf = (unsigned char *)nj_host_alloc(vm, (nj_size)cap);
    if (!buf) { fclose(fp); return nj_throw_oom(vm); }
    while ((c = fgetc(fp)) != EOF) {
        if (len == cap) {
            unsigned char *nb = (unsigned char *)nj_host_alloc(vm, (nj_size)(cap * 2u));
            nj_u4 i;
            if (!nb) {
                nj_host_free(vm, buf);
                fclose(fp);
                return nj_throw_oom(vm);
            }
            for (i = 0u; i < len; i++) nb[i] = buf[i];
            nj_host_free(vm, buf);
            buf = nb;
            cap *= 2u;
        }
        buf[len++] = (unsigned char)c;
    }
    if (ferror(fp)) {
        fclose(fp);
        nj_host_free(vm, buf);
        return nj_throw(vm, "java/io/IOException", "cannot read SVG file");
    }
    fclose(fp);
    *out = buf;
    *outlen = len;
    return NJ_OK;
#else
    return nj_throw(vm, "java/io/IOException", "file loading disabled");
#endif
}

static nj_ref m2g_wrap_svg_image(nj_vm *vm, m2g_image *img)
{
    nj_ref o;
    nj_status st;
    if (!img) return NULL;
    o = nj_object_new(vm, CN_SVGIMAGE);
    if (!o) return NULL;
    st = nj_call_special(vm, o, CN_SVGIMAGE, "<init>", "()V", NULL, NULL);
    if (st != NJ_OK) return NULL;
    m2g_set_ptr(vm, o, CN_SVGIMAGE, img);
    if (img) img->owner = o;
    return o;
}

static nj_status m2g_load_svg_common(nj_vm *vm, const unsigned char *buf,
                                     nj_u4 len, nj_ref handler,
                                     const char *base, nj_ref *out)
{
    char err[256];
    m2g_doc *doc;
    m2g_image *img;
    nj_ref o;
    nj_u4 mark;
    nj_status st;
    err[0] = 0;
    doc = m2g_doc_parse(vm, buf, (size_t)len, err, sizeof(err));
    if (!doc) {
        return nj_throw(vm, "java/io/IOException", err[0] ? err : "invalid SVG");
    }
    img = m2g_image_new(vm, doc, doc->width, doc->height);
    if (!img) return nj_throw_oom(vm);
    o = m2g_wrap_svg_image(vm, img);
    if (!o) return vm->exception ? NJ_ERR : nj_throw_oom(vm);
    mark = nj_root_mark(vm);
    o = nj_root(vm, o);
    if (handler) {
        handler = nj_root(vm, handler);
        m2g_rput(vm, o, CN_SVGIMAGE, "_handler", D_EXT, handler);
    }
    if (base && base[0]) {
        size_t n = 0;
        char *bc;
        while (base[n]) n++;
        bc = (char *)nj_host_alloc(vm, (nj_size)(n + 1u));
        if (!bc) { nj_root_release(vm, mark); return nj_throw_oom(vm); }
        m2g_copy_c(bc, n + 1u, base);
        img->base = bc;
        {
            nj_ref bs = nj_string_new(vm, base);
            if (!bs) { nj_root_release(vm, mark); return vm->exception ? NJ_ERR : nj_throw_oom(vm); }
            m2g_rput(vm, o, CN_SVGIMAGE, "_base", D_STRING, bs);
        }
    }
    st = m2g_image_request_all(vm, o, img);
    if (st != NJ_OK) { nj_root_release(vm, mark); return st; }
    nj_root_release(vm, mark);
    *out = o;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* Constructor and simple accessors                                    */
/* ------------------------------------------------------------------ */
NJFN(m2g_svgimage_init) { NJ_UNUSED(args); return NJ_OK; }
NJFN(m2g_simage_init) { NJ_UNUSED(args); return NJ_OK; }
NJFN(m2g_sgraphics_init)
{
    nj_ref self = NJ_THIS(args);
    (void)th;
    m2g_iput(vm, self, CN_SGRAPH, "_quality", 2);
    m2g_put_translate(vm, self, CN_SGRAPH, "_alpha", 1.0f);
    return NJ_OK;
}
NJFN(m2g_svganimator_init) { NJ_UNUSED(args); return NJ_OK; }

NJFN(m2g_svgimage_get_width)
{
    m2g_image *im = m2g_image_of(vm, NJ_THIS(args));
    ret->i = im ? im->width : 0;
    return NJ_OK;
}

NJFN(m2g_svgimage_set_width)
{
    m2g_image *im = m2g_image_of(vm, NJ_THIS(args));
    int w = NJ_ARG_INT(args, 0);
    if (w < 0) return nj_throw(vm, "java/lang/IllegalArgumentException", "negative viewport width");
    if (im) {
        im->width = w;
        if (im->doc) im->doc->width = w;
        m2g_image_changed(vm, im);
    }
    return NJ_OK;
}

NJFN(m2g_svgimage_get_height)
{
    m2g_image *im = m2g_image_of(vm, NJ_THIS(args));
    ret->i = im ? im->height : 0;
    return NJ_OK;
}

NJFN(m2g_svgimage_set_height)
{
    m2g_image *im = m2g_image_of(vm, NJ_THIS(args));
    int h = NJ_ARG_INT(args, 0);
    if (h < 0) return nj_throw(vm, "java/lang/IllegalArgumentException", "negative viewport height");
    if (im) {
        im->height = h;
        if (im->doc) im->doc->height = h;
        m2g_image_changed(vm, im);
    }
    return NJ_OK;
}

NJFN(m2g_svgimage_get_document)
{
    nj_ref self = NJ_THIS(args);
    m2g_image *im = m2g_image_of(vm, self);
    if (!im || !im->doc) { ret->r = NULL; return NJ_OK; }
    ret->r = m2g_wrap_node(vm, self, &im->doc->root);
    return ret->r ? NJ_OK : NJ_ERR;
}

NJFN(m2g_svgimage_request_completed)
{
    nj_ref self = NJ_THIS(args);
    nj_ref uri = NJ_ARG_REF(args, 0);
    nj_ref stream = NJ_ARG_REF(args, 1);
    m2g_image *im;
    m2g_res *r;
    char ubuf[1024];
    unsigned char *buf = NULL;
    nj_u4 len = 0u;
    nj_status st;
    if (!uri) return nj_throw(vm, "java/lang/NullPointerException", "uri is null");
    im = m2g_image_of(vm, self);
    if (!im) return NJ_OK;
    m2g_jstr(vm, uri, ubuf, (int)sizeof(ubuf));
    r = m2g_res_find(im, ubuf);
    if (!r) return NJ_OK;
    if (stream) {
        st = m2g_read_stream_all(vm, stream, &buf, &len);
        if (st != NJ_OK) return st;
    }
    if (r->data) nj_host_free(vm, r->data);
    if (r->pixels) nj_host_free(vm, r->pixels);
    r->pixels = NULL;
    r->pw = 0;
    r->ph = 0;
    r->decoded = 0;
    r->decode_ok = 0;
    r->data = buf;
    r->len = len;
    r->complete = 1;
    m2g_image_changed(vm, im);
    return NJ_OK;
}

NJFN(m2g_svgimage_empty)
{
    nj_ref self;
    nj_ref handler = NJ_ARG_REF(args, 0);
    m2g_doc *d;
    m2g_image *im;
    nj_u4 mark;
    nj_status st;
    d = m2g_doc_new_empty(vm);
    if (!d) return nj_throw_oom(vm);
    im = m2g_image_new(vm, d, d->width, d->height);
    if (!im) return nj_throw_oom(vm);
    self = m2g_wrap_svg_image(vm, im);
    if (!self) return vm->exception ? NJ_ERR : nj_throw_oom(vm);
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    if (handler) {
        handler = nj_root(vm, handler);
        m2g_rput(vm, self, CN_SVGIMAGE, "_handler", D_EXT, handler);
    }
    st = m2g_image_request_all(vm, self, im);
    nj_root_release(vm, mark);
    if (st != NJ_OK) return st;
    ret->r = self;
    return NJ_OK;
}

NJFN(m2g_simage_create_image_is)
{
    nj_ref in = NJ_ARG_REF(args, 0);
    nj_ref handler = NJ_ARG_REF(args, 1);
    unsigned char *buf = NULL;
    nj_u4 len = 0u;
    nj_status st = m2g_read_stream_all(vm, in, &buf, &len);
    if (st != NJ_OK) return st;
    st = m2g_load_svg_common(vm, buf, len, handler, NULL, &ret->r);
    nj_host_free(vm, buf);
    return st;
}

NJFN(m2g_simage_create_image_str)
{
    nj_ref name = NJ_ARG_REF(args, 0);
    nj_ref handler = NJ_ARG_REF(args, 1);
    unsigned char *buf = NULL;
    nj_u4 len = 0u;
    char path[1024];
    nj_status st;
    path[0] = 0;
    if (!name) return nj_throw(vm, "java/lang/NullPointerException", "name is null");
    m2g_jstr(vm, name, path, (int)sizeof(path));
    st = m2g_read_string_file(vm, name, &buf, &len);
    if (st != NJ_OK) return st;
    st = m2g_load_svg_common(vm, buf, len, handler, path, &ret->r);
    nj_host_free(vm, buf);
    return st;
}

/* ------------------------------------------------------------------ */
/* SVGImage events                                                     */
/* ------------------------------------------------------------------ */
typedef struct m2g_hpt {
    float x, y;
} m2g_hpt;

static int m2g_hnameeq(const char *a, const char *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (b[i] >= 'A' && b[i] <= 'Z') {
            if (c != (char)(b[i] - 'A' + 'a')) return 0;
        } else if (c != b[i]) {
            return 0;
        }
    }
    return 1;
}

static void m2g_hcopy(char *out, int cap, const char *s, const char *e)
{
    int n = 0;
    if (!out || cap <= 0) return;
    while (s < e && n + 1 < cap) out[n++] = *s++;
    out[n] = 0;
}

/* Presentation attribute or inline style declaration.  Style wins. */
static int m2g_hprop(m2g_node *n, const char *key, char *out, int cap)
{
    const char *s = m2g_node_attr(n, "style");
    const char *v;
    size_t klen = strlen(key);
    if (s) {
        const char *p = s;
        while (*p) {
            const char *semi = p;
            const char *colon;
            while (*semi && *semi != ';') semi++;
            colon = p;
            while (colon < semi && *colon != ':') colon++;
            if (colon < semi) {
                const char *ks = p;
                while (ks < colon && (*ks == ' ' || *ks == '\t' ||
                                      *ks == '\n' || *ks == '\r')) ks++;
                while (colon > ks && (colon[-1] == ' ' || colon[-1] == '\t' ||
                                      colon[-1] == '\n' || colon[-1] == '\r')) colon--;
                if ((size_t)(colon - ks) == klen &&
                    m2g_hnameeq(ks, key, klen)) {
                    const char *vs = p + (colon - p) + 1;
                    const char *ve = semi;
                    /* colon was moved back over whitespace; use the first
                     * colon after p instead. */
                    colon = p;
                    while (colon < semi && *colon != ':') colon++;
                    vs = colon + 1;
                    while (vs < ve && (*vs == ' ' || *vs == '\t' ||
                                       *vs == '\n' || *vs == '\r')) vs++;
                    while (ve > vs && (ve[-1] == ' ' || ve[-1] == '\t' ||
                                       ve[-1] == '\n' || ve[-1] == '\r')) ve--;
                    m2g_hcopy(out, cap, vs, ve);
                    return 1;
                }
            }
            p = *semi ? semi + 1 : semi;
        }
    }
    v = m2g_node_attr(n, key);
    if (v) {
        const char *e = v;
        while (*e) e++;
        while (v < e && (*v == ' ' || *v == '\t' || *v == '\n' ||
                         *v == '\r')) v++;
        while (e > v && (e[-1] == ' ' || e[-1] == '\t' ||
                         e[-1] == '\n' || e[-1] == '\r')) e--;
        m2g_hcopy(out, cap, v, e);
        return 1;
    }
    return 0;
}

static int m2g_hget(m2g_node *n, const char *key, char *out, int cap)
{
    int level = 0;
    char buf[128];
    while (n) {
        if (m2g_hprop(n, key, buf, (int)sizeof(buf))) {
            if (!m2g_ceq(buf, "inherit")) {
                if (out && cap > 0) m2g_hcopy(out, cap, buf, buf + strlen(buf));
                return 1;
            }
            level = 1;
        }
        n = n->parent;
    }
    (void)level;
    if (out && cap > 0) out[0] = 0;
    return 0;
}

/* Resolve a font-size (including percentages) in the hit-test style
 * cascade.  Percentages are relative to the parent's computed size. */
static float m2g_hfont_size(m2g_node *n, int depth)
{
    char v[64];
    float f;
    int lr;
    if (!n || depth > 32) return 12.0f;
    if (!m2g_hprop(n, "font-size", v, (int)sizeof(v)))
        return m2g_hfont_size(n->parent, depth + 1);
    if (m2g_ceq(v, "inherit"))
        return m2g_hfont_size(n->parent, depth + 1);
    lr = m2g_parse_length(v, &f);
    if (lr > 0 && isfinite(f) && f > 0.0f) return f;
    if (lr == 0 && isfinite(f) && f > 0.0f) {
        f = m2g_hfont_size(n->parent, depth + 1) * f / 100.0f;
        return isfinite(f) && f > 0.0f ? f : 12.0f;
    }
    return 12.0f;
}

static int m2g_hchain_display_none(m2g_node *n)
{
    char v[64];
    if (m2g_hprop(n, "display", v, (int)sizeof(v)) && m2g_ceq(v, "none"))
        return 1;
    return 0;
}

static int m2g_hpaint(m2g_node *n, int *fill, int *stroke)
{
    char v[64];
    *fill = 1;
    *stroke = 0;
    if (m2g_hget(n, "fill", v, (int)sizeof(v))) {
        if (m2g_ceq(v, "none")) *fill = 0;
    }
    if (m2g_hget(n, "stroke", v, (int)sizeof(v))) {
        if (!m2g_ceq(v, "none") && v[0]) *stroke = 1;
    }
    return 0;
}

static float m2g_hstroke_width(m2g_node *n, float vw, float vh)
{
    char v[64];
    float f;
    if (m2g_hget(n, "stroke-width", v, (int)sizeof(v))) {
        int lr = m2g_parse_length(v, &f);
        if (lr == 0)
            f = f * sqrtf((vw * vw + vh * vh) * 0.5f) / 100.0f;
        if (lr < 0) return 1.0f;
        if (!isfinite(f) || f < 0.0f) return 0.0f;
        return f;
    }
    return 1.0f;
}

/* Coordinate/geometry length with percentage resolution for hit testing. */
static float m2g_hlen(m2g_node *n, const char *name, float ref, float def)
{
    const char *s = m2g_node_attr(n, name);
    float f;
    int r;
    if (!s) return def;
    r = m2g_parse_length(s, &f);
    if (r < 0 || !isfinite(f)) return def;
    return r == 0 ? ref * f / 100.0f : f;
}

static float m2g_hseg_d2(float x, float y, float x1, float y1,
                         float x2, float y2)
{
    float dx = x2 - x1, dy = y2 - y1;
    float wx = x - x1, wy = y - y1;
    float dd = dx * dx + dy * dy;
    float t = dd > 0.0f ? (wx * dx + wy * dy) / dd : 0.0f;
    float ex, ey;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    ex = wx - t * dx;
    ey = wy - t * dy;
    return ex * ex + ey * ey;
}

static int m2g_hpt_in_poly(const m2g_hpt *p, int n, float x, float y)
{
    int i, j, inside = 0;
    for (i = 0, j = n - 1; i < n; j = i++) {
        float xi = p[i].x, yi = p[i].y, xj = p[j].x, yj = p[j].y;
        if (m2g_hseg_d2(x, y, xi, yi, xj, yj) <= 1.0e-12f)
            return 1;
        if (((yi > y) != (yj > y)) &&
            (x < (xj - xi) * (y - yi) / (yj - yi) + xi))
            inside = !inside;
    }
    return inside;
}

static int m2g_hsub_hit(const m2g_hpt *pts, int n, int closed,
                        int fill, int stroke, float sw, float x, float y)
{
    int i;
    float lim = sw * 0.5f;
    if (fill && n >= 3 && m2g_hpt_in_poly(pts, n, x, y)) return 1;
    if (stroke && sw > 0.0f) {
        for (i = 0; i + 1 < n; i++)
            if (m2g_hseg_d2(x, y, pts[i].x, pts[i].y,
                            pts[i + 1].x, pts[i + 1].y) <= lim * lim)
                return 1;
        if (closed && n > 1 &&
            m2g_hseg_d2(x, y, pts[n - 1].x, pts[n - 1].y,
                        pts[0].x, pts[0].y) <= lim * lim)
            return 1;
    }
    return 0;
}

static int m2g_hpath_fill_hit(nj_vm *vm, const m2g_path *p, float x,
                              float y, int evenodd)
{
    int cap = p->count * 20 + 8;
    int maxsub = p->count + 1;
    m2g_hpt *pts = (m2g_hpt *)nj_host_alloc(vm,
                        (nj_size)((size_t)cap * sizeof(*pts)));
    int *starts = (int *)nj_host_alloc(vm,
                        (nj_size)((size_t)maxsub * sizeof(int)));
    int *lens = (int *)nj_host_alloc(vm,
                        (nj_size)((size_t)maxsub * sizeof(int)));
    int alln = 0, nsp = 0, subn = 0, start = 0;
    int i;
    float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f;
    int result = 0;
    if (!pts || !starts || !lens) goto done;
    for (i = 0; i < p->count; i++) {
        const m2g_path_cmd *c = &p->cmd[i];
        int k;
        if (c->cmd == 'M') {
            if (subn >= 2 && nsp < maxsub) {
                starts[nsp] = start; lens[nsp] = subn; nsp++;
            }
            subn = 0;
            cx = sx = c->p[0]; cy = sy = c->p[1];
            start = alln;
            if (alln < cap) {
                pts[alln].x = cx; pts[alln].y = cy; alln++; subn++;
            }
        } else if (c->cmd == 'L') {
            cx = c->p[0]; cy = c->p[1];
            if (alln < cap) {
                pts[alln].x = cx; pts[alln].y = cy; alln++; subn++;
            }
        } else if (c->cmd == 'Q' && c->nparam >= 4) {
            float ox = cx, oy = cy;
            for (k = 1; k <= 12; k++) {
                float t = (float)k / 12.0f, mt = 1.0f - t;
                float px = mt * mt * ox + 2.0f * mt * t * c->p[0] +
                           t * t * c->p[2];
                float py = mt * mt * oy + 2.0f * mt * t * c->p[1] +
                           t * t * c->p[3];
                if (alln < cap) {
                    pts[alln].x = px; pts[alln].y = py; alln++; subn++;
                }
            }
            cx = c->p[2]; cy = c->p[3];
        } else if (c->cmd == 'C' && c->nparam >= 6) {
            float ox = cx, oy = cy;
            for (k = 1; k <= 16; k++) {
                float t = (float)k / 16.0f, mt = 1.0f - t;
                float px = mt * mt * mt * ox + 3.0f * mt * mt * t * c->p[0] +
                           3.0f * mt * t * t * c->p[2] + t * t * t * c->p[4];
                float py = mt * mt * mt * oy + 3.0f * mt * mt * t * c->p[1] +
                           3.0f * mt * t * t * c->p[3] + t * t * t * c->p[5];
                if (alln < cap) {
                    pts[alln].x = px; pts[alln].y = py; alln++; subn++;
                }
            }
            cx = c->p[4]; cy = c->p[5];
        } else if (c->cmd == 'Z') {
            if (subn >= 2 && nsp < maxsub) {
                starts[nsp] = start; lens[nsp] = subn; nsp++;
            }
            subn = 0;
            cx = sx; cy = sy;
        }
    }
    if (subn >= 2 && nsp < maxsub) {
        starts[nsp] = start; lens[nsp] = subn; nsp++;
    }
    {
        int s, winding = 0, crossings = 0;
        for (s = 0; s < nsp; s++) {
            int m = lens[s], k;
            const m2g_hpt *sub = pts + starts[s];
            for (k = 0; k < m; k++) {
                int j = (k + 1) % m;
                float x1 = sub[k].x, y1 = sub[k].y;
                float x2 = sub[j].x, y2 = sub[j].y;
                float xi;
                if ((y1 > y) == (y2 > y)) continue;
                xi = x1 + (y - y1) * (x2 - x1) / (y2 - y1);
                if (xi > x) {
                    crossings++;
                    winding += (y2 > y1) ? 1 : -1;
                }
            }
        }
        result = evenodd ? (crossings & 1) : (winding != 0);
    }
done:
    if (pts) nj_host_free(vm, pts);
    if (starts) nj_host_free(vm, starts);
    if (lens) nj_host_free(vm, lens);
    return result;
}

static int m2g_hpath_test(nj_vm *vm, m2g_node *n, float x, float y,
                          int fill, int stroke, float sw)
{
    const char *d = m2g_node_attr(n, "d");
    m2g_path *p;
    m2g_hpt *pts = NULL;
    int cap, np = 0, hit = 0, i, fillhit = 0;
    float cx = 0.0f, cy = 0.0f, sx = 0.0f, sy = 0.0f;
    if (!d) return 0;
    p = m2g_path_new_from_d(vm, d);
    if (!p) return 0;
    if (p->bad || p->count <= 0) goto path_done;
    if (fill) {
        char fr[32];
        int evenodd = 0, nsub = 0;
        if (m2g_hget(n, "fill-rule", fr, (int)sizeof(fr)) &&
            m2g_ceq(fr, "evenodd"))
            evenodd = 1;
        for (i = 0; i < p->count; i++)
            if (p->cmd[i].cmd == 'M') nsub++;
        if (evenodd || nsub > 1) {
            fillhit = m2g_hpath_fill_hit(vm, p, x, y, evenodd);
            fill = 0;
        }
    }
    cap = p->count * 20 + 8;
    pts = (m2g_hpt *)nj_host_alloc(vm, (nj_size)((size_t)cap * sizeof(*pts)));
    if (!pts) goto path_done;
    for (i = 0; i < p->count && !hit; i++) {
        const m2g_path_cmd *c = &p->cmd[i];
        int k;
        if (c->cmd == 'M') {
            if (np >= 2 && m2g_hsub_hit(pts, np, 0, fill, stroke, sw, x, y))
                hit = 1;
            np = 0;
            cx = sx = c->p[0];
            cy = sy = c->p[1];
            if (np < cap) { pts[np].x = cx; pts[np].y = cy; np++; }
        } else if (c->cmd == 'L') {
            cx = c->p[0];
            cy = c->p[1];
            if (np < cap) { pts[np].x = cx; pts[np].y = cy; np++; }
        } else if (c->cmd == 'Q' && c->nparam >= 4) {
            float ox = cx, oy = cy;
            for (k = 1; k <= 12; k++) {
                float t = (float)k / 12.0f, mt = 1.0f - t;
                float px = mt * mt * ox + 2.0f * mt * t * c->p[0] +
                           t * t * c->p[2];
                float py = mt * mt * oy + 2.0f * mt * t * c->p[1] +
                           t * t * c->p[3];
                if (np < cap) { pts[np].x = px; pts[np].y = py; np++; }
            }
            cx = c->p[2]; cy = c->p[3];
        } else if (c->cmd == 'C' && c->nparam >= 6) {
            float ox = cx, oy = cy;
            for (k = 1; k <= 16; k++) {
                float t = (float)k / 16.0f, mt = 1.0f - t;
                float px = mt * mt * mt * ox + 3.0f * mt * mt * t * c->p[0] +
                           3.0f * mt * t * t * c->p[2] + t * t * t * c->p[4];
                float py = mt * mt * mt * oy + 3.0f * mt * mt * t * c->p[1] +
                           3.0f * mt * t * t * c->p[3] + t * t * t * c->p[5];
                if (np < cap) { pts[np].x = px; pts[np].y = py; np++; }
            }
            cx = c->p[4]; cy = c->p[5];
        } else if (c->cmd == 'Z') {
            if (np >= 2 && m2g_hsub_hit(pts, np, 1, fill, stroke, sw, x, y))
                hit = 1;
            np = 0;
            cx = sx; cy = sy;
        }
    }
    if (!hit && np >= 2 &&
        m2g_hsub_hit(pts, np, 0, fill, stroke, sw, x, y))
        hit = 1;
path_done:
    if (pts) nj_host_free(vm, pts);
    if (p) {
        if (p->cmd) nj_host_free(vm, p->cmd);
        nj_host_free(vm, p);
    }
    return hit || fillhit;
}

static int m2g_hinv(const m2g_matrix *m, float x, float y,
                    float *ox, float *oy);

static int m2g_hshape_local(nj_vm *vm, m2g_node *n, float x, float y,
                            float vw, float vh)
{
    const char *name = n->name ? n->name : "";
    int fill = 1, stroke = 0;
    int pe_vis = 1, pe_fill = -1, pe_stroke = -1;
    char pe[64];
    float sw, f;
    if (m2g_hget(n, "pointer-events", pe, (int)sizeof(pe))) {
        if (m2g_ceq(pe, "none")) return 0;
        else if (m2g_ceq(pe, "all")) {
            pe_vis = 0; pe_fill = 1; pe_stroke = 1;
        } else if (m2g_ceq(pe, "visible")) {
            pe_fill = 1; pe_stroke = 1;
        } else if (m2g_ceq(pe, "painted")) {
            pe_vis = 0;
        } else if (m2g_ceq(pe, "visibleFill")) {
            pe_fill = 1; pe_stroke = 0;
        } else if (m2g_ceq(pe, "visibleStroke")) {
            pe_fill = 0; pe_stroke = 1;
        } else if (m2g_ceq(pe, "fill")) {
            pe_vis = 0; pe_fill = 1; pe_stroke = 0;
        } else if (m2g_ceq(pe, "stroke")) {
            pe_vis = 0; pe_fill = 0; pe_stroke = 1;
        }
    }
    if (pe_vis) {
        if (m2g_hget(n, "visibility", pe, (int)sizeof(pe)) &&
            (m2g_ceq(pe, "hidden") || m2g_ceq(pe, "collapse")))
            return 0;
    }
    m2g_hpaint(n, &fill, &stroke);
    if (pe_fill >= 0) fill = pe_fill;
    if (pe_stroke >= 0) stroke = pe_stroke;
    sw = m2g_hstroke_width(n, vw, vh);
    if (m2g_ceq(name, "rect")) {
        float x0 = m2g_hlen(n, "x", vw, 0.0f), y0 = m2g_hlen(n, "y", vh, 0.0f);
        float w = m2g_hlen(n, "width", vw, 0.0f), h = m2g_hlen(n, "height", vh, 0.0f);
        float dx, dy;
        if (!(w > 0.0f) || !(h > 0.0f)) return 0;
        if (fill && x >= x0 && x <= x0 + w && y >= y0 && y <= y0 + h)
            return 1;
        if (stroke && sw > 0.0f) {
            dx = x < x0 ? x0 - x : (x > x0 + w ? x - x0 - w : 0.0f);
            dy = y < y0 ? y0 - y : (y > y0 + h ? y - y0 - h : 0.0f);
            if (dx * dx + dy * dy <= (sw * 0.5f) * (sw * 0.5f)) return 1;
        }
        return 0;
    }
    if (m2g_ceq(name, "circle") || m2g_ceq(name, "ellipse")) {
        float cx = m2g_hlen(n, "cx", vw, 0.0f), cy = m2g_hlen(n, "cy", vh, 0.0f);
        float rx, ry;
        if (m2g_ceq(name, "circle")) {
            rx = ry = m2g_hlen(n, "r", vw, 0.0f);
        } else {
            rx = m2g_hlen(n, "rx", vw, 0.0f);
            ry = m2g_hlen(n, "ry", vh, 0.0f);
        }
        if (!(rx > 0.0f) || !(ry > 0.0f)) return 0;
        f = ((x - cx) * (x - cx)) / (rx * rx) +
            ((y - cy) * (y - cy)) / (ry * ry);
        if (fill && f <= 1.0f) return 1;
        if (stroke && sw > 0.0f) {
            float rr = sqrtf(f);
            float d = fabsf(rr - 1.0f) * (rx < ry ? rx : ry);
            if (d <= sw * 0.5f) return 1;
        }
        return 0;
    }
    if (m2g_ceq(name, "line")) {
        if (!stroke || !(sw > 0.0f)) return 0;
        return m2g_hseg_d2(x, y, m2g_hlen(n, "x1", vw, 0.0f),
                           m2g_hlen(n, "y1", vh, 0.0f),
                           m2g_hlen(n, "x2", vw, 0.0f),
                           m2g_hlen(n, "y2", vh, 0.0f)) <=
               (sw * 0.5f) * (sw * 0.5f);
    }
    if (m2g_ceq(name, "polyline") || m2g_ceq(name, "polygon")) {
        const char *s = m2g_node_attr(n, "points");
        float v[512];
        m2g_hpt pts[256];
        int m = s ? m2g_parse_float_list(s, v, 512) : 0;
        int np = 0, i;
        for (i = 0; i + 1 < m && np < 256; i += 2) {
            pts[np].x = v[i];
            pts[np].y = v[i + 1];
            np++;
        }
        return m2g_hsub_hit(pts, np, m2g_ceq(name, "polygon"),
                            fill, stroke, sw, x, y);
    }
    if (m2g_ceq(name, "path"))
        return m2g_hpath_test(vm, n, x, y, fill, stroke, sw);
    if (m2g_ceq(name, "image")) {
        float x0 = m2g_hlen(n, "x", vw, 0.0f), y0 = m2g_hlen(n, "y", vh, 0.0f);
        float w = m2g_hlen(n, "width", vw, 0.0f), h = m2g_hlen(n, "height", vh, 0.0f);
        return w > 0.0f && h > 0.0f &&
               x >= x0 && x <= x0 + w && y >= y0 && y <= y0 + h;
    }
    if (m2g_ceq(name, "text")) {
        const char *q = n->text;
        float x0 = m2g_hlen(n, "x", vw, 0.0f), y0 = m2g_hlen(n, "y", vh, 0.0f);
        float sz = 12.0f;
        float adv = 0.0f;
        char tmp[64];
        unsigned char ch;
        if (!q) return 0;
        if (!fill) return 0;
        sz = m2g_hfont_size(n, 0);
        while ((ch = (unsigned char)*q) != 0) {
            if (ch < 0x80) { adv += sz * 0.6f; q++; }
            else if ((ch & 0xE0) == 0xC0) { adv += sz; q += 2; }
            else if ((ch & 0xF0) == 0xE0) { adv += sz; q += 3; }
            else { adv += sz; q += 4; }
        }
        if (m2g_hget(n, "text-anchor", tmp, (int)sizeof(tmp))) {
            if (m2g_ceq(tmp, "end")) x0 -= adv;
            else if (m2g_ceq(tmp, "middle")) x0 -= adv * 0.5f;
        }
        if (x >= x0 && x <= x0 + adv && y >= y0 - sz && y <= y0 + sz * 0.25f)
            return 1;
        return 0;
    }
    if (m2g_ceq(name, "use")) {
        const char *href = m2g_node_attr(n, "xlink:href");
        m2g_node *t;
        const char *tr;
        m2g_matrix tm;
        float xoff, yoff, lx, ly;
        float b[4];
        int has = 0;
        if (!href) href = m2g_node_attr(n, "href");
        if (!href || href[0] != '#') return 0;
        t = m2g_doc_get_element_by_id(n->doc, href + 1);
        if (!t || t == n) return 0;
        m2g_node_local_bbox(vm, t, b, &has);
        if (!has) return 0;
        /* The renderer applies the use x/y translation and then the
         * referenced element's own transform. Reverse those here so the
         * point is in the same target-local space as its bounding box. */
        xoff = m2g_hlen(n, "x", vw, 0.0f);
        yoff = m2g_hlen(n, "y", vh, 0.0f);
        m2g_mat_ident(&tm);
        tr = m2g_node_attr(t, "transform");
        if (tr && *tr) m2g_mat_parse(tr, &tm);
        if (!m2g_hinv(&tm, x - xoff, y - yoff, &lx, &ly)) return 0;
        return lx >= b[0] && lx <= b[2] && ly >= b[1] && ly <= b[3];
    }
    return 0;
}

static int m2g_hinv(const m2g_matrix *m, float x, float y,
                    float *ox, float *oy)
{
    float det = m->a * m->d - m->b * m->c;
    float dx, dy;
    if (!isfinite(det) || det == 0.0f) return 0;
    dx = x - m->e;
    dy = y - m->f;
    *ox = (m->d * dx - m->b * dy) / det;
    *oy = (-m->c * dx + m->a * dy) / det;
    return isfinite(*ox) && isfinite(*oy);
}

static int m2g_hhas_shape_name(const char *name)
{
    return m2g_ceq(name, "rect") || m2g_ceq(name, "circle") ||
           m2g_ceq(name, "ellipse") || m2g_ceq(name, "line") ||
           m2g_ceq(name, "polyline") || m2g_ceq(name, "polygon") ||
           m2g_ceq(name, "path") || m2g_ceq(name, "text") ||
           m2g_ceq(name, "image") || m2g_ceq(name, "use");
}

static m2g_node *m2g_hit_walk(nj_vm *vm, m2g_node *n, float sx, float sy,
                              float vw, float vh, int depth)
{
    m2g_node *best = NULL, *c;
    const char *name;
    int self = 0;
    if (!n || depth > 128 || m2g_hchain_display_none(n)) return NULL;
    name = n->name ? n->name : "";
    if (m2g_ceq(name, "defs") || m2g_ceq(name, "title") ||
        m2g_ceq(name, "desc") || m2g_ceq(name, "metadata") ||
        m2g_ceq(name, "style"))
        return NULL;
    if (m2g_hhas_shape_name(name)) {
        m2g_matrix m;
        float lx, ly;
        if (m2g_node_screen_ctm(n->doc, n, vw, vh, &m) &&
            m2g_hinv(&m, sx, sy, &lx, &ly) &&
            m2g_hshape_local(vm, n, lx, ly, vw, vh))
            self = 1;
        if (self) best = n;
    }
    for (c = n->first; c; c = c->next) {
        m2g_node *h = m2g_hit_walk(vm, c, sx, sy, vw, vh, depth + 1);
        if (h) best = h;
    }
    return best;
}

NJFN(m2g_svgimage_dispatch_mouse)
{
    nj_ref self = NJ_THIS(args);
    nj_ref ts = NJ_ARG_REF(args, 0);
    int x = NJ_ARG_INT(args, 1), y = NJ_ARG_INT(args, 2);
    m2g_image *im = m2g_image_of(vm, self);
    char type[64];
    m2g_node *target;
    if (!ts) return nj_throw(vm, "java/lang/NullPointerException", "type is null");
    if (x < 0 || y < 0)
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative mouse coordinate");
    if (!im || !im->doc) return NJ_OK;
    m2g_jstr(vm, ts, type, (int)sizeof(type));
    if (!m2g_ceq(type, "click") && !m2g_ceq(type, "DOMActivate") &&
        !m2g_ceq(type, "DOMFocusIn") && !m2g_ceq(type, "DOMFocusOut"))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "unsupported mouse event type");
    if (x >= im->width || y >= im->height) return NJ_OK;
    target = m2g_hit_walk(vm, im->doc->root_elem, (float)x, (float)y,
                          (float)im->width, (float)im->height, 0);
    if (!target) return NJ_OK;
    if (!m2g_dispatch_event(vm, self, target, type)) return NJ_ERR;
    if (m2g_ceq(type, "click") && !m2g_dispatch_event(vm, self, target, "DOMActivate"))
        return NJ_ERR;
    return NJ_OK;
}

/* Attribute a pointer release on the animator component to the topmost
 * element under the pointer and synthesize the SVG click flow. */
static int m2g_click_at(nj_vm *vm, nj_ref self, m2g_image *im, int x, int y)
{
    m2g_node *target;
    if (!im || !im->doc || !im->doc->root_elem) return 1;
    if (x < 0 || y < 0 || x >= im->width || y >= im->height) return 1;
    target = m2g_hit_walk(vm, im->doc->root_elem, (float)x, (float)y,
                          (float)im->width, (float)im->height, 0);
    if (!target) return 1;
    if (!m2g_dispatch_event(vm, self, target, "click")) return 0;
    if (!m2g_dispatch_event(vm, self, target, "DOMActivate")) return 0;
    return 1;
}

NJFN(m2g_svgimage_activate)
{
    nj_ref self = NJ_THIS(args);
    m2g_image *im = m2g_image_of(vm, self);
    if (im && im->doc && im->doc->focus) {
        if (!m2g_dispatch_event(vm, self, im->doc->focus, "DOMActivate")) return NJ_ERR;
    }
    return NJ_OK;
}

NJFN(m2g_svgimage_focus_on)
{
    nj_ref self = NJ_THIS(args);
    nj_ref e = NJ_ARG_REF(args, 0);
    m2g_image *im = m2g_image_of(vm, self);
    m2g_node *old, *n = NULL;
    if (!im || !im->doc) return NJ_OK;
    if (e) {
        if (!m2g_obj_is(vm, e, CN_SVGELEMENT))
            return m2g_dom(vm, DOM_WRONG_DOCUMENT_ERR,
                           "element is not an SVG element");
        n = (m2g_node *)m2g_ptr(vm, e);
        if (!n || n->doc != im->doc)
            return m2g_dom(vm, DOM_WRONG_DOCUMENT_ERR,
                           "element belongs to another document");
    }
    old = im->doc->focus;
    if (old && old != n) {
        if (!m2g_dispatch_event(vm, self, old, "DOMFocusOut")) return NJ_ERR;
    }
    im->doc->focus = n;
    if (n && n != old) {
        if (!m2g_dispatch_event(vm, self, n, "DOMFocusIn")) return NJ_ERR;
    }
    return NJ_OK;
}

NJFN(m2g_svgimage_increment_time)
{
    nj_ref self = NJ_THIS(args);
    float s = NJ_ARG_FLOAT(args, 0);
    m2g_image *im = m2g_image_of(vm, self);
    if (!(s >= 0.0f))
        return nj_throw(vm, "java/lang/IllegalArgumentException", "negative time increment");
    if (im && im->doc) {
        im->doc->current_time += s;
        m2g_anim_update(vm, im->doc, im->doc->current_time);
        m2g_image_changed(vm, im);
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* ScalableGraphics                                                    */
/* ------------------------------------------------------------------ */
NJFN(m2g_sgraphics_create_instance)
{
    nj_ref o = nj_object_new(vm, CN_SGRAPH);
    nj_status st;
    if (!o) return nj_throw_oom(vm);
    st = nj_call_special(vm, o, CN_SGRAPH, "<init>", "()V", NULL, NULL);
    if (st != NJ_OK) return st;
    ret->r = o;
    return NJ_OK;
}

NJFN(m2g_sgraphics_bind_target)
{
    nj_ref self = NJ_THIS(args), target = NJ_ARG_REF(args, 0);
    nj_class *gcls;
    nj_ref cur;
    if (!target) return nj_throw(vm, "java/lang/NullPointerException", "target is null");
    cur = m2g_rget(vm, self, CN_SGRAPH, "_target", D_OBJECT);
    if (cur) return nj_throw(vm, "java/lang/IllegalStateException", "already bound");
    gcls = nj_class_lookup(vm, CN_GRAPHICS);
    if (!gcls || !target->cls || !nj_class_is_assignable(target->cls, gcls))
        return nj_throw(vm, "java/lang/IllegalArgumentException", "target must be a Graphics");
    m2g_rput(vm, self, CN_SGRAPH, "_target", D_OBJECT, target);
    return NJ_OK;
}

NJFN(m2g_sgraphics_release_target)
{
    nj_ref self = NJ_THIS(args);
    if (!m2g_rget(vm, self, CN_SGRAPH, "_target", D_OBJECT))
        return nj_throw(vm, "java/lang/IllegalStateException", "not bound");
    m2g_rput(vm, self, CN_SGRAPH, "_target", D_OBJECT, NULL);
    return NJ_OK;
}

NJFN(m2g_sgraphics_render)
{
    nj_ref self = NJ_THIS(args);
    nj_ref target = m2g_rget(vm, self, CN_SGRAPH, "_target", D_OBJECT);
    nj_ref imobj = NJ_ARG_REF(args, 2);
    m2g_image *im;
    int xx = NJ_ARG_INT(args, 0), yy = NJ_ARG_INT(args, 1);
    float alpha = m2g_fget(vm, self, CN_SGRAPH, "_alpha");
    if (!imobj) return nj_throw(vm, "java/lang/NullPointerException", "image is null");
    if (!target) return nj_throw(vm, "java/lang/IllegalStateException", "not bound");
    im = m2g_image_of(vm, imobj);
    if (!im) return nj_throw(vm, "java/lang/IllegalArgumentException", "unsupported ScalableImage");
    if (!m2g_render_image(vm, im, target, xx, yy, alpha))
        return nj_throw(vm, "java/lang/RuntimeException", "SVG rendering failed");
    return NJ_OK;
}

NJFN(m2g_sgraphics_set_quality)
{
    int q = NJ_ARG_INT(args, 0);
    if (q != 1 && q != 2)
        return nj_throw(vm, "java/lang/IllegalArgumentException", "invalid rendering quality");
    m2g_iput(vm, NJ_THIS(args), CN_SGRAPH, "_quality", q);
    return NJ_OK;
}

NJFN(m2g_sgraphics_set_transparency)
{
    float a = NJ_ARG_FLOAT(args, 0);
    if (!(a >= 0.0f && a <= 1.0f))
        return nj_throw(vm, "java/lang/IllegalArgumentException", "transparency out of range");
    m2g_put_translate(vm, NJ_THIS(args), CN_SGRAPH, "_alpha", a);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* SVGAnimator / AnimatorImpl                                          */
/* ------------------------------------------------------------------ */
static nj_ref m2g_anim_image(nj_vm *vm, nj_ref anim)
{
    return m2g_rget(vm, anim, CN_ANIMIMPL, "_image", D_SVGIMAGE);
}

static nj_ref m2g_anim_listener(nj_vm *vm, nj_ref anim)
{
    return m2g_rget(vm, anim, CN_ANIMIMPL, "_listener", D_SVGEL);
}

static int m2g_anim_state(nj_vm *vm, nj_ref anim)
{
    return m2g_iget(vm, anim, CN_ANIMIMPL, "_state");
}

static void m2g_anim_repaint(nj_vm *vm, nj_ref anim)
{
    nj_ref canvas = m2g_rget(vm, anim, CN_ANIMIMPL, "_canvas", D_OBJECT);
    if (canvas)
        (void)nj_call(vm, canvas, "javax/microedition/lcdui/Canvas",
                      "repaint", "()V", NULL, NULL);
}

static int m2g_anim_queue_has(nj_vm *vm, nj_ref anim)
{
    nj_ref q = m2g_rget(vm, anim, CN_ANIMIMPL, "_queue",
                        "Ljava/util/Vector;");
    nj_value out;
    if (!q) return 0;
    if (nj_call(vm, q, "java/util/Vector", "size", "()I", NULL, &out) != NJ_OK)
        return 0;
    return out.i > 0;
}

/* Stop and detach the periodic timer used to drive animation playback. */
static void m2g_anim_cancel_timer(nj_vm *vm, nj_ref anim)
{
    nj_ref timer = m2g_rget(vm, anim, CN_ANIMIMPL, "_timer",
                            "Ljava/util/Timer;");
    m2g_rput(vm, anim, CN_ANIMIMPL, "_timer", "Ljava/util/Timer;", NULL);
    m2g_rput(vm, anim, CN_ANIMIMPL, "_task", D_OBJECT, NULL);
    if (timer)
        (void)nj_call(vm, timer, "java/util/Timer", "cancel", "()V",
                      NULL, NULL);
}

/* Run and remove every queued invokeLater Runnable. */
static nj_status m2g_anim_drain_queue(nj_vm *vm, nj_ref anim)
{
    nj_ref q = m2g_rget(vm, anim, CN_ANIMIMPL, "_queue",
                        "Ljava/util/Vector;");
    if (!q) return NJ_OK;
    for (;;) {
        nj_value out, idx;
        nj_ref r;
        nj_u4 mark;
        nj_status st;
        idx.i = 0;
        st = nj_call(vm, q, "java/util/Vector", "size", "()I", NULL, &out);
        if (st != NJ_OK) return st;
        if (out.i <= 0) return NJ_OK;
        out.r = NULL;
        st = nj_call(vm, q, "java/util/Vector", "elementAt",
                     "(I)Ljava/lang/Object;", &idx, &out);
        if (st != NJ_OK) return st;
        r = out.r;
        if (!r) {
            (void)nj_call(vm, q, "java/util/Vector", "removeElementAt",
                          "(I)V", &idx, NULL);
            continue;
        }
        mark = nj_root_mark(vm);
        r = nj_root(vm, r);
        st = nj_call(vm, q, "java/util/Vector", "removeElementAt",
                     "(I)V", &idx, NULL);
        if (st == NJ_OK)
            st = nj_call(vm, r, "java/lang/Runnable", "run", "()V",
                         NULL, NULL);
        nj_root_release(vm, mark);
        if (st != NJ_OK) return st;
    }
}

static nj_status m2g_anim_start_timer(nj_vm *vm, nj_ref anim)
{
    nj_ref timer, task;
    float inc = m2g_fget(vm, anim, CN_ANIMIMPL, "_timeInc");
    nj_s8 period = (nj_s8)(inc * 1000.0f);
    nj_u4 mark = nj_root_mark(vm);
    nj_value a[5] = {{0}};
    nj_status st;

    if (period < 1) period = 1;
    timer = nj_object_new(vm, "java/util/Timer");
    if (!timer) {
        nj_root_release(vm, mark);
        return nj_throw_oom(vm);
    }
    timer = nj_root(vm, timer);
    st = nj_call_special(vm, timer, "java/util/Timer", "<init>", "()V",
                         NULL, NULL);
    if (st != NJ_OK) {
        nj_root_release(vm, mark);
        return st;
    }
    task = nj_object_new(vm, CN_ANIMTASK);
    if (!task) {
        (void)nj_call(vm, timer, "java/util/Timer", "cancel", "()V",
                      NULL, NULL);
        nj_root_release(vm, mark);
        return nj_throw_oom(vm);
    }
    task = nj_root(vm, task);
    a[0].r = anim;
    st = nj_call_special(vm, task, CN_ANIMTASK, "<init>",
                         "(Ljavax/microedition/m2g/SVGAnimator;)V",
                         a, NULL);
    if (st != NJ_OK) {
        (void)nj_call(vm, timer, "java/util/Timer", "cancel", "()V",
                      NULL, NULL);
        nj_root_release(vm, mark);
        return st;
    }
    m2g_rput(vm, anim, CN_ANIMIMPL, "_timer", "Ljava/util/Timer;", timer);
    m2g_rput(vm, anim, CN_ANIMIMPL, "_task", D_OBJECT, task);
    a[0].r = task;
    a[1].j = period;
    a[3].j = period;
    st = nj_call(vm, timer, "java/util/Timer", "schedule",
                 "(Ljava/util/TimerTask;JJ)V", a, NULL);
    if (st != NJ_OK) {
        m2g_anim_cancel_timer(vm, anim);
        nj_root_release(vm, mark);
        return st;
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(m2g_svganimator_create1)
{
    nj_ref img = NJ_ARG_REF(args, 0);
    nj_ref canvas, anim;
    nj_status st;
    nj_u4 mark;
    if (!img) return nj_throw(vm, "java/lang/NullPointerException", "svgImage is null");
    mark = nj_root_mark(vm);
    canvas = nj_object_new(vm, CN_CANVASIMPL);
    if (!canvas) { nj_root_release(vm, mark); return nj_throw_oom(vm); }
    canvas = nj_root(vm, canvas);
    st = nj_call_special(vm, canvas, CN_CANVAS, "<init>", "()V", NULL, NULL);
    if (st != NJ_OK) { nj_root_release(vm, mark); return st; }
    anim = nj_object_new(vm, CN_ANIMIMPL);
    if (!anim) { nj_root_release(vm, mark); return nj_throw_oom(vm); }
    anim = nj_root(vm, anim);
    m2g_rput(vm, anim, CN_ANIMIMPL, "_image", D_SVGIMAGE, img);
    m2g_rput(vm, anim, CN_ANIMIMPL, "_canvas", D_OBJECT, canvas);
    m2g_rput(vm, anim, CN_ANIMIMPL, "_listener", D_SVGEL, NULL);
    m2g_iput(vm, anim, CN_ANIMIMPL, "_state", 0);
    m2g_put_translate(vm, anim, CN_ANIMIMPL, "_timeInc", 0.1f);
    {
        nj_ref q = nj_object_new(vm, "java/util/Vector");
        if (!q) {
            nj_root_release(vm, mark);
            return nj_throw_oom(vm);
        }
        q = nj_root(vm, q);
        st = nj_call_special(vm, q, "java/util/Vector", "<init>", "()V",
                             NULL, NULL);
        if (st != NJ_OK) {
            nj_root_release(vm, mark);
            return st;
        }
        m2g_rput(vm, anim, CN_ANIMIMPL, "_queue", "Ljava/util/Vector;", q);
    }
    m2g_rput(vm, canvas, CN_CANVASIMPL, "_anim", D_SVGANIMATOR, anim);
    m2g_rput(vm, img, CN_SVGIMAGE, "_anim", D_SVGANIMATOR, anim);
    nj_root_release(vm, mark);
    ret->r = anim;
    return NJ_OK;
}

NJFN(m2g_svganimator_create2)
{
    nj_ref img = NJ_ARG_REF(args, 0);
    nj_ref cls = NJ_ARG_REF(args, 1);
    if (!img) return nj_throw(vm, "java/lang/NullPointerException", "svgImage is null");
    if (cls) {
        char b[256];
        m2g_jstr(vm, cls, b, (int)sizeof(b));
        if (!m2g_ceq(b, "javax.microedition.lcdui.Canvas") &&
            !m2g_ceq(b, "javax/microedition/lcdui/Canvas"))
            return nj_throw(vm, "java/lang/IllegalArgumentException",
                            "unsupported component class");
    }
    return m2g_svganimator_create1(vm, th, args, ret);
}

NJFN(m2g_anim_set_listener)
{
    m2g_rput(vm, NJ_THIS(args), CN_ANIMIMPL, "_listener", D_SVGEL, NJ_ARG_REF(args, 0));
    return NJ_OK;
}

NJFN(m2g_anim_set_time_inc)
{
    float f = NJ_ARG_FLOAT(args, 0);
    if (!(f > 0.0f)) return nj_throw(vm, "java/lang/IllegalArgumentException", "invalid time increment");
    m2g_put_translate(vm, NJ_THIS(args), CN_ANIMIMPL, "_timeInc", f);
    if (m2g_anim_state(vm, NJ_THIS(args)) == 1 ||
        m2g_anim_state(vm, NJ_THIS(args)) == 2) {
        nj_status st;
        m2g_anim_cancel_timer(vm, NJ_THIS(args));
        st = m2g_anim_start_timer(vm, NJ_THIS(args));
        if (st != NJ_OK) return st;
    }
    return NJ_OK;
}

NJFN(m2g_anim_get_time_inc)
{
    nj_field *f = m2g_fld(vm, CN_ANIMIMPL, "_timeInc", "F");
    ret->f = f ? m2g_bits2f(nj_field_read_bits32(vm, NJ_THIS(args), f)) : 0.0f;
    return NJ_OK;
}

NJFN(m2g_anim_play)
{
    int st = m2g_anim_state(vm, NJ_THIS(args));
    if (st == 1) return nj_throw(vm, "java/lang/IllegalStateException", "already playing");
    if (st != 0 && st != 2)
        return nj_throw(vm, "java/lang/IllegalStateException", "bad animator state");
    if (st == 0) {
        nj_status s = m2g_anim_start_timer(vm, NJ_THIS(args));
        if (s != NJ_OK) return s;
    }
    m2g_iput(vm, NJ_THIS(args), CN_ANIMIMPL, "_state", 1);
    return NJ_OK;
}

NJFN(m2g_anim_pause)
{
    int st = m2g_anim_state(vm, NJ_THIS(args));
    if (st != 1) return nj_throw(vm, "java/lang/IllegalStateException", "not playing");
    m2g_iput(vm, NJ_THIS(args), CN_ANIMIMPL, "_state", 2);
    return NJ_OK;
}

NJFN(m2g_anim_stop)
{
    int st = m2g_anim_state(vm, NJ_THIS(args));
    if (st != 1 && st != 2) return nj_throw(vm, "java/lang/IllegalStateException", "not playing");
    m2g_anim_cancel_timer(vm, NJ_THIS(args));
    m2g_iput(vm, NJ_THIS(args), CN_ANIMIMPL, "_state", 0);
    return NJ_OK;
}

NJFN(m2g_anim_get_component)
{
    ret->r = m2g_rget(vm, NJ_THIS(args), CN_ANIMIMPL, "_canvas", D_OBJECT);
    return NJ_OK;
}

NJFN(m2g_anim_invoke)
{
    nj_ref self = NJ_THIS(args), r = NJ_ARG_REF(args, 0);
    nj_status st;
    if (!r) return nj_throw(vm, "java/lang/NullPointerException", "runnable is null");
    if (m2g_anim_state(vm, self) == 0)
        return nj_throw(vm, "java/lang/IllegalStateException", "animator is stopped");
    st = nj_call(vm, r, "java/lang/Runnable", "run", "()V", NULL, NULL);
    if (st == NJ_OK) m2g_anim_repaint(vm, self);
    return st;
}

NJFN(m2g_anim_invoke_later)
{
    nj_ref self = NJ_THIS(args), r = NJ_ARG_REF(args, 0);
    nj_ref q;
    nj_status st;
    if (!r) return nj_throw(vm, "java/lang/NullPointerException", "runnable is null");
    if (m2g_anim_state(vm, self) == 0)
        return nj_throw(vm, "java/lang/IllegalStateException", "animator is stopped");
    q = m2g_rget(vm, self, CN_ANIMIMPL, "_queue", "Ljava/util/Vector;");
    if (!q) {
        st = nj_call(vm, r, "java/lang/Runnable", "run", "()V", NULL, NULL);
        if (st == NJ_OK) m2g_anim_repaint(vm, self);
        return st;
    }
    {
        nj_value a;
        a.r = r;
        st = nj_call(vm, q, "java/util/Vector", "add",
                     "(Ljava/lang/Object;)Z", &a, NULL);
    }
    return st;
}

NJFN(m2g_animtask_init)
{
    nj_ref self = NJ_THIS(args), anim = NJ_ARG_REF(args, 0);
    nj_status st;
    st = nj_call_special(vm, self, "java/util/TimerTask", "<init>", "()V",
                         NULL, NULL);
    if (st != NJ_OK) return st;
    m2g_rput(vm, self, CN_ANIMTASK, "_anim", D_SVGANIMATOR, anim);
    return NJ_OK;
}

NJFN(m2g_animtask_run)
{
    nj_ref self = NJ_THIS(args);
    nj_ref anim = m2g_rget(vm, self, CN_ANIMTASK, "_anim", D_SVGANIMATOR);
    nj_ref img, canvas;
    nj_value a;
    nj_status st;
    if (!anim) return NJ_OK;
    if (m2g_anim_state(vm, anim) == 2) {
        if (!m2g_anim_queue_has(vm, anim)) return NJ_OK;
        st = m2g_anim_drain_queue(vm, anim);
        if (st != NJ_OK) return st;
        m2g_anim_repaint(vm, anim);
        return NJ_OK;
    }
    if (m2g_anim_state(vm, anim) != 1) return NJ_OK;
    st = m2g_anim_drain_queue(vm, anim);
    if (st != NJ_OK) return st;
    img = m2g_anim_image(vm, anim);
    if (img) {
        a.f = m2g_fget(vm, anim, CN_ANIMIMPL, "_timeInc");
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "incrementTime", "(F)V", &a, NULL);
        if (st != NJ_OK) return st;
    }
    canvas = m2g_rget(vm, anim, CN_ANIMIMPL, "_canvas", D_OBJECT);
    if (canvas)
        st = nj_call(vm, canvas, "javax/microedition/lcdui/Canvas",
                     "repaint", "()V", NULL, NULL);
    return st;
}

static void m2g_anim_to_listener(nj_vm *vm, nj_ref self, const char *name,
                                 const char *desc, nj_value *args)
{
    nj_ref anim = m2g_rget(vm, self, CN_CANVASIMPL, "_anim", D_SVGANIMATOR);
    nj_ref lis;
    if (!anim) return;
    lis = m2g_anim_listener(vm, anim);
    if (!lis) return;
    nj_call(vm, lis, CN_SVGEL, name, desc, args, NULL);
}

NJFN(m2g_canvas_paint)
{
    nj_ref self = NJ_THIS(args);
    nj_ref g = NJ_ARG_REF(args, 0);
    nj_ref anim = m2g_rget(vm, self, CN_CANVASIMPL, "_anim", D_SVGANIMATOR);
    nj_ref img;
    m2g_image *im;
    if (!anim || !g) return NJ_OK;
    img = m2g_anim_image(vm, anim);
    if (!img) return NJ_OK;
    im = m2g_image_of(vm, img);
    if (!im) return NJ_OK;
    {
        nj_value a[5];
        a[0].i = 0x00ffffff;
        a[1].i = 0;
        a[2].i = 0;
        a[3].i = im->width;
        a[4].i = im->height;
        (void)nj_call(vm, g, "javax/microedition/lcdui/Graphics",
                      "setColor", "(I)V", a, NULL);
        (void)nj_call(vm, g, "javax/microedition/lcdui/Graphics",
                      "fillRect", "(IIII)V", a + 1, NULL);
    }
    m2g_render_image(vm, im, g, 0, 0, 1.0f);
    return NJ_OK;
}

NJFN(m2g_canvas_key_pressed)
{
    nj_value a[1]; a[0].i = NJ_ARG_INT(args, 0);
    m2g_anim_to_listener(vm, NJ_THIS(args), "keyPressed", "(I)V", a);
    return NJ_OK;
}

NJFN(m2g_canvas_key_released)
{
    nj_value a[1]; a[0].i = NJ_ARG_INT(args, 0);
    m2g_anim_to_listener(vm, NJ_THIS(args), "keyReleased", "(I)V", a);
    return NJ_OK;
}

NJFN(m2g_canvas_pointer_pressed)
{
    nj_value a[2]; a[0].i = NJ_ARG_INT(args, 0); a[1].i = NJ_ARG_INT(args, 1);
    m2g_anim_to_listener(vm, NJ_THIS(args), "pointerPressed", "(II)V", a);
    return NJ_OK;
}

NJFN(m2g_canvas_pointer_released)
{
    nj_value a[2];
    nj_ref self = NJ_THIS(args), anim, img;
    int x = NJ_ARG_INT(args, 0), y = NJ_ARG_INT(args, 1);
    a[0].i = x; a[1].i = y;
    m2g_anim_to_listener(vm, self, "pointerReleased", "(II)V", a);
    anim = m2g_rget(vm, self, CN_CANVASIMPL, "_anim", D_SVGANIMATOR);
    if (anim) {
        img = m2g_anim_image(vm, anim);
        if (img) {
            m2g_image *im = m2g_image_of(vm, img);
            m2g_click_at(vm, img, im, x, y);
        }
    }
    return NJ_OK;
}

NJFN(m2g_canvas_show_notify)
{
    m2g_anim_to_listener(vm, NJ_THIS(args), "showNotify", "()V", NULL);
    return NJ_OK;
}

NJFN(m2g_canvas_hide_notify)
{
    m2g_anim_to_listener(vm, NJ_THIS(args), "hideNotify", "()V", NULL);
    return NJ_OK;
}

NJFN(m2g_canvas_size_changed)
{
    nj_value a[2]; a[0].i = NJ_ARG_INT(args, 0); a[1].i = NJ_ARG_INT(args, 1);
    m2g_anim_to_listener(vm, NJ_THIS(args), "sizeChanged", "(II)V", a);
    return NJ_OK;
}

/* External resources are not fetched by the base renderer. */
void m2g_notify_external(nj_vm *vm, m2g_image *img, nj_ref image_obj,
                         nj_ref handler)
{
    NJ_UNUSED(vm); NJ_UNUSED(img); NJ_UNUSED(image_obj); NJ_UNUSED(handler);
}
