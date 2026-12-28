/*
 * nano_j2me - src/midp/nj_m2g.h
 *
 * Internal contract for the JSR-226 (Mobile SVG / M2G) DOM, SVG model and
 * renderer.  The Java-facing classes live in nj_lib_m2g.c; the XML parser,
 * DOM tree, traits and small software rasterizer live in nj_m2g_svg.c.
 */
#ifndef NJ_M2G_H
#define NJ_M2G_H

#include "nj_midp.h"

typedef struct m2g_attr {
    char *name;
    char *value;
} m2g_attr;

typedef struct m2g_node m2g_node;
typedef struct m2g_doc m2g_doc;
typedef struct m2g_point m2g_point;
typedef struct m2g_image m2g_image;
typedef struct m2g_res m2g_res;
typedef struct m2g_anim m2g_anim;

struct m2g_node {
    m2g_doc *doc;
    m2g_node *parent;
    m2g_node *first;
    m2g_node *last;
    m2g_node *next;
    char *name;                 /* local tag name, or "#document" */
    char *ns;                   /* namespace URI, or NULL */
    char *text;                 /* only kept for <text> content */
    m2g_attr *attrs;
    int nattrs;
    int capattrs;
    m2g_attr *ovr;              /* animation overrides (presentation values) */
    int novr;
    int capovr;
    void *listeners;            /* owned by nj_lib_m2g.c */
    int wrapper_slot;           /* 1-based Java wrapper cache slot, 0 = none */
    m2g_anim *anim;             /* set on SMIL animation elements */
};

struct m2g_point {
    float x, y;
    m2g_doc *live;
};

struct m2g_doc {
    m2g_node root;              /* "#document" node */
    m2g_node *root_elem;        /* <svg> */
    int width;
    int height;
    float current_scale;
    float current_rotate;
    float current_time;
    float current_tx;
    float current_ty;
    m2g_node *focus;
    m2g_point current_translate;
    m2g_image *image;
    m2g_anim *anims;
};

struct m2g_res {
    char *uri;
    unsigned char *data;
    nj_u4 len;
    nj_u4 *pixels;              /* decoded ARGB8888 image, host memory */
    int pw;
    int ph;
    int decoded;
    int decode_ok;
    int requested;
    int complete;
    m2g_res *next;
};

struct m2g_image {
    m2g_doc *doc;
    int width;
    int height;
    int activated;
    char *base;
    m2g_res *res;
    nj_ref owner;
    float time_inc;
    int playing;
    int paused;
};

typedef struct m2g_matrix {
    float a, b, c, d, e, f;
} m2g_matrix;

typedef struct m2g_rect {
    float x, y, w, h;
} m2g_rect;

typedef struct m2g_color {
    int r, g, b;
} m2g_color;

typedef struct m2g_path_cmd {
    char cmd;
    float p[8];
    int nparam;
} m2g_path_cmd;

typedef struct m2g_path {
    int count;
    int cap;
    int bad;
    m2g_path_cmd *cmd;
} m2g_path;

enum {
    M2G_ANIM_ANIMATE = 0,
    M2G_ANIM_SET = 1,
    M2G_ANIM_COLOR = 2,
    M2G_ANIM_TRANSFORM = 3
};

struct m2g_anim {
    m2g_anim *next;
    m2g_node *target;
    char *attr;
    char *values;
    char *from;
    char *to;
    char *by;
    float begin;
    float dur;
    float end_time;
    float *manual_begins;
    float *manual_ends;
    int nmanual_begin;
    int nmanual_end;
    int capmanual_begin;
    int capmanual_end;
    float repeat;
    int kind;
    int ttype;                  /* animateTransform: 0 translate, 1 scale, 2 rotate */
    int has_dur;
    int has_end;
    int has_begin;
    int fill_freeze;
    int begin_click;
    int calc;                   /* 0 linear, 1 discrete, 2 paced, 3 spline */
    int nkeys;
    float key_times[32];
    int nsp;
    float key_splines[31 * 4];
};

/* SVG namespace URIs */
#define M2G_NS_SVG   "http://www.w3.org/2000/svg"
#define M2G_NS_XLINK "http://www.w3.org/1999/xlink"

/* Parser / model ---------------------------------------------------- */
m2g_doc *m2g_doc_parse(nj_vm *vm, const unsigned char *data, size_t len,
                       char *err, size_t errcap);
m2g_doc *m2g_doc_new_empty(nj_vm *vm);
void m2g_doc_destroy_children(nj_vm *vm, m2g_node *n);
void m2g_doc_destroy(nj_vm *vm, m2g_doc *d);
m2g_image *m2g_image_new(nj_vm *vm, m2g_doc *doc, int width, int height);
m2g_node *m2g_doc_root(m2g_doc *d);
m2g_node *m2g_doc_root_element(m2g_doc *d);
m2g_node *m2g_doc_create_element(nj_vm *vm, m2g_doc *d, const char *ns,
                                 const char *qname);
