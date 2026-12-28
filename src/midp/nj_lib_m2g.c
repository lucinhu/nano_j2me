/*
 * nano_j2me - src/midp/nj_lib_m2g.c
 *
 * JSR-226 (Mobile SVG / M2G) class library for the built-in runtime.
 *
 * The Java API is implemented in C over the m2g_node/m2g_doc model in
 * nj_m2g_svg.c.  The model objects are ordinary host allocations tracked by
 * the VM; Java wrapper objects hold the model pointer in a long field `_p`
 * and are cached per SVGImage so DOM node identity (and listener state) is
 * stable for the lifetime of the wrapper tree.
 *
 * The DOM/SVG interfaces are built-in interface classes.  A concrete wrapper
 * class may only have one built-in super; we use the interface chain as the
 * superclass (SVGSVGElement -> SVGLocatableElement -> SVGElement -> Element ->
 * Node), and late init adds EventTarget/SVGAnimationElement where needed.
 */
#include "nj_midp.h"
#include "nj_m2g.h"
#include <math.h>

#if NJ_USE_LIBC
#  include <string.h>
#  include <stdio.h>
#endif

#ifndef NJ_UNUSED
#  define NJ_UNUSED(x) ((void)(x))
#endif
#define M(name, desc, flags) { name, desc, flags }
#define F(name, desc, flags) { name, desc, flags }
#define NF(a) ((nj_u2)(sizeof(a) / sizeof((a)[0])))
#define NJFN(name) NJ_NATIVE_FN(name)

static int m2g_ceq(const char *a, const char *b);

static const char *const m2g_locatable_names[] = {
    "rect", "circle", "ellipse", "line", "polyline", "polygon",
    "path", "use", "image", "text", "svg", "a", "g", NULL
};

static const char *const m2g_animation_names[] = {
    "animate", "animateColor", "animateMotion", "animateTransform",
    "set", NULL
};

static int m2g_node_name_in(const m2g_node *n, const char *const *names)
{
    const char *const *p;
    if (!n || !n->name) return 0;
    for (p = names; *p; p++)
        if (m2g_ceq(n->name, *p)) return 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Names and descriptors                                               */
/* ------------------------------------------------------------------ */
#define CN_NODE        "org/w3c/dom/Node"
#define CN_ELEMENT     "org/w3c/dom/Element"
#define CN_DOCUMENT    "org/w3c/dom/Document"
#define CN_DOMEX       "org/w3c/dom/DOMException"
#define CN_EVENT       "org/w3c/dom/events/Event"
#define CN_EVENTLISTENER "org/w3c/dom/events/EventListener"
#define CN_EVENTTARGET "org/w3c/dom/events/EventTarget"
#define CN_SVGELEMENT  "org/w3c/dom/svg/SVGElement"
#define CN_SVGLOCATABLE "org/w3c/dom/svg/SVGLocatableElement"
#define CN_SVGANIM     "org/w3c/dom/svg/SVGAnimationElement"
#define CN_SVGSVG      "org/w3c/dom/svg/SVGSVGElement"
#define CN_SVGEX       "org/w3c/dom/svg/SVGException"
#define CN_SVGMATRIX   "org/w3c/dom/svg/SVGMatrix"
#define CN_SVGPATH     "org/w3c/dom/svg/SVGPath"
#define CN_SVGPOINT    "org/w3c/dom/svg/SVGPoint"
#define CN_SVGRECT     "org/w3c/dom/svg/SVGRect"
#define CN_SVGRGB      "org/w3c/dom/svg/SVGRGBColor"
#define CN_EXT         "javax/microedition/m2g/ExternalResourceHandler"
#define CN_SGRAPH      "javax/microedition/m2g/ScalableGraphics"
#define CN_SIMAGE      "javax/microedition/m2g/ScalableImage"
#define CN_SVGIMAGE    "javax/microedition/m2g/SVGImage"
#define CN_SVGEL       "javax/microedition/m2g/SVGEventListener"
#define CN_SVGANIMATOR "javax/microedition/m2g/SVGAnimator"
#define CN_DOCIMPL     "com/lucinhu/nj2me/m2g/DocumentImpl"
#define CN_NODEIMPL    "com/lucinhu/nj2me/m2g/NodeImpl"
#define CN_SVGLOCIMPL  "com/lucinhu/nj2me/m2g/SVGLocatableImpl"
#define CN_SVGSVGIMPL  "com/lucinhu/nj2me/m2g/SVGSVGImpl"
#define CN_SVG_ANIMIMPL "com/lucinhu/nj2me/m2g/SVGAnimationImpl"
#define CN_MATRIXIMPL  "com/lucinhu/nj2me/m2g/MatrixImpl"
#define CN_PATHIMPL    "com/lucinhu/nj2me/m2g/PathImpl"
#define CN_POINTIMPL   "com/lucinhu/nj2me/m2g/PointImpl"
#define CN_RECTIMPL    "com/lucinhu/nj2me/m2g/RectImpl"
#define CN_COLORIMPL   "com/lucinhu/nj2me/m2g/ColorImpl"
#define CN_EVENTIMPL   "com/lucinhu/nj2me/m2g/EventImpl"
#define CN_ANIMIMPL    "com/lucinhu/nj2me/m2g/AnimatorImpl"
#define CN_ANIMTASK    "com/lucinhu/nj2me/m2g/AnimTaskImpl"
#define CN_CANVASIMPL  "com/lucinhu/nj2me/m2g/M2GCanvas"
#define CN_CANVAS      "javax/microedition/lcdui/Canvas"
#define CN_GRAPHICS    "javax/microedition/lcdui/Graphics"
#define CN_DISPLAYABLE "javax/microedition/lcdui/Displayable"

#define D_NODE         "L" CN_NODE ";"
#define D_ELEMENT      "L" CN_ELEMENT ";"
#define D_DOCUMENT     "L" CN_DOCUMENT ";"
#define D_EVENT        "L" CN_EVENT ";"
#define D_EVENTLISTENER "L" CN_EVENTLISTENER ";"
#define D_EVENTTARGET  "L" CN_EVENTTARGET ";"
#define D_SVGELEMENT   "L" CN_SVGELEMENT ";"
#define D_SVGLOCATABLE "L" CN_SVGLOCATABLE ";"
#define D_SVGANIM      "L" CN_SVGANIM ";"
#define D_SVGSVG       "L" CN_SVGSVG ";"
#define D_SVGMATRIX    "L" CN_SVGMATRIX ";"
#define D_SVGPATH      "L" CN_SVGPATH ";"
#define D_SVGPOINT     "L" CN_SVGPOINT ";"
#define D_SVGRECT      "L" CN_SVGRECT ";"
#define D_SVGRGB       "L" CN_SVGRGB ";"
#define D_EXT          "L" CN_EXT ";"
#define D_SGRAPH       "L" CN_SGRAPH ";"
#define D_SIMAGE       "L" CN_SIMAGE ";"
#define D_SVGIMAGE     "L" CN_SVGIMAGE ";"
#define D_SVGEL        "L" CN_SVGEL ";"
#define D_SVGANIMATOR  "L" CN_SVGANIMATOR ";"
#define D_STRING       "Ljava/lang/String;"
#define D_OBJECT       "Ljava/lang/Object;"
#define D_INPUTSTREAM  "Ljava/io/InputStream;"
#define D_RUNNABLE     "Ljava/lang/Runnable;"
#define D_OBJARR       "[Ljava/lang/Object;"

/* DOMException codes (JSR-226 subset) */
#define DOM_INDEX_SIZE_ERR              1
#define DOM_HIERARCHY_REQUEST_ERR       3
#define DOM_WRONG_DOCUMENT_ERR          4
#define DOM_NO_MODIFICATION_ALLOWED_ERR 7
#define DOM_NOT_FOUND_ERR               8
#define DOM_NOT_SUPPORTED_ERR           9
#define DOM_INVALID_STATE_ERR           11
#define DOM_INVALID_MODIFICATION_ERR    13
#define DOM_INVALID_ACCESS_ERR          15
#define DOM_TYPE_MISMATCH_ERR           17
#define SVG_INVALID_VALUE_ERR           1
#define SVG_MATRIX_NOT_INVERTABLE       2

/* fields */
#define P_PTR    "_p"
#define P_OWNER  "_owner"

/* ------------------------------------------------------------------ */
/* Generic helpers                                                     */
/* ------------------------------------------------------------------ */
static nj_field *m2g_fld(nj_vm *vm, const char *cls, const char *name,
                         const char *desc)
{
    return nj_field_lookup(vm, cls, name, desc, 0);
}

static nj_field *m2g_ofld(nj_vm *vm, nj_ref o, const char *name,
                          const char *desc)
{
    if (!o || !o->cls) return NULL;
    return nj_field_lookup(vm, o->cls->name, name, desc, 0);
}

static nj_u4 m2g_f2bits(float v)
{
    union { float f; nj_u4 u; } u;
    u.u = 0;
    u.f = v;
    return u.u;
}

static float m2g_bits2f(nj_u4 v)
{
    union { float f; nj_u4 u; } u;
    u.u = v;
    return u.f;
}

static float m2g_fget(nj_vm *vm, nj_ref o, const char *cls, const char *name)
{
    nj_field *f = m2g_fld(vm, cls, name, "F");
    return f ? m2g_bits2f(nj_field_read_bits32(vm, o, f)) : 0.0f;
}

static void *m2g_ptr(nj_vm *vm, nj_ref o)
{
    nj_field *f;
    if (!o) return NULL;
    f = m2g_ofld(vm, o, P_PTR, "J");
    if (!f) return NULL;
    return (void *)(uintptr_t)nj_field_read_long(vm, o, f);
}

static void m2g_set_ptr(nj_vm *vm, nj_ref o, const char *cls, void *p)
{
    nj_field *f = m2g_fld(vm, cls, P_PTR, "J");
    if (f) nj_field_write_long(vm, o, f, (nj_s8)(uintptr_t)p);
}

static nj_ref m2g_owner(nj_vm *vm, nj_ref o)
{
    nj_field *f;
    if (!o) return NULL;
    f = m2g_ofld(vm, o, P_OWNER, D_SVGIMAGE);
    return f ? nj_field_read_ref(vm, o, f) : NULL;
}

static m2g_image *m2g_image_of(nj_vm *vm, nj_ref o)
{
    nj_field *f = m2g_fld(vm, CN_SVGIMAGE, P_PTR, "J");
    if (!o || !f) return NULL;
    return (m2g_image *)(uintptr_t)nj_field_read_long(vm, o, f);
}

static nj_status m2g_throw_code(nj_vm *vm, const char *cls, int code,
                                const char *msg)
{
    nj_ref e, m = NULL;
    nj_u4 mark;
    nj_value a[2];
    nj_status st;

    e = nj_object_new(vm, cls);
    if (!e) return vm->exception ? NJ_ERR : nj_throw_oom(vm);
    mark = nj_root_mark(vm);
    e = nj_root(vm, e);
    if (msg) {
        m = nj_string_new(vm, msg);
        if (!m) { nj_root_release(vm, mark); return NJ_ERR; }
        m = nj_root(vm, m);
    }
    a[0].i = code;
    a[1].r = m;
    st = nj_call_special(vm, e, cls, "<init>", "(SLjava/lang/String;)V",
                         a, NULL);
    nj_root_release(vm, mark);
    if (st != NJ_OK) return st;
    return nj_throw_ref(vm, e);
}

static nj_status m2g_dom(nj_vm *vm, int code, const char *msg)
{
    return m2g_throw_code(vm, CN_DOMEX, code, msg);
}

static nj_status m2g_svgex(nj_vm *vm, int code, const char *msg)
{
    return m2g_throw_code(vm, CN_SVGEX, code, msg);
}

/* Convert a Java String argument into a C buffer.  Returns 1 on success. */
static int m2g_jstr(nj_vm *vm, nj_ref s, char *buf, int cap)
{
    (void)vm;
    if (!s || cap <= 0) { if (cap > 0) buf[0] = 0; return 0; }
    nj_string_to_utf8(s, buf, cap);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Object constructors (value wrappers)                                */
/* ------------------------------------------------------------------ */
static nj_ref m2g_new_matrix_from(nj_vm *vm, const m2g_matrix *src)
{
    nj_ref o = nj_object_new(vm, CN_MATRIXIMPL);
    m2g_matrix *p;
    if (!o) return NULL;
    p = (m2g_matrix *)nj_host_alloc(vm, (nj_size)sizeof(*p));
    if (!p) return NULL;
    if (src) *p = *src; else m2g_mat_ident(p);
    m2g_set_ptr(vm, o, CN_MATRIXIMPL, p);
    return o;
}

static nj_ref m2g_new_point_obj(nj_vm *vm, m2g_point *p)
{
    nj_ref o = nj_object_new(vm, CN_POINTIMPL);
    if (!o) return NULL;
    if (!p) {
        p = (m2g_point *)nj_host_alloc(vm, (nj_size)sizeof(*p));
        if (!p) return NULL;
    }
    m2g_set_ptr(vm, o, CN_POINTIMPL, p);
    return o;
}

static nj_ref m2g_new_rect_obj(nj_vm *vm, const m2g_rect *src)
{
    nj_ref o = nj_object_new(vm, CN_RECTIMPL);
    m2g_rect *p;
    if (!o) return NULL;
    p = (m2g_rect *)nj_host_alloc(vm, (nj_size)sizeof(*p));
    if (!p) return NULL;
    if (src) *p = *src;
    else { p->x = p->y = p->w = p->h = 0.0f; }
    m2g_set_ptr(vm, o, CN_RECTIMPL, p);
    return o;
}

static nj_ref m2g_new_path_obj(nj_vm *vm, m2g_path *p)
{
    nj_ref o;
    if (!p) p = m2g_path_new(vm);
    if (!p) return NULL;
    o = nj_object_new(vm, CN_PATHIMPL);
    if (!o) return NULL;
    m2g_set_ptr(vm, o, CN_PATHIMPL, p);
    return o;
}

static nj_ref m2g_new_color_obj(nj_vm *vm, int r, int g, int b)
{
    nj_ref o = nj_object_new(vm, CN_COLORIMPL);
    nj_field *f;
    if (!o) return NULL;
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    f = m2g_fld(vm, CN_COLORIMPL, "r", "I");
    if (f) nj_field_write_int(vm, o, f, r);
    f = m2g_fld(vm, CN_COLORIMPL, "g", "I");
    if (f) nj_field_write_int(vm, o, f, g);
    f = m2g_fld(vm, CN_COLORIMPL, "b", "I");
    if (f) nj_field_write_int(vm, o, f, b);
    return o;
}

/* ------------------------------------------------------------------ */
/* Exceptions                                                          */
/* ------------------------------------------------------------------ */
static void m2g_store_message(nj_vm *vm, nj_ref self, nj_ref msg)
{
    nj_field *f = nj_field_lookup(vm, "java/lang/Throwable", "detailMessage",
                                  "Ljava/lang/String;", 0);
    if (f) nj_rput(vm, self, f, msg);
}

NJFN(m2g_domex_init)
{
    nj_ref self = NJ_THIS(args);
    m2g_store_message(vm, self, NJ_ARG_REF(args, 1));
    {
        nj_field *f = m2g_fld(vm, CN_DOMEX, "code", "S");
        if (f) nj_field_write_int(vm, self, f, NJ_ARG_INT(args, 0));
    }
    return NJ_OK;
}

NJFN(m2g_svgex_init)
{
    nj_ref self = NJ_THIS(args);
    m2g_store_message(vm, self, NJ_ARG_REF(args, 1));
    {
        nj_field *f = m2g_fld(vm, CN_SVGEX, "code", "S");
        if (f) nj_field_write_int(vm, self, f, NJ_ARG_INT(args, 0));
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* SVGMatrix implementation                                            */
/* ------------------------------------------------------------------ */
#define MATM(vm, o) ((m2g_matrix *)m2g_ptr((vm), (o)))

NJFN(m2g_mat_get_component)
{
    m2g_matrix *m = MATM(vm, NJ_THIS(args));
    int idx = NJ_ARG_INT(args, 0);
    if (idx < 0 || idx > 5) return m2g_dom(vm, DOM_INDEX_SIZE_ERR, "bad matrix component");
    if (!m) { ret->f = 0.0f; return NJ_OK; }
    switch (idx) {
    case 0: ret->f = m->a; break;
    case 1: ret->f = m->b; break;
    case 2: ret->f = m->c; break;
    case 3: ret->f = m->d; break;
    case 4: ret->f = m->e; break;
    default: ret->f = m->f; break;
    }
    return NJ_OK;
}

NJFN(m2g_mat_multiply)
{
    m2g_matrix *m = MATM(vm, NJ_THIS(args));
    m2g_matrix *n = MATM(vm, NJ_ARG_REF(args, 0));
    if (!NJ_ARG_REF(args, 0)) return nj_throw(vm, "java/lang/NullPointerException", "matrix is null");
    if (m && n) m2g_mat_mul(m, n);
    ret->r = NJ_THIS(args);
    return NJ_OK;
}

NJFN(m2g_mat_inverse)
{
    m2g_matrix *m = MATM(vm, NJ_THIS(args));
    float det;
    m2g_matrix inv;
    if (!m) return m2g_svgex(vm, SVG_MATRIX_NOT_INVERTABLE, "no matrix");
    det = m->a * m->d - m->b * m->c;
    if (det == 0.0f) return m2g_svgex(vm, SVG_MATRIX_NOT_INVERTABLE, "singular matrix");
    inv.a = m->d / det;
    inv.b = -m->b / det;
    inv.c = -m->c / det;
    inv.d = m->a / det;
    inv.e = (m->c * m->f - m->d * m->e) / det;
    inv.f = (m->b * m->e - m->a * m->f) / det;
    ret->r = m2g_new_matrix_from(vm, &inv);
    if (!ret->r) return nj_throw_oom(vm);
    return NJ_OK;
}

NJFN(m2g_jmat_translate)
{
    m2g_matrix *m = MATM(vm, NJ_THIS(args));
    if (m) m2g_mat_translate(m, NJ_ARG_FLOAT(args, 0), NJ_ARG_FLOAT(args, 1));
    ret->r = NJ_THIS(args);
    return NJ_OK;
}

NJFN(m2g_jmat_scale)
{
    m2g_matrix *m = MATM(vm, NJ_THIS(args));
    float s = NJ_ARG_FLOAT(args, 0);
    if (m) m2g_mat_scale(m, s, s);
    ret->r = NJ_THIS(args);
    return NJ_OK;
}

NJFN(m2g_jmat_rotate)
{
    m2g_matrix *m = MATM(vm, NJ_THIS(args));
    if (m) m2g_mat_rotate(m, NJ_ARG_FLOAT(args, 0));
    ret->r = NJ_THIS(args);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* SVGPath implementation                                              */
/* ------------------------------------------------------------------ */
#define PATHM(vm, o) ((m2g_path *)m2g_ptr((vm), (o)))

static int path_cmd_nparams(char cmd)
{
    switch (cmd) {
    case 'M': case 'L': return 2;
    case 'Q': return 4;
    case 'C': return 6;
    case 'Z': return 0;
    default: return 0;
    }
}

NJFN(m2g_path_count)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    ret->i = p ? p->count : 0;
    return NJ_OK;
}

NJFN(m2g_path_get_segment)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    int idx = NJ_ARG_INT(args, 0);
    if (!p || idx < 0 || idx >= p->count)
        return m2g_dom(vm, DOM_INDEX_SIZE_ERR, "bad path segment index");
    ret->i = (unsigned char)p->cmd[idx].cmd;
    return NJ_OK;
}

NJFN(m2g_path_get_param)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    int ci = NJ_ARG_INT(args, 0), pi = NJ_ARG_INT(args, 1);
    int n;
    if (!p || ci < 0 || ci >= p->count)
        return m2g_dom(vm, DOM_INDEX_SIZE_ERR, "bad path segment index");
    n = path_cmd_nparams(p->cmd[ci].cmd);
    if (pi < 0 || pi >= n)
        return m2g_dom(vm, DOM_INDEX_SIZE_ERR, "bad path parameter index");
    ret->f = p->cmd[ci].p[pi];
    return NJ_OK;
}

NJFN(m2g_path_move_to)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    if (p) m2g_path_add(vm, p, 'M', NJ_ARG_FLOAT(args, 0), NJ_ARG_FLOAT(args, 1),
                        0, 0, 0, 0, 2);
    return NJ_OK;
}

NJFN(m2g_path_line_to)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    if (p) m2g_path_add(vm, p, 'L', NJ_ARG_FLOAT(args, 0), NJ_ARG_FLOAT(args, 1),
                        0, 0, 0, 0, 2);
    return NJ_OK;
}