m2g_node *m2g_doc_get_element_by_id(m2g_doc *d, const char *id);
int m2g_elem_supported(const char *name);
int m2g_child_allowed(const m2g_node *parent, const char *child);
int m2g_use_subtree_valid(m2g_doc *d, m2g_node *subtree);
int m2g_node_is_ancestor(m2g_node *anc, m2g_node *node);
void m2g_node_detach(m2g_node *n);
void m2g_node_append(m2g_doc *d, m2g_node *parent, m2g_node *child);
void m2g_node_insert_before(m2g_doc *d, m2g_node *parent, m2g_node *child,
                            m2g_node *ref);
const char *m2g_node_attr(m2g_node *n, const char *name);
const char *m2g_node_override(const m2g_node *n, const char *name);
void m2g_node_set_attr(nj_vm *vm, m2g_node *n, const char *name,
                       const char *value);
void m2g_node_remove_attr(nj_vm *vm, m2g_node *n, const char *name);
void m2g_node_set_override(nj_vm *vm, m2g_node *n, const char *name,
                           const char *value);
void m2g_node_clear_overrides(nj_vm *vm, m2g_node *n);
void m2g_anim_init(nj_vm *vm, m2g_doc *d);
void m2g_anim_rebuild(nj_vm *vm, m2g_doc *d);
void m2g_anim_update(nj_vm *vm, m2g_doc *d, float time);
void m2g_anim_free(nj_vm *vm, m2g_doc *d);
int m2g_node_is_animation(const m2g_node *n);
int m2g_subtree_has_animation(const m2g_node *n);
void m2g_anim_begin(nj_vm *vm, m2g_node *n, float offset);
void m2g_anim_end(nj_vm *vm, m2g_node *n, float offset);
int m2g_anim_underlying(m2g_node *n, const char *name, char *out, size_t cap);
char *m2g_strdup_n(nj_vm *vm, const char *s, size_t len);
char *m2g_strdup(nj_vm *vm, const char *s);
void m2g_set_id(nj_vm *vm, m2g_node *n, const char *id);

/* Paths ------------------------------------------------------------- */
m2g_path *m2g_path_new(nj_vm *vm);
m2g_path *m2g_path_new_from_d(nj_vm *vm, const char *d);
void m2g_path_add(nj_vm *vm, m2g_path *p, char cmd, float a, float b,
                  float c, float d, float e, float f, int n);
void m2g_path_clear(m2g_path *p);

/* Matrix helpers ---------------------------------------------------- */
void m2g_mat_ident(m2g_matrix *m);
void m2g_mat_mul(m2g_matrix *m, const m2g_matrix *n);
void m2g_mat_translate(m2g_matrix *m, float tx, float ty);
void m2g_mat_scale(m2g_matrix *m, float sx, float sy);
void m2g_mat_rotate(m2g_matrix *m, float degrees);
void m2g_mat_skewx(m2g_matrix *m, float degrees);
void m2g_mat_skewy(m2g_matrix *m, float degrees);
void m2g_mat_apply(const m2g_matrix *m, float x, float y, float *ox, float *oy);
int m2g_mat_parse(const char *s, m2g_matrix *out);
void m2g_view_matrix(const float vb[4], float vw, float vh, const char *par,
                     m2g_matrix *out);
void m2g_doc_view_matrix(const m2g_doc *d, float vw, float vh,
                         m2g_matrix *out);
int m2g_node_screen_ctm(const m2g_doc *d, const m2g_node *n,
                        float vw, float vh, m2g_matrix *out);
void m2g_node_local_bbox(nj_vm *vm, m2g_node *n, float b[4], int *has);
void m2g_node_viewport(const m2g_node *n, float *vw, float *vh);

/* Traits and points ------------------------------------------------- */
int m2g_color_parse(const char *s, int *r, int *g, int *b);
int m2g_parse_float(const char *s, float *out);
int m2g_parse_float_list(const char *s, float *out, int max);
int m2g_parse_length(const char *s, float *out);

/* Rendering --------------------------------------------------------- */
int m2g_render_image(nj_vm *vm, m2g_image *img, nj_ref graphics,
                     int x, int y, float alpha);
void m2g_notify_external(nj_vm *vm, m2g_image *img, nj_ref image_obj,
                         nj_ref handler);
void m2g_image_reconcile(nj_vm *vm, m2g_image *img, nj_ref image_obj);
void m2g_image_on_href_change(nj_vm *vm, m2g_node *n);
void m2g_image_changed(nj_vm *vm, m2g_image *img);
m2g_res *m2g_image_lookup_res(nj_vm *vm, m2g_image *img, const char *href);
void m2g_uri_resolve(const char *base, const char *href, char *out, size_t cap);

#endif /* NJ_M2G_H */