NJFN(m2g_path_quad_to)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    if (p) m2g_path_add(vm, p, 'Q', NJ_ARG_FLOAT(args, 0), NJ_ARG_FLOAT(args, 1),
                        NJ_ARG_FLOAT(args, 2), NJ_ARG_FLOAT(args, 3),
                        0, 0, 4);
    return NJ_OK;
}

NJFN(m2g_path_curve_to)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    if (p) m2g_path_add(vm, p, 'C', NJ_ARG_FLOAT(args, 0), NJ_ARG_FLOAT(args, 1),
                        NJ_ARG_FLOAT(args, 2), NJ_ARG_FLOAT(args, 3),
                        NJ_ARG_FLOAT(args, 4), NJ_ARG_FLOAT(args, 5), 6);
    return NJ_OK;
}

NJFN(m2g_path_close)
{
    m2g_path *p = PATHM(vm, NJ_THIS(args));
    if (p) m2g_path_add(vm, p, 'Z', 0, 0, 0, 0, 0, 0, 0);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* SVGPoint / SVGRect / SVGRGBColor implementation                     */
/* ------------------------------------------------------------------ */
#define POINTM(vm, o) ((m2g_point *)m2g_ptr((vm), (o)))
#define RECTM(vm, o) ((m2g_rect *)m2g_ptr((vm), (o)))

NJFN(m2g_pt_set_x) { m2g_point *p = POINTM(vm, NJ_THIS(args)); if (p) { p->x = NJ_ARG_FLOAT(args, 0); if (p->live) { p->live->current_tx = p->x; if (p->live->image) m2g_image_changed(vm, p->live->image); } } return NJ_OK; }
NJFN(m2g_pt_set_y) { m2g_point *p = POINTM(vm, NJ_THIS(args)); if (p) { p->y = NJ_ARG_FLOAT(args, 0); if (p->live) { p->live->current_ty = p->y; if (p->live->image) m2g_image_changed(vm, p->live->image); } } return NJ_OK; }
NJFN(m2g_pt_get_x) { m2g_point *p = POINTM(vm, NJ_THIS(args)); ret->f = p ? (p->live ? p->live->current_tx : p->x) : 0.0f; return NJ_OK; }
NJFN(m2g_pt_get_y) { m2g_point *p = POINTM(vm, NJ_THIS(args)); ret->f = p ? (p->live ? p->live->current_ty : p->y) : 0.0f; return NJ_OK; }

NJFN(m2g_rect_set_x) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); if (p) p->x = NJ_ARG_FLOAT(args, 0); return NJ_OK; }
NJFN(m2g_rect_set_y) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); if (p) p->y = NJ_ARG_FLOAT(args, 0); return NJ_OK; }
NJFN(m2g_rect_set_w) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); if (p) p->w = NJ_ARG_FLOAT(args, 0); return NJ_OK; }
NJFN(m2g_rect_set_h) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); if (p) p->h = NJ_ARG_FLOAT(args, 0); return NJ_OK; }
NJFN(m2g_rect_get_x) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); ret->f = p ? p->x : 0.0f; return NJ_OK; }
NJFN(m2g_rect_get_y) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); ret->f = p ? p->y : 0.0f; return NJ_OK; }
NJFN(m2g_rect_get_w) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); ret->f = p ? p->w : 0.0f; return NJ_OK; }
NJFN(m2g_rect_get_h) { m2g_rect *p = RECTM(vm, NJ_THIS(args)); ret->f = p ? p->h : 0.0f; return NJ_OK; }

NJFN(m2g_col_get_r) { nj_field *f = m2g_fld(vm, CN_COLORIMPL, "r", "I"); ret->i = f ? nj_iget(vm, NJ_THIS(args), f) : 0; return NJ_OK; }
NJFN(m2g_col_get_g) { nj_field *f = m2g_fld(vm, CN_COLORIMPL, "g", "I"); ret->i = f ? nj_iget(vm, NJ_THIS(args), f) : 0; return NJ_OK; }
NJFN(m2g_col_get_b) { nj_field *f = m2g_fld(vm, CN_COLORIMPL, "b", "I"); ret->i = f ? nj_iget(vm, NJ_THIS(args), f) : 0; return NJ_OK; }

/* ------------------------------------------------------------------ */
/* Event implementation                                                */
/* ------------------------------------------------------------------ */
NJFN(m2g_event_get_current_target)
{
    nj_field *f = m2g_fld(vm, CN_EVENTIMPL, "target", D_EVENTTARGET);
    ret->r = f ? nj_rget(vm, NJ_THIS(args), f) : NULL;
    return NJ_OK;
}

NJFN(m2g_event_get_type)
{
    nj_field *f = m2g_fld(vm, CN_EVENTIMPL, "type", D_STRING);
    ret->r = f ? nj_rget(vm, NJ_THIS(args), f) : NULL;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* DOM wrapper cache and event dispatch                                */
/* ------------------------------------------------------------------ */
static nj_ref m2g_wrap_node(nj_vm *vm, nj_ref owner, m2g_node *n)
{
    nj_field *fcache, *fcnt, *fp, *fo;
    nj_ref cache, w;
    nj_s4 count;
    nj_u4 cap;

    if (!vm || !owner || !n) return NULL;
    fcache = m2g_fld(vm, CN_SVGIMAGE, "_cache", D_OBJARR);
    fcnt = m2g_fld(vm, CN_SVGIMAGE, "_cacheN", "I");
    if (!fcache || !fcnt) return NULL;
    cache = nj_rget(vm, owner, fcache);
    if (n->wrapper_slot > 0 && cache &&
        (nj_u4)n->wrapper_slot <= nj_array_length(cache)) {
        w = nj_array_get_ref(cache, (nj_u4)(n->wrapper_slot - 1));
        if (w) return w;
    }
    count = nj_iget(vm, owner, fcnt);
    if (count < 0) count = 0;
    cap = cache ? nj_array_length(cache) : 0u;
    if (!cache || (nj_u4)count >= cap) {
        nj_u4 ncap = cap ? cap * 2u : 16u;
        nj_ref nc;
        nj_s4 i;
        if (ncap <= (nj_u4)count) ncap = (nj_u4)count + 8u;
        nc = nj_object_array_new(vm, "java/lang/Object", ncap);
        if (!nc) return NULL;
        for (i = 0; i < count; i++)
            nj_array_set_ref(nc, (nj_u4)i,
                             nj_array_get_ref(cache, (nj_u4)i));
        nj_rput(vm, owner, fcache, nc);
        cache = nc;
    }
    {
        const char *cls;
        if (n == &n->doc->root) cls = CN_DOCIMPL;
        else if (n->name && m2g_ceq(n->name, "svg")) cls = CN_SVGSVGIMPL;
        else if (m2g_node_name_in(n, m2g_animation_names)) cls = CN_SVG_ANIMIMPL;
        else if (m2g_node_name_in(n, m2g_locatable_names)) cls = CN_SVGLOCIMPL;
        else cls = CN_NODEIMPL;
        w = nj_object_new(vm, cls);
        if (!w) return NULL;
        fp = m2g_fld(vm, cls, P_PTR, "J");
        fo = m2g_fld(vm, cls, P_OWNER, D_SVGIMAGE);
        if (fp) nj_field_write_long(vm, w, fp, (nj_s8)(uintptr_t)n);
        if (fo) nj_rput(vm, w, fo, owner);
        nj_array_set_ref(cache, (nj_u4)count, w);
        nj_iput(vm, owner, fcnt, count + 1);
        n->wrapper_slot = (int)count + 1;
        return w;
    }
}

static int m2g_listener_add(nj_vm *vm, nj_ref self, nj_ref type,
                            nj_ref listener, int add)
{
    nj_field *fa = m2g_ofld(vm, self, "listeners", D_OBJARR);
    nj_field *fc = m2g_ofld(vm, self, "listenerCount", "I");
    nj_ref arr;
    nj_s4 count, i;
    char tbuf[256];

    if (!fa || !fc) return 1;
    if (!m2g_jstr(vm, type, tbuf, (int)sizeof(tbuf))) return 0;
    arr = nj_rget(vm, self, fa);
    count = nj_iget(vm, self, fc);
    if (count < 0) count = 0;
    for (i = 0; i < count; i++) {
        nj_ref lt = nj_array_get_ref(arr, (nj_u4)(i * 2));
        nj_ref ll = nj_array_get_ref(arr, (nj_u4)(i * 2 + 1));
        if (ll == listener && nj_string_equals_utf8(lt, tbuf)) {
            if (!add) {
                nj_s4 j;
                for (j = i; j + 1 < count; j++) {
                    nj_array_set_ref(arr, (nj_u4)(j * 2),
                                     nj_array_get_ref(arr, (nj_u4)(j * 2 + 2)));
                    nj_array_set_ref(arr, (nj_u4)(j * 2 + 1),
                                     nj_array_get_ref(arr, (nj_u4)(j * 2 + 3)));
                }
                nj_array_set_ref(arr, (nj_u4)((count - 1) * 2), NULL);
                nj_array_set_ref(arr, (nj_u4)((count - 1) * 2 + 1), NULL);
                nj_iput(vm, self, fc, count - 1);
            }
            return 1;
        }
    }
    if (!add) return 1;
    if (!arr || nj_array_length(arr) < (nj_u4)(count * 2 + 2)) {
        nj_u4 cap = arr ? nj_array_length(arr) : 0u;
        nj_u4 ncap = cap ? cap * 2u : 8u;
        nj_ref na;
        if (ncap < (nj_u4)(count * 2 + 2)) ncap = (nj_u4)(count * 2 + 2);
        na = nj_object_array_new(vm, "java/lang/Object", ncap);
        if (!na) return 0;
        for (i = 0; i < count * 2; i++)
            nj_array_set_ref(na, (nj_u4)i, nj_array_get_ref(arr, (nj_u4)i));
        nj_rput(vm, self, fa, na);
        arr = na;
    }
    nj_array_set_ref(arr, (nj_u4)(count * 2), type);
    nj_array_set_ref(arr, (nj_u4)(count * 2 + 1), listener);
    nj_iput(vm, self, fc, count + 1);
    return 1;
}

static int m2g_fire_listeners(nj_vm *vm, nj_ref self, nj_ref event,
                              const char *type_c)
{
    nj_field *fa = m2g_ofld(vm, self, "listeners", D_OBJARR);
    nj_field *fc = m2g_ofld(vm, self, "listenerCount", "I");
    nj_field *ft = m2g_fld(vm, CN_EVENTIMPL, "target", D_EVENTTARGET);
    nj_ref arr;
    nj_ref snap;
    nj_s4 count, i;
    nj_u4 mark;

    if (!fa || !fc) return 1;
    arr = nj_rget(vm, self, fa);
    count = nj_iget(vm, self, fc);
    if (!arr || count <= 0) return 1;
    mark = nj_root_mark(vm);
    snap = nj_object_array_new(vm, "java/lang/Object", (nj_u4)count * 2u);
    if (!snap) { nj_root_release(vm, mark); return 0; }
    snap = nj_root(vm, snap);
    for (i = 0; i < count && (nj_u4)(i * 2 + 1) < nj_array_length(snap); i++) {
        nj_array_set_ref(snap, (nj_u4)(i * 2),
                         nj_array_get_ref(arr, (nj_u4)(i * 2)));
        nj_array_set_ref(snap, (nj_u4)(i * 2 + 1),
                         nj_array_get_ref(arr, (nj_u4)(i * 2 + 1)));
    }
    nj_rput(vm, event, ft, self);
    for (i = 0; i < count; i++) {
        nj_ref lt = nj_array_get_ref(snap, (nj_u4)(i * 2));
        nj_ref ll = nj_array_get_ref(snap, (nj_u4)(i * 2 + 1));
        nj_value a[1];
        nj_status st;
        if (!ll || !nj_string_equals_utf8(lt, type_c)) continue;
        /* A listener removed by an earlier listener in this dispatch is
         * no longer registered and must not be invoked for the current
         * event. */
        {
            nj_field *na = m2g_ofld(vm, self, "listeners", D_OBJARR);
            nj_field *nc = m2g_ofld(vm, self, "listenerCount", "I");
            nj_ref cur = na ? nj_rget(vm, self, na) : NULL;
            nj_s4 n = nc ? nj_iget(vm, self, nc) : 0;
            nj_s4 j;
            int alive = 0;
            for (j = 0; j < n && cur; j++) {
                nj_ref cl = nj_array_get_ref(cur, (nj_u4)(j * 2 + 1));
                nj_ref ct = nj_array_get_ref(cur, (nj_u4)(j * 2));
                if (cl == ll && nj_string_equals_utf8(ct, type_c)) {
                    alive = 1;
                    break;
                }
            }
            if (!alive) continue;
        }
        a[0].r = event;
        st = nj_call(vm, ll, CN_EVENTLISTENER, "handleEvent",
                     "(L" CN_EVENT ";)V", a, NULL);
        if (st != NJ_OK || nj_has_exception(vm)) {
            nj_root_release(vm, mark);
            return 0;
        }
    }
    nj_root_release(vm, mark);
    return 1;
}

static int m2g_dispatch_event(nj_vm *vm, nj_ref owner, m2g_node *target,
                              const char *type)
{
    nj_ref ev, ts;
    m2g_node *cur;
    nj_u4 mark;
    int ok = 1;

    if (!vm || !owner || !target) return 1;
    mark = nj_root_mark(vm);
    ev = nj_object_new(vm, CN_EVENTIMPL);
    if (!ev) { nj_root_release(vm, mark); return 0; }
    ev = nj_root(vm, ev);
    ts = nj_string_new(vm, type);
    if (!ts) { nj_root_release(vm, mark); return 0; }
    ts = nj_root(vm, ts);
    {
        nj_field *ft = m2g_fld(vm, CN_EVENTIMPL, "type", D_STRING);
        if (ft) nj_rput(vm, ev, ft, ts);
    }
    for (cur = target; cur && cur->doc && cur != &cur->doc->root;
         cur = cur->parent) {
        nj_ref cw = m2g_wrap_node(vm, owner, cur);
        m2g_node *ch;
        if (!cw) { ok = 0; break; }
        if (type[0] == 'c' && type[1] == 'l' && type[2] == 'i' &&
            type[3] == 'c' && type[4] == 'k' && type[5] == 0) {
            for (ch = cur->first; ch; ch = ch->next) {
                if (ch->anim && ch->anim->begin_click)
                    m2g_anim_begin(vm, ch, 0.0f);
            }
        }
        if (!m2g_fire_listeners(vm, cw, ev, type)) { ok = 0; break; }
    }
    nj_root_release(vm, mark);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Node / Document implementation                                      */
/* ------------------------------------------------------------------ */
NJFN(m2g_node_namespace)
{
    m2g_node *n = (m2g_node *)m2g_ptr(vm, NJ_THIS(args));
    if (!n || (n->doc && n == &n->doc->root) || !n->ns) ret->r = NULL;
    else ret->r = nj_string_new(vm, n->ns);
    return NJ_OK;
}

NJFN(m2g_node_local_name)
{
    m2g_node *n = (m2g_node *)m2g_ptr(vm, NJ_THIS(args));
    if (!n || (n->doc && n == &n->doc->root) || !n->name ||
        (n->name[0] == '#' && n->name[1] == 'd')) {
        ret->r = NULL;
    } else {
        ret->r = nj_string_new(vm, n->name);
    }
    return NJ_OK;
}

NJFN(m2g_node_parent)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = (m2g_node *)m2g_ptr(vm, self);
    nj_ref owner = m2g_owner(vm, self);
    if (!n || !n->parent) { ret->r = NULL; return NJ_OK; }
    ret->r = m2g_wrap_node(vm, owner, n->parent);
    return (ret->r || !owner) ? NJ_OK : NJ_ERR;
}

static m2g_node *m2g_arg_node(nj_vm *vm, nj_ref arg)
{
    return (m2g_node *)m2g_ptr(vm, arg);
}

static int m2g_is_doc_node(const m2g_node *n)
{
    return n && n->doc && n == &n->doc->root;
}

static int m2g_subtree_has_id(const m2g_node *n)
{
    const m2g_node *root = n, *c;
    const char *v;
    if (!n) return 0;
    v = m2g_node_attr((m2g_node *)n, "id");
    if (v && v[0]) return 1;
    c = n->first;
    while (c) {
        v = m2g_node_attr((m2g_node *)c, "id");
        if (v && v[0]) return 1;
        if (c->first) { c = c->first; continue; }
        while (c && c != root && !c->next) c = c->parent;
        if (!c || c == root) break;
        c = c->next;
    }
    return 0;
}

static nj_status m2g_check_child_move(nj_vm *vm, m2g_node *parent,
                                      m2g_node *child)
{
    if (!child || !parent)
        return nj_throw(vm, "java/lang/NullPointerException", "child is null");
    if (!parent->doc || child->doc != parent->doc)
        return m2g_dom(vm, DOM_WRONG_DOCUMENT_ERR, "different document");
    if (m2g_is_doc_node(parent))
        return m2g_dom(vm, DOM_HIERARCHY_REQUEST_ERR,
                       "Document nodes do not accept children");
    if (child == parent)
        return m2g_dom(vm, DOM_HIERARCHY_REQUEST_ERR, "node cannot contain itself");
    if (m2g_is_doc_node(child))
        return m2g_dom(vm, DOM_HIERARCHY_REQUEST_ERR, "document root not insertable");
    if (m2g_node_is_ancestor(child, parent))
        return m2g_dom(vm, DOM_HIERARCHY_REQUEST_ERR, "cycle in document tree");
    if (!child->name || !m2g_elem_supported(child->name))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "unsupported child element");
    if (child->parent && m2g_is_doc_node(child->parent) &&
        !m2g_is_doc_node(parent))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR,
                       "document root element cannot be moved");
    if (!m2g_child_allowed(parent, child->name))
        return m2g_dom(vm, DOM_HIERARCHY_REQUEST_ERR,
                       "child element not allowed in this parent");
    if (child->parent && m2g_subtree_has_id(child))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "element with id cannot be moved");
    if (!m2g_use_subtree_valid(parent->doc, child))
        return m2g_dom(vm, DOM_INVALID_STATE_ERR, "invalid use reference in subtree");
    return NJ_OK;
}

static void m2g_after_dom_change(nj_vm *vm, m2g_node *target,
                                 m2g_node *subtree, nj_ref owner)
{
    if (!target || !target->doc || !target->doc->image) return;
    if (m2g_subtree_has_animation(subtree))
        m2g_anim_rebuild(vm, target->doc);
    m2g_image_reconcile(vm, target->doc->image, owner);
    m2g_image_changed(vm, target->doc->image);
}

NJFN(m2g_node_append_child)
{
    nj_ref self = NJ_THIS(args);
    nj_ref arg = NJ_ARG_REF(args, 0);
    m2g_node *n = m2g_arg_node(vm, self);
    m2g_node *c = m2g_arg_node(vm, arg);
    nj_ref owner = m2g_owner(vm, self);
    nj_status st;
    if (!n) return nj_throw(vm, "java/lang/NullPointerException", "node is null");
    if (!c) return nj_throw(vm, "java/lang/NullPointerException", "newChild is null");
    st = m2g_check_child_move(vm, n, c);
    if (st != NJ_OK) return st;
    m2g_node_append(n->doc, n, c);
    m2g_after_dom_change(vm, n, c, owner);
    ret->r = arg;
    return NJ_OK;
}

NJFN(m2g_node_remove_child)
{
    nj_ref self = NJ_THIS(args);
    nj_ref arg = NJ_ARG_REF(args, 0);
    m2g_node *n = m2g_arg_node(vm, self);
    m2g_node *c = m2g_arg_node(vm, arg);
    nj_ref owner = m2g_owner(vm, self);
    if (!n) return nj_throw(vm, "java/lang/NullPointerException", "node is null");
    if (!c) return nj_throw(vm, "java/lang/NullPointerException", "oldChild is null");
    if (m2g_is_doc_node(n))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "cannot remove document root");
    if (c->parent != n)
        return m2g_dom(vm, DOM_NOT_FOUND_ERR, "child not found");
    if (m2g_subtree_has_id(c))
        return m2g_dom(vm, DOM_INVALID_ACCESS_ERR, "element with id cannot be removed");
    m2g_node_detach(c);
    m2g_after_dom_change(vm, n, c, owner);
    ret->r = arg;
    return NJ_OK;
}

NJFN(m2g_node_native_insert_before)
{
    nj_ref self = NJ_THIS(args);
    nj_ref arg = NJ_ARG_REF(args, 0);
    nj_ref refa = NJ_ARG_REF(args, 1);
    m2g_node *n = m2g_arg_node(vm, self);
    m2g_node *c = m2g_arg_node(vm, arg);
    m2g_node *r = refa ? m2g_arg_node(vm, refa) : NULL;
    nj_ref owner = m2g_owner(vm, self);
    nj_status st;
    if (!n) return nj_throw(vm, "java/lang/NullPointerException", "node is null");
    if (!c) return nj_throw(vm, "java/lang/NullPointerException", "newChild is null");
    st = m2g_check_child_move(vm, n, c);
    if (st != NJ_OK) return st;
    if (refa) {
        if (!r) return nj_throw(vm, "java/lang/NullPointerException", "refChild is null");
        if (r->parent != n) return m2g_dom(vm, DOM_NOT_FOUND_ERR, "refChild not a child");
        if (r == c) { ret->r = arg; return NJ_OK; }
    }
    m2g_node_insert_before(n->doc, n, c, r);
    m2g_after_dom_change(vm, n, c, owner);
    ret->r = arg;
    return NJ_OK;
}

NJFN(m2g_doc_get_document_element)
{
    nj_ref self = NJ_THIS(args);
    m2g_node *n = m2g_arg_node(vm, self);
    nj_ref owner = m2g_owner(vm, self);
    if (!n || !n->doc || !n->doc->root_elem) { ret->r = NULL; return NJ_OK; }
    ret->r = m2g_wrap_node(vm, owner, n->doc->root_elem);
    return ret->r ? NJ_OK : NJ_ERR;
}

NJFN(m2g_doc_native_get_element_by_id)
{
    nj_ref self = NJ_THIS(args);
    nj_ref ids = NJ_ARG_REF(args, 0);
    m2g_node *n = m2g_arg_node(vm, self);
    nj_ref owner = m2g_owner(vm, self);
    char id[512];
    m2g_node *r;
    if (!ids) return nj_throw(vm, "java/lang/NullPointerException", "id is null");
    if (!n || !n->doc) { ret->r = NULL; return NJ_OK; }
    m2g_jstr(vm, ids, id, (int)sizeof(id));
    r = m2g_doc_get_element_by_id(n->doc, id);
    if (!r) { ret->r = NULL; return NJ_OK; }
    ret->r = m2g_wrap_node(vm, owner, r);
    return ret->r ? NJ_OK : NJ_ERR;
}

NJFN(m2g_doc_create_element_ns)
{
    nj_ref self = NJ_THIS(args);
    nj_ref ns = NJ_ARG_REF(args, 0);
    nj_ref qn = NJ_ARG_REF(args, 1);
    m2g_node *n = m2g_arg_node(vm, self);
    nj_ref owner = m2g_owner(vm, self);
    char nbuf[512], qbuf[512];
    m2g_node *e;
    if (!ns) return nj_throw(vm, "java/lang/NullPointerException", "namespaceURI is null");
    if (!qn) return nj_throw(vm, "java/lang/NullPointerException", "qualifiedName is null");
    if (!n || !n->doc) return nj_throw(vm, "java/lang/NullPointerException", "document is null");
    m2g_jstr(vm, qn, qbuf, (int)sizeof(qbuf));
    m2g_jstr(vm, ns, nbuf, (int)sizeof(nbuf));
    if (!m2g_ceq(nbuf, M2G_NS_SVG))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "only the SVG namespace is supported");
    if (!m2g_elem_supported(qbuf))
        return m2g_dom(vm, DOM_NOT_SUPPORTED_ERR, "unsupported element name");
    e = m2g_doc_create_element(vm, n->doc, M2G_NS_SVG, qbuf);
    if (!e) return nj_throw_oom(vm);
    ret->r = m2g_wrap_node(vm, owner, e);
    return ret->r ? NJ_OK : NJ_ERR;
}

#include "nj_lib_m2g_api.inc"
#include "nj_lib_m2g_m2g.inc"
#include "nj_lib_m2g_classes.inc"

void m2g_image_changed(nj_vm *vm, m2g_image *img)
{
    nj_ref anim;
    if (!vm || !img || !img->owner) return;
    anim = m2g_rget(vm, img->owner, CN_SVGIMAGE, "_anim", D_SVGANIMATOR);
    if (!anim) return;
    if (m2g_anim_state(vm, anim) == 2) m2g_anim_repaint(vm, anim);
}
